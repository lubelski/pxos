// Datebook: the Day, Week and Month views, typing an event's title in
// place, Event Details, Event Time, the note, Go to Date, and where
// Datebook was left. The events themselves, and which touch a day, are in
// datebook.h. The design is page "Datebook" of the PxOS Figma file;
// docs/datebook.md says it for people.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

// Day starts: 4:00 to 12:00; Day ends: 16:00 to 23:00 (the hour the last
// row shows). Each the first and last hour the Day view shows when no event
// is earlier or later. These words are stored (settings.txt); on the
// 12-hour clock the dialog shows the same hours as the 12-hour words
// (App::appPrefChoices()).
constexpr const char* kDayStartNames[] = {"4:00", "5:00", "6:00", "7:00", "8:00", "9:00", "10:00", "11:00", "12:00"};
constexpr const char* kDayStartNames12[] = {"4:00 am", "5:00 am", "6:00 am",  "7:00 am", "8:00 am",
                                            "9:00 am", "10:00 am", "11:00 am", "12:00 pm"};
constexpr int kDayStartFirst = 4;
constexpr const char* kDayEndNames[] = {"16:00", "17:00", "18:00", "19:00", "20:00", "21:00", "22:00", "23:00"};
constexpr const char* kDayEndNames12[] = {"4:00 pm", "5:00 pm", "6:00 pm", "7:00 pm",
                                          "8:00 pm", "9:00 pm", "10:00 pm", "11:00 pm"};
constexpr int kDayEndFirst = 16;

constexpr AppPref kDatebookPrefList[] = {
    {"font", "Font:", fonts::kAppFontChoices, fonts::kAppFontChoiceCount, fonts::kAppFontSystem},
    {"day-starts", "Day starts:", kDayStartNames, 9, 4},
    {"day-ends", "Day ends:", kDayEndNames, 8, 4},
};
constexpr AppPref kDatebookStateList[] = {{"view", nullptr, nullptr, 0, 0},
                                          {"day", nullptr, nullptr, 0, 0},
                                          {"note", nullptr, nullptr, 0, 0}};

constexpr const char* kViewLogNames[3] = {"day", "week", "month"};
constexpr const char* kWeekLetters[7] = {"M", "T", "W", "T", "F", "S", "S"};
constexpr const char* kWeekNames[7] = {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};

// The Day view's parts at Classic's line (design page "Datebook", row
// 1a): rows 44 px tall from 5 px under the title row, the time right-
// aligned 8 px in, a 5 px bar beside it, the title 21 px after the bar
// (room for three bars side by side), and the note mark at the right.
constexpr int kDayRowH = 44;
constexpr int kBarW = 5, kBarStep = 8, kBarRoom = 21;
// The bracket variant's "[" before a row's start and end times: a 2 px
// line (Compact's strokes), 2 px ticks 3 px past it, 2 px from the digits.
constexpr int kTimeBracketLine = 2, kTimeBracketTick = 3, kTimeBracketGap = 2;
constexpr int kTimeBracketRoom = kTimeBracketLine + kTimeBracketTick + kTimeBracketGap;
// DateBk6's rows: each event's "[" in the left margin, lanes 4 px apart.
constexpr int kDateBkLaneStep = 4;
// The Mac's events' bars in the Day view and marks in the Month view:
// solid, 2 px thinner than Datebook's own, in the middle of their place.
constexpr int kOutsideBarW = 3;
constexpr int kNoteW = 18, kNoteH = 22;
// The arrows at the title row's right end, previous and next, 44 px each,
// the touch floor, in every font.
constexpr int kArrowW = 44;
// The views' picture buttons at the foot: as tall as a button, square, and
// each picture 27 px in whole pixels, its lines 3 px as the device bar's.
constexpr int kPictureSize = 27;
// The scroll bar's column at the right.
constexpr int kScrollRoom = 28;
// The Week view's parts, in pixels in every font (owner, 2026-12-12): a
// timed bar 2 px in from its column's sides; the all-day strip's rows, up
// to three, and opened, a 20 px row for each all-day event of the busiest
// day, its mark 18 px tall. Below each view, a rule 8 px of paper above
// the buttons.
constexpr int kWeekBarInset = 2;
// Bars whose tops are less than a title's line apart (a line of Glance
// with the bar's 3 px padding) stand side by side, 2 px apart.
constexpr int kWeekTitleLineH = 18, kWeekLaneGap = 2;
constexpr int kWeekMarkRowsMost = 3;
constexpr int kWeekStripPitch = 20, kWeekStripMarkH = 18;
constexpr int kDatebookRuleAboveButtons = 8;
constexpr int kDatebookButtonsAboveBar = 8;

// Event Details (row 4): a dialog as Task Details is, a row each for the
// date, the time and the note, 68 px apart.
constexpr int kDetailsW = 464, kDetailsH = 412;
constexpr int kDetailsLabelRight = 176;
constexpr int kDetailsDateTop = 72, kDetailsTimeTop = 140, kDetailsNoteTop = 208;

// The last day a date may be: Set Date's years run to 2099.
constexpr int32_t kLastDay = static_cast<int32_t>(daysFromCivil(2099, 12, 31));

int32_t clampDay(int32_t d) { return std::max<int32_t>(0, std::min(kLastDay, d)); }

DateTime dateOf(int32_t day) { return fromSeconds(static_cast<int64_t>(day) * 86400); }

// Monday 0 to Sunday 6.
int mondayIndex(int32_t day) { return (weekdayOf(day) + 6) % 7; }

// A time of day kept as minutes from midnight, on clock `f`: "9:00 am",
// "1:30 pm" (12-hour) or "9:00", "13:30" (24-hour, as the log has it).
// The end of a day, 24:00, is midnight.
std::string clockText(int minute, TimeFormat f) {
  char buf[12];
  formatTime(minute / 60 % 24, minute % 60, f, buf, sizeof(buf));
  return buf;
}

// From `from` to `to`, joined by `dash`: on the 12-hour clock "9:00 –
// 10:00 am" when both are in one half of one day, else each whole,
// "11:00 am – 1:00 pm"; "9:00 – 10:00" on the 24-hour clock.
std::string clockSpanText(int from, int to, bool sameDay, TimeFormat f, const char* dash) {
  if (f == TimeFormat::TwelveHour && sameDay && (from / 60 % 24 < 12) == (to / 60 % 24 < 12)) {
    char digits[8];
    formatShortTime(from / 60 % 24, from % 60, f, digits, sizeof(digits));
    return digits + std::string(dash) + clockText(to, f);
  }
  return clockText(from, f) + dash + clockText(to, f);
}

// The Day view's times on the 12-hour clock, short as the Week view's
// hours: "9a" for a whole hour, "12:30p" for any other, the digits in the
// row's font and "a" or "p" after them in the small font on their
// baseline. The "a" or "p" has a column of its own, so the digits keep one
// right edge. The 24-hour clock's are "9:00" and "13:30".
int amPmRoom(const Font& small, int gap) {
  return gap + std::max(Surface::textWidth(small, "a"), Surface::textWidth(small, "p"));
}
// A time's digits as the Day view shows them: "9", "12:30" (12-hour, the
// "a" or "p" apart), "9:00", "13:30" (24-hour).
void dayDigits(int minute, TimeFormat tf, char* digits, size_t len) {
  const int hour = minute / 60 % 24, m = minute % 60;
  if (tf == TimeFormat::TwelveHour && m == 0) {
    std::snprintf(digits, len, "%d", hour12(hour));
  } else {
    formatShortTime(hour, m, tf, digits, len);
  }
}
// A time's width as the Day view sets it: `prefix` and the digits in `f`,
// and `amPm`, the room for "a" or "p" (0 on the 24-hour clock).
int dayTimeW(const Font& f, int minute, TimeFormat tf, int amPm, const char* prefix) {
  char digits[8];
  dayDigits(minute, tf, digits, sizeof(digits));
  return Surface::textWidth(f, (std::string(prefix) + digits).c_str()) + amPm;
}
// `prefix` and the time, right-aligned at `right` (its "a" or "p" in the
// room amPmRoom() keeps before `right`).
void dayTime(Surface& s, const Font& f, const Font& small, int gap, int right, int top, const std::string& prefix,
             int minute, TimeFormat tf) {
  char digits[8];
  const int hour = minute / 60 % 24;
  dayDigits(minute, tf, digits, sizeof(digits));
  if (tf == TimeFormat::TwentyFourHour) {
    s.textRight(f, right, top, (prefix + digits).c_str(), kBlack);
    return;
  }
  const int room = amPmRoom(small, gap);
  s.textRight(f, right - room, top, (prefix + digits).c_str(), kBlack);
  s.text(small, right - room + gap, top + f.ascent - small.ascent, hour < 12 ? "a" : "p", kBlack);
}

// The week's hours down its left: the widest of the day's labels.
int weekLabelsW(const Font& small, TimeFormat f) {
  int w = 0;
  for (int h = 0; h < 24; ++h) {
    char label[8];
    formatHour(h, f, label, sizeof(label));
    w = std::max(w, Surface::textWidth(small, label));
  }
  return w;
}

// "Sat 5 Dec"
std::string shortDay(int32_t day) {
  const DateTime t = dateOf(day);
  char buf[24];
  std::snprintf(buf, sizeof(buf), "%s %d %s", kWeekNames[mondayIndex(day)], t.day, monthAbbrev(t.month));
  return buf;
}

// `text` cut with an ellipsis to fit `width`.
std::string fitText(const Font& f, std::string text, int width) {
  if (Surface::textWidth(f, text.c_str()) <= width) return text;
  while (!text.empty() && Surface::textWidth(f, (text + "…").c_str()) > width) dropLastCharacter(text);
  while (!text.empty() && text.back() == ' ') text.pop_back();
  return text + "…";
}

const Font& smallFont() { return *fonts::family(FontFamily::Compact).standard; }

// A note mark, as Tasks draws one.
void noteMark(Surface& s, const Rect& n) {
  s.strokeRoundRect(n.x, n.y, n.w, n.h, Corners::all(2), 2, kBlack);
  s.fill({n.x + 4, n.y + 6, 10, 2}, kBlack);
  s.fill({n.x + 4, n.y + 11, 10, 2}, kBlack);
  s.fill({n.x + 4, n.y + 16, 7, 2}, kBlack);
}

// Event Time's digits and spinners, as Set Time's.
void valueBox(Surface& s, const Rect& r, const Font& f, int textTop, const char* text, bool selected) {
  if (selected) s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(10), kBlack);
  s.textCentered(f, r.x, r.w, textTop, text, selected ? kWhite : kBlack);
}

void spinner(Surface& s, const Rect& r, bool up) {
  s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), kWhite);
  s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), 3, kBlack);
  const float y = r.y + 28;
  const float pts[] = {static_cast<float>(r.x + 25), up ? y + 10 : y, static_cast<float>(r.x + 36), up ? y : y + 10,
                       static_cast<float>(r.x + 47), up ? y + 10 : y};
  s.polyline(pts, 3, 3, kBlack);
}

// A time of day stepped: the hour by one, the minutes by five, each
// wrapping in its own field as Set Time's do. The hour runs through the
// whole day on either clock: on the 12-hour one, Up from 11 am is 12 pm,
// and am or pm follows (unlike Set Time's, whose hour keeps its half).
int stepClock(int minute, int field, int d) {
  int h = minute / 60 % 24, m = minute % 60;
  if (field == 0) {
    h = (h + d + 24) % 24;
  } else {
    m = ((m / 5) * 5 + 5 * d + 60) % 60;
  }
  return h * 60 + m;
}

// A day stepped by its day, month or year, as Set Date steps them.
int32_t stepDate(int32_t day, int field, int d) {
  DateTime t = dateOf(day);
  if (field == 0) {
    const int dim = daysInMonth(t.year, t.month);
    t.day = (t.day - 1 + d + dim) % dim + 1;
  } else if (field == 1) {
    t.month = (t.month - 1 + d + 12) % 12 + 1;
  } else {
    t.year = std::max(2000, std::min(2099, t.year + d));
  }
  t.day = std::min(t.day, daysInMonth(t.year, t.month));
  return static_cast<int32_t>(daysFromCivil(t.year, t.month, t.day));
}

int64_t instantOf(int32_t day, int minute) { return static_cast<int64_t>(day) * kMinutesPerDay + minute; }

}  // namespace

