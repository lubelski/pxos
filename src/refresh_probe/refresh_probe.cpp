#include "refresh_probe.h"

#include <cstdio>
#include <cstring>

namespace rprobe {

const TimingCase kTimingCases[kTimingCaseCount] = {
    {"line", "LINE", Refresh::Window, kLineRect, 6},
    {"half_line", "HALF LINE", Refresh::Window, kHalfLineRect, 6},
    {"cell", "CELL", Refresh::Window, kCellRect, 6},
    {"column", "COLUMN", Refresh::Window, kColumnRect, 6},
    {"text_area", "TEXT AREA", Refresh::Window, kTextAreaRect, 6},
    {"fast", "FAST", Refresh::Fast, kLineRect, 6},
    {"line_lower", "LINE Y+4", Refresh::Window, kLineLowerRect, 4},
    {"line_tall", "LINE H60", Refresh::Window, kLineTallRect, 4},
    {"full", "FULL", Refresh::Full, kLineRect, 2},
};

namespace {

int gOverflows = 0;

constexpr int kMargin = 16;

const char* const kMenuLabels[kMenuCount] = {
    "TIME REFRESHES", "TYPING BY EYE", "LOST TAPS: PLAIN", "LOST TAPS: POLLED", "LOST TAPS: FULL", "LOST TAPS: ASYNC",
};
const char* const kMenuHints[kMenuCount] = {
    "STRIPS AND FULL SCREEN. HANDS OFF.", "LINE ONLY. WATCH FOR GHOSTS.", "LINE ONLY, NO TOUCH DURING IT",
    "LINE ONLY, TOUCH READ DURING IT",    "FULL SCREEN, NO TOUCH DURING IT", "FULL SCREEN, REDRAWN IN BACKGROUND",
};

// Each row of letter keys and where it starts.
const char* const kRows[3] = {"QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};
constexpr int kRowX[3] = {0, 24, 24};
constexpr int kKeyW = 48;
constexpr int kKeyH = 80;
constexpr int kKeyTop = 476;

const char* tapsTitle(TapMode m) {
  switch (m) {
    case TapMode::Plain:
      return "LOST TAPS: PLAIN";
    case TapMode::Polled:
      return "LOST TAPS: POLLED";
    case TapMode::Full:
      return "LOST TAPS: FULL";
    case TapMode::Async:
      return "LOST TAPS: ASYNC";
  }
  return "LOST TAPS";
}

void drawTitle(probe::Canvas& c, const char* title) {
  c.fillRect({0, 0, kW, kTitleH}, true);
  drawText(c, title, kMargin, (kTitleH - probe::Canvas::textHeight(3)) / 2, 3, false);
}

void sortSmall(uint32_t* v, int n) {
  for (int i = 1; i < n; ++i)
    for (int j = i; j > 0 && v[j - 1] > v[j]; --j) {
      const uint32_t t = v[j];
      v[j] = v[j - 1];
      v[j - 1] = t;
    }
}

struct Stats {
  uint32_t min, median, max;
};
// The median of an even count is the lower middle value.
Stats stats(const uint32_t* in, int n) {
  uint32_t v[kMaxReps];
  for (int i = 0; i < n; ++i) v[i] = in[i];
  sortSmall(v, n);
  return {v[0], v[(n - 1) / 2], v[n - 1]};
}

}  // namespace

const char* refreshName(Refresh r) {
  switch (r) {
    case Refresh::Full:
      return "full";
    case Refresh::Fast:
      return "fast";
    case Refresh::Window:
      return "window";
    case Refresh::FastAsync:
      return "fast_async";
  }
  return "?";
}

const char* screenName(Screen s) {
  switch (s) {
    case Screen::Menu:
      return "menu";
    case Screen::Timing:
      return "timing";
    case Screen::TimingDone:
      return "timing_done";
    case Screen::Typing:
      return "typing";
    case Screen::Taps:
      return "taps";
    case Screen::TapsDone:
      return "taps_done";
  }
  return "?";
}

const char* tapModeName(TapMode m) {
  switch (m) {
    case TapMode::Plain:
      return "plain";
    case TapMode::Polled:
      return "polled";
    case TapMode::Full:
      return "full";
    case TapMode::Async:
      return "async";
  }
  return "?";
}

Rect menuButton(int i) { return {kMargin, 72 + i * 108, kW - 2 * kMargin, 96}; }

Key keyAt(int i) {
  for (int row = 0; row < 3; ++row) {
    const int n = static_cast<int>(std::strlen(kRows[row]));
    if (i < n) return {{kRowX[row] + i * kKeyW, kKeyTop + row * kKeyH, kKeyW, kKeyH}, kRows[row][i]};
    i -= n;
  }
  const int y3 = kKeyTop + 2 * kKeyH;
  const int y4 = kKeyTop + 3 * kKeyH;
  switch (i) {
    case 0:
      return {{kRowX[2] + 7 * kKeyW, y3, kW - (kRowX[2] + 7 * kKeyW), kKeyH}, kKeyDelete};
    case 1:
      return {{0, y4, 120, kKeyH}, kKeyMode};
    case 2:
      return {{120, y4, 240, kKeyH}, ' '};
    case 3:
      return {{360, y4, 120, kKeyH}, kKeyClean};
    default:
      return {kNoRect, 0};
  }
}

int keyIndexAt(Point p) {
  for (int i = 0; i < kKeyCount; ++i)
    if (keyAt(i).r.contains(p)) return i;
  return -1;
}

void drawText(probe::Canvas& c, const char* s, int x, int y, int scale, bool black) {
  if (x < 0 || x + probe::Canvas::textWidth(s, scale) > kW || y < 0 || y + probe::Canvas::textHeight(scale) > kH)
    ++gOverflows;
  c.text(s, x, y, scale, black);
}

int drawWrapped(probe::Canvas& c, const char* s, int x, int y, int maxW, int scale, int pitch) {
  const int maxChars = (maxW + scale) / (6 * scale);
  char line[96];
  int n = 0;
  const char* p = s;
  for (;;) {
    while (*p == ' ') ++p;
    if (!*p) break;
    const char* w = p;
    while (*p && *p != ' ') ++p;
    const int wl = static_cast<int>(p - w);
    if (n > 0 && n + 1 + wl > maxChars) {
      line[n] = '\0';
      drawText(c, line, x, y, scale);
      y += pitch;
      n = 0;
    }
    if (n > 0) line[n++] = ' ';
    for (int i = 0; i < wl && n < static_cast<int>(sizeof(line)) - 1; ++i) line[n++] = w[i];
  }
  if (n > 0) {
    line[n] = '\0';
    drawText(c, line, x, y, scale);
    y += pitch;
  }
  return y;
}

int textOverflows() { return gOverflows; }

// ---------------------------------------------------------------------------

Probe::Probe(Device& device, const char* buildId) : d_(device), buildId_(buildId) {}

void Probe::start() { enter(Screen::Menu, "boot"); }

Timing Probe::show(Refresh kind, const Rect& window, const char* why, const char* extra) {
  inRefresh_ = true;
  const uint32_t t0 = d_.now();
  const Timing t = d_.refresh(kind, window);
  inRefresh_ = false;
  ++refreshCount_;
  armed_ = false;

  char where[96] = "";
  if (kind == Refresh::Window) {
    const PanelRect p = toPanel(window);
    std::snprintf(where, sizeof(where), " window=%d,%d,%d,%d panel=%d,%d,%d,%d takes_window=%d", window.x, window.y,
                  window.w, window.h, p.x, p.y, p.w, p.h, driverTakesWindow(window) ? 1 : 0);
  }
  char line[320];
  std::snprintf(line, sizeof(line),
                "rprobe: refresh n=%lu screen=%s why=%s kind=%s%s%s call_ms=%lu done_ms=%lu wait_ms=%lu waits=%u "
                "polls=%u t=%lu",
                static_cast<unsigned long>(refreshCount_), screenName(screen_), why, refreshName(kind), where, extra,
                static_cast<unsigned long>(t.callMs), static_cast<unsigned long>(t.doneMs),
                static_cast<unsigned long>(t.waitMs), static_cast<unsigned>(t.longWaits),
                static_cast<unsigned>(t.polls), static_cast<unsigned long>(t0));
  d_.log(line);
  flushPending();
  return t;
}

// Presses that arrived inside the refresh just finished, logged now so that
// printing never runs inside a refresh wait.
void Probe::flushPending() {
  for (int i = 0; i < pendingCount_; ++i) logPress(pending_[i].p, pending_[i].t, true, "queued");
  pendingCount_ = 0;
  if (pendingDropped_ > 0) {
    char line[96];
    std::snprintf(line, sizeof(line), "rprobe: press_log_overflow dropped=%lu",
                  static_cast<unsigned long>(pendingDropped_));
    d_.log(line);
    pendingDropped_ = 0;
  }
}

void Probe::logPress(Point p, uint32_t t, bool during, const char* result) {
  char line[200];
  if (screen_ == Screen::Taps) {
    std::snprintf(line, sizeof(line),
                  "rprobe: press n=%lu screen=taps mode=%s x=%d y=%d during_refresh=%d result=%s handled=%lu t=%lu",
                  static_cast<unsigned long>(pressCount_), tapModeName(mode_), p.x, p.y, during ? 1 : 0, result,
                  static_cast<unsigned long>(handled_ + queued_), static_cast<unsigned long>(t));
  } else {
    std::snprintf(line, sizeof(line), "rprobe: press n=%lu screen=%s x=%d y=%d during_refresh=%d result=%s t=%lu",
                  static_cast<unsigned long>(pressCount_), screenName(screen_), p.x, p.y, during ? 1 : 0, result,
                  static_cast<unsigned long>(t));
  }
  d_.log(line);
}

void Probe::enter(Screen s, const char* why) {
  if (asyncPending_) {
    d_.finishAsync();
    asyncPending_ = false;
  }
  d_.setPollDuringRefresh(false);
  screen_ = s;
  queued_ = 0;
  pendingCount_ = 0;
  updatesSinceFull_ = 0;

  char line[160];
  std::snprintf(line, sizeof(line), "rprobe: screen name=%s why=%s%s%s t=%lu", screenName(s), why,
                s == Screen::Taps || s == Screen::TapsDone ? " mode=" : "",
                s == Screen::Taps || s == Screen::TapsDone ? tapModeName(mode_) : "",
                static_cast<unsigned long>(d_.now()));
  d_.log(line);

  switch (s) {
    case Screen::Menu:
      drawMenu();
      break;
    case Screen::Timing:
      caseIdx_ = 0;
      rep_ = 0;
      drawTiming();
      break;
    case Screen::TimingDone:
      drawTimingDone();
      break;
    case Screen::Typing:
      len_ = 0;
      text_[0] = '\0';
      typingFast_ = false;
      drawTyping();
      break;
    case Screen::Taps:
      seen_ = seenDuring_ = handled_ = ignored_ = queued_ = tapRefreshes_ = 0;
      anyPress_ = false;
      asyncDirty_ = false;
      drawTaps();
      break;
    case Screen::TapsDone:
      drawTapsDone();
      break;
  }
  show(Refresh::Full, kNoRect, why);

  if (s == Screen::Timing) nextStepAt_ = d_.now() + kTimingStartMs;
  if (s == Screen::Taps) {
    intEdges0_ = d_.intEdges();
    intGroups0_ = d_.intGroups();
    if (mode_ == TapMode::Polled) d_.setPollDuringRefresh(true);
  }
}

void Probe::touchDown(Point p) {
  const uint32_t now = d_.now();
  const bool during = inRefresh_ || asyncPending_;
  ++pressCount_;
  if (screen_ == Screen::Taps) {
    tapsPress(p, now, during);
    return;
  }
  if (inRefresh_) {
    // Only the polled lost-taps run reads touch inside a refresh.
    if (pendingCount_ < kMaxPending) {
      pending_[pendingCount_++] = {p, now};
    } else {
      ++pendingDropped_;
    }
    return;
  }
  if (!armed_) {
    logPress(p, now, false, "ignored_not_released_since_refresh");
    return;
  }
  switch (screen_) {
    case Screen::Menu:
      logPress(p, now, false, "menu");
      menuTap(p);
      break;
    case Screen::Timing:
      logPress(p, now, false, "ignored_timing_running");
      break;
    case Screen::TimingDone:
      logPress(p, now, false, "to_menu");
      enter(Screen::Menu, "tap_after_timing");
      break;
    case Screen::Typing:
      typingTap(p);
      break;
    case Screen::TapsDone:
      logPress(p, now, false, "run_again");
      enter(Screen::Taps, "run_again");
      break;
    case Screen::Taps:
      break;
  }
}

void Probe::touchUp(uint32_t heldMs) {
  if (inRefresh_) return;  // never print inside a refresh wait
  char line[96];
  std::snprintf(line, sizeof(line), "rprobe: up held_ms=%lu t=%lu", static_cast<unsigned long>(heldMs),
                static_cast<unsigned long>(d_.now()));
  d_.log(line);
}

void Probe::bottomButton() {
  if (inRefresh_) {
    pendingMenu_ = true;
    return;
  }
  char line[96];
  std::snprintf(line, sizeof(line), "rprobe: bottom_button screen=%s t=%lu", screenName(screen_),
                static_cast<unsigned long>(d_.now()));
  d_.log(line);
  enter(Screen::Menu, "bottom_button");
}

void Probe::tick(bool fingerDown) {
  const uint32_t now = d_.now();
  if (!fingerDown) armed_ = true;
  if (pendingMenu_) {
    pendingMenu_ = false;
    bottomButton();
    return;
  }
  if (screen_ == Screen::Timing && static_cast<int32_t>(now - nextStepAt_) >= 0) {
    timingStep();
    return;
  }
  if (screen_ == Screen::Taps) {
    if (asyncPending_ && !d_.asyncBusy()) finishAsyncRefresh(now);
    if (anyPress_ && !asyncPending_ && queued_ == 0 && now - lastPressAt_ >= kTapsIdleMs) finishTaps();
  }
}

// --- Menu -------------------------------------------------------------------

void Probe::drawMenu() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.clear();
  drawTitle(c, "REFRESH AND TAP PROBE");
  for (int i = 0; i < kMenuCount; ++i) {
    const Rect r = menuButton(i);
    c.strokeRect(r, 4, true);
    drawText(c, kMenuLabels[i], r.x + 16, r.y + 20, 3);
    drawText(c, kMenuHints[i], r.x + 16, r.y + 60, 2);
  }
  drawText(c, "BOTTOM BUTTON: BACK TO THIS MENU", kMargin, 734, 2);
  char id[48];
  std::snprintf(id, sizeof(id), "BUILD %s", buildId_);
  for (char* q = id; *q; ++q)
    if (*q >= 'a' && *q <= 'z') *q = static_cast<char>(*q - 'a' + 'A');
  drawText(c, id, kMargin, 764, 2);
}

void Probe::menuTap(Point p) {
  for (int i = 0; i < kMenuCount; ++i) {
    if (!menuButton(i).contains(p)) continue;
    switch (i) {
      case 0:
        enter(Screen::Timing, "menu");
        return;
      case 1:
        enter(Screen::Typing, "menu");
        return;
      default:
        mode_ = static_cast<TapMode>(i - 2);
        enter(Screen::Taps, "menu");
        return;
    }
  }
}

// --- Timing test --------------------------------------------------------------

void Probe::drawTiming() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.clear();
  drawTitle(c, "TIME REFRESHES");
  drawWrapped(c,
              "HANDS OFF THE SCREEN. THE PROBE REDRAWS STRIPS ON ITS OWN, 46 TIMES IN ABOUT A MINUTE. WATCH WHICH "
              "PART FLASHES EACH TIME. THE RESULTS SHOW AT THE END.",
              kMargin, 80, kW - 2 * kMargin, 3, 36);
  int y = 472;
  drawText(c, "THE STRIPS, IN ORDER:", kMargin, y, 2);
  y += 26;
  const char* const legend[] = {
      "LINE       480 X 56, Y 336",     "HALF LINE  240 X 56, Y 336",   "CELL       24 X 56, X 8, Y 336",
      "COLUMN     24 X 400, X 8, Y 56", "TEXT AREA  480 X 400, Y 56",   "FAST       WHOLE SCREEN, FAST",
      "LINE Y+4   LINE, 4 PX LOWER",    "LINE H60   LINE, 60 PX TALL",  "FULL       WHOLE SCREEN, FULL",
  };
  for (const char* s : legend) {
    drawText(c, s, kMargin, y, 2);
    y += 24;
  }
  drawWrapped(c, "Y+4 AND H60 ARE OFF THE 8 PX GRID, SO THE DRIVER SHOULD REDRAW THE WHOLE SCREEN.", kMargin, y + 6,
              kW - 2 * kMargin, 2, 22);
}

