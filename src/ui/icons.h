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

// A direction on the screen as the reader sees it.
enum class Arrow : uint8_t { Up, Down, Left, Right };
// Which way a person turns the device, looking at its face, to hold it
// `to` after `from`. Right edge up is a quarter turn anticlockwise from
// Upright (orientation.h) and Right edge down a quarter turn clockwise, so
// back to Upright is the other way. Between the two turned ones it is a
// half turn, which the Rotation action never makes.
enum class Turn : uint8_t { None, Clockwise, Anticlockwise, Half };
constexpr int quarterTurnsAnticlockwise(Orientation o) {
  return o == Orientation::RightEdgeUp ? 1 : o == Orientation::RightEdgeDown ? 3 : 0;
}
constexpr Turn deviceTurn(Orientation from, Orientation to) {
  const int q = (quarterTurnsAnticlockwise(to) - quarterTurnsAnticlockwise(from) + 4) % 4;
  return q == 0 ? Turn::None : q == 1 ? Turn::Anticlockwise : q == 3 ? Turn::Clockwise : Turn::Half;
}
// Where the keyboard goes the next time the Keyboard control is used, as
// the reader sees it. Upright it opens up from the bottom and closes back
// down. Turned it opens out of the bar as the strip beside it, toward the
// text, and closes back into the bar: right edge up the bar is at the
// reader's right, so it opens to the left; right edge down, to the right.
constexpr Arrow keyboardArrow(Orientation held, bool open) {
  switch (held) {
    case Orientation::Upright:
      return open ? Arrow::Down : Arrow::Up;
    case Orientation::RightEdgeUp:
      return open ? Arrow::Right : Arrow::Left;
    case Orientation::RightEdgeDown:
      return open ? Arrow::Left : Arrow::Right;
  }
  return Arrow::Up;
}

// The device bar's icons, white on the bar, centered on (cx, cy). Each is
// drawn in the reader's frame, so it reads upright however the device is
// held. Menu, Full refresh and Rotation are the drawings the owner chose on
// the Figma page "Prefs index" (2026-11-30); they show what the action
// does, not a sign for it.
// Home: the launcher's grid under a small roof, the grid shaped as the
// launcher is when held as `held`: tall upright (4 x 5), wide turned (6 x 3).
void drawHomeIcon(Surface& s, float cx, float cy, Orientation held = Orientation::Upright);
// Menu: the menu bar, solid, and its list hanging from it.
void drawMenuIcon(Surface& s, float cx, float cy);
// Keyboard: the keyboard, and a chevron on the side it moves toward the
// next time the control is used (keyboardArrow()). The keyboard is drawn
// at the same pixels whatever the chevron shows; the chevron sits in the
// space kept for it on that side, keyboardChevronBox().
void drawKeyboardIcon(Surface& s, float cx, float cy, Arrow toward = Arrow::Up);
// The pixels the Keyboard icon's chevron may cover when it points to `a`,
// with the keyboard centered on (cx, cy). The keyboard draws nothing there.
Rect keyboardChevronBox(float cx, float cy, Arrow a);
// A chevron, 14 px across and 7 px deep in 3 px strokes, its point toward
// `a`, centered on (cx, cy): the bar icons' arrows.
void drawChevron(Surface& s, float cx, float cy, Arrow a, uint8_t tone = kWhite);
void drawUpIcon(Surface& s, float cx, float cy);
void drawDownIcon(Surface& s, float cx, float cy);
// Scroll: a smaller Up over a smaller Down.
void drawScrollIcon(Surface& s, float cx, float cy);
// Full refresh: the screen caught mid-flash, a page with its top-left half
// solid and the rest still showing three lines of text.
void drawFullRefreshIcon(Surface& s, float cx, float cy);
// Rotation: the screen it will become. The outline of the screen held as
// `to`, solid, its bar edge a thick band, over the outline of the screen
// held now (`held`), faint: light gray in Gray4, dots in Mono. The two share
// their lower-left corner, the lower-right toward right edge down. No arrow.
void drawRotationIcon(Surface& s, float cx, float cy, Orientation held = Orientation::Upright,
                      Orientation to = Orientation::RightEdgeUp);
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