const AppPrefsSpec kDatebookPrefs = {"datebook", "Datebook Preferences", 1, kDatebookPrefList, 3};
const AppPrefsSpec kDatebookState = {"datebook", nullptr, 1, kDatebookStateList, 3, AppPrefsKind::Unsaved};

const char* const* App::appPrefChoices(const AppPref& p) const {
  if (timeFormat() == TimeFormat::TwelveHour) {
    if (p.choices == kDayStartNames) return kDayStartNames12;
    if (p.choices == kDayEndNames) return kDayEndNames12;
  }
  return p.choices;
}

uint32_t App::datebookPref(int pref) const {
  return datebookPrefs_ < 0 ? kDatebookPrefs.prefs[pref].initial : appPrefs_.get(datebookPrefs_, pref);
}

FontFamily App::datebookFont() const {
  return fonts::appFont(datebookPref(kDatebookPrefFont), settings_.fontFamily);
}

// --- Opening, and where Datebook was left ---------------------------------------

Refresh App::openDatebook(const char* why) {
  screen_ = Screen::Datebook;
  overlay_ = Overlay::None;
  const uint32_t view = appPrefs_.get(datebookState_, kDatebookStateView);
  dbView_ = view <= 2 ? static_cast<DateView>(view) : DateView::Day;
  // From the launcher, today, as Palm's opened; after a deep sleep, the
  // day it was left on.
  const bool restoring = std::strcmp(why, "restore") == 0;
  const uint32_t day = appPrefs_.get(datebookState_, kDatebookStateDay);
  dbDay_ = restoring && day > 0 ? clampDay(static_cast<int32_t>(day - 1)) : today();
  dbPage_ = 0;
  weekShown_ = 0;
  weekStripOpen_ = false;
  evEditing_ = false;
  const uint32_t note = appPrefs_.get(datebookState_, kDatebookStateNote);
  log("ui: app state load app=datebook view=%s day=%s note=%08lx why=%s", kViewLogNames[static_cast<int>(dbView_)],
      eventDayText(dbDay_).c_str(), static_cast<unsigned long>(note), why);
  if (restoring && note && events_.indexOf(note) >= 0) return openEventNote(note, false);
  return Refresh::Fast;
}

void App::saveDatebookState(const char* why) {
  const uint32_t note = screen_ == Screen::EventNote && events_.indexOf(evNote_) >= 0 ? evNote_ : 0;
  const uint32_t v[3] = {static_cast<uint32_t>(dbView_), static_cast<uint32_t>(dbDay_ + 1), note};
  const bool changed = setAppState(datebookState_, v);
  log("ui: app state save app=datebook view=%s day=%s note=%08lx changed=%d why=%s",
      kViewLogNames[static_cast<int>(dbView_)], eventDayText(dbDay_).c_str(), static_cast<unsigned long>(note),
      changed ? 1 : 0, why);
}

Refresh App::datebookShow(DateView v, int32_t day, const char* why) {
  if (!commitEventEdit("show")) leftNotSaved();
  day = clampDay(day);
  if (v == dbView_ && day == dbDay_ && (v != DateView::Day || dbPage_ == 0)) {
    log("ui: datebook show unchanged view=%s day=%s why=%s", kViewLogNames[static_cast<int>(v)],
        eventDayText(day).c_str(), why);
    return Refresh::None;
  }
  dbView_ = v;
  dbDay_ = day;
  dbPage_ = 0;
  weekShown_ = 0;
  weekStripOpen_ = false;
  log("ui: datebook show view=%s day=%s why=%s", kViewLogNames[static_cast<int>(v)], eventDayText(day).c_str(), why);
  return Refresh::Fast;
}

Refresh App::datebookPage(int delta, const char* from) {
  if (!commitEventEdit("page")) return openAlert("Event", "Not saved", "The event store is full or not available.");
  weekShown_ = 0;
  weekStripOpen_ = false;
  if (dbView_ == DateView::Day) {
    const int pages = dayPageCount();
    // A busy day's pages first; past its last, the next day; before its
    // first, the previous day's last (design page "Datebook", row 3a).
    if ((delta > 0 && dbPage_ + 1 < pages) || (delta < 0 && dbPage_ > 0)) {
      dbPage_ += delta;
      log("ui: datebook page view=day day=%s page=%d/%d from=%s", eventDayText(dbDay_).c_str(), dbPage_ + 1, pages,
          from);
      return Refresh::Fast;
    }
  }
  return datebookStep(delta, from);
}

Refresh App::datebookStep(int delta, const char* from) {
  if (!commitEventEdit("page")) return openAlert("Event", "Not saved", "The event store is full or not available.");
  weekShown_ = 0;
  weekStripOpen_ = false;
  const int32_t before = dbDay_;
  switch (dbView_) {
    case DateView::Day: {
      const int32_t next = clampDay(dbDay_ + delta);
      if (next == dbDay_) return Refresh::None;
      // The day before opens on its last page when Up turned back to it;
      // the arrows always open a day on its first.
      const bool upToLast = delta < 0 && std::strcmp(from, "key") == 0;
      dbDay_ = next;
      dbPage_ = 0;
      if (upToLast) dbPage_ = dayPageCount() - 1;
      break;
    }
    case DateView::Week:
      dbDay_ = clampDay(dbDay_ + 7 * delta);
      break;
    case DateView::Month: {
      DateTime t = dateOf(dbDay_);
      int m = t.month - 1 + delta;
      t.year += m < 0 ? -1 : m / 12;
      t.month = (m % 12 + 12) % 12 + 1;
      if (t.year < 2000 || t.year > 2099) return Refresh::None;
      t.day = std::min(t.day, daysInMonth(t.year, t.month));
      dbDay_ = static_cast<int32_t>(daysFromCivil(t.year, t.month, t.day));
      break;
    }
  }
  if (dbDay_ == before) return Refresh::None;
  log("ui: datebook page view=%s day=%s page=%d/%d from=%s", kViewLogNames[static_cast<int>(dbView_)],
      eventDayText(dbDay_).c_str(), currentPage() + 1, pageCount(), from);
  return Refresh::Fast;
}

int32_t App::weekStartOf(int32_t day) const { return day - mondayIndex(day); }

std::string App::datebookTitle() const {
  const DateTime t = dateOf(dbDay_);
  char buf[40];
  switch (dbView_) {
    case DateView::Day:
      std::snprintf(buf, sizeof(buf), "%d %s", t.day, monthAbbrev(t.month));
      break;
    case DateView::Week: {
      const int32_t first = weekStartOf(dbDay_);
      const DateTime a = dateOf(first), b = dateOf(first + 6);
      if (a.month == b.month) {
        std::snprintf(buf, sizeof(buf), "%d – %d %s", a.day, b.day, monthAbbrev(b.month));
      } else {
        std::snprintf(buf, sizeof(buf), "%d %s – %d %s", a.day, monthAbbrev(a.month), b.day, monthAbbrev(b.month));
      }
      break;
    }
    case DateView::Month:
      std::snprintf(buf, sizeof(buf), "%s %d", monthName(t.month), t.year);
      break;
  }
  return buf;
}

// --- The Day view's rows -----------------------------------------------------------

App::DayGeom App::dayGeom() const {
  const LineLayout l = fonts::lineLayout(datebookFont());
  const fonts::Family& fam = fonts::family(datebookFont());
  DayGeom g;
  g.rowH = l.tapH(kDayRowH);
  g.top = l.titleH() + l.px(5);
  g.bottom = datebookRuleY() - l.px(4);
  // Two lines a row where the row holds them (Compact): the end under the
  // start, and a title of two lines (design page "Datebook", row 1b).
  g.lines = g.rowH >= 2 * l.line ? 2 : 1;
  const Font& f = *fam.standard;
  // On the 12-hour clock, room for "a" or "p" right after the digits, as
  // the Week view's hours have it ("9a").
  g.amPmGap = 0;
  const int amPm = timeFormat() == TimeFormat::TwelveHour ? amPmRoom(smallFont(), g.amPmGap) : 0;
  int timeW = std::max(Surface::textWidth(f, "00:00") + amPm, Surface::textWidth(smallFont(), "All day"));
  // With two lines a row, the end time under the start: today after a
  // dash; in the bracket variant, the dash gone and a "[" before the two.
  const int bracketRoom = gDayVariantBracket ? kTimeBracketRoom : 0;
  if (g.lines == 2)
    timeW = std::max(timeW, gDayVariantBracket ? Surface::textWidth(f, "00:00") + amPm + bracketRoom
                                                : Surface::textWidth(f, "–00:00") + amPm);
  g.titleRight = area().w - kScrollRoom;
  if (gDayVariantDateBk) {
    // DateBk6's rows: a "[" per event in the left margin, a lane each,
    // then the times right-aligned in one column (spacing A: as wide as
    // the widest time could be; B: as the day's widest), then the titles,
    // 8 px on. No bars.
    const std::vector<DaySlot>& slots = daySlotsShown();
    int lanes = 1;
    for (const DaySlot& sl : slots)
      if (!sl.allDay() && sl.event != -1) lanes = std::max(lanes, std::min(sl.lane, 2) + 1);
    const int bracketRoom = (lanes - 1) * kDateBkLaneStep + kTimeBracketLine + kTimeBracketTick + kTimeBracketGap;
    const fonts::Family& smallFam = fonts::family(FontFamily::Compact);
    const int boldAmPm = timeFormat() == TimeFormat::TwelveHour ? amPmRoom(*smallFam.bold, g.amPmGap) : 0;
    int digitsW = std::max(Surface::textWidth(f, "00:00") + amPm, Surface::textWidth(*fam.bold, "00:00") + boldAmPm);
    if (gDayVariantSpacing == 2) {
      digitsW = 0;
      for (const DaySlot& sl : slots) {
        if (sl.allDay()) continue;
        digitsW = std::max(digitsW, sl.endOf != -1 ? dayTimeW(*fam.bold, sl.minute, timeFormat(), boldAmPm, "")
                                                   : dayTimeW(f, sl.minute, timeFormat(), amPm, ""));
      }
    }
    bool allDayRows = gDayVariantSpacing != 2;
    for (const DaySlot& sl : slots) allDayRows = allDayRows || sl.allDay();
    const int x0 = l.px(4);
    g.timeRight = x0 + std::max(bracketRoom + digitsW, allDayRows ? Surface::textWidth(smallFont(), "All day") : 0);
    g.barX = x0;  // the brackets' first lane
    g.titleX = g.timeRight + 6;  // the "a" or "p"'s own 2 px of paper after it make 8
    return g;
  }
  if (gDayVariantSpacing == 0) {
    g.timeRight = l.px(8) + timeW;
    g.barX = g.timeRight + 5;
    g.titleX = g.barX + kBarRoom;
    return g;
  }
  // The variants (a round for the owner to choose from): the Week view's
  // edge margin, 4 px from the time to the bars, as many bars side by side
  // as the day needs, and 8 px from them to the titles. Spacing B sizes
  // the time column for the times the day shows.
  const std::vector<DaySlot>& slots = daySlotsShown();
  int lanes = 1;
  for (const DaySlot& sl : slots)
    if (!sl.allDay() && sl.event != -1) lanes = std::max(lanes, std::min(sl.lane, 2) + 1);
  if (gDayVariantSpacing == 2) {
    timeW = 0;
    for (const DaySlot& sl : slots) {
      if (sl.allDay()) {
        timeW = std::max(timeW, Surface::textWidth(smallFont(), "All day"));
        continue;
      }
      const int startW = dayTimeW(f, sl.minute, timeFormat(), amPm, "");
      timeW = std::max(timeW, startW);
      const Event* e = slotEvent(sl);
      int from = 0, to = 0;
      if (g.lines == 2 && e && eventSpanOn(*e, dbDay_, from, to)) {
        if (gDayVariantBracket) {
          timeW = std::max(timeW, std::max(startW, dayTimeW(f, to, timeFormat(), amPm, "")) + bracketRoom);
        } else {
          timeW = std::max(timeW, dayTimeW(f, to, timeFormat(), amPm, "–"));
        }
      }
    }
  }
  g.timeRight = l.px(4) + timeW;
  g.barX = g.timeRight + 2;  // the "a" or "p"'s own 2 px of paper after it make 4
  g.titleX = g.barX + (lanes - 1) * kBarStep + kBarW + 8;
  return g;
}

// The Day view's variants, for a round of renders the owner chooses from;
// the one chosen stays and the switches go before anything merges.
int gDayVariantSpacing = 0;
int gDayVariantBracket = 0;
int gDayVariantDateBk = 0;