void Probe::timingStep() {
  const TimingCase& tc = kTimingCases[caseIdx_];
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.flipRect(tc.rect);
  char extra[64];
  std::snprintf(extra, sizeof(extra), " case=%s rep=%d", tc.name, rep_ + 1);
  results_[caseIdx_][rep_] = show(tc.kind, tc.rect, "timing", extra);
  ++rep_;
  if (rep_ >= tc.reps) {
    uint32_t call[kMaxReps], wait[kMaxReps], done[kMaxReps];
    for (int i = 0; i < tc.reps; ++i) {
      call[i] = results_[caseIdx_][i].callMs;
      wait[i] = results_[caseIdx_][i].waitMs;
      done[i] = results_[caseIdx_][i].doneMs;
    }
    const Stats sc = stats(call, tc.reps), sw = stats(wait, tc.reps), sd = stats(done, tc.reps);
    char line[256];
    std::snprintf(line, sizeof(line),
                  "rprobe: summary test=timing case=%s kind=%s takes_window=%d n=%d call_ms_min=%lu call_ms_med=%lu "
                  "call_ms_max=%lu wait_ms_med=%lu done_ms_med=%lu",
                  tc.name, refreshName(tc.kind), tc.kind == Refresh::Window && driverTakesWindow(tc.rect) ? 1 : 0,
                  tc.reps, static_cast<unsigned long>(sc.min), static_cast<unsigned long>(sc.median),
                  static_cast<unsigned long>(sc.max), static_cast<unsigned long>(sw.median),
                  static_cast<unsigned long>(sd.median));
    d_.log(line);
    ++caseIdx_;
    rep_ = 0;
  }
  if (caseIdx_ >= kTimingCaseCount) {
    char line[96];
    std::snprintf(line, sizeof(line), "rprobe: summary test=timing done cases=%d", kTimingCaseCount);
    d_.log(line);
    enter(Screen::TimingDone, "timing_done");
    return;
  }
  nextStepAt_ = d_.now() + kTimingGapMs;
}

