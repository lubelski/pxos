// Timer: a countdown set in minutes and seconds, with presets, Start,
// Pause, Resume and Reset; its alert when it goes off, wherever the person
// is, with the screen blinking and the frontlight pulsing; and its state
// kept at every change (as-timer), so it runs through sleep and a restart
// (docs/timer.md). The countdown itself is in timer.h.
#include <algorithm>
#include <cstdio>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"

namespace ui {

namespace {

constexpr AppPref kTimerStateList[] = {{"state", nullptr, nullptr, 0, 0},
                                       {"duration", nullptr, nullptr, 0, 0},  // 0: the default, 5:00
                                       {"end-lo", nullptr, nullptr, 0, 0},
                                       {"end-hi", nullptr, nullptr, 0, 0},
                                       {"left-ms", nullptr, nullptr, 0, 0}};
static_assert(sizeof(kTimerStateList) / sizeof(kTimerStateList[0]) == Timer::kStateWords);

// The alert, the size of Categories' alerts.
constexpr int kTimerDoneW = 464, kTimerDoneH = 296;

// The presets, in minutes.
constexpr int kPresets[5] = {1, 3, 5, 10, 25};
constexpr const char* kPresetNames[5] = {"1", "3", "5", "10", "25"};
// The spinners step the minutes by 1 and the seconds by 5.
constexpr int kSecondsStep = 5;

// The blinks (docs/timer.md): a burst every kBlinkEveryMs, each burst
// inverted for kBlinkOnMs, back for as long, inverted again, back; for
// kBlinkForMs or until OK. Each step is one fast refresh.
constexpr uint32_t kBlinkEveryMs = 5000;
constexpr uint32_t kBlinkOnMs = 700;
constexpr uint32_t kBlinkForMs = 60000;

bool blinkInvertedAt(uint32_t sinceMs) {
  const uint32_t p = sinceMs % kBlinkEveryMs;
  return p < kBlinkOnMs || (p >= 2 * kBlinkOnMs && p < 3 * kBlinkOnMs);
}

// "2026-11-29T09:46:00" for the log.
void isoClock(int64_t ms, char* out, size_t len) {
  const DateTime t = fromSeconds(ms / 1000);
  std::snprintf(out, len, "%04d-%02d-%02dT%02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

void spinner(Surface& s, const Rect& r, bool up) {
  s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), kWhite);
  s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), 3, kBlack);
  const float cx = r.x + r.w / 2.0f, y = r.y + r.h / 2.0f - 5;
  const float pts[] = {cx - 11, up ? y + 10 : y, cx, up ? y : y + 10, cx + 11, up ? y + 10 : y};
  s.polyline(pts, 3, 3, kBlack);
}

}  // namespace

const AppPrefsSpec kTimerState = {"timer", nullptr, 1, kTimerStateList, Timer::kStateWords, AppPrefsKind::Unsaved};

int64_t App::timerMsLeft(uint32_t nowMs) const {
  return timer_.state() == TimerState::Running ? timer_.msLeft(clockMs(nowMs)) : -1;
}

void App::saveTimerState(const char* why) {
  uint32_t v[Timer::kStateWords];
  timer_.save(v);
  const bool changed = setAppState(timerState_, v);
  char end[24];
  isoClock(timer_.endMs(), end, sizeof(end));
  log("ui: timer state=%s duration=%d end=%s changed=%d why=%s", timerStateName(timer_.state()), timer_.duration(),
      timer_.state() == TimerState::Running || timer_.state() == TimerState::Done ? end : "none", changed ? 1 : 0,
      why);
}

void App::loadTimerState() {
  if (timerState_ < 0) return;
  uint32_t v[Timer::kStateWords];
  for (int i = 0; i < Timer::kStateWords; ++i) v[i] = appPrefs_.get(timerState_, i);
  timer_.load(v, clockMs(nowMs_));
  char end[24];
  isoClock(timer_.endMs(), end, sizeof(end));
  log("ui: timer load state=%s duration=%d end=%s", timerStateName(timer_.state()), timer_.duration(),
      timer_.state() == TimerState::Running || timer_.state() == TimerState::Done ? end : "none");
  // Gone off before the restart, and never seen: its alert, without the
  // blinks. One still running goes off at the first tick() past its end.
  if (timer_.state() == TimerState::Done) timerDoneWaiting_ = true;
}