const std::vector<DaySlot>& App::daySlotsShown() const {
  const int first = kDayStartFirst + static_cast<int>(datebookPref(kDatebookPrefDayStarts));
  const int last = kDayEndFirst + static_cast<int>(datebookPref(kDatebookPrefDayEnds));
  const bool pending = evEditing_ && evEdit_.id == 0;
  events_.focus(dbDay_);
  char key[128];
  std::snprintf(key, sizeof(key), "%d/%u/%u/%d/%ld/%d/%d/%d/%ld/%d/%ld/%d", gDayVariantDateBk,
                static_cast<unsigned>(events_.collection().changes()), static_cast<unsigned>(events_.outsideVersion()),
                events_.count(), static_cast<long>(dbDay_),
                first, last, pending ? 1 : 0, static_cast<long>(evEdit_.day), evEdit_.start,
                static_cast<long>(evEdit_.endDay), evEdit_.end);
  if (daySlotsKey_ == key) return daySlots_;
  daySlotsKey_ = key;
  daySlots_ = gDayVariantDateBk ? dateBkSlots(events_.all(), dbDay_, first, last, pending ? &evEdit_ : nullptr)
                                : daySlots(events_.all(), dbDay_, first, last, pending ? &evEdit_ : nullptr);
  return daySlots_;
}

void App::dayPages(std::vector<int>& starts) const {
  const std::vector<DaySlot>& slots = daySlotsShown();
  const DayGeom g = dayGeom();
  const int n = static_cast<int>(slots.size());
  int allDay = 0;
  while (allDay < n && slots[static_cast<size_t>(allDay)].allDay()) ++allDay;
  starts.assign(1, 0);
  int start = 0;
  while (true) {
    // The rows from `start` that fit; the rule under the all-day events
    // takes 4 px where it falls inside the page.
    int y = g.top, fit = 0;
    for (int i = start; i < n; ++i) {
      if (i == allDay && allDay > 0 && i > start) y += 4;
      if (i > start && y + g.rowH > g.bottom) break;
      y += g.rowH;
      ++fit;
    }
    if (start + fit >= n) return;
    // The next page repeats the last row of this one.
    start = fit >= 2 ? start + fit - 1 : start + fit;
    starts.push_back(start);
  }
}

int App::dayPageCount() const {
  std::vector<int> starts;
  dayPages(starts);
  return static_cast<int>(starts.size());
}

void App::placeDayPage(int page, std::vector<std::pair<int, int>>& out) const {
  out.clear();
  std::vector<int> starts;
  dayPages(starts);
  const std::vector<DaySlot>& slots = daySlotsShown();
  const DayGeom g = dayGeom();
  const int n = static_cast<int>(slots.size());
  page = std::max(0, std::min(page, static_cast<int>(starts.size()) - 1));
  const int start = starts[static_cast<size_t>(page)];
  const int end = page + 1 < static_cast<int>(starts.size()) ? starts[static_cast<size_t>(page + 1)] + 1 : n;
  int allDay = 0;
  while (allDay < n && slots[static_cast<size_t>(allDay)].allDay()) ++allDay;
  int y = g.top;
  for (int i = start; i < end; ++i) {
    if (i == allDay && allDay > 0 && i > start) y += 4;
    out.push_back({i, y});
    y += g.rowH;
  }
}

const Event* App::slotEvent(const DaySlot& s) const {
  if (s.event == kPendingEvent) return &evEdit_;
  if (s.event < 0) return nullptr;
  const Event& e = events_.all()[static_cast<size_t>(s.event)];
  // The event being typed shows its title as typed.
  if (evEditing_ && evEdit_.id == e.id) return &evEdit_;
  return &e;
}

uint32_t App::slotEventId(const DaySlot& s) const {
  if (s.event < 0) return 0;
  return events_.all()[static_cast<size_t>(s.event)].id;
}

int App::dayPageOfEvent(uint32_t id) const {
  const std::vector<DaySlot>& slots = daySlotsShown();
  int row = -1;
  for (size_t i = 0; i < slots.size(); ++i) {
    const DaySlot& s = slots[i];
    if ((id == 0 && s.event == kPendingEvent) || (id != 0 && s.event >= 0 && slotEventId(s) == id)) {
      row = static_cast<int>(i);
      break;
    }
  }
  if (row < 0) return -1;
  std::vector<int> starts;
  dayPages(starts);
  // The first page that shows it: a row repeated at the top of the next
  // page belongs to the one before.
  int page = 0;
  for (size_t p = 0; p < starts.size(); ++p)
    if (starts[p] <= row) page = static_cast<int>(p);
  if (page > 0 && starts[static_cast<size_t>(page)] == row) --page;
  return page;
}

// --- Places on screen ----------------------------------------------------------------

Rect App::datebookArrow(int i) const {
  const LineLayout l = layout();
  return {area().w - (2 - i) * kArrowW, 0, kArrowW, l.titleBandH()};
}

// Datebook's buttons, New and the views, in all three views: 8 px above
// the device bar (the area's foot), lower than the system's row (16 px
// at Classic's line, 11 at Compact's), on trial here before it is the
// system's (owner, 2026-12-12). Over the keyboard, where the system's row
// is.
int App::datebookButtonsTop() const {
  const LineLayout l = layout();
  return kbBelow() ? buttonsTop() : area().h - kDatebookButtonsAboveBar - l.buttonH();
}

// The 1 px rule across the area above the buttons, with 8 px of paper
// between, in all three views: the Week view's grid and the Month view's
// end on it, the Day view's rows and its scroll bar above it.
int App::datebookRuleY() const { return datebookButtonsTop() - kDatebookRuleAboveButtons - 1; }

Rect App::datebookNewButton() const {
  static constexpr int kW[1] = {104};
  static constexpr const char* kLabels[1] = {"New"};
  const LineLayout l = layout();
  return chrome::rowButton(l, l.px(16), datebookButtonsTop(), kbBelow() ? l.buttonKeyboardH() : l.buttonH(), kW,
                           kLabels, 0);
}

// The views as picture buttons in a row after New, their borders shared,
// each square and as tall as a button (never under the touch floor). At
// Classic's line six fit across an upright screen, at Compact's eight.
Rect App::datebookViewButton(int v) const {
  const LineLayout l = layout();
  const int h = kbBelow() ? l.buttonKeyboardH() : l.buttonH();
  const int x = datebookNewButton().right() + l.buttonGap();
  return {x + v * (h - 2), datebookButtonsTop(), h, h};
}

int App::datebookViewButtonsRoom() const {
  const LineLayout l = layout();
  const int h = kbBelow() ? l.buttonKeyboardH() : l.buttonH();
  const int x = datebookNewButton().right() + l.buttonGap();
  return (area().w - l.px(16) - x - 2) / (h - 2);
}

App::WeekGeom App::weekGeom() const {
  const LineLayout l = layout();
  const fonts::Family& fam = fonts::family(datebookFont());
  WeekGeom g;
  g.timeRight = weekLabelsW(smallFont(), timeFormat()) + l.px(4);
  g.x0 = g.timeRight + l.px(6);
  // The grid runs to the area's right edge: even columns, the last taking
  // what is left over.
  g.right = area().w;
  g.colW = (g.right - g.x0) / 7;
  g.headTop = l.titleH() + 2;
  g.headH = std::max(kTouchMin, fam.bold->lineHeight + 8);
  g.markTop = g.headTop + g.headH + 2;
  // The grid's foot, a solid rule, sits 8 px of paper above the buttons.
  g.gridBottom = datebookRuleY();
  // The scale: Day starts to Day ends, earlier or later when an event of
  // the week is. The strip: as many rows as the week's busiest day has
  // all-day events, up to three.
  g.firstHour = kDayStartFirst + static_cast<int>(datebookPref(kDatebookPrefDayStarts));
  g.lastHour = kDayEndFirst + static_cast<int>(datebookPref(kDatebookPrefDayEnds));
  const int32_t first = weekStartOf(dbDay_);
  events_.focus(dbDay_);
  const std::vector<Event>& all = events_.all();
  int allDay[7] = {};
  for (const EventOnDay& h : events_.inDays(first, first + 6)) {
    const Event& e = all[static_cast<size_t>(h.event)];
    if (e.allDay() && h.day >= first && h.day < first + 7) {
      g.allDayMost = std::max(g.allDayMost, ++allDay[h.day - first]);
      continue;
    }
    int from, to;
    if (!eventSpanOn(e, h.day, from, to)) continue;
    g.firstHour = std::min(g.firstHour, from / 60);
    g.lastHour = std::max(g.lastHour, (std::max(to, from + 1) + 59) / 60);
  }
  g.lastHour = std::min(24, std::max(g.lastHour, g.firstHour + 1));
  g.markRows = std::min(kWeekMarkRowsMost, g.allDayMost);
  g.ruleY = g.markRows > 0 ? g.markTop + g.markRows * g.markPitch + 2 : g.markTop;
  g.gridTop = g.ruleY + 6;
  return g;
}

void App::weekMarks(const WeekGeom& g, std::vector<WeekMark>& out, std::vector<bool>& more) const {
  out.clear();
  more.assign(7, false);
  const int32_t first = weekStartOf(dbDay_);
  const std::vector<Event>& all = events_.all();
  const std::vector<EventOnDay> hits = events_.inDays(first, first + 6);
  for (int i = 0; i < 7; ++i) {
    const int32_t day = first + i;
    const Rect c = g.column(i);
    std::vector<int> allDay;
    std::vector<int> spanEvents;
    std::vector<OverlapSpan> spans;
    for (const EventOnDay& h : hits) {
      if (h.day != day) continue;
      const Event& e = all[static_cast<size_t>(h.event)];
      int from, to;
      if (e.allDay()) {
        allDay.push_back(h.event);
      } else if (eventSpanOn(e, day, from, to)) {
        spanEvents.push_back(h.event);
        OverlapSpan sp;
        sp.from = from;
        sp.to = std::max(to, from + 1);
        sp.top = g.yOf(std::max(sp.from, g.firstHour * 60)) + 1;
        spans.push_back(sp);
      }
    }
    // All day: a mark a row; past the rows, two marks and an ellipsis in
    // the third.
    const int n = static_cast<int>(allDay.size());
    const int rows = n <= g.markRows ? n : g.markRows - 1;
    for (int k = 0; k < rows; ++k) {
      const Event& e = all[static_cast<size_t>(allDay[static_cast<size_t>(k)])];
      WeekMark m;
      m.day = i;
      m.event = allDay[static_cast<size_t>(k)];
      m.allDay = true;
      m.startsHere = e.day >= day;
      m.endsHere = e.endDay <= day;
      const int x0 = m.startsHere ? c.x + 4 : c.x;
      const int x1 = m.endsHere ? c.right() - 4 : c.right();
      m.r = {x0, g.markTop + k * g.markPitch, x1 - x0, g.markH};
      out.push_back(m);
    }
    more[static_cast<size_t>(i)] = n > rows;
    // Timed: a bar from start to end, 2 px in from the column's sides. Where
    // events overlap, the group's first is 90% of the width at the left and
    // each later one 90% at the right, drawn over it in order of start; but
    // events whose bars start less than a title's line apart stand side by
    // side in that room, split evenly 2 px apart, so none hides another's
    // title (stackOverlaps).
    stackOverlaps(spans, kWeekTitleLineH);
    std::vector<size_t> drawn(spans.size());
    for (size_t k = 0; k < spans.size(); ++k) drawn[static_cast<size_t>(spans[k].order)] = k;
    const int inner = c.w - 2 * kWeekBarInset;
    const int narrow = (inner * 9 + 5) / 10;
    for (size_t k : drawn) {
      const OverlapSpan& sp = spans[k];
      WeekMark m;
      m.day = i;
      m.event = spanEvents[k];
      m.over = sp.over;
      // The room: the whole width, or 90% at the left (under) or right (over).
      const int roomX = c.x + kWeekBarInset + (sp.over ? inner - narrow : 0);
      const int roomW = sp.over || sp.under ? narrow : inner;
      // Its lane in the room, the last taking what is left over.
      const int laneW = std::max(1, (roomW - (sp.lanes - 1) * kWeekLaneGap) / sp.lanes);
      const int x = roomX + sp.lane * (laneW + kWeekLaneGap);
      const int w = sp.lane == sp.lanes - 1 ? roomX + roomW - x : laneW;
      const int y1 = g.yOf(std::min(sp.to, g.lastHour * 60)) - 1;
      m.r = {x, sp.top, w, std::max(4, y1 - sp.top)};
      out.push_back(m);
    }
  }
}

