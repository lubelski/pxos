// Layout the App's screens share between its source files (app.cpp, and
// Tasks' app_tasks.cpp): the memo text's sizes and the dialogs' parts. Not
// for use outside the App. Pure C++.
#pragma once

#include "font.h"
#include "gfx.h"

namespace ui {

// Memos > Options > Preferences… > Font (and Tasks' Font): the text and
// the list in each of Palm's four styles (docs/fonts.md). Standard and
// Bold keep the layout Medium had before them: a 52 px pitch, each line's
// band for a line refresh from the multiple of 8 at or above 4 px over the
// line, 56 px tall. Large and Large Bold keep Large's: a 64 px pitch from
// a first line at y 80, so each band starts 8 px above its line on a
// multiple of 8 and is 56 px tall. A band holds the text, the cursor and
// the dotted rule.
struct MemoType {
  const Font* text;
  int pitch;      // line to line
  int ruleBelow;  // the dotted rule under a line, from the line's top
  int cursorH;    // the cursor, from 2 px below the line's top
  int bandH;      // a line refresh's band
  const Font* list;    // the list's titles
  const Font* number;  // and its numbers, right-aligned
  int rowH;
  int numberRight, titleLeft;
};

// A list's first row, under the title row. Restore's list keeps 62 px rows.
inline constexpr int kListTop = 64;
inline constexpr int kRowH = 62;

// The Delete and Restart alerts. kConfirmAction is Delete or Restart.
inline constexpr Rect kConfirm = {8, 230, 464, 330};
inline constexpr Rect kConfirmAction = {32, 474, 150, 56};
inline constexpr Rect kConfirmCancel = {198, 474, 150, 56};

// Set Time and Set Date dialogs share a frame, spinners and buttons.
inline constexpr Rect kDialog = {8, 300, 464, 412};
inline constexpr Rect kOk = {40, 632, 140, 56};
inline constexpr Rect kCancel = {196, 632, 160, 56};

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
inline constexpr int kFontsStyleCount = 6;
extern const char* const kFontsStyleNames[kFontsStyleCount];

}  // namespace ui
