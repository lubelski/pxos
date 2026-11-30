// The parts every screen shares: the title tab, the device bar, the scroll
// bar, command buttons, pickers, menus, popup lists and dialogs. Each has a
// draw function and, where it takes taps, the rectangles to hit-test. Layout
// numbers are from the Figma design (pages "Remaster v2" and "v0.2"). Pure
// C++.
#pragma once

#include "gfx.h"
#include "settings.h"

namespace ui::chrome {

constexpr int kTitleH = 56;  // title tab height; a 4 px rule sits at y 52
constexpr int kBarY = 720;   // the device bar, 80 px tall
constexpr Rect kContent = {0, kTitleH, kScreenW, kBarY - kTitleH};

// --- Title row ------------------------------------------------------------

// The black tab at top-left and the rule under the row. Returns the tab.
Rect titleTab(Surface& s, const char* title);
int titleTabWidth(const char* title);
// The picker at the right of the title row ("▾ All"). Returns its hit area.
Rect titlePicker(Surface& s, const char* value);
Rect titlePickerRect(const char* value);

// --- Device bar -------------------------------------------------------------

// `count` equal slots (4 to 6, Preferences > Buttons) along the bottom of
// the screen, each drawing its action: an icon, the time, or nothing.
// Slots never draw a pressed state.
constexpr int deviceBarSlotW(int count) { return kScreenW / count; }  // 120, 96, 80
void deviceBar(Surface& s, const ButtonAction* slots, int count, const char* time);
// The slot under (x, y), 0 to count - 1 from the left, or -1 off the bar.
int deviceBarSlotAt(int x, int y, int count);

// --- Content ----------------------------------------------------------------

// The scroll bar at the right edge: arrows, track, and a thumb for `page` of
// `pages`.
void scrollBar(Surface& s, int page, int pages);
// The same, ending above `bottom`: the keyboard's top when it is open.
void scrollBar(Surface& s, int page, int pages, int bottom);
constexpr Rect kScrollUpArrow = {452, kTitleH, 28, 28};
constexpr Rect kScrollDownArrow = {452, 692, 28, 28};
// A scroll bar ending above `bottom` (the device bar's top for scrollBar),
// whose thumb covers `size` of the track from `start` (fractions of 1).
void scrollBarSpan(Surface& s, float start, float size, int bottom);
constexpr Rect scrollDownArrow(int bottom) { return {452, bottom - 28, 28, 28}; }

// A dotted rule under a line of text, as Palm's memo editor drew them.
void dottedRule(Surface& s, int x, int y, int w);

// A Palm command button: a rounded rectangle with a small radius. The
// default (primary) button comes first. Gray4: tight soft shadow, slight gray
// fill, primary one level darker (design option F). Mono: hard 1-pixel
// shadow and no fill.
void commandButton(Surface& s, const Rect& r, const char* label, bool primary);

// A form row: label right-aligned at labelRight, then a picker ("▾ value").
// Returns the picker's hit area.
Rect pickerRow(Surface& s, int labelRight, int top, const char* label, const char* value);
Rect pickerRowRect(int labelRight, int top, const char* value);
// A form row that only shows a value: label right-aligned at labelRight,
// then the value (Storage's rows).
void valueRow(Surface& s, int labelRight, int top, const char* label, const char* value);
// A form row whose value is a framed field (Set Time:, Set Date:).
void fieldRow(Surface& s, int labelRight, int top, const char* label, const Rect& field, const char* value);

void chevronDown(Surface& s, float x, float y);  // 16 x 9

// A dialog: rounded frame with a black title band.
void dialogFrame(Surface& s, const Rect& r, const char* title);

// --- Menus and popups -------------------------------------------------------

struct Menu {
  const char* title;
  const char* const* items;
  int count;
};

// The full-width menu bar with menu `open` shown and its dropdown under it.
// The dropdown hangs from the bar's 4 px rule with no top border of its
// own, so the two meet in one line.
void menuBar(Surface& s, const Menu* menus, int count, int open);
Rect menuTitleRect(const Menu* menus, int count, int i);
// The dropdown's box, from the rule's lower edge (y 56) down.
Rect dropdownRect(const Menu* menus, int count, int open);
// Index of the dropdown item under (x, y), or -1.
int dropdownItemAt(const Menu* menus, int count, int open, int x, int y);

// A popup list (a picker's choices) whose box is `box`, with item
// `selected` highlighted. Item rows are 60 px.
void popupList(Surface& s, const Rect& box, const char* const* items, int count, int selected);
Rect popupRect(int left, int top, const char* const* items, int count);
int popupItemAt(const Rect& box, int count, int x, int y);

}  // namespace ui::chrome