int App::weekStripMarks(const WeekGeom& g, std::vector<WeekStripMark>& out) const {
  out.clear();
  const int32_t first = weekStartOf(dbDay_);
  const std::vector<Event>& all = events_.all();
  // As many rows as fit above the grid's foot, the rule and its shadow
  // under them.
  const int fit = std::max(1, (g.gridBottom - g.markTop - 2 - 2 - 3) / kWeekStripPitch);
  const int rows = std::min(g.allDayMost, fit);
  // Each event a mark across its days, from its first day this week, in
  // the first row free across them: by first day, then the day's order.
  std::vector<int32_t> rowEnds(static_cast<size_t>(rows), first - 1);
  for (const EventOnDay& h : events_.inDays(first, first + 6)) {
    const Event& e = all[static_cast<size_t>(h.event)];
    if (!e.allDay() || h.day != std::max(e.day, first)) continue;
    const int32_t last = std::min(e.endDay, first + 6);
    size_t row = 0;
    while (row < rowEnds.size() && rowEnds[row] >= h.day) ++row;
    if (row == rowEnds.size()) continue;  // past the rows that fit
    rowEnds[row] = last;
    const Rect a = g.column(static_cast<int>(h.day - first)), b = g.column(static_cast<int>(last - first));
    WeekStripMark m;
    m.event = h.event;
    m.row = static_cast<int>(row);
    m.r = {a.x + kWeekBarInset, g.markTop + m.row * kWeekStripPitch, b.right() - kWeekBarInset - a.x - kWeekBarInset,
           kWeekStripMarkH};
    out.push_back(m);
  }
  return g.markTop + rows * kWeekStripPitch + 2;
}

int App::monthTop() const {
  const LineLayout l = layout();
  return l.titleH() + l.px(34);
}

// The grid runs to the area's edges: even columns, the last taking what is
// left over, and six even rows, the last taking what is left over above
// the rule, which is its foot.
Rect App::monthCell(int col, int row) const {
  const int w = area().w / 7;
  const int bottom = datebookRuleY();
  const int h = (bottom - monthTop()) / 6;
  const int x = col * w, y = monthTop() + row * h;
  return {x, y, col == 6 ? area().w - x : w, row == 5 ? bottom - y : h};
}

// --- Drawing ----------------------------------------------------------------------

void App::drawDatebook(Surface& s) const {
  events_.focus(dbDay_);
  switch (dbView_) {
    case DateView::Day:
      drawDayView(s);
      break;
    case DateView::Week:
      drawWeekView(s);
      break;
    case DateView::Month:
      drawMonthView(s);
      break;
  }
  drawDatebookFoot(s);
}

void App::drawDatebookFoot(Surface& s) const {
  const LineLayout l = layout();
  s.fill({0, datebookRuleY(), area().w, 1}, kBlack);
  chrome::commandButton(s, datebookNewButton(), "New", false, l);
  for (int v = 0; v < 3; ++v) {
    const Rect r = datebookViewButton(v);
    const bool chosen = static_cast<int>(dbView_) == v;
    // The view shown is pressed: black, its picture white.
    if (chosen) {
      s.fill(r, kBlack);
    } else {
      s.fill({r.x, r.y, r.w, 2}, kBlack);
      s.fill({r.x, r.bottom() - 2, r.w, 2}, kBlack);
      s.fill({r.x, r.y, 2, r.h}, kBlack);
      s.fill({r.right() - 2, r.y, 2, r.h}, kBlack);
    }
    drawViewPicture(s, static_cast<DateView>(v), r.x + (r.w - kPictureSize) / 2, r.y + (r.h - kPictureSize) / 2,
                    chosen ? kWhite : kBlack);
  }
  // Previous and next, at the title row's right end.
  const Rect a = datebookArrow(0), b = datebookArrow(1);
  const float cy = a.y + a.h / 2.0f;
  const float left[] = {a.x + 26.0f, cy - 10, a.x + 16.0f, cy, a.x + 26.0f, cy + 10};
  const float right[] = {b.x + 18.0f, cy - 10, b.x + 28.0f, cy, b.x + 18.0f, cy + 10};
  s.polyline(left, 3, 3, kBlack);
  s.polyline(right, 3, 3, kBlack);
}

// A view's picture, 27 px square at (x, y), in whole pixels, each a shape
// of its own that reads at a glance (owner, 2026-12-05: the shared page
// frame made them look alike): Day, a bar down the left and the day's rows
// beside it; Week, seven narrow columns; Month, a grid of small cells.
void App::drawViewPicture(Surface& s, DateView v, int x, int y, uint8_t tone) {
  switch (v) {
    case DateView::Day:
      s.fill({x + 1, y, 4, kPictureSize}, tone);
      for (int k = 0; k < 4; ++k) s.fill({x + 9, y + 1 + k * 7, kPictureSize - 10, 3}, tone);
      break;
    case DateView::Week:
      for (int k = 0; k < 7; ++k) s.fill({x + 1 + k * 4, y, 2, kPictureSize}, tone);
      break;
    case DateView::Month:
      for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) s.fill({x + 1 + c * 7, y + 1 + r * 7, 5, 5}, tone);
      break;
  }
}

void App::drawDayView(Surface& s) const {
  const LineLayout l = layout();
  const fonts::Family& fam = fonts::family(datebookFont());
  const Font& text = *fam.standard;
  const DayGeom g = dayGeom();
  const std::vector<DaySlot>& slots = daySlotsShown();
  std::vector<std::pair<int, int>> placed;
  placeDayPage(dbPage_, placed);
  if (placed.empty()) return;
  const int firstRow = placed.front().first, lastRow = placed.back().first;
  const auto rowTop = [&](int row) {
    for (const auto& p : placed)
      if (p.first == row) return p.second;
    return -1;
  };
  const int lh = text.lineHeight;
  for (const auto& [row, top] : placed) {
    const DaySlot& slot = slots[static_cast<size_t>(row)];
    const Event* e = slotEvent(slot);
    chrome::lightRule(s, g.titleX, top + g.rowH - 1, g.titleRight - g.titleX);
    // The rule under the all-day events.
    if (slot.allDay() && row + 1 < static_cast<int>(slots.size()) && !slots[static_cast<size_t>(row + 1)].allDay() &&
        row < lastRow)
      s.fill({l.px(16), top + g.rowH + 1, g.titleRight - l.px(16), 2}, kBlack);
    // The time.
    if (slot.allDay()) {
      const Font& f = smallFont();
      s.textRight(f, g.timeRight, top + (g.rowH - f.lineHeight) / 2, "All day", kBlack);
    } else if (gDayVariantDateBk) {
      // DateBk6: one time a row; an event's end on a row of its own, in
      // bold (DateBk's red).
      const bool end = slot.endOf != -1;
      dayTime(s, end ? *fam.bold : text, end ? *fonts::family(FontFamily::Compact).bold : smallFont(), g.amPmGap,
              g.timeRight, top + (g.rowH - lh) / 2 - 1, "", slot.minute, timeFormat());
    } else if (g.lines == 2 && e) {
      int from = 0, to = 0;
      eventSpanOn(*e, dbDay_, from, to);
      const int y = top + (g.rowH - 2 * lh) / 2;
      dayTime(s, text, smallFont(), g.amPmGap, g.timeRight, y, "", slot.minute, timeFormat());
      dayTime(s, text, smallFont(), g.amPmGap, g.timeRight, y + lh, gDayVariantBracket ? "" : "–", to,
              timeFormat());
      if (gDayVariantBracket) {
        // A "[" joining the start and the end: from the start's capitals to
        // the end's baseline, just left of the wider of the two, its line
        // as thick as the digits' strokes and its ticks pointing at them.
        const int amPm = timeFormat() == TimeFormat::TwelveHour ? amPmRoom(smallFont(), g.amPmGap) : 0;
        const int wide = std::max(dayTimeW(text, slot.minute, timeFormat(), amPm, ""),
                                  dayTimeW(text, to, timeFormat(), amPm, ""));
        const int x = g.timeRight - wide - kTimeBracketGap - kTimeBracketTick - kTimeBracketLine;
        const int y0 = y + text.ascent - text.caps, y1 = y + lh + text.ascent;
        const int w = kTimeBracketLine + kTimeBracketTick;
        s.fill({x, y0, kTimeBracketLine, y1 - y0}, kBlack);
        s.fill({x, y0, w, kTimeBracketLine}, kBlack);
        s.fill({x, y1 - kTimeBracketLine, w, kTimeBracketLine}, kBlack);
      }
    } else {
      dayTime(s, text, smallFont(), g.amPmGap, g.timeRight, top + (g.rowH - lh) / 2 - 1, "", slot.minute,
              timeFormat());
    }
    if (!e) continue;
    // The title, and its note mark.
    const bool typing = evEditing_ && (slot.event == kPendingEvent || (evEdit_.id && e == &evEdit_));
    int right = g.titleRight;
    if (e->outside()) {
      // The Mac's calendar's name at the right, where a note mark would be.
      const Font& f = smallFont();
      const std::string name = fitText(f, events_.calendarName(*e), (g.titleRight - g.titleX) / 3);
      s.textRight(f, g.titleRight - 4, top + (g.rowH - f.lineHeight) / 2, name.c_str(), s.gray() ? kDark : kBlack);
      right = g.titleRight - 4 - Surface::textWidth(f, name.c_str()) - 12;
    } else if (!e->note.empty()) {
      const Rect n = {g.titleRight - kNoteW - 4, top + (g.rowH - kNoteH) / 2, kNoteW, kNoteH};
      noteMark(s, n);
      right = n.x - 12;
    }
    const int room = right - g.titleX;
    if (typing) {
      // Typed in place: one line, the cursor kept in view, on a dotted
      // rule as a task's description is.
      // The text from `start`, the first character that keeps the cursor
      // inside the room.
      const std::string& shown = e->title;
      const int cursor = std::min(evCursor_, static_cast<int>(shown.size()));
      int start = 0;
      while (start < cursor && textSpanWidth(text, shown, start, cursor) > room - 4) {
        ++start;
        while (start < cursor && (static_cast<unsigned char>(shown[static_cast<size_t>(start)]) & 0xC0) == 0x80) ++start;
      }
      std::string visible = shown.substr(static_cast<size_t>(start));
      while (!visible.empty() && Surface::textWidth(text, visible.c_str()) > room) dropLastCharacter(visible);
      const int y = top + (g.rowH - lh) / 2 - 1;
      s.text(text, g.titleX, y, visible.c_str(), kBlack);
      const int cx = g.titleX + textSpanWidth(text, shown, start, cursor);
      s.fill({cx, y + 2, 2, lh - 4}, kBlack);
    } else if (g.lines == 2) {
      std::vector<TextLine> lines;
      wrapText(text, e->title, room, lines);
      const int n = std::min<int>(2, static_cast<int>(lines.size()));
      const int y = top + (g.rowH - n * lh) / 2;
      for (int i = 0; i < n; ++i) {
        const TextLine& t = lines[static_cast<size_t>(i)];
        std::string line = e->title.substr(static_cast<size_t>(t.start));
        if (i + 1 < n || static_cast<int>(lines.size()) <= 2)
          line = e->title.substr(static_cast<size_t>(t.start), static_cast<size_t>(t.end - t.start));
        while (!line.empty() && line.back() == ' ') line.pop_back();
        s.text(text, g.titleX, y + i * lh, fitText(text, line, room).c_str(), kBlack);
      }
    } else {
      s.text(text, g.titleX, top + (g.rowH - lh) / 2 - 1, fitText(text, e->title, room).c_str(), kBlack);
    }
  }
  // The bars: each timed event's, from its row to the last row it reaches,
  // side by side where events overlap. One that began on an earlier page
  // runs from the page's top.
  const int pageBottom = placed.back().second + g.rowH;
  if (gDayVariantDateBk) {
    // DateBk6's "[": from the start's time to the end's, in the left
    // margin, a lane each where events overlap; a tick at each end shown
    // on this page. The Mac's are 1 px, Datebook's own 2 px.
    const int timeTop = (g.rowH - lh) / 2 - 1;
    for (size_t r = 0; r < slots.size(); ++r) {
      const DaySlot& slot = slots[r];
      if (slot.allDay() || slot.event == -1) continue;
      const int row = static_cast<int>(r);
      if (slot.lastRow < firstRow || row > lastRow) continue;
      const bool hasEnd = slots[static_cast<size_t>(slot.lastRow)].endOf == slot.event;
      const bool startShown = row >= firstRow, endShown = hasEnd && slot.lastRow <= lastRow;
      const int y0 = startShown ? rowTop(row) + timeTop + text.ascent - text.caps : placed.front().second;
      const int y1 = endShown ? rowTop(slot.lastRow) + timeTop + text.ascent : pageBottom;
      const Event* e = slotEvent(slot);
      const int w = e && e->outside() ? 1 : kTimeBracketLine;
      const int x = g.barX + std::min(slot.lane, 2) * kDateBkLaneStep;
      s.fill({x, y0, w, y1 - y0}, kBlack);
      if (startShown) s.fill({x, y0, w + kTimeBracketTick, w}, kBlack);
      if (endShown) s.fill({x, y1 - w, w + kTimeBracketTick, w}, kBlack);
    }
    return;
  }
  for (size_t r = 0; r < slots.size(); ++r) {
    const DaySlot& slot = slots[r];
    if (slot.allDay() || slot.event == -1) continue;
    const int row = static_cast<int>(r);
    if (slot.lastRow < firstRow || row > lastRow) continue;
    const int y0 = row >= firstRow ? rowTop(row) + 4 : placed.front().second;
    const int endTop = slot.lastRow <= lastRow ? rowTop(slot.lastRow) : -1;
    const int y1 = endTop >= 0 ? endTop + g.rowH - 4 : pageBottom;
    const int x = g.barX + std::min(slot.lane, 2) * kBarStep;
    const Rect bar = {x, y0, kBarW, std::max(4, y1 - y0)};
    const Event* e = slotEvent(slot);
    if (e && e->outside()) {
      s.fill({bar.x + (kBarW - kOutsideBarW) / 2, bar.y, kOutsideBarW, bar.h}, kBlack);
    } else {
      s.fill(bar, kBlack);
    }
  }
}