App::TimerLayout App::timerLayout() const {
  TimerLayout l;
  l.dx = (area().w - kScreenW) / 2;
  // Lower where there is room (upright, the keyboard closed).
  l.top = buttonsTop() - chrome::kTitleH >= 560 ? 96 : 72;
  const int x = l.dx;
  l.minutes = {x + 12, l.top, 168, 140};
  l.seconds = {x + 220, l.top, 168, 140};
  l.up = {x + 400, l.top, 68, 66};
  l.down = {x + 400, l.top + 74, 68, 66};
  l.presetsCaption = l.top + 150;
  for (int i = 0; i < 5; ++i) l.presets[i] = {x + 12 + i * 93, l.top + 178, 84, 56};
  l.status = l.top + 254;
  l.first = lowerLeftButton(x + 16, 130);
  l.second = lowerLeftButton(x + 162, 150);
  return l;
}

Refresh App::openTimer() {
  screen_ = Screen::Timer;
  timerShown_ = -1;
  log("ui: timer open state=%s duration=%d left_ms=%lld", timerStateName(timer_.state()), timer_.duration(),
      static_cast<long long>(timer_.msLeft(clockMs(nowMs_))));
  return Refresh::Fast;
}

Refresh App::startTimer(int seconds, uint32_t nowMs, const char* from) {
  nowMs_ = nowMs;
  if (seconds < 1 || seconds > kTimerMaxSeconds) {
    log("ui: timer refused reason=range seconds=%d from=%s", seconds, from);
    return Refresh::None;
  }
  // Whatever it was doing, it starts again at this duration.
  const bool alertUp = overlay_ == Overlay::TimerDone || blinking_;
  if (timer_.state() == TimerState::Done) dismissTimer(from);
  timer_.reset();
  timer_.setDuration(seconds);
  timer_.start(clockMs(nowMs));
  char end[24];
  isoClock(timer_.endMs(), end, sizeof(end));
  log("ui: timer start seconds=%d end=%s from=%s", seconds, end, from);
  saveTimerState("start");
  if (asleep_) return Refresh::None;
  if (alertUp) return noteRefresh(fullRefresh());
  return screen_ == Screen::Timer && overlay_ == Overlay::None ? noteRefresh(Refresh::Fast) : Refresh::None;
}

Refresh App::tapTimer(int x, int y) {
  const TimerLayout l = timerLayout();
  const int64_t now = clockMs(nowMs_);
  const TimerState st = timer_.state();
  if (l.first.contains(x, y)) {
    char end[24];
    if (st == TimerState::Idle) {
      if (!timer_.start(now)) return Refresh::None;  // 0:00
      isoClock(timer_.endMs(), end, sizeof(end));
      log("ui: timer start seconds=%d end=%s from=tap", timer_.duration(), end);
      saveTimerState("start");
    } else if (st == TimerState::Running) {
      timer_.pause(now);
      log("ui: timer pause left_ms=%lld", static_cast<long long>(timer_.msLeft(now)));
      saveTimerState("pause");
    } else if (st == TimerState::Paused) {
      timer_.resume(now);
      isoClock(timer_.endMs(), end, sizeof(end));
      log("ui: timer resume left_ms=%lld end=%s", static_cast<long long>(timer_.msLeft(now)), end);
      saveTimerState("resume");
    } else {
      return Refresh::None;
    }
    return Refresh::Fast;
  }
  if (st != TimerState::Idle) {
    if (!l.second.contains(x, y)) return Refresh::None;
    timer_.reset();
    log("ui: timer reset duration=%d", timer_.duration());
    saveTimerState("reset");
    return Refresh::Fast;
  }
  // Setting the duration: a field, the spinners, a preset.
  if (l.minutes.contains(x, y) || l.seconds.contains(x, y)) {
    const int f = l.minutes.contains(x, y) ? 0 : 1;
    if (f == timerField_) return Refresh::None;
    timerField_ = f;
    return Refresh::Fast;
  }
  if (l.up.contains(x, y) || l.down.contains(x, y)) {
    const int d = l.up.contains(x, y) ? 1 : -1;
    int m = timer_.duration() / 60, sec = timer_.duration() % 60;
    if (timerField_ == 0) {
      m = (m + d + 100) % 100;
    } else {
      sec = ((sec / kSecondsStep + d) * kSecondsStep + 60) % 60;
    }
    timer_.setDuration(m * 60 + sec);
    log("ui: timer set duration=%d", timer_.duration());
    saveTimerState("set");
    return Refresh::Fast;
  }
  for (int i = 0; i < 5; ++i) {
    if (!l.presets[i].contains(x, y)) continue;
    const bool changed = timer_.setDuration(kPresets[i] * 60);
    log("ui: timer preset minutes=%d", kPresets[i]);
    if (!changed) return Refresh::None;
    saveTimerState("preset");
    return Refresh::Fast;
  }
  return Refresh::None;
}