void Probe::drawTimingDone() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.clear();
  drawTitle(c, "REFRESH TIMES");
  int y = 76;
  drawText(c, "MEDIAN MS", kMargin, y, 2);
  y += 30;
  drawText(c, "CASE", kMargin, y, 2);
  drawText(c, "CALL", 160, y, 2);
  drawText(c, "WAIT", 250, y, 2);
  drawText(c, "PATH", 340, y, 2);
  y += 20;
  c.fillRect({kMargin, y, kW - 2 * kMargin, 2}, true);
  y += 12;
  for (int i = 0; i < kTimingCaseCount; ++i) {
    const TimingCase& tc = kTimingCases[i];
    uint32_t call[kMaxReps], wait[kMaxReps];
    for (int k = 0; k < tc.reps; ++k) {
      call[k] = results_[i][k].callMs;
      wait[k] = results_[i][k].waitMs;
    }
    const Stats sc = stats(call, tc.reps), sw = stats(wait, tc.reps);
    char a[16], b[16];
    std::snprintf(a, sizeof(a), "%lu", static_cast<unsigned long>(sc.median));
    std::snprintf(b, sizeof(b), "%lu", static_cast<unsigned long>(sw.median));
    const char* path = tc.kind == Refresh::Full   ? "FULL"
                       : tc.kind == Refresh::Fast ? "FAST"
                       : driverTakesWindow(tc.rect) ? "WINDOW"
                                                    : "FALLBACK";
    drawText(c, tc.label, kMargin, y, 2);
    drawText(c, a, 160, y, 2);
    drawText(c, b, 250, y, 2);
    drawText(c, path, 340, y, 2);
    y += 34;
  }
  y += 10;
  y = drawWrapped(c,
                  "CALL: HOW LONG THE DRIVER CALL TOOK. WAIT: HOW LONG THE PANEL SAID BUSY. FALLBACK: THE DRIVER "
                  "SHOULD HAVE REDRAWN THE WHOLE SCREEN. THE LOG HAS EVERY CALL.",
                  kMargin, y, kW - 2 * kMargin, 2, 24);
  drawWrapped(c, "TAP ANYWHERE FOR THE MENU.", kMargin, y + 16, kW - 2 * kMargin, 3, 30);
}

