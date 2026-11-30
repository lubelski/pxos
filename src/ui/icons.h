// The launcher's applications and their icons, and the device bar's icons.
// Original drawings from the Figma design, made of the drawing layer's
// shapes. Pure C++.
#pragma once

#include <cstddef>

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
// Light: a sun, a ring with eight short rays, the common sign for a
// screen's light.
void drawLightIcon(Surface& s, float cx, float cy);

// The keyboard's icons for its Shift, Delete, Return and Space keys, about
// 34 x 26 px, centered on (cx, cy), drawn in `tone` (white on the inverted
// Shift key). Strokes are 3 px.
void drawShiftKeyIcon(Surface& s, float cx, float cy, uint8_t tone);   // an outline arrow pointing up
void drawDeleteKeyIcon(Surface& s, float cx, float cy, uint8_t tone);  // a key shape pointing left, an x in it
void drawReturnKeyIcon(Surface& s, float cx, float cy, uint8_t tone);  // an arrow down, then left
void drawSpaceKeyIcon(Surface& s, float cx, float cy, uint8_t tone);   // an open box, the space mark
void drawTabKeyIcon(Surface& s, float cx, float cy, uint8_t tone);     // an arrow right to a bar

// The battery in the launcher's title row, its left edge at x: an outline
// 44 x 24 with a 5 px tip, filled in batteryBars() steps of 8 px, a lightning
// bolt after the tip while charging, and a question mark in an empty
// outline when the level is not known (`percent` -1). Returns the right
// edge of what it drew: the tip's, or the bolt's.
int drawBattery(Surface& s, int x, int percent, bool charging);
// The icon's fill for a level: 0 to 4 quarters, the nearest quarter
// (0-12% empty, 13-37% one, ..., 88-100% full), or -1 when not known.
constexpr int batteryBars(int percent) { return percent < 0 ? -1 : ((percent > 100 ? 100 : percent) + 12) / 25; }
// Preferences > General's Battery row: "87%, charging", "87%",
// "Charging" or "Unknown".
void formatBattery(int percent, bool charging, char* out, size_t len);

}  // namespace ui