Refresh App::tickTimer() {
  const int64_t now = clockMs(nowMs_);
  if (timer_.due(now)) return timerGoesOff();
  Refresh r = Refresh::None;
  if (blinking_) {
    const uint32_t since = nowMs_ - blinkStartMs_;
    const bool inverted = since < kBlinkForMs && blinkInvertedAt(since);
    if (since >= kBlinkForMs) {
      // A minute is enough: the alert stays, the right way round, and a
      // full refresh clears what the blinks left.
      blinking_ = blinkInverted_ = false;
      log("ui: timer blink stop why=timeout blinks=%d", blinks_);
      return fullRefresh();
    }
    if (inverted != blinkInverted_) {
      blinkInverted_ = inverted;
      if (inverted) {
        ++blinks_;
        log("ui: timer blink n=%d light=1", blinks_);
      }
      r = Refresh::Fast;
    }
  }
  // The alert, when the screen is free for it.
  if (timerDoneWaiting_) r = moreRefresh(r, openWaiting());
  // Timer's own screen: the countdown, as it moves on.
  if (screen_ == Screen::Timer && overlay_ == Overlay::None && timerShown_ >= 0 &&
      timer_.state() == TimerState::Running && timer_.shownSeconds(now) != timerShown_)
    r = moreRefresh(r, Refresh::Fast);
  return r;
}

Refresh App::timerGoesOff() {
  const int64_t now = clockMs(nowMs_);
  timer_.finish();
  char screen[96];
  describe(screen, sizeof(screen));
  log("ui: timer done late_ms=%lld %s", static_cast<long long>(now - timer_.endMs()), screen);
  saveTimerState("done");
  blinking_ = true;
  blinkInverted_ = false;
  blinkStartMs_ = nowMs_;
  blinks_ = 0;
  timerDoneWaiting_ = true;
  // A menu or a popup gives way; a dialog keeps the alert waiting for its
  // close, while the screen blinks all the same.
  if (overlay_ == Overlay::Menu || overlay_ == Overlay::Popup) {
    log("ui: close overlay=%s why=timer", overlay_ == Overlay::Menu ? "menu" : "popup");
    overlay_ = Overlay::None;
  }
  Refresh r = openWaiting();
  if (r == Refresh::None) log("ui: timer alert waits overlay=open");
  // The first blink at once.
  blinkInverted_ = true;
  ++blinks_;
  log("ui: timer blink n=%d light=1", blinks_);
  return Refresh::Fast;
}

Refresh App::dismissTimer(const char* why) {
  const uint32_t since = nowMs_ - blinkStartMs_;
  log("ui: timer dismissed why=%s after_ms=%lu blinks=%d", why, static_cast<unsigned long>(since), blinks_);
  blinking_ = blinkInverted_ = false;
  timerDoneWaiting_ = false;
  timer_.reset();
  saveTimerState("dismissed");
  if (overlay_ == Overlay::TimerDone) {
    log("ui: close overlay=timer_done why=%s", why);
    overlay_ = Overlay::None;
  }
  timerShown_ = -1;
  // The blinks leave ghosts: a full refresh, which starts the count of
  // closes again.
  return fullRefresh();
}

