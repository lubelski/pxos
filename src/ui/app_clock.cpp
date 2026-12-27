// Clock: the time large, the weekday and the date under it, from the
// organizer's clock (the clock chip's), redrawn as the minute changes
// (docs/clock.md). Its Options menu opens Preferences' Set Time and Set
// Date.
#include <cstdio>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"

namespace ui {

namespace {

// The face: the time in Set Time's digits (Digits Large) with am or pm on
// its baseline (none on the 24-hour clock), and the date 152 px below the
// time's top.
constexpr int kDateBelow = 152;
constexpr int kHalfGap = 12;  // between the time and am or pm

int64_t minuteOf(const DateTime& t) { return toSeconds(t) / 60; }

}  // namespace

void App::drawClock(Surface& s, const DateTime& now) const {
  const Size a = area();
  const int bottom = contentBottom();
  const Font& digits = fonts::kDigitsLarge;
  const Font& half = fonts::kBold;
  const Font& date = fonts::kStandard;
  // The block, centered between the title row and the area's bottom (or the
  // keyboard's rule).
  const int blockH = kDateBelow + date.lineHeight;
  const int top = chrome::kTitleH + (bottom - chrome::kTitleH - blockH) / 2;
  if (!clockKnown_) {
    clockFaceMinute_ = -1;
    drawEmptyList(s, bottom, "Clock not set", "Options > Set Time… sets it.");
    return;
  }
  clockFaceMinute_ = minuteOf(now);
  char time[8];
  formatShortTime(now, timeFormat(), time, sizeof(time));
  // am or pm on the 12-hour clock; the 24-hour one's time stands alone.
  const char* ampm = timeFormat() == TimeFormat::TwelveHour ? amPm(now.hour) : "";
  const int tw = Surface::textWidth(digits, time);
  const int w = tw + (*ampm ? kHalfGap + Surface::textWidth(half, ampm) : 0);
  const int x = (a.w - w) / 2;
  const int baseline = top + digits.ascent;
  s.text(digits, x, top, time, kBlack);
  if (*ampm) s.text(half, x + tw + kHalfGap, baseline - half.ascent, ampm, kBlack);
  char line[48];
  formatLongDate(now, line, sizeof(line));
  s.textCentered(date, 0, a.w, top + kDateBelow, line, kBlack);
}

Refresh App::tick(uint32_t nowMs) {
  nowMs_ = nowMs;
  if (asleep_ || pressedCell_ >= 0) return Refresh::None;
  // A cover the worker finished (the library's, or the sleep screen's).
  takeCover();
  // A picture's view, in gray on the panel, is not drawn over: a fast
  // refresh would leave its gray in traces. What a timer brings shows when
  // it closes.
  if (readerPicture_ >= 0) {
    tickTimer();
    return Refresh::None;
  }
  // Clock's face, when the minute it shows has gone. Only the time's
  // digits change; on the hour the date may too,
  // and a full refresh clears what an hour of fast ones left.
  if (screen_ == Screen::Clock && overlay_ == Overlay::None && clockKnown_ && clockFaceMinute_ >= 0) {
    const DateTime t = now(nowMs);
    const int64_t minute = minuteOf(t);
    if (minute != clockFaceMinute_) {
      clockFaceMinute_ = minute;
      const Refresh r = t.minute == 0 ? fullRefresh() : Refresh::Fast;
      char time[8];
      formatShortTime(t, TimeFormat::TwelveHour, time, sizeof(time));  // the log's form, whatever the face shows
      log("ui: clock minute %s refresh=%s", time, refreshName(r));
      return noteRefresh(r);
    }
  }
  // The card's apps, as the card comes and goes, and a card app's minute.
  if (const Refresh r = moreRefresh(cardAppsTick(), scriptTick()); r != Refresh::None)
    return noteRefresh(moreRefresh(r, tickTimer()));
  // The Reader waiting for the card: the library listed, the book reopened.
  if (overlay_ == Overlay::None) {
    const Refresh r = readerTick();
    if (r != Refresh::None) return noteRefresh(moreRefresh(r, tickTimer()));
    if (const Refresh c = readerCoverTick(); c != Refresh::None) return noteRefresh(moreRefresh(c, tickTimer()));
    if (const Refresh p = readerPictureTick(); p != Refresh::None) return noteRefresh(moreRefresh(p, tickTimer()));
    if (const Refresh f = filesTick(); f != Refresh::None) return noteRefresh(moreRefresh(f, tickTimer()));
    if (const Refresh b = browserTick(); b != Refresh::None) return noteRefresh(moreRefresh(b, tickTimer()));
    sleepCoverTick();
  }
  return noteRefresh(tickTimer());
}

Refresh App::openSetTime(const char* from) {
  if (!clockKnown_) return askForClock(from);
  const DateTime t = now(nowMs_);
  editHour_ = t.hour;
  editMinute_ = t.minute;
  editField_ = 1;
  overlay_ = Overlay::SetTime;
  log("ui: dialog open name=set_time from=%s", from);
  return Refresh::Fast;
}

Refresh App::openSetDate(const char* from) {
  if (!clockKnown_) return askForClock(from);
  const DateTime t = now(nowMs_);
  editDay_ = t.day;
  editMonth_ = t.month;
  editYear_ = t.year;
  editField_ = 0;
  dueFor_ = DueFor::None;
  overlay_ = Overlay::SetDate;
  log("ui: dialog open name=set_date from=%s", from);
  return Refresh::Fast;
}

}  // namespace ui