// --- Typing test ----------------------------------------------------------------

void Probe::drawTyping() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.clear();
  drawTitle(c, "TYPING BY EYE");
  drawWrapped(c,
              "TYPE ON THE KEYS. EACH KEY REDRAWS ONLY THE CURSOR LINE. IF IT LOOKS DIRTY, TAP CLEAN. THE NUMBER AT "
              "THE RIGHT COUNTS REDRAWS SINCE THE LAST CLEAN.",
              kMargin, 72, kW - 2 * kMargin, 3, 36);
  drawTypingLine();
  drawWrapped(c, "MODE WINDOW: ONLY THE LINE REDRAWS. MODE FAST: THE WHOLE SCREEN REDRAWS. TYPE SLOWLY.", kMargin,
              400, kW - 2 * kMargin, 2, 20);
  for (int i = 0; i < kKeyCount; ++i) {
    const Key k = keyAt(i);
    const Rect inner = {k.r.x + 3, k.r.y + 3, k.r.w - 6, k.r.h - 6};
    c.strokeRect(inner, 2, true);
    const int cx = k.r.x + k.r.w / 2;
    if (k.code >= 'A' && k.code <= 'Z') {
      const char s[2] = {k.code, '\0'};
      drawText(c, s, cx - probe::Canvas::textWidth(s, 4) / 2, k.r.y + 26, 4);
    } else {
      const char* label = k.code == ' '          ? "SPACE"
                          : k.code == kKeyDelete ? "DEL"
                          : k.code == kKeyClean  ? "CLEAN"
                                                 : nullptr;
      if (label) {
        drawText(c, label, cx - probe::Canvas::textWidth(label, 3) / 2, k.r.y + 30, 3);
      } else {
        const char* mode = typingFast_ ? "FAST" : "WINDOW";
        drawText(c, "MODE", cx - probe::Canvas::textWidth("MODE", 2) / 2, k.r.y + 20, 2);
        drawText(c, mode, cx - probe::Canvas::textWidth(mode, 2) / 2, k.r.y + 44, 2);
      }
    }
  }
}

