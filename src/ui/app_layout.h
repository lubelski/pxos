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

// Set Time and Set Date dialogs share a frame, spinners and buttons.
inline constexpr Rect kDialog = {8, 300, 464, 412};
inline constexpr Rect kOk = {40, 632, 140, 56};
inline constexpr Rect kCancel = {196, 632, 160, 56};

// Datebook's Go to Date: Set Date with Today beside OK and Cancel.
inline constexpr Rect kGoToOk = {24, 632, 124, 56};
inline constexpr Rect kGoToCancel = {160, 632, 140, 56};
inline constexpr Rect kGoToToday = {312, 632, 144, 56};

// Datebook's Event Time (design page "Datebook", row 4): Start and End as
// two fields, Set Time's digits and spinners under them (Set Date's when
// All day is ticked, in the same place), All day, OK and Cancel. Drawn at
// Classic's sizes in every font, as Set Time and Set Date are, its foot
// where theirs is.
inline constexpr Rect kEventTimeDialog = {8, 180, 464, 532};
inline constexpr Rect kEventTimeField[2] = {{24, 250, 208, 76}, {248, 250, 208, 76}};
inline constexpr Rect kEventTimeHour = {12, 342, 146, 140};    // hit area; drawn to fit the hour
inline constexpr Rect kEventTimeMinute = {198, 342, 172, 140};
inline constexpr Rect kEventTimeDate[3] = {{24, 360, 96, 104}, {128, 360, 104, 104}, {240, 360, 132, 104}};
inline constexpr Rect kEventTimeUp = {384, 342, 72, 66};
inline constexpr Rect kEventTimeDown = {384, 416, 72, 66};
inline constexpr Rect kEventTimeAllDay = {24, 498, 220, 56};  // the box and its label
// On the 12-hour clock, am and pm beside All day, as Set Time's are under
// its digits, their right edge the spinners'.
inline constexpr Rect kEventTimeAm = {256, 500, 100, 54};
inline constexpr Rect kEventTimePm = {356, 500, 100, 54};
inline constexpr Rect kEventTimeOk = {40, 632, 140, 56};
inline constexpr Rect kEventTimeCancel = {196, 632, 160, 56};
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