namespace {

// A week bar's title (docs/datebook.md): in Glance, by words, as many lines
// as the bar holds (at most `most`), 3 px in from its edges, the lines a
// descender's foot and a row of paper apart. A bar shorter than one line
// with its padding (18 px) shows none.
constexpr int kBarTitlePad = 3;

void barTitle(Surface& s, const Rect& r, const std::string& title, uint8_t tone, int most = 1 << 20) {
  const Font& f = fonts::kGlance;
  const int drop = f.caps + f.descent, pitch = drop + 1;
  const int room = r.h - 2 * kBarTitlePad + 1;  // the last line's foot may touch the bottom pad's inner row
  const int maxLines = std::min(most, room >= drop ? 1 + (room - drop) / pitch : 0);
  // The paper after each glyph may fall in the right-hand pad.
  const int width = r.w - 2 * kBarTitlePad + 1;
  if (maxLines <= 0 || width < Surface::textWidth(f, "n")) return;
  const std::vector<std::string> lines = wrapWordsUnmarked(f, title, width, maxLines);
  const int top = r.y + kBarTitlePad - (f.ascent - f.caps);
  for (size_t k = 0; k < lines.size(); ++k)
    s.text(f, r.x + kBarTitlePad, top + static_cast<int>(k) * pitch, lines[k].c_str(), tone);
}

// A box's 1 px outline, white inside.
void outlined(Surface& s, const Rect& r) {
  s.fill(r, kWhite);
  s.fill({r.x, r.y, r.w, 1}, kBlack);
  s.fill({r.x, r.bottom() - 1, r.w, 1}, kBlack);
  s.fill({r.x, r.y, 1, r.h}, kBlack);
  s.fill({r.right() - 1, r.y, 1, r.h}, kBlack);
}

}  // namespace

void App::drawWeekView(Surface& s) const {
  const LineLayout l = layout();
  const fonts::Family& fam = fonts::family(datebookFont());
  const Font& text = *fam.standard;
  const Font& bold = *fam.bold;
  const Font& small = smallFont();
  const WeekGeom g = weekGeom();
  const int32_t first = weekStartOf(dbDay_), now = today();
  // The days' headings, "M 30"; today's in black. In the font's bold where
  // the widest fits a column, else in Compact's.
  const Font& headFont =
      Surface::textWidth(bold, "W 30") <= g.colW - 6 ? bold : *fonts::family(FontFamily::Compact).bold;
  for (int i = 0; i < 7; ++i) {
    const Rect c = g.column(i);
    char head[12];
    std::snprintf(head, sizeof(head), "%s %d", kWeekLetters[i], dateOf(first + i).day);
    const bool isToday = first + i == now;
    if (isToday) s.fill({c.x + 2, g.headTop + 2, c.w - 4, g.headH - 4}, kBlack);
    s.textCentered(headFont, c.x, c.w, g.headTop + (g.headH - headFont.lineHeight) / 2, head, isToday ? kWhite : kBlack);
  }
  s.fill({0, g.ruleY, g.right, 2}, kBlack);
  // The hours: a line each, the even hours labelled at the left, so noon
  // always is; every fourth hour where even ones are closer than a line of
  // the labels' font. A labelled hour's line is one dot in four, another's
  // one in eight. The last hour's line is the grid's foot, a solid rule,
  // and its label, which would run into it, is not shown; nor is a label
  // that would run into the rule over the grid's top (the first hour's,
  // when it is even), the same rule at the top as at the foot.
  const int hours = g.lastHour - g.firstHour;
  const int every = 2 * (g.gridBottom - g.gridTop) / hours < small.lineHeight ? 4 : 2;
  for (int h = g.firstHour; h < g.lastHour; ++h) {
    const int y = g.yOf(h * 60);
    const int top = y - small.lineHeight / 2;
    const bool labelled = h % every == 0 && top >= g.ruleY + 2 && top + small.lineHeight <= g.gridBottom;
    chrome::lightRule(s, g.x0, y, g.right - g.x0, labelled ? 4 : 8);
    if (!labelled) continue;
    char label[8];
    formatHour(h, timeFormat(), label, sizeof(label));
    s.textRight(small, g.timeRight, top, label, kBlack);
  }
  // The days' dividers, Monday's left edge too.
  for (int i = 0; i < 7; ++i) chrome::divider(s, {g.x0 + i * g.colW, g.gridTop, 1, g.gridBottom - g.gridTop});
  // The events: black bars, outlined marks for all day; an ellipsis for
  // all-day events past the marks' rows.
  std::vector<WeekMark> marks;
  std::vector<bool> more;
  weekMarks(g, marks, more);
  const std::vector<Event>& all = events_.all();
  for (size_t k = 0; k < marks.size(); ++k) {
    const WeekMark& m = marks[k];
    const bool theirs = all[static_cast<size_t>(m.event)].outside();
    // The Mac's events are outlined, white inside, not gray: a gray fill
    // left ghosts on the panel. An all-day mark is outlined either way, in
    // 1 px, and its inside stays white.
    if (m.allDay) {
      s.fill({m.r.x, m.r.y, m.r.w, 1}, kBlack);
      s.fill({m.r.x, m.r.bottom() - 1, m.r.w, 1}, kBlack);
      if (m.startsHere) s.fill({m.r.x, m.r.y, 1, m.r.h}, kBlack);
      if (m.endsHere) s.fill({m.r.right() - 1, m.r.y, 1, m.r.h}, kBlack);
    } else {
      // A bar over others has a row of paper round it where it sits on
      // them, so the two read apart.
      if (m.over)
        for (size_t b = 0; b < k; ++b) {
          if (marks[b].allDay || marks[b].day != m.day) continue;
          const Rect& u = marks[b].r;
          const int x0 = std::max(m.r.x - 1, u.x), x1 = std::min(m.r.right() + 1, u.right());
          const int y0 = std::max(m.r.y - 1, u.y), y1 = std::min(m.r.bottom() + 1, u.bottom());
          if (x1 > x0 && y1 > y0) s.fill({x0, y0, x1 - x0, y1 - y0}, kWhite);
        }
      if (theirs) {
        outlined(s, m.r);
      } else {
        s.fill(m.r, kBlack);
      }
    }
    // A timed bar's title in Glance: white on Datebook's own, black inside
    // the Mac's outline.
    if (!m.allDay) barTitle(s, m.r, all[static_cast<size_t>(m.event)].title, theirs ? kBlack : kWhite);
    // The bar shown over the headings, outlined.
    if (weekShown_ && all[static_cast<size_t>(m.event)].id == weekShown_ && m.day + first == weekShownDay_)
      s.strokeRoundRect(m.r.x - 4, m.r.y - 4, m.r.w + 8, m.r.h + 8, Corners::all(2), 2, kBlack);
  }
  // A day with more all-day events than the rows hold: Compact's ellipsis,
  // its dots in the middle of the third row. They sit on the baseline, 2 px
  // tall, and its ink is its advance less 2 px of paper at the right.
  for (int i = 0; i < 7; ++i) {
    if (!more[static_cast<size_t>(i)]) continue;
    const Rect c = g.column(i);
    const char* dots = "\xE2\x80\xA6";
    const int inkW = Surface::textWidth(small, dots) - 2;
    const int rowTop = g.markTop + (g.markRows - 1) * g.markPitch;
    s.text(small, c.x + (c.w - inkW) / 2, rowTop + (g.markH - 2) / 2 - (small.ascent - 2), dots, kBlack);
  }
  // The strip opened, over the top of the grid, which keeps its place:
  // white from the strip's top, each all-day event a mark across its days,
  // titled in Glance, then a 2 px rule and a 3 px shadow.
  if (weekStripOpen_ && g.markRows > 0) {
    std::vector<WeekStripMark> strip;
    const int foot = weekStripMarks(g, strip);
    const int top = g.headTop + g.headH;
    const Rect shadow = {0, foot + 2, g.right, 3};
    if (s.gray()) {
      s.fill(shadow, kLight);
    } else {
      s.checkerOdd(shadow, kBlack);
    }
    s.fill({0, top, g.right, foot - top}, kWhite);
    for (const WeekStripMark& m : strip) {
      outlined(s, m.r);
      barTitle(s, m.r, all[static_cast<size_t>(m.event)].title, kBlack, 1);
    }
    s.fill({0, foot, g.right, 2}, kBlack);
  }
  // The event tapped: its day, time and title over the headings, until
  // the next tap (row 2b).
  Event e;
  if (weekShown_ && shownEvent(weekShown_, e)) {
    const Rect band = {4, g.headTop, area().w - 12, g.ruleY - g.headTop};
    s.fill(band, kWhite);
    s.strokeRoundRect(band.x, band.y, band.w, band.h, Corners::all(4), 2, kBlack);
    std::string when = shortDay(weekShownDay_) + ", ";
    int from, to;
    if (e.allDay()) {
      when = e.endDay > e.day ? shortDay(e.day) + " – " + shortDay(e.endDay) + ", all day" : when + "all day";
    } else if (eventSpanOn(e, weekShownDay_, from, to)) {
      when += clockSpanText(e.start, e.end, e.endDay == e.day, timeFormat(), "–");
    }
    if (e.outside()) when += " · " + events_.calendarName(e);
    const int pad = l.px(12);
    const int lines = band.h >= small.lineHeight + text.lineHeight + 4 ? 2 : 1;
    const int y = band.y + (band.h - (lines == 2 ? small.lineHeight + text.lineHeight : text.lineHeight)) / 2;
    if (lines == 2) s.text(small, band.x + pad, y, fitText(small, when, band.w - 2 * pad).c_str(), kBlack);
    s.text(text, band.x + pad, lines == 2 ? y + small.lineHeight : y, fitText(text, e.title, band.w - 2 * pad).c_str(),
           kBlack);
  }
}