// Draws only inside kLineRect, so a window refresh of it shows every change.
void Probe::drawTypingLine() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.fillRect(kLineRect, false);
  drawText(c, text_, 8, kLineRect.y + 14, 4);
  c.fillRect({8 + len_ * 24, kLineRect.y + 10, 4, 36}, true);
  char n[12];
  std::snprintf(n, sizeof(n), "%lu", static_cast<unsigned long>(updatesSinceFull_));
  drawText(c, n, kW - 8 - probe::Canvas::textWidth(n, 2), kLineRect.y + 21, 2);
}

void Probe::typingTap(Point p) {
  const uint32_t now = d_.now();
  const int i = keyIndexAt(p);
  if (i < 0) {
    logPress(p, now, false, "no_key");
    return;
  }
  const char code = keyAt(i).code;
  char key[8];
  if (code == ' ') {
    std::snprintf(key, sizeof(key), "space");
  } else if (code == kKeyDelete) {
    std::snprintf(key, sizeof(key), "del");
  } else if (code == kKeyMode) {
    std::snprintf(key, sizeof(key), "mode");
  } else if (code == kKeyClean) {
    std::snprintf(key, sizeof(key), "clean");
  } else {
    std::snprintf(key, sizeof(key), "%c", code);
  }
  char line[200];
  std::snprintf(line, sizeof(line), "rprobe: key screen=typing key=%s x=%d y=%d updates_since_full=%lu mode=%s t=%lu",
                key, p.x, p.y, static_cast<unsigned long>(updatesSinceFull_), typingFast_ ? "fast" : "window",
                static_cast<unsigned long>(now));
  d_.log(line);

  if (code == kKeyClean) {
    std::snprintf(line, sizeof(line), "rprobe: clean screen=typing updates_since_full=%lu mode=%s",
                  static_cast<unsigned long>(updatesSinceFull_), typingFast_ ? "fast" : "window");
    d_.log(line);
    updatesSinceFull_ = 0;
    drawTyping();
    show(Refresh::Full, kNoRect, "clean");
    return;
  }
  if (code == kKeyMode) {
    // The mode key's label is outside the line, so this one redraws it all.
    typingFast_ = !typingFast_;
    ++updatesSinceFull_;
    drawTyping();
    show(Refresh::Fast, kNoRect, "mode");
    return;
  }
  if (code == kKeyDelete) {
    if (len_ > 0) text_[--len_] = '\0';
  } else {
    if (len_ >= kLineMaxChars) {
      len_ = 0;
      d_.log("rprobe: line_full screen=typing restart=1");
    }
    text_[len_++] = code;
    text_[len_] = '\0';
  }
  ++updatesSinceFull_;
  drawTypingLine();
  if (typingFast_) {
    show(Refresh::Fast, kNoRect, "key");
  } else {
    show(Refresh::Window, kLineRect, "key");
  }
}

