// The launcher's applications and their icons, and the actions' icons.
// Original drawings from the Figma design, made of the drawing layer's
// shapes. Pure C++.
#pragma once

#include <cstddef>

#include "clock.h"
#include "gfx.h"

namespace ui {

// The organizer's apps. Each keeps the number it had when the launcher also
// showed 17 placeholder apps (Calendar 1, Card Game 2, Contacts 4,
// Converter 5, Expense 6, Files 7, Journal 8, Mail 9, Notes 11, Puzzle 13,
// Reader 14, Security 15, Sketch 16, Sync 17, Units 20, Weather 21, World
// Clock 22), which went on 2026-12-01: those numbers are never given
// again. A sleep record from before then may hold one, as its retired
// placeholder byte (resume.h), and is read safely. An app added since
// takes the next number: Fonts 23, Reader 24 (not the placeholder's 14),
// Datebook 25 (not the placeholder Calendar's 1), Files 27 (not the
// placeholder's 7).
enum class AppId : uint8_t {
  Calc = 0, Clock = 3, Memos = 10, Prefs = 12, Sync = 17, Tasks = 18, Timer = 19, Fonts = 23, Reader = 24,
  Datebook = 25, Drive = 26, Files = 27, Browser = 28,
};
// The apps, A to Z by their labels: the launcher's order.
// AppId::Reader is the books app, labelled Books; its code keeps the name.
constexpr AppId kApps[] = {AppId::Reader, AppId::Browser, AppId::Calc,  AppId::Clock, AppId::Datebook,
                           AppId::Drive,  AppId::Files,   AppId::Fonts, AppId::Memos, AppId::Prefs,
                           AppId::Sync,   AppId::Tasks,   AppId::Timer};
constexpr int kAppCount = sizeof(kApps) / sizeof(kApps[0]);
// The numbers AppId has ever used (0 to 28). The sleep record's retired
// placeholder byte only ever held 0 to 22 (src/power/power.cpp).
constexpr int kAppNumbersUsed = 29;
const char* appName(AppId id);   // the launcher label, "Prefs"
const char* appTitle(AppId id);  // the whole name, "Preferences"
// The app's short name in stored text ("calc", "prefs"): the launcher's
// categories keep each app's category under it (app-calc).
const char* appKey(AppId id);

// Draws an app's icon in black, in the launcher cell whose top-left corner is
// (cellX, cellY), in the style iconStyle() gives.
void drawAppIcon(Surface& s, AppId id, int cellX, int cellY);
// The icons of the card's apps (card_apps.h) are pictures of kIconSize x
// kIconSize, a bit a pixel, the top row first and each row from its left:
// the part of a cell that all the icons above lie in, and no larger.
constexpr int kIconSize = 60, kIconX = 27, kIconY = 17;  // and where that is in the cell
constexpr size_t kIconBytes = kIconSize * kIconSize / 8;
void drawCardIcon(Surface& s, const uint8_t* bits, int cellX, int cellY);
// The icon of an app with none of its own: a card with the first letter of
// its name.
void drawInitialIcon(Surface& s, const char* name, int cellX, int cellY);
// The icons have a part gray, as a 1 px stipple, the checkerboard
// Surface::checker() draws (Mono black and white; Gray4 the light gray, as
// the dividers): Picks, the owner's choices from the design rounds
// (docs/launcher.md#stippled-icons). The other styles stay for trying
// again: Solid is the icons as they were before, StippleA and StippleB the
// round's two proposals (an icon with one proposal draws it for both).
// Fonts and Sync are solid in every style. Picks unless the build says
// otherwise (-DX4_UI_STIPPLE_ICONS=0 Solid, 1 A, 2 B); the host tests set
// it to render the others.
enum class IconStyle : uint8_t { Solid, StippleA, StippleB, Picks };
// Memos' line mixes (0 to 2, kMemosMixCount): 0 is the one Picks draws.
constexpr int kMemosMixCount = 3;
void drawMemosMix(Surface& s, int mix, int cellX, int cellY);
void setIconStyle(IconStyle style);
IconStyle iconStyle();
// Round 2 of the trial: how the stipple meets the outline, with Clock as
// the test case. Each variant is Clock's face filled one way
// (docs/launcher.md#round-2-how-the-fill-meets-the-outline).
struct StippleVariant {
  const char* label;  // the launcher label the sampler gives it, "2 Flush"
  bool gap;           // a pixel of white between the face's gray and the ring
  bool flipPhase;     // the checkerboard's other phase: black where x + y is odd
  bool halo;          // a pixel of white round the hands
  int density;        // how much of the gray is black: 25, 50 or 75 (%)
};
constexpr StippleVariant kClockVariants[] = {
    {"1 Ref", true, false, true, 50},       {"2 Flush", false, false, true, 50},
    {"3 Flush odd", false, true, true, 50}, {"4 No halo", true, false, false, 50},
    {"5 Bare", false, false, false, 50},    {"6 Light", true, false, true, 25},
    {"7 Dark", true, false, true, 75},      {"8 Bare light", false, false, false, 25},
};
constexpr int kClockVariantCount = sizeof(kClockVariants) / sizeof(kClockVariants[0]);
// Clock with its face gray as `v` says, in the launcher cell at (cellX, cellY).
void drawClockVariant(Surface& s, const StippleVariant& v, int cellX, int cellY);
// The sampler build (-DX4_UI_STIPPLE_SAMPLER=1): the launcher's cells show
// the Clock variants, in order, each labelled, then Clock as it is
// ("9 Solid"), in place of the apps. For judging the fill on the panel;
// a tap on a cell still opens the app that would be there.
#ifndef X4_UI_STIPPLE_SAMPLER
#define X4_UI_STIPPLE_SAMPLER 0
#endif
bool stippleSampler();  // the build's choice unless a test sets it
void setStippleSampler(bool on);

// The tones an icon's gray part is drawn in: black and white checkered in
// Mono, the light gray in Gray4.
void stippleTones(const Surface& s, uint8_t& a, uint8_t& b);
// Sync's mark: two arrows round a rounded square, about 44 x 44 px,
// centered on (cx, cy), a pixel corner, in black: the launcher's Sync icon
// and the Sync app's button.
void drawSyncMark(Surface& s, int cx, int cy);
// Drive's mark: a memory card, its contacts at the top and its label part
// gray (the stipple), about 44 x 56 px centered on (cx, cy): the launcher's
// Drive icon and the Drive app's Share button. `gray` false draws it
// without the gray part (the Solid style).
void drawDriveMark(Surface& s, int cx, int cy, bool gray = true);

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
// Which way the keyboard goes when it closes, as the reader sees it: the
// way the Keyboard icon's chevron points while the keyboard is open.
// Upright it opens up from the bottom and closes back down. Turned it opens
// out of the bar as the strip beside it, toward the text, and closes back
// into the bar: right edge up the bar is at the reader's right, so it
// closes to the right; right edge down, to the left.
constexpr Arrow keyboardCloseArrow(Orientation held) {
  switch (held) {
    case Orientation::Upright:
      return Arrow::Down;
    case Orientation::RightEdgeUp:
      return Arrow::Right;
    case Orientation::RightEdgeDown:
      return Arrow::Left;
  }
  return Arrow::Down;
}

// The actions' icons, white on the floating bar's black (and on the
// Preferences tiles), centered on (cx, cy). They were drawn for the device
// bar, which is gone. Each is drawn in the reader's frame, so it reads upright however the device is
// held. Menu, Full refresh and Rotation are the drawings the owner chose on
// the Figma page "Prefs index" (2026-11-30); they show what the action
// does, not a sign for it.
// Home: the launcher's grid, three tiles by two, under a small 2 px roof,
// the same held any way.
void drawHomeIcon(Surface& s, float cx, float cy);
// Menu: the menu bar, solid, and its list hanging from it.
void drawMenuIcon(Surface& s, float cx, float cy);
// Keyboard: the keyboard alone while it is closed; while it is open, the
// keyboard and a chevron on the side it goes back toward when it closes
// (keyboardCloseArrow()). The keyboard is drawn at the same pixels open or
// closed; the chevron sits in the space kept for it on that side,
// keyboardChevronBox().
void drawKeyboardIcon(Surface& s, float cx, float cy, Orientation held = Orientation::Upright, bool open = false);
// The pixels the Keyboard icon's chevron may cover when it points to `a`,
// with the keyboard centered on (cx, cy). The keyboard draws nothing there.
Rect keyboardChevronBox(float cx, float cy, Arrow a);
// A chevron, 14 px across and 7 px deep in 3 px strokes, its point toward
// `a`, centered on (cx, cy): the bar icons' arrows.
void drawChevron(Surface& s, float cx, float cy, Arrow a, uint8_t tone = kWhite);
void drawUpIcon(Surface& s, float cx, float cy);
void drawDownIcon(Surface& s, float cx, float cy);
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
void drawDarkModeIcon(Surface& s, float cx, float cy);
void drawMoreIcon(Surface& s, float cx, float cy);

// The keyboard's icons for its Shift, Delete, Return and Space keys, about
// 34 x 26 px, centered on (cx, cy), drawn in `tone` (white on the inverted
// Shift key). Strokes are 3 px.
void drawShiftKeyIcon(Surface& s, float cx, float cy, uint8_t tone);   // an outline arrow pointing up
void drawDeleteKeyIcon(Surface& s, float cx, float cy, uint8_t tone);  // a key shape pointing left, an x in it
void drawReturnKeyIcon(Surface& s, float cx, float cy, uint8_t tone);  // an arrow down, then left
void drawSpaceKeyIcon(Surface& s, float cx, float cy, uint8_t tone);   // an open box, the space mark
void drawTabKeyIcon(Surface& s, float cx, float cy, uint8_t tone);     // an arrow right to a bar
// Hide: the keyboard small, a 26 x 16 outline with two rows of keys and a
// space bar, over a down chevron; the Keyboard control's drawing, saying
// the keyboard goes away (docs/without-the-device-bar.md).
void drawHideKeyIcon(Surface& s, float cx, float cy, uint8_t tone);

// The battery icon's fill for a level (drawBatteryTank): 0 to 4 quarters, the nearest quarter
// (0-12% empty, 13-37% one, ..., 88-100% full), or -1 when not known.
constexpr int batteryBars(int percent) { return percent < 0 ? -1 : ((percent > 100 ? 100 : percent) + 12) / 25; }
// The launcher's bar's battery (docs/launcher.md, "The launcher's bar"):
// a small upright tank, its body 12 x 20 with a 1 px wall and a 6 x 2 tip
// on top, filled from the bottom in batteryBars() steps of 4 px inside a
// 1 px gap; a question mark in the empty tank when the level is not known,
// and a small lightning bolt after it while charging. Centered on `mid`,
// its left edge at x. Returns the right edge of what it drew.
int drawBatteryTank(Surface& s, int x, int percent, bool charging, int mid);
// The launcher's bar's Wi-Fi status: a fan of three bands over a dot,
// opening upward 45 degrees either side of upright, the dot's middle at
// (cx, bottom - 2) and the outer band's top 16 px over it. `bands` 0 to
// 3 of the bands, from the dot out, are filled and the rest outlined;
// `off` draws the fan's outline alone, one wedge with no bands and no dot.
// kWifiFanW wide, centered on cx.
constexpr int kWifiFanW = 24;
void drawWifiFan(Surface& s, int cx, int bottom, int bands, bool off);
// Preferences > General's Battery row: "87%, charging", "87%",
// "Charging" or "Unknown".
void formatBattery(int percent, bool charging, char* out, size_t len);

}  // namespace ui