void App::drawTimer(Surface& s) const {
  const TimerLayout l = timerLayout();
  const int64_t now = clockMs(nowMs_);
  const Font& digits = fonts::kDigitsLarge;
  const TimerState st = timer_.state();
  char text[16];
  if (st == TimerState::Idle) {
    timerShown_ = -1;
    // The duration in two fields, as Set Time's: the one the spinners set
    // black, the digits white.
    char m[4], sec[4];
    std::snprintf(m, sizeof(m), "%d", timer_.duration() / 60);
    std::snprintf(sec, sizeof(sec), "%02d", timer_.duration() % 60);
    const Rect boxes[2] = {l.minutes, l.seconds};
    const char* values[2] = {m, sec};
    for (int f = 0; f < 2; ++f) {
      const Rect& r = boxes[f];
      if (f == timerField_) s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(10), kBlack);
      s.textCentered(digits, r.x, r.w, r.y - 8, values[f], f == timerField_ ? kWhite : kBlack);
    }
    s.textCentered(digits, l.minutes.right(), l.seconds.x - l.minutes.right(), l.top - 14, ":", kBlack);
    spinner(s, l.up, true);
    spinner(s, l.down, false);
    s.text(fonts::kStandard, l.presets[0].x, l.presetsCaption, "Minutes", kBlack);
    for (int i = 0; i < 5; ++i)
      chrome::commandButton(s, l.presets[i], kPresetNames[i], timer_.duration() == kPresets[i] * 60);
    chrome::commandButton(s, l.first, "Start", true);
    return;
  }
  // Running or paused: what is left, large, and when it ends.
  const int shown = timer_.shownSeconds(now);
  timerShown_ = st == TimerState::Running ? shown : -1;
  formatTimer(shown, text, sizeof(text));
  s.textCentered(digits, 0, area().w, l.top - 8, text, kBlack);
  char line[48];
  if (st == TimerState::Done) {
    // Under its alert, until OK: 0:00, when it went off, no buttons.
    char at[16];
    formatTime(fromSeconds(timer_.endMs() / 1000), timeFormat(), at, sizeof(at));
    std::snprintf(line, sizeof(line), "Went off at %s", at);
    s.textCentered(fonts::kStandard, 0, area().w, l.top + 170, line, kBlack);
    return;
  }
  if (st == TimerState::Running) {
    char at[16];
    formatTime(fromSeconds(timer_.endMs() / 1000), timeFormat(), at, sizeof(at));
    std::snprintf(line, sizeof(line), "Ends at %s", at);
  } else {
    char of[16];
    formatTimer(timer_.duration(), of, sizeof(of));
    std::snprintf(line, sizeof(line), "Paused, of %s", of);
  }
  s.textCentered(fonts::kStandard, 0, area().w, l.top + 170, line, kBlack);
  chrome::commandButton(s, l.first, st == TimerState::Running ? "Pause" : "Resume", true);
  chrome::commandButton(s, l.second, "Reset", false);
}

// The alert is the house alert, as Categories' are (app_categories.cpp):
// 464 px wide, standing where Set Time ends (dialogFoot()) upright, or 8 px above
// the keyboard's rule, centered turned; an icon in a circle at its left,
// the message beside it, and OK.
Rect App::timerDoneRect() const {
  const Size a = area();
  const int x = (a.w - kTimerDoneW) / 2;
  if (turned(orientation())) return {x, std::max(4, (a.h - kTimerDoneH) / 2), kTimerDoneW, kTimerDoneH};
  const int bottom = kbBelow() ? kbRuleY() - 8 : dialogFoot();
  return {x, std::max(4, bottom - kTimerDoneH), kTimerDoneW, kTimerDoneH};
}

Rect App::timerDoneOk() const {
  const Rect r = timerDoneRect();
  return {r.x + 16, r.bottom() - 72, 140, 56};
}

void App::drawTimerDone(Surface& s) const {
  const Rect r = timerDoneRect();
  chrome::dialogFrame(s, r, "Timer");
  // The icon: in the alert's circle, where Categories' alerts put "?" or
  // "!", a clock's two hands and their hub.
  const int ix = r.x + 24, iy = r.y + 80;
  s.strokeEllipse(ix, iy, 56, 56, 4, kBlack);
  const float cx = ix + 28.0f, cy = iy + 28.0f;
  s.line(cx, cy, cx, cy - 15, 4, kBlack);
  s.line(cx, cy, cx + 12, cy + 4, 4, kBlack);
  s.fillEllipse(cx - 3, cy - 3, 6, 6, kBlack);
  // "Timer done." then what it was and when: "1:00 is up, at 9:44 am."
  char of[16], at[16];
  formatTimer(timer_.duration(), of, sizeof(of));
  formatTime(fromSeconds(timer_.endMs() / 1000), timeFormat(), at, sizeof(at));
  const std::string msg = std::string("Timer done. ") + of + " is up, at " + at + ".";
  std::vector<TextLine> lines;
  const int textX = ix + 56 + 20, textW = r.right() - 20 - textX;
  wrapText(fonts::kStandard, msg, textW, lines);
  const int lh = fonts::kStandard.lineHeight;
  for (size_t i = 0; i < lines.size() && i < 4; ++i) {
    std::string l = msg.substr(static_cast<size_t>(lines[i].start), static_cast<size_t>(lines[i].end - lines[i].start));
    while (!l.empty() && l.back() == ' ') l.pop_back();
    s.text(fonts::kStandard, textX, iy + 4 + static_cast<int>(i) * lh, l.c_str(), kBlack);
  }
  chrome::commandButton(s, timerDoneOk(), "OK", true);
}

}  // namespace ui