void App::drawMonthView(Surface& s) const {
  const LineLayout l = layout();
  const fonts::Family& fam = fonts::family(datebookFont());
  const Font& text = *fam.standard;
  const Font& bold = *fam.bold;
  const DateTime t = dateOf(dbDay_);
  const int32_t firstOfMonth = static_cast<int32_t>(daysFromCivil(t.year, t.month, 1));
  const int32_t gridFirst = weekStartOf(firstOfMonth);
  const int dim = daysInMonth(t.year, t.month);
  const int32_t now = today();
  // The days' letters over the columns.
  for (int c = 0; c < 7; ++c) {
    const Rect cell = monthCell(c, 0);
    s.textCentered(bold, cell.x, cell.w, l.titleH() + (monthTop() - l.titleH() - bold.lineHeight) / 2,
                   kWeekLetters[c], kBlack);
  }
  // The grid: always six weeks, so it keeps its place from month to month
  // (design axiom 3). Lines only between the days and across the area; the
  // last row's foot is the rule under every view (drawDatebookFoot).
  const int gridTop = monthCell(0, 0).y, gridBottom = datebookRuleY();
  for (int r = 0; r < 6; ++r) s.fill({0, monthCell(0, r).y, area().w, 1}, kBlack);
  for (int c = 1; c < 7; ++c) s.fill({monthCell(c, 0).x, gridTop, 1, gridBottom - gridTop}, kBlack);
  const std::vector<EventOnDay> hits = events_.inDays(firstOfMonth, firstOfMonth + dim - 1);
  const std::vector<Event>& all = events_.all();
  const Font& small = smallFont();
  for (int k = 0; k < 42; ++k) {
    const int32_t day = gridFirst + k;
    if (day < firstOfMonth || day >= firstOfMonth + dim) continue;  // other months' days are blank
    const Rect c = monthCell(k % 7, k / 7);
    char num[4];
    std::snprintf(num, sizeof(num), "%d", dateOf(day).day);
    const int numW = Surface::textWidth(text, num);
    if (day == now) {
      s.fill({c.x + 4, c.y + 3, numW + 8, text.lineHeight - 2}, kBlack);
      s.text(text, c.x + 8, c.y + 2, num, kWhite);
    } else {
      s.text(text, c.x + 8, c.y + 2, num, kBlack);
    }
    // The day last shown, outlined.
    if (day == dbDay_) s.strokeRoundRect(c.x + 2, c.y + 2, c.w - 3, c.h - 3, Corners::all(0), 3, kBlack);
    // A mark per event: a black bar for a timed one, an outlined bar for
    // one all day, which runs across its days. The Mac's timed marks are
    // thinner, 3 px to Datebook's 5, and its all-day marks white inside,
    // as in the Week and Day views. Up to three, then "+N".
    std::vector<int> evs;
    for (const EventOnDay& h : hits)
      if (h.day == day) evs.push_back(h.event);
    const int markTop = c.y + text.lineHeight + 6, pitch = 8;
    const int room = std::max(0, (c.bottom() - 4 - markTop) / pitch);
    const int marks = std::min<int>({3, static_cast<int>(evs.size()), room});
    for (int m = 0; m < marks; ++m) {
      const Event& e = all[static_cast<size_t>(evs[static_cast<size_t>(m)])];
      const int y = markTop + m * pitch;
      if (e.allDay()) {
        const int x0 = e.day == day ? c.x + 6 : c.x + 1;
        const int x1 = e.endDay == day ? c.right() - 6 : c.right();
        s.fill({x0, y, x1 - x0, 2}, kBlack);
        s.fill({x0, y + 4, x1 - x0, 2}, kBlack);
        if (e.day == day) s.fill({x0, y, 2, 6}, kBlack);
        if (e.endDay == day) s.fill({x1 - 2, y, 2, 6}, kBlack);
      } else if (e.outside()) {
        s.fill({c.x + 8, y + 1, std::min(30, c.w - 16), kOutsideBarW}, kBlack);
      } else {
        s.fill({c.x + 8, y, std::min(30, c.w - 16), 5}, kBlack);
      }
    }
    // More than the marks show: "+N" under them where the cell has room,
    // else at its top right, beside the number.
    if (static_cast<int>(evs.size()) > marks) {
      char more[8];
      std::snprintf(more, sizeof(more), "+%d", static_cast<int>(evs.size()) - marks);
      const int below = markTop + marks * pitch;
      if (marks > 0 && below + small.lineHeight <= c.bottom() - 2) {
        s.text(small, c.x + 8, below, more, kBlack);
      } else {
        s.textRight(small, c.right() - 5, c.y + 4, more, kBlack);
      }
    }
  }
}

// --- Taps ---------------------------------------------------------------------------

Refresh App::tapDatebook(int x, int y) {
  events_.focus(dbDay_);
  // The week's all-day strip opened: any tap closes it, and does nothing
  // else.
  if (dbView_ == DateView::Week && weekStripOpen_) {
    weekStripOpen_ = false;
    log("ui: datebook week strip=closed");
    return Refresh::Fast;
  }
  // Previous and next: a day, a week or a month, whatever the page.
  for (int i = 0; i < 2; ++i)
    if (datebookArrow(i).contains(x, y)) return datebookStep(i == 0 ? -1 : 1, "arrow");
  if (datebookNewButton().contains(x, y)) return newEvent("new");
  for (int v = 0; v < 3; ++v)
    if (datebookViewButton(v).contains(x, y)) {
      log("ui: datebook view=%s", kViewLogNames[v]);
      return datebookShow(static_cast<DateView>(v), dbDay_, "button");
    }
  switch (dbView_) {
    case DateView::Day:
      return tapDayView(x, y);
    case DateView::Week:
      return tapWeekView(x, y);
    case DateView::Month: {
      const DateTime t = dateOf(dbDay_);
      const int32_t firstOfMonth = static_cast<int32_t>(daysFromCivil(t.year, t.month, 1));
      const int32_t gridFirst = weekStartOf(firstOfMonth);
      for (int k = 0; k < 42; ++k) {
        if (!monthCell(k % 7, k / 7).contains(x, y)) continue;
        const int32_t day = gridFirst + k;
        if (day < firstOfMonth || day >= firstOfMonth + daysInMonth(t.year, t.month)) return Refresh::None;
        return datebookShow(DateView::Day, day, "month");
      }
      return Refresh::None;
    }
  }
  return Refresh::None;
}

Refresh App::tapWeekView(int x, int y) {
  const WeekGeom g = weekGeom();
  const int32_t first = weekStartOf(dbDay_);
  std::vector<WeekMark> marks;
  std::vector<bool> more;
  weekMarks(g, marks, more);
  const std::vector<Event>& all = events_.all();
  // The event shown: a second tap on its bar, or a tap on its title over
  // the headings, opens its day, on the page that holds it (row 2b: "A
  // second tap on it opens the day").
  const auto openShown = [&](const char* why) {
    const uint32_t id = weekShown_;
    const int32_t day = weekShownDay_;
    datebookShow(DateView::Day, day, why);
    dbSel_ = id;
    const int page = dayPageOfEvent(id);
    if (page >= 0) dbPage_ = page;
    return Refresh::Fast;
  };
  if (weekShown_ && y >= g.headTop && y < g.ruleY) return openShown("week_title");
  // The all-day strip, between the headings and the grid: a tap anywhere
  // on it opens it over the top of the grid.
  if (g.markRows > 0 && y >= g.headTop + g.headH && y < g.gridTop) {
    weekShown_ = 0;
    weekStripOpen_ = true;
    std::vector<WeekStripMark> strip;
    const int rows = (weekStripMarks(g, strip) - 2 - g.markTop) / kWeekStripPitch;
    log("ui: datebook week strip=open rows=%d marks=%d", rows, static_cast<int>(strip.size()));
    return Refresh::Fast;
  }
  // A bar: the one on top under the finger; else the nearest in its column,
  // its middle within reach of a finger (a short bar's hit area grows to
  // the touch floor).
  const int col = x < g.x0 ? -1 : std::min(6, (x - g.x0) / g.colW);
  int hit = -1, best = 1 << 30;
  for (size_t k = 0; k < marks.size(); ++k) {
    const WeekMark& m = marks[k];
    if (m.day != col || m.allDay) continue;
    if (m.r.contains(x, y)) {
      hit = static_cast<int>(k);
      best = -1;
      continue;
    }
    if (best < 0) continue;
    const int reach = std::max(0, (kTouchMin - m.r.h) / 2);
    if (y < m.r.y - reach || y >= m.r.bottom() + reach) continue;
    const int d = std::abs(y - (m.r.y + m.r.h / 2));
    if (d < best) {
      best = d;
      hit = static_cast<int>(k);
    }
  }
  if (hit >= 0) {
    const WeekMark& m = marks[static_cast<size_t>(hit)];
    const uint32_t id = all[static_cast<size_t>(m.event)].id;
    if (weekShown_ == id && weekShownDay_ == first + m.day) return openShown("week_bar");
    weekShown_ = id;
    weekShownDay_ = first + m.day;
    log("ui: datebook week shows id=%08lx day=%s", static_cast<unsigned long>(id), eventDayText(weekShownDay_).c_str());
    return Refresh::Fast;
  }
  // Anything else puts the title away; with none shown, a day's heading or
  // its empty column opens that day.
  if (weekShown_) {
    weekShown_ = 0;
    return Refresh::Fast;
  }
  if (col >= 0 && y >= g.headTop && y < g.gridBottom) return datebookShow(DateView::Day, first + col, "week");
  return Refresh::None;
}

Refresh App::tapDayView(int x, int y) {
  const DayGeom g = dayGeom();
  if (x >= area().w - kScrollRoom || y < g.top || y >= g.bottom) return Refresh::None;
  std::vector<std::pair<int, int>> placed;
  placeDayPage(dbPage_, placed);
  const std::vector<DaySlot>& slots = daySlotsShown();
  for (const auto& [row, top] : placed) {
    if (y < top || y >= top + g.rowH) continue;
    const DaySlot slot = slots[static_cast<size_t>(row)];
    const Event* e = slotEvent(slot);
    const bool onTitle = x >= g.titleX - 4;
    const bool typedRow = e && evEditing_ && (slot.event == kPendingEvent || (evEdit_.id && e == &evEdit_));
    const Font& text = *fonts::family(datebookFont()).standard;
    if (typedRow && onTitle) {
      const TextLine line{0, static_cast<int>(evEdit_.title.size())};
      evCursor_ = offsetAtX(text, evEdit_.title, line, x - g.titleX);
      log("ui: event cursor at=%d", evCursor_);
      return Refresh::Fast;
    }
    const int minute = slot.minute;
    // The Mac's event: kept as it is now, since ending the typing below may
    // read the events again.
    const Event theirs = e && e->outside() && !typedRow ? *e : Event();
    uint32_t id = typedRow ? evEdit_.id : slotEventId(slot);
    std::string title = e ? e->title : std::string();
    const bool hasNote = e && !e->note.empty();
    // Anything else ends the typing first; the tap then acts on its event
    // as it is stored.
    if (evEditing_) {
      const bool ok = commitEventEdit("tap");
      if (typedRow) id = evEdit_.id;  // a new event once stored, or 0 when thrown away
      if (!ok) return openAlert("Event", "Not saved", "The event store is full or not available.");
    }
    // An empty hour: a new event there, an hour long (row 4).
    if (slot.event == -1) return newEventAt(dbDay_, minute, "tap");
    if (theirs.outside()) return openOutsideEvent(theirs);
    if (!id) return Refresh::Fast;
    dbSel_ = id;
    if (!onTitle) return openEventDetails(id);
    if (hasNote && x >= g.titleRight - kNoteW - 16) return openEventNote(id, false);
    const TextLine line{0, static_cast<int>(title.size())};
    const int cursor = Surface::textWidth(text, title.c_str()) <= g.titleRight - g.titleX
                           ? offsetAtX(text, title, line, x - g.titleX)
                           : static_cast<int>(title.size());
    return editEventTitle(id, cursor);
  }
  return Refresh::None;
}

// --- Typing a title in place -----------------------------------------------------

Refresh App::newEventAt(int32_t day, int minute, const char* why) {
  if (evEditing_ && !commitEventEdit("new")) return openAlert("Event", "Not saved", "The event store is full or not available.");
  screen_ = Screen::Datebook;
  overlay_ = Overlay::None;
  dbView_ = DateView::Day;
  if (day != dbDay_) dbPage_ = 0;
  dbDay_ = day;
  const int end = minute + 60;
  evEdit_ = timedEvent("", day, minute, end >= kMinutesPerDay ? day + 1 : day, end % kMinutesPerDay);
  evEditing_ = true;
  evEditChanged_ = false;
  evCursor_ = 0;
  if (!kbOpen_) {
    setKeyboardOpen(true);
    kbLayout_ = lettersLayout();
    kbShift_ = keyboard::Shift::Off;
  }
  const int page = dayPageOfEvent(0);
  if (page >= 0) dbPage_ = page;
  log("ui: event new day=%s time=%s page=%d/%d why=%s", eventDayText(day).c_str(),
      clockText(minute, TimeFormat::TwentyFourHour).c_str(),
      dbPage_ + 1, dayPageCount(), why);
  return Refresh::Fast;
}