// --- Lost-taps test ---------------------------------------------------------------

void Probe::drawTaps() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.clear();
  drawTitle(c, tapsTitle(mode_));
  drawWrapped(c,
              "TAP THE BOX 20 TIMES, AS FAST AS YOU CAN, WITH ONE FINGER. COUNT YOUR TAPS. THEN STOP. THE RESULT "
              "SHOWS 3 SECONDS AFTER YOUR LAST TAP.",
              kMargin, 76, kW - 2 * kMargin, 3, 36);
  drawTapsCounter();
  const char* how = "";
  switch (mode_) {
    case TapMode::Plain:
      how = "EACH TAP REDRAWS THE LINE ABOVE. TOUCH IS NOT READ WHILE IT REDRAWS.";
      break;
    case TapMode::Polled:
      how = "EACH TAP REDRAWS THE LINE ABOVE. TOUCH IS READ WHILE IT REDRAWS.";
      break;
    case TapMode::Full:
      how = "EACH TAP REDRAWS THE WHOLE SCREEN. TOUCH IS NOT READ WHILE IT REDRAWS.";
      break;
    case TapMode::Async:
      how = d_.asyncSupported() ? "EACH TAP REDRAWS THE WHOLE SCREEN IN THE BACKGROUND. TOUCH IS READ MEANWHILE."
                                : "ASYNC IS NOT AVAILABLE ON THIS PANEL. IT RUNS AS FULL.";
      break;
  }
  drawWrapped(c, how, kMargin, 404, kW - 2 * kMargin, 2, 22);
  c.strokeRect(kTapBox, 6, true);
  const char* label = "TAP HERE";
  drawText(c, label, kW / 2 - probe::Canvas::textWidth(label, 5) / 2, kTapBox.y + kTapBox.h / 2 - 18, 5);
}

