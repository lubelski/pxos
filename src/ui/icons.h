// The launcher's applications and their icons, and the device bar's icons.
// Original drawings from the Figma design, made of the drawing layer's
// shapes. Pure C++.
#pragma once

#include "clock.h"
#include "gfx.h"

namespace ui {

enum class AppId : uint8_t {
  Calc, Calendar, CardGame, Clock, Contacts, Converter, Expense, Files, Journal, Mail, Memos, Notes,
  Prefs, Puzzle, Reader, Security, Sketch, Sync, Tasks, Timer, Units, Weather, WorldClock,
};
constexpr int kAppCount = 23;
const char* appName(AppId id);  // the launcher label, "World Clock"

// Draws an app's icon in black, in the launcher cell whose top-left corner is
// (cellX, cellY). `now` gives the Calendar icon its day.
void drawAppIcon(Surface& s, AppId id, int cellX, int cellY, const DateTime& now);

// The device bar's icons, white on the bar, centered on (cx, cy).
void drawHomeIcon(Surface& s, float cx, float cy);
void drawMenuIcon(Surface& s, float cx, float cy);
void drawKeyboardIcon(Surface& s, float cx, float cy);
void drawUpIcon(Surface& s, float cx, float cy);
void drawDownIcon(Surface& s, float cx, float cy);
// Scroll: a smaller Up over a smaller Down.
void drawScrollIcon(Surface& s, float cx, float cy);
// Full refresh: a circular arrow turning clockwise, the common sign for
// reloading what is shown.
void drawFullRefreshIcon(Surface& s, float cx, float cy);
// Rotation: the device's outline with a quarter-turn arrow over it.
void drawRotationIcon(Surface& s, float cx, float cy);

// The keyboard's icons for its Shift, Delete, Return and Space keys, about
// 34 x 26 px, centered on (cx, cy), drawn in `tone` (white on the inverted
// Shift key). Strokes are 3 px.
void drawShiftKeyIcon(Surface& s, float cx, float cy, uint8_t tone);   // an outline arrow pointing up
void drawDeleteKeyIcon(Surface& s, float cx, float cy, uint8_t tone);  // a key shape pointing left, an x in it
void drawReturnKeyIcon(Surface& s, float cx, float cy, uint8_t tone);  // an arrow down, then left
void drawSpaceKeyIcon(Surface& s, float cx, float cy, uint8_t tone);   // an open box, the space mark
void drawTabKeyIcon(Surface& s, float cx, float cy, uint8_t tone);     // an arrow right to a bar

// The battery in the launcher's title row, its left edge at x.
void drawBattery(Surface& s, int x);

}  // namespace ui