Refresh App::newEvent(const char* why) {
  // The next free hour: after the clock's on today, from Day starts on
  // another day (row 4).
  const int32_t day = dbDay_;
  int base = kDayStartFirst + static_cast<int>(datebookPref(kDatebookPrefDayStarts));
  if (day == today()) base = std::min(23, now(nowMs_).hour + 1);
  std::vector<int> busy(24, 0);
  for (int i : events_.onDay(day)) {
    int from, to;
    if (!eventSpanOn(events_.all()[static_cast<size_t>(i)], day, from, to)) continue;
    for (int h = from / 60; h < 24 && h * 60 < std::max(to, from + 1); ++h) busy[static_cast<size_t>(h)] = 1;
  }
  int hour = base;
  while (hour < 24 && busy[static_cast<size_t>(hour)]) ++hour;
  if (hour >= 24) hour = base;
  return newEventAt(day, hour * 60, why);
}

Refresh App::editEventTitle(uint32_t id, int cursor) {
  Event e;
  if (!events_.find(id, e)) return Refresh::None;
  evEdit_ = e;
  evEditing_ = true;
  evEditChanged_ = false;
  evCursor_ = std::max(0, std::min(cursor, static_cast<int>(e.title.size())));
  dbSel_ = id;
  if (!kbOpen_) {
    setKeyboardOpen(true);
    kbLayout_ = lettersLayout();
    kbShift_ = keyboard::Shift::Off;
  }
  const int page = dayPageOfEvent(id);
  if (page >= 0) dbPage_ = page;
  log("ui: event edit id=%08lx cursor=%d", static_cast<unsigned long>(id), evCursor_);
  return Refresh::Fast;
}

bool App::commitEventEdit(const char* why) {
  if (!evEditing_) return true;
  evEditing_ = false;
  const Event e = evEdit_;
  if (e.title.empty() && e.note.empty()) {
    // An event with no title is thrown away, new or emptied, as an empty
    // task is.
    bool ok = true;
    if (e.id) {
      ok = events_.remove(e.id);
      log("ui: event discarded id=%08lx reason=empty stored=%d why=%s", static_cast<unsigned long>(e.id), ok ? 1 : 0,
          why);
    } else {
      log("ui: event discarded id=new reason=empty why=%s", why);
    }
    if (dbSel_ == e.id) dbSel_ = 0;
    evEdit_.id = 0;
    return ok || !eventsStoreOk_;
  }
  bool stored = true;
  if (!e.id || evEditChanged_) {
    const uint32_t id = events_.save(e, stored);
    evEdit_.id = id;
    log("ui: event saved id=%08lx bytes=%u ok=%d why=%s", static_cast<unsigned long>(id),
        static_cast<unsigned>(eventBody(e).size()), stored ? 1 : 0, why);
  }
  dbSel_ = evEdit_.id;
  evEditChanged_ = false;
  return stored || !eventsStoreOk_;
}

Refresh App::saveEvent(const Event& e, const char* why) {
  bool stored = true;
  const uint32_t id = events_.save(e, stored);
  log("ui: event saved id=%08lx bytes=%u ok=%d why=%s", static_cast<unsigned long>(id),
      static_cast<unsigned>(eventBody(e).size()), stored ? 1 : 0, why);
  if (!stored && eventsStoreOk_) return openAlert("Event", "Not saved", "The event store is full or not available.");
  return Refresh::Fast;
}

Refresh App::eventKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  using keyboard::Shift;
  const bool types = k.kind == KeyKind::Char || k.kind == KeyKind::Space || k.kind == KeyKind::Tab;
  if (!evEditing_) {
    if (modeKey(k) != Refresh::None) return Refresh::Fast;
    if (!types) return Refresh::None;
    // A letter with no title being typed starts a new event with it, at
    // the next free hour, as Tasks' list does.
    const keyboard::Layout layout = kbLayout_;
    const Shift shift = kbShift_;
    log("ui: datebook typed new event");
    newEvent("typed");
    kbLayout_ = layout;
    kbShift_ = shift;
  }
  std::string& t = evEdit_.title;
  const size_t noteBytes = evEdit_.note.empty() ? 0 : evEdit_.note.size() + 2;
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
      return modeKey(k);
    case KeyKind::Return:
      // Ends the title (row 4).
      log("ui: kb key=return");
      if (!commitEventEdit("return")) return openAlert("Event", "Not saved", "The event store is full or not available.");
      return Refresh::Fast;
    case KeyKind::Delete:
      log("ui: kb key=del");
      if (evCursor_ == 0) return Refresh::None;
      {
        const int start = charStartBefore(t, evCursor_);
        t.erase(static_cast<size_t>(start), static_cast<size_t>(evCursor_ - start));
        evCursor_ = start;
      }
      break;
    case KeyKind::Tab:
      log("ui: kb key=tab");
      if (t.size() + noteBytes + 4 > kEventMaxBytes) return Refresh::None;
      t.insert(static_cast<size_t>(evCursor_), keyboard::kTabSpaces);
      evCursor_ += 4;
      break;
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      if (c == ' ') {
        log("ui: kb key=space");
      } else {
        log("ui: kb key=*");
      }
      if (t.size() + noteBytes >= kEventMaxBytes) {
        log("ui: kb full bytes=%u", static_cast<unsigned>(t.size() + noteBytes));
        return Refresh::None;
      }
      t.insert(static_cast<size_t>(evCursor_), 1, c);
      ++evCursor_;
      if (kbShift_ == Shift::Once && k.kind == KeyKind::Char && c >= 'A' && c <= 'Z') kbShift_ = Shift::Off;
      break;
    }
  }
  evEditChanged_ = true;
  return Refresh::Fast;
}

// --- Event Details ---------------------------------------------------------------------

std::string App::eventTimeText(const Event& e, TimeFormat f) const {
  if (e.allDay()) {
    if (e.endDay > e.day) return shortDay(e.day) + " – " + shortDay(e.endDay);
    return "All day";
  }
  std::string out = clockSpanText(e.start, e.end, e.endDay == e.day, f, " – ");
  if (e.endDay > e.day) out += std::string(" ") + kWeekNames[mondayIndex(e.endDay)];
  return out;
}

bool App::shownEvent(uint32_t id, Event& out) const {
  if (events_.find(id, out)) return true;
  for (const Event& e : events_.all())
    if (e.id == id && e.outside()) {
      out = e;
      return true;
    }
  return false;
}

Refresh App::openOutsideEvent(const Event& e) {
  const DateTime t = dateOf(e.day);
  char date[24];
  std::snprintf(date, sizeof(date), "%s %d %s", kWeekNames[mondayIndex(e.day)], t.day, monthAbbrev(t.month));
  std::string when = date;
  if (e.allDay()) {
    when += e.endDay > e.day ? " – " + shortDay(e.endDay) + ", all day" : ", all day";
  } else {
    when += ", " + eventTimeText(e, timeFormat());
  }
  std::string where = events_.calendarName(e);
  const std::string place = EventBook::location(e);
  if (!place.empty()) where += " · " + place;
  const std::string body = when + "\n" + where + "\nChange it on the Mac.";
  // Counts and ids only in the log: never a title, a name or a place.
  log("ui: datebook outside event id=%08lx calendar=%d", static_cast<unsigned long>(e.id), e.calendar);
  const LineLayout l = layout();
  const std::string headline = fitText(fonts::kBold, e.title, l.px(392));
  return openAlert("From the Mac", headline.c_str(), body.c_str());
}

Refresh App::openEventDetails(uint32_t id) {
  Event e;
  if (!events_.find(id, e)) return Refresh::None;
  evDraft_ = e;
  dbSel_ = id;
  overlay_ = Overlay::EventDetails;
  log("ui: dialog open name=event_details id=%08lx", static_cast<unsigned long>(id));
  return Refresh::Fast;
}

Rect App::eventDetailsRect() const {
  const LineLayout l = layout();
  const int w = l.px(kDetailsW), h = l.dialogH(kDetailsH);
  const int x = (area().w - w) / 2;
  if (turned(orientation())) return {x, std::max(4, (area().h - h) / 2), w, h};
  const int bottom = kbBelow() ? kbRuleY() - 8 : dialogFoot();
  return {x, std::max(4, bottom - h), w, h};
}

Rect App::eventDetailsDate() const {
  const chrome::DialogBox d = {eventDetailsRect(), layout()};
  return chrome::pickerRowRect(d.x(kDetailsLabelRight), d.y(kDetailsDateTop), "Wed 30 Dec 26", d.type);
}

Rect App::eventDetailsTime() const {
  const chrome::DialogBox d = {eventDetailsRect(), layout()};
  const int x = d.x(kDetailsLabelRight + 12);
  return chrome::fieldRect(x, d.y(kDetailsTimeTop), d.r.right() - d.type.px(16) - x, d.type);
}

Rect App::eventDetailsNote() const {
  const chrome::DialogBox d = {eventDetailsRect(), layout()};
  const int x = d.x(kDetailsLabelRight + 12);
  return chrome::fieldRect(x, d.y(kDetailsNoteTop), d.r.right() - d.type.px(16) - x, d.type);
}

Rect App::eventDetailsButton(int i) const {
  static constexpr int kW[3] = {124, 140, 136};
  static constexpr const char* kLabels[3] = {"OK", "Cancel", "Delete…"};
  return chrome::DialogBox{eventDetailsRect(), layout()}.button(kW, kLabels, i);
}

Refresh App::tapEventDetails(int x, int y) {
  if (eventDetailsDate().contains(x, y)) return openDatebookDate(false);
  if (eventDetailsTime().contains(x, y)) return openEventTime();
  Event stored;
  const bool exists = events_.find(evDraft_.id, stored);
  if (eventDetailsNote().contains(x, y)) {
    // The note: what the dialog changed is kept, as OK keeps it.
    if (!exists) return closeOverlay("gone");
    if (!(evDraft_ == stored)) saveEvent(evDraft_, "details");
    overlay_ = Overlay::None;
    log("ui: close overlay=event_details why=note");
    return openEventNote(evDraft_.id, true);
  }
  if (eventDetailsButton(0).contains(x, y)) {
    const bool changed = exists && !(evDraft_ == stored);
    log("ui: dialog ok name=event_details id=%08lx changed=%d", static_cast<unsigned long>(evDraft_.id),
        changed ? 1 : 0);
    if (changed) {
      const Refresh r = saveEvent(evDraft_, "details");
      if (overlay_ == Overlay::Alert) return moreRefresh(r, closeRefresh());
      // The day shows where the event went.
      if (evDraft_.day != stored.day) {
        dbDay_ = evDraft_.day;
        dbPage_ = 0;
      }
      const int page = dayPageOfEvent(evDraft_.id);
      if (page >= 0) dbPage_ = page;
    }
    return closeOverlay("ok");
  }
  if (eventDetailsButton(1).contains(x, y)) {
    log("ui: dialog cancel name=event_details");
    return closeOverlay("cancel");
  }
  if (eventDetailsButton(2).contains(x, y)) {
    deleting_ = Deleting::Event;
    deleteId_ = evDraft_.id;
    deleteReturn_ = Overlay::EventDetails;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Event\"");
    return Refresh::Fast;
  }
  return Refresh::None;  // modal
}

void App::drawEventDetails(Surface& s) const {
  const chrome::DialogBox d = {eventDetailsRect(), layout()};
  const LineLayout& l = d.type;
  chrome::dialogFrame(s, d.r, "Event Details", l);
  const int labelRight = d.x(kDetailsLabelRight);
  const DateTime t = dateOf(evDraft_.day);
  char date[24];
  std::snprintf(date, sizeof(date), "%s %d %s %02d", kWeekNames[mondayIndex(evDraft_.day)], t.day, monthAbbrev(t.month),
                t.year % 100);
  chrome::pickerRow(s, labelRight, d.y(kDetailsDateTop), "Date:", date, l);
  const Rect time = eventDetailsTime();
  chrome::fieldRow(s, labelRight, d.y(kDetailsTimeTop), "Time:", time,
                   fitText(fonts::kStandard, eventTimeText(evDraft_, timeFormat()), time.w - 28).c_str());
  const Rect note = eventDetailsNote();
  const std::string first = evDraft_.note.substr(0, evDraft_.note.find('\n'));
  chrome::fieldRow(s, labelRight, d.y(kDetailsNoteTop), "Note:", note,
                   fitText(fonts::kStandard, first, note.w - 28).c_str());
  chrome::commandButton(s, eventDetailsButton(0), "OK", true, l);
  chrome::commandButton(s, eventDetailsButton(1), "Cancel", false, l);
  chrome::commandButton(s, eventDetailsButton(2), "Delete…", false, l);
}