// Draws only inside kLineRect.
void Probe::drawTapsCounter() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.fillRect(kLineRect, false);
  char s[32];
  std::snprintf(s, sizeof(s), "HANDLED %lu", static_cast<unsigned long>(handled_));
  drawText(c, s, 8, kLineRect.y + 14, 4);
}

void Probe::tapsPress(Point p, uint32_t now, bool during) {
  ++seen_;
  if (during) ++seenDuring_;
  if (!anyPress_) firstPressAt_ = now;
  anyPress_ = true;
  lastPressAt_ = now;

  if (inRefresh_) {
    // Read from inside a blocking refresh (polled mode). The driver re-reads
    // the framebuffer after the wait, so nothing is drawn until it returns.
    ++queued_;
    if (pendingCount_ < kMaxPending) {
      pending_[pendingCount_++] = {p, now};
    } else {
      ++pendingDropped_;
    }
    return;
  }
  const bool needsArmed = mode_ == TapMode::Plain || mode_ == TapMode::Full;
  if (needsArmed && !armed_) {
    ++ignored_;
    logPress(p, now, during, "ignored_not_released_since_refresh");
    return;
  }
  ++handled_;
  logPress(p, now, during, "handled");
  drawTapsCounter();
  if (mode_ == TapMode::Async) {
    // The async refresh keeps its own copy of the frame, so drawing now is
    // safe; the next refresh shows it.
    asyncDirty_ = true;
    if (!asyncPending_) kickAsync();
    return;
  }
  tapsRefresh();
}

void Probe::tapsRefresh() {
  const Refresh kind = mode_ == TapMode::Full ? Refresh::Fast : Refresh::Window;
  show(kind, kLineRect, "tap");
  ++tapRefreshes_;
  // Presses queued during that refresh: count them, then show them all with
  // one more refresh, which may queue more.
  while (queued_ > 0) {
    handled_ += queued_;
    queued_ = 0;
    drawTapsCounter();
    show(kind, kLineRect, "queued_taps");
    ++tapRefreshes_;
  }
}

