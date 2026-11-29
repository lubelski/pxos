// The launcher's applications and their icons, and the bottom bar's icons.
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

// The bottom bar's icons, white on the bar.
void drawHomeIcon(Surface& s);
void drawMenuIcon(Surface& s);
void drawKeyboardIcon(Surface& s);
void drawUpIcon(Surface& s);
void drawDownIcon(Surface& s);

// The battery in the launcher's title row, its left edge at x.
void drawBattery(Surface& s, int x);

}  // namespace ui