// --- Event Time ---------------------------------------------------------------------------

Refresh App::openEventTime() {
  evTimeDraft_ = evDraft_;
  evTimeField_ = 0;
  evTimeDigit_ = 0;
  overlay_ = Overlay::EventTime;
  log("ui: dialog open name=event_time all_day=%d", evTimeDraft_.allDay() ? 1 : 0);
  return Refresh::Fast;
}

Refresh App::tapEventTime(int x, int y) {
  Event& e = evTimeDraft_;
  const auto back = [&](const char* why) {
    log("ui: close overlay=event_time why=%s", why);
    overlay_ = Overlay::EventDetails;
    return Refresh::Fast;
  };
  if (kEventTimeOk.contains(x, y)) {
    evDraft_.day = e.day;
    evDraft_.start = e.start;
    evDraft_.endDay = e.endDay;
    evDraft_.end = e.end;
    log("ui: event time %s", eventTimeText(e, TimeFormat::TwentyFourHour).c_str());
    return back("ok");
  }
  if (kEventTimeCancel.contains(x, y)) return back("cancel");
  for (int f = 0; f < 2; ++f)
    if (kEventTimeField[f].contains(x, y)) {
      if (evTimeField_ == f) return Refresh::None;
      evTimeField_ = f;
      evTimeDigit_ = 0;
      return Refresh::Fast;
    }
  if (kEventTimeAllDay.contains(x, y)) {
    if (e.allDay()) {
      // Timed again: an hour from Day starts.
      const int start = (kDayStartFirst + static_cast<int>(datebookPref(kDatebookPrefDayStarts))) * 60;
      e.start = static_cast<int16_t>(start);
      e.end = static_cast<int16_t>(start + 60);
      e.endDay = e.day;
    } else {
      e.start = kAllDay;
      e.end = kAllDay;
      e.endDay = e.day;
    }
    evTimeDigit_ = 0;
    log("ui: event time all_day=%d", e.allDay() ? 1 : 0);
    return Refresh::Fast;
  }
  if (e.allDay()) {
    for (int f = 0; f < 3; ++f)
      if (kEventTimeDate[f].contains(x, y)) {
        if (evTimeDigit_ == f) return Refresh::None;
        evTimeDigit_ = f;
        return Refresh::Fast;
      }
  } else if (kEventTimeHour.contains(x, y) || kEventTimeMinute.contains(x, y)) {
    const int f = kEventTimeHour.contains(x, y) ? 0 : 1;
    if (evTimeDigit_ == f) return Refresh::None;
    evTimeDigit_ = f;
    return Refresh::Fast;
  }
  // The chosen field's time set to `minute`: Start moves End with it,
  // keeping the length; an End before Start ends the next day.
  const auto setTime = [&](int minute) {
    if (evTimeField_ == 0) {
      const int64_t length = instantOf(e.endDay, e.end) - instantOf(e.day, e.start);
      e.start = static_cast<int16_t>(minute);
      const int64_t end = instantOf(e.day, e.start) + std::max<int64_t>(0, length);
      e.endDay = static_cast<int32_t>(end / kMinutesPerDay);
      e.end = static_cast<int16_t>(end % kMinutesPerDay);
    } else {
      e.end = static_cast<int16_t>(minute);
      e.endDay = e.end < e.start ? e.day + 1 : e.day;
    }
  };
  // am and pm, on the 12-hour clock: the chosen field's hour moves by
  // twelve.
  if (!e.allDay() && timeFormat() == TimeFormat::TwelveHour &&
      (kEventTimeAm.contains(x, y) || kEventTimePm.contains(x, y))) {
    const int m = (evTimeField_ == 0 ? e.start : e.end) % kMinutesPerDay;
    if ((m >= 12 * 60) == kEventTimePm.contains(x, y)) return Refresh::None;
    setTime((m + 12 * 60) % kMinutesPerDay);
    return Refresh::Fast;
  }
  if (!kEventTimeUp.contains(x, y) && !kEventTimeDown.contains(x, y)) return Refresh::None;
  const int d = kEventTimeUp.contains(x, y) ? 1 : -1;
  if (e.allDay()) {
    if (evTimeField_ == 0) {
      // Starts moves Ends with it, keeping the days between.
      const int32_t span = e.endDay - e.day;
      e.day = stepDate(e.day, evTimeDigit_, d);
      e.endDay = clampDay(e.day + span);
    } else {
      e.endDay = std::max(e.day, stepDate(e.endDay, evTimeDigit_, d));
    }
    return Refresh::Fast;
  }
  setTime(stepClock(evTimeField_ == 0 ? e.start : e.end, evTimeDigit_, d));
  return Refresh::Fast;
}

void App::drawEventTime(Surface& s) const {
  const Event& e = evTimeDraft_;
  chrome::dialogFrame(s, kEventTimeDialog, "Event Time");
  const Font& small = smallFont();
  // Start and End, the chosen one black.
  for (int f = 0; f < 2; ++f) {
    const Rect r = kEventTimeField[f];
    const bool chosen = evTimeField_ == f;
    if (chosen) {
      s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), kBlack);
    } else {
      s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), 2, kBlack);
    }
    const char* label = e.allDay() ? (f == 0 ? "Starts" : "Ends") : (f == 0 ? "Start" : "End");
    std::string value;
    if (e.allDay()) {
      value = shortDay(f == 0 ? e.day : e.endDay);
    } else if (f == 0) {
      value = clockText(e.start, timeFormat());
    } else {
      value = clockText(e.end, timeFormat());
      if (e.endDay > e.day) value += std::string(" ") + kWeekNames[mondayIndex(e.endDay)];
    }
    const uint8_t tone = chosen ? kWhite : kBlack;
    s.textCentered(small, r.x, r.w, r.y + 6, label, tone);
    s.textCentered(fonts::kBold, r.x, r.w, r.y + r.h - fonts::kBold.lineHeight - 6, value.c_str(), tone);
  }
  // The chosen field's digits, where Set Time's are (Set Date's when all
  // day), and the spinners beside them.
  if (e.allDay()) {
    const DateTime t = dateOf(evTimeField_ == 0 ? e.day : e.endDay);
    char v[3][8];
    std::snprintf(v[0], sizeof(v[0]), "%d", t.day);
    std::snprintf(v[1], sizeof(v[1]), "%s", monthAbbrev(t.month));
    std::snprintf(v[2], sizeof(v[2]), "%d", t.year);
    for (int f = 0; f < 3; ++f) {
      const Rect& r = kEventTimeDate[f];
      valueBox(s, r, fonts::kDigitsMedium, r.y + (r.h - fonts::kDigitsMedium.lineHeight) / 2, v[f], evTimeDigit_ == f);
    }
  } else {
    const int m = (evTimeField_ == 0 ? e.start : e.end) % kMinutesPerDay;
    const bool twelve = timeFormat() == TimeFormat::TwelveHour;
    char h[4], mm[4];
    std::snprintf(h, sizeof(h), "%d", twelve ? hour12(m / 60) : m / 60);
    std::snprintf(mm, sizeof(mm), "%02d", m % 60);
    const int hw = std::max(120, Surface::textWidth(fonts::kDigitsLarge, h) + 12);
    const Rect hourBox = {kEventTimeHour.right() - hw, kEventTimeHour.y, hw, kEventTimeHour.h};
    valueBox(s, hourBox, fonts::kDigitsLarge, kEventTimeHour.y - 8, h, evTimeDigit_ == 0);
    s.textCentered(fonts::kDigitsLarge, kEventTimeHour.right(), kEventTimeMinute.x - kEventTimeHour.right(),
                   kEventTimeHour.y - 14, ":", kBlack);
    valueBox(s, kEventTimeMinute, fonts::kDigitsLarge, kEventTimeMinute.y - 8, mm, evTimeDigit_ == 1);
    if (twelve) amPmSegments(s, kEventTimeAm, kEventTimePm, m >= 12 * 60);
  }
  spinner(s, kEventTimeUp, true);
  spinner(s, kEventTimeDown, false);
  // All day: a box and its label.
  const Rect box = {kEventTimeAllDay.x + 16, kEventTimeAllDay.y + 10, 36, 36};
  s.strokeRoundRect(box.x, box.y, box.w, box.h, Corners::all(4), 3, kBlack);
  if (e.allDay()) {
    const float pts[] = {box.x + 8.0f, box.y + 18.0f, box.x + 15.0f, box.y + 26.0f, box.x + 28.0f, box.y + 10.0f};
    s.polyline(pts, 3, 3, kBlack);
  }
  s.text(fonts::kStandard, box.right() + 14, box.y + (box.h - fonts::kStandard.lineHeight) / 2, "All day", kBlack);
  chrome::commandButton(s, kEventTimeOk, "OK", true);
  chrome::commandButton(s, kEventTimeCancel, "Cancel", false);
}

// --- Set Date for Datebook ---------------------------------------------------------------

Refresh App::openDatebookDate(bool goTo) {
  const DateTime t = dateOf(goTo ? dbDay_ : evDraft_.day);
  editDay_ = t.day;
  editMonth_ = t.month;
  editYear_ = t.year;
  editField_ = 0;
  dateFor_ = goTo ? DateFor::GoTo : DateFor::Event;
  overlay_ = Overlay::SetDate;
  log("ui: dialog open name=%s", goTo ? "go_to_date" : "event_date");
  return Refresh::Fast;
}

Refresh App::tapDatebookDate(int x, int y) {
  const int32_t day = static_cast<int32_t>(daysFromCivil(editYear_, editMonth_, editDay_));
  if (dateFor_ == DateFor::GoTo) {
    if (kGoToCancel.contains(x, y)) return closeOverlay("cancel");
    const bool ok = kGoToOk.contains(x, y), todayTapped = kGoToToday.contains(x, y);
    if (!ok && !todayTapped) return Refresh::None;
    // Today goes straight there, without OK (row 3c).
    const int32_t to = todayTapped ? today() : day;
    log("ui: go_to_date %s why=%s", eventDayText(to).c_str(), todayTapped ? "today" : "ok");
    const Refresh close = closeOverlay(todayTapped ? "today" : "ok");
    datebookShow(dbView_, to, "go_to_date");
    return moreRefresh(close, Refresh::Fast);
  }
  // Event Date: the event's first day; its last moves with it.
  const bool ok = kOk.contains(x, y);
  if (!ok && !kCancel.contains(x, y)) return Refresh::None;
  if (ok) {
    const int32_t delta = day - evDraft_.day;
    evDraft_.day = day;
    evDraft_.endDay = clampDay(evDraft_.endDay + delta);
    log("ui: event_date %s", eventDayText(day).c_str());
  }
  dateFor_ = DateFor::None;
  log("ui: close overlay=set_date why=%s", ok ? "ok" : "cancel");
  overlay_ = Overlay::EventDetails;
  return Refresh::Fast;
}

// --- The note ------------------------------------------------------------------------------

Refresh App::openEventNote(uint32_t id, bool fromDetails) {
  Event e;
  if (!events_.find(id, e)) return Refresh::None;
  screen_ = Screen::EventNote;
  overlay_ = Overlay::None;
  evNote_ = id;
  evNoteFromDetails_ = fromDetails;
  dbSel_ = id;
  draft_ = e.note;
  draftId_ = id;
  draftChanged_ = false;
  cursor_ = static_cast<int>(draft_.size());
  viewPage_ = 0;
  editTop_ = 0;
  wrapValid_ = false;
  log("ui: event note open id=%08lx bytes=%u from=%s", static_cast<unsigned long>(id),
      static_cast<unsigned>(draft_.size()), fromDetails ? "details" : "day");
  // An empty note opens to be typed in, as a task's does.
  if (kbOpen_) {
    startEditing(cursor_);
  } else if (draft_.empty()) {
    return openKeyboard(0);
  }
  return Refresh::Fast;
}

Refresh App::closeEventNote() {
  if (kbOpen_) log("ui: keyboard close why=done");
  setKeyboardOpen(false);
  const Commit c = commitDraft();
  screen_ = Screen::Datebook;
  dbView_ = DateView::Day;
  dbPage_ = std::min(dbPage_, dayPageCount() - 1);
  log("ui: event note close");
  if (c == Commit::NotSaved) return openAlert("Note", "Not saved", "The event store is full or not available.");
  if (evNoteFromDetails_ && events_.indexOf(evNote_) >= 0) return openEventDetails(evNote_);
  return Refresh::Fast;
}

}  // namespace ui