void Probe::kickAsync() {
  asyncDirty_ = false;
  asyncStartMs_ = d_.startAsync();
  asyncStartedAt_ = d_.now();
  asyncPending_ = true;
}

void Probe::finishAsyncRefresh(uint32_t now) {
  const uint32_t busyMs = now - asyncStartedAt_;
  const uint32_t finishMs = d_.finishAsync();
  asyncPending_ = false;
  ++refreshCount_;
  ++tapRefreshes_;
  char line[240];
  std::snprintf(line, sizeof(line),
                "rprobe: refresh n=%lu screen=taps why=tap kind=fast_async start_ms=%lu busy_ms=%lu finish_ms=%lu "
                "async_supported=%d t=%lu",
                static_cast<unsigned long>(refreshCount_), static_cast<unsigned long>(asyncStartMs_),
                static_cast<unsigned long>(busyMs), static_cast<unsigned long>(finishMs),
                d_.asyncSupported() ? 1 : 0, static_cast<unsigned long>(asyncStartedAt_ - asyncStartMs_));
  d_.log(line);
  if (asyncDirty_) kickAsync();
}

void Probe::finishTaps() {
  intEdges_ = d_.intEdges() - intEdges0_;
  intGroups_ = d_.intGroups() - intGroups0_;
  char line[320];
  std::snprintf(line, sizeof(line),
                "rprobe: summary test=taps mode=%s handled=%lu seen=%lu during_refresh=%lu ignored=%lu refreshes=%lu "
                "int_groups=%lu int_edges=%lu span_ms=%lu async_supported=%d",
                tapModeName(mode_), static_cast<unsigned long>(handled_), static_cast<unsigned long>(seen_),
                static_cast<unsigned long>(seenDuring_), static_cast<unsigned long>(ignored_),
                static_cast<unsigned long>(tapRefreshes_), static_cast<unsigned long>(intGroups_),
                static_cast<unsigned long>(intEdges_), static_cast<unsigned long>(lastPressAt_ - firstPressAt_),
                d_.asyncSupported() ? 1 : 0);
  d_.log(line);
  enter(Screen::TapsDone, "idle");
}

void Probe::drawTapsDone() {
  probe::Canvas c(d_.frameBuffer(), d_.widthBytes());
  c.clear();
  drawTitle(c, tapsTitle(mode_));
  char s[48];
  std::snprintf(s, sizeof(s), "HANDLED %lu", static_cast<unsigned long>(handled_));
  drawText(c, s, kMargin, 84, 5);
  int y = 152;
  const struct {
    const char* name;
    uint32_t value;
  } rows[] = {
      {"SEEN", seen_},
      {"SEEN MID-REFRESH", seenDuring_},
      {"REJECTED", ignored_},
      {"REFRESHES", tapRefreshes_},
      {"PULSE GROUPS", intGroups_},
  };
  for (const auto& r : rows) {
    std::snprintf(s, sizeof(s), "%s %lu", r.name, static_cast<unsigned long>(r.value));
    drawText(c, s, kMargin, y, 3);
    y += 38;
  }
  y += 10;
  const char* const notes[] = {
      "HANDLED: TAPS THE TEST COUNTED.",
      "SEEN: TOUCH-DOWNS THE FIRMWARE READ.",
      "REJECTED: SEEN, BUT THE FINGER WAS ALREADY DOWN WHEN A REDRAW ENDED.",
      "PULSE GROUPS: TOUCHES THE TOUCH CHIP SIGNALLED ON ITS INTERRUPT LINE, EVEN DURING A REDRAW.",
      "0 PULSE GROUPS MEANS THE LINE SHOWED NOTHING.",
  };
  for (const char* n : notes) y = drawWrapped(c, n, kMargin, y, kW - 2 * kMargin, 2, 22) + 8;
  y += 12;
  y = drawWrapped(c, "COMPARE HANDLED WITH THE TAPS YOU COUNTED.", kMargin, y, kW - 2 * kMargin, 3, 32);
  y += 12;
  y = drawWrapped(c, "TAP ANYWHERE TO RUN AGAIN.", kMargin, y, kW - 2 * kMargin, 3, 32);
  y += 12;
  drawWrapped(c, "BOTTOM BUTTON: MENU.", kMargin, y, kW - 2 * kMargin, 3, 32);
}

}  // namespace rprobe
