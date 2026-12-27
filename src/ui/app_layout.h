// Layout the App's screens share between its source files (app.cpp, and
// Tasks' app_tasks.cpp): the memo text's sizes and the dialogs' parts. Not
// for use outside the App. Pure C++.
#pragma once

#include "font.h"
#include "gfx.h"

namespace ui {

// The memo text's and the Memos list's layout, and the fonts they draw in:
// Memos > Options > Preferences… > Font (and Tasks' Font) chooses the font
// (docs/fonts.md), and its line sets the sizes (line_layout.h,
// docs/layout.md). At Classic's line: a 52 px pitch, the dotted rule 38 px
// under the line's top, each line's band for a line refresh from the
// multiple of 8 at or above 4 px over the line, 56 px tall, and 62 px list
// rows. A band holds the text, the cursor and the dotted rule.
struct MemoType {
  const Font* text;    // the memo text: the font's reading style
  int pitch;      // line to line
  int ruleBelow;  // the dotted rule under a line, from the line's top
  int cursorH;    // the cursor, from 2 px below the line's top
  int bandH;      // a line refresh's band
  const Font* list;    // the list's titles
  const Font* number;  // and its numbers, right-aligned: the font's bold
  int rowH;
  int numberRight, titleLeft;
  int listTop;    // the list's first row
  int textTop;    // the memo's text area, where a tap on a line counts from
  int lineTop;    // the memo's first line
};

// A list's first row, under Classic's title row, and its rows: Restore's
// list. The lists that follow their font's line take theirs from it
// (LineLayout::listTop(), rowH()).
inline constexpr int kListTop = 64;
inline constexpr int kRowH = 62;

// The Delete and Restart alerts, at Classic's line (App::alertBox()).
inline constexpr Rect kConfirm = {8, 230, 464, 330};

// Set Time and Set Date dialogs share a frame, spinners and buttons. They
// are drawn at Classic's sizes in every font, at these places, and shifted
// to where every dialog stands (App::dialogShift()): 444 px wide, the
// Classic dialogs' width on the 480 px side. The buttons are right-aligned
// along the foot, OK rightmost, 16 px above it and from its right edge.
inline constexpr Rect kDialog = {16, 300, 444, 412};
inline constexpr Rect kOk = {304, 640, 140, 56};
inline constexpr Rect kCancel = {128, 640, 160, 56};

// Datebook's Go to Date: Set Date with Today to the left of Cancel and OK.
inline constexpr Rect kGoToOk = {334, 640, 110, 56};
inline constexpr Rect kGoToCancel = {188, 640, 130, 56};
inline constexpr Rect kGoToToday = {52, 640, 120, 56};

// Datebook's Event Time (design page "Datebook", row 4): Start and End as
// two fields, Set Time's digits and spinners under them (Set Date's when
// All day is ticked, in the same place), All day, OK and Cancel. Drawn at
// Classic's sizes in every font, as Set Time and Set Date are, standing
// where every dialog does (App::dialogShift()).
inline constexpr Rect kEventTimeDialog = {16, 180, 444, 492};
inline constexpr Rect kEventTimeField[2] = {{32, 250, 198, 76}, {246, 250, 198, 76}};
inline constexpr Rect kEventTimeHour = {20, 342, 138, 140};    // hit area; drawn to fit the hour
inline constexpr Rect kEventTimeMinute = {198, 342, 164, 140};
inline constexpr Rect kEventTimeDate[3] = {{24, 360, 96, 104}, {128, 360, 104, 104}, {240, 360, 124, 104}};
inline constexpr Rect kEventTimeUp = {376, 342, 72, 66};
inline constexpr Rect kEventTimeDown = {376, 416, 72, 66};
inline constexpr Rect kEventTimeAllDay = {24, 498, 220, 56};  // the box and its label
// On the 12-hour clock, am and pm beside All day, as Set Time's are under
// its digits, their right edge the spinners'.
inline constexpr Rect kEventTimeAm = {248, 500, 100, 54};
inline constexpr Rect kEventTimePm = {348, 500, 100, 54};
inline constexpr Rect kEventTimeOk = {304, 600, 140, 56};
inline constexpr Rect kEventTimeCancel = {128, 600, 160, 56};
// Its tapped parts, for the tests: Start, End, the hour (or day), the
// minutes (or month), the year, Up, Down, All day, am, pm.
inline constexpr int kEventTimeRows = 10;
inline constexpr Rect kEventTimeRowRects[kEventTimeRows] = {
    kEventTimeField[0], kEventTimeField[1], kEventTimeHour, kEventTimeMinute, kEventTimeDate[2],
    kEventTimeUp,       kEventTimeDown,     kEventTimeAllDay, kEventTimeAm,   kEventTimePm};

}  // namespace ui

#include "app_prefs.h"

namespace ui {

// Where Tasks was left (app_prefs.h, kind Unsaved), "as-tasks": the task
// whose description or note was being typed or read (0: the list), the
// cursor's place or the note's first line shown as a byte offset, whether
// it was being typed in, the list's page, and whether it was the note.
// The category the list showed: 0 for All, else its number plus one.
enum TasksState : int {
  kTasksStateTask, kTasksStateOffset, kTasksStateTyping, kTasksStateListPage, kTasksStateNote, kTasksStateCategory
};
extern const AppPrefsSpec kTasksState;

// Datebook's preferences and where it was left (app_datebook.cpp):
// "ap-datebook" (Font, Day starts, Day ends) and "as-datebook" (the view,
// the day shown plus one, 0 for today, and the note's event).
enum DatebookPref : int { kDatebookPrefFont, kDatebookPrefDayStarts, kDatebookPrefDayEnds };
extern const AppPrefsSpec kDatebookPrefs;
enum DatebookState : int { kDatebookStateView, kDatebookStateDay, kDatebookStateNote };
extern const AppPrefsSpec kDatebookState;
// Where a card app was as the device went to sleep (app_cards.cpp), "as-card".
extern const AppPrefsSpec kCardState;

// Where Calc was left (app_calc.cpp), "as-calc": Calc::save()'s words.
extern const AppPrefsSpec kCalcState;
// Where the timer is (app_timer.cpp), "as-timer": Timer::save()'s words.
extern const AppPrefsSpec kTimerState;
// Where Fonts was left (app_fonts.cpp), "as-fonts": the family, the style,
// the view, its page, and the glyph view's character.
extern const AppPrefsSpec kFontsState;
// The Sync app's last sync and its log (app_sync.cpp), "as-sync".
extern const AppPrefsSpec kSyncState;
// Fonts' styles, as its style picker lists them: the four text styles,
// then the two sizes of display digits.
inline constexpr int kFontsStyleCount = 4;
extern const char* const kFontsStyleNames[kFontsStyleCount];

}  // namespace ui
