// What Preferences stores, and its byte format for the device's NVS. Pure C++.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "clock.h"
#include "orientation.h"

namespace ui {

// What a device control does. Every row of the Buttons panel offers the same
// ten actions. Up and Down turn a page; Time shows the clock in a device
// bar slot and does nothing when pressed; Nothing is a blank slot that
// ignores taps. Scroll (an experiment, docs/launcher.md) is drawn as both
// triangles: a flick up that starts on its bar slot, or a tap on the slot's
// upper half, pages up; a flick down, or a tap on its lower half, pages
// down. A press of a button set to it does nothing.
// FullRefresh redraws the screen as it is with a full refresh, to clear
// ghosting. Rotation turns the screen between Upright and the turned
// orientation last chosen (docs/orientation.md). Light turns the
// frontlight on or off at the brightness and warmth Preferences > Light
// holds (docs/light.md). Esc lets go of the focus the 5-way navigator moves
// (docs/navigator.md): no item is focused, the screen as before; with
// nothing focused it does nothing. The values are stored, so a new action
// goes at the end.
enum class ButtonAction : uint8_t {
  Home, Menu, Keyboard, Time, Up, Down, Nothing, Scroll, FullRefresh, Rotation, Light, Esc,
};
constexpr int kButtonActionCount = 12;
const char* buttonActionName(ButtonAction a);  // "Home", "Up", "Full refresh"

// The device bar's two layouts, Preferences > Buttons > Bar
// (docs/navigator.md): Slots, 4 to 6 equal slots in an 80 px bar (the
// default); or Navigator, a 96 px bar with a square 5-way control in its
// middle and four slots of its own, two each side. The values are stored.
// The screen calls them "Button Bar" and "5-way Nav" (app_buttons.cpp);
// the settings file and the log keep these names.
enum class BarLayout : uint8_t { Slots, Navigator };
constexpr int kBarLayoutCount = 2;
const char* barLayoutName(BarLayout l);  // "Slots", "Navigator"

// The controls the Buttons panel sets: the two side buttons, the Slots
// layout's device bar slots (1 to 6 from the left), the bottom button (the
// capacitive pad below the screen), then the Navigator layout's four slots
// (1 and 2 left of the control, 3 and 4 right of it). The bar shows 4, 5 or
// 6 of its slots (Settings::barSlots), or the Navigator's four; the rows
// of the slots it does not show are hidden and keep their actions.
// kControlCount is the first nine, as format 11 stored them, in its place
// in the record; the Navigator's four are stored at its end (format 12).
enum class Control : uint8_t {
  LeftButton, RightButton, BarSlot1, BarSlot2, BarSlot3, BarSlot4, BarSlot5, BarSlot6, BottomButton,
  NavSlot1, NavSlot2, NavSlot3, NavSlot4,
};
constexpr int kControlCount = 9;
constexpr int kNavSlots = 4;
constexpr int kAllControlCount = kControlCount + kNavSlots;
constexpr int kMinBarSlots = 4;
constexpr int kMaxBarSlots = 6;
constexpr int kDefaultBarSlots = 5;
const char* controlLabel(Control c);  // "Left button:", "Bar slot 1:"
// The same, held as `o`: turned, the side buttons are named by where they
// are, "Upper button:" and "Lower button:" (sideButtonControl()).
const char* controlLabel(Control c, Orientation o);
constexpr Control barSlot(int i) { return static_cast<Control>(static_cast<int>(Control::BarSlot1) + i); }
constexpr Control navSlot(int i) { return static_cast<Control>(static_cast<int>(Control::NavSlot1) + i); }
constexpr bool isNavSlot(Control c) { return c >= Control::NavSlot1 && c <= Control::NavSlot4; }
// The control of the bar's slot `i` (0 first) in layout `l`.
constexpr Control layoutSlot(BarLayout l, int i) { return l == BarLayout::Navigator ? navSlot(i) : barSlot(i); }
// True when the Buttons panel shows control `c` with `barSlots` slots in
// the bar, in layout `l`: the buttons, and the slots the bar shows.
constexpr bool controlShown(Control c, int barSlots, BarLayout l = BarLayout::Slots) {
  if (isNavSlot(c)) return l == BarLayout::Navigator;
  const int i = static_cast<int>(c) - static_cast<int>(Control::BarSlot1);
  if (i < 0 || i >= kMaxBarSlots) return true;
  return l == BarLayout::Slots && i < barSlots;
}
// The side buttons name Up and Down "Page up" and "Page down".
constexpr bool isSideButton(Control c) { return c == Control::LeftButton || c == Control::RightButton; }
// The action's name on a control's row. The side buttons call Up and Down
// "Page up" and "Page down", as in v0.1; every other name is the same.
const char* controlActionName(Control c, ButtonAction a);

// Auto-sleep choices, in minutes since the last touch or button; 0 means
// never (docs/power.md). Until auto-sleep acted on it, the setting was
// "Auto-off" and offered 3 minutes; a stored 3 loads as 5.
constexpr int kAutoSleepChoices[] = {1, 2, 5, 10, 0};
constexpr int kAutoSleepChoiceCount = 5;
void formatAutoSleep(int minutes, char* out, size_t len);  // "2 minutes", "Never"

// The launcher labels' spacing, normal or a pixel more between letters.
// Until 2026-12-01 it was a row of Preferences > Text; it is now the
// launcher's own, Options > Display Options (app.h, kLauncherPrefs). The
// settings record still holds its byte (LabelStyle): a Wide read from an
// older record or settings.txt is moved to the launcher's preferences
// once, and the byte is written Normal after. The panel also chose the
// size, weight and rendering of Inter's cuts until the same day; those
// went with Inter, and their bytes are kept too (kLabelStyleBytes),
// written as v0.1's choices and read only to check them.
enum class LabelSpacing : uint8_t { Normal, Wide };  // Wide: 1 px more between letters

// The default font, Preferences > Text > Default font: the font of the
// collection the interface draws in, and every app whose own Font is
// Default (fonts.h, docs/fonts.md). Until 2026-12-01 it was the "system
// font", a family of Palm's four styles. The values are stored, so a new
// font goes at the end.
enum class FontFamily : uint8_t { Classic, Thin, Compact, Block };
constexpr int kFontFamilyCount = 4;
const char* fontFamilyName(FontFamily f);  // "Classic", "Thin", "Compact", "Block"

// The Text panel's rows: the default font (until 2026-12-01 also the
// launcher labels' spacing, now in the launcher's Display Options).
enum class TextOption : uint8_t { DefaultFont };
constexpr int kTextOptionCount = 1;
const char* textOptionLabel(TextOption o);               // "Default font:"
int textOptionChoiceCount(TextOption o);
const char* const* textOptionChoiceNames(TextOption o);  // {"Classic", "Thin", "Compact", "Block"}
const char* textOptionChoiceName(TextOption o, int i);   // "Thin"

// The launcher labels' spacing as an older record or settings.txt held it
// (LabelSpacing): read, moved to the launcher's preferences, and written
// Normal.
struct LabelStyle {
  LabelSpacing spacing;

  // v0.1's labels: normal spacing.
  static LabelStyle defaults();
  bool operator==(const LabelStyle& o) const;
  bool operator!=(const LabelStyle& o) const { return !(*this == o); }
};

// The label style's bytes in the stored record, from format 2: size (0 to
// 2), weight (0 to 2), spacing (0 or 1) and rendering (0 to 2), as the
// Text panel had them for Inter. Only spacing is used; the others are
// written as v0.1's 20 px (2), Medium (0) and Standard (0), and a record
// with any of them out of those ranges is refused, as before.
constexpr size_t kLabelStyleBytes = 4;

// The order of the keyboard's letters, Preferences > Keyboard > Layout:
// QWERTY, or A to Z in rows as Palm OS's keyboard had them. Numbers and
// symbols are the same in both.
enum class KeyboardLayout : uint8_t { Qwerty, Alphabetical };
constexpr int kKeyboardLayoutCount = 2;
const char* keyboardLayoutName(KeyboardLayout l);  // "QWERTY", "Alphabetical"

// Preferences > Light: five steps of brightness, dimmest first, and five
// of warmth, coolest first (docs/light.md).
constexpr int kLightSteps = 5;
constexpr uint8_t kDefaultLightStep = 2;  // the middle of each
const char* lightBrightnessName(int step);  // "1" to "5"
const char* lightWarmthName(int step);      // "Coolest", "Cool", "Neutral", "Warm", "Warmest"

// Preferences > Display: a black border along each of the panel's four
// edges, each Off, 4, 8 or 12 px wide. The edges are the device's own,
// named as it is held upright, since the bezel that covers them is
// physical: when the screen turns, each edge keeps its width
// (docs/display.md). The values are stored, so the order stays.
enum class Edge : uint8_t { Top, Bottom, Left, Right };
constexpr int kEdgeCount = 4;
constexpr int kBorderChoiceCount = 4;
constexpr uint8_t kBorderWidths[kBorderChoiceCount] = {0, 4, 8, 12};
// The Display panel's choices and the settings text's values.
constexpr const char* kBorderWidthNames[kBorderChoiceCount] = {"Off", "4 px", "8 px", "12 px"};
// The choice that is `px` wide, or -1 for a width not offered.
constexpr int borderChoice(int px) {
  for (int k = 0; k < kBorderChoiceCount; ++k)
    if (kBorderWidths[k] == px) return k;
  return -1;
}
struct Border {
  uint8_t px[kEdgeCount];  // by Edge, each one of kBorderWidths
  constexpr int width(Edge e) const { return px[static_cast<int>(e)]; }
  constexpr bool any() const { return px[0] || px[1] || px[2] || px[3]; }
  constexpr bool operator==(const Border& o) const {
    return px[0] == o.px[0] && px[1] == o.px[1] && px[2] == o.px[2] && px[3] == o.px[3];
  }
  // Every edge `w` wide: the one width format 9's single switch gave.
  static constexpr Border all(uint8_t w) { return {{w, w, w, w}}; }
};

// Preferences > Display > Appearance: Light, dark on light as the panel
// has always been, or Dark, the whole interface light on black but the
// device bar (docs/display.md#appearance). The values are stored.
enum class Appearance : uint8_t { Light, Dark };
constexpr int kAppearanceCount = 2;
const char* appearanceName(Appearance a);  // "Light", "Dark"

struct Settings {
  int64_t clockSeconds;     // the clock when it was last set (see clock.h)
  uint8_t autoSleepMinutes;  // one of kAutoSleepChoices
  ButtonAction buttons[kAllControlCount];  // by Control
  LabelStyle labels;  // an older spacing, until the App moves it to the launcher (LabelStyle)
  bool showLowercase;  // Preferences > Keyboard: letter keys in lower case while shift is off
  uint8_t barSlots;    // Preferences > Buttons: the device bar's slots, 4 to 6
  KeyboardLayout keyboardLayout;
  // Preferences > General > Orientation, and the turned orientation the
  // Rotation action turns to from Upright: the last one chosen, Right edge
  // up until one has been (never Upright).
  Orientation orientation;
  Orientation lastTurned;
  // Preferences > Light: the frontlight on or off, its brightness and its
  // warmth, 0 to kLightSteps - 1. Off by default, at the middle steps.
  bool lightOn;
  uint8_t lightBrightness;
  uint8_t lightWarmth;
  // Preferences > Text > Default font. Classic by default.
  FontFamily fontFamily;
  // Preferences > Display: the black border's width at each of the
  // panel's edges, the interface laid out inside it (chrome.h). Off on
  // every edge by default.
  Border border;
  // Preferences > General > Developer mode: serial commands may drive the
  // interface (docs/developer-mode.md). Off by default. Not in a
  // snapshot's settings.txt, so a restore never turns it on.
  bool developerMode;
  // Preferences > Buttons > Bar: Slots ("Button Bar" on screen) by default.
  BarLayout barLayout;
  // Preferences > General > Set Time's 12-hour or 24-hour clock (clock.h):
  // how every time of day on screen is shown. 12-hour by default.
  TimeFormat timeFormat;
  // Preferences > Display > Appearance. Light by default.
  Appearance appearance;

  static Settings defaults();
  // Side buttons Page up and Page down; slots Menu, Keyboard, Time, Up,
  // Down, and Nothing in the sixth; bottom button Home; the Navigator's
  // slots Menu, Keyboard, Esc, Time.
  static void defaultButtons(ButtonAction out[kAllControlCount]);
  bool operator==(const Settings& o) const;
};

// The Text panel's choice for row `o` in `s`, and setting it (choice <
// textOptionChoiceCount(o)).
int textOptionValue(const Settings& s, TextOption o);
void setTextOption(Settings& s, TextOption o, int choice);
// The Text panel's Default: Classic.
void setTextDefaults(Settings& s);

// Any control may take any action, and two controls may share one. The one
// rule: Home stays on at least one control the device has, so there is
// always a way back to the launcher (owner's direction, 2026-11-29). A bar
// slot past the bar's count, or of the layout not in use, is not on the
// device and does not count.
// Nothing is refused for it (owner, 2026-12-07: "it should not be possible
// to get blocked"): a change that would leave no Home shown gives Home to
// the bottom button, which is on the device in every layout and has Home
// by default, where Palm's Home key sat; when the bottom button is what
// gave up Home, to the bar's first slot instead.
// HomeGiven: changed, and Home moved to another control (homeTarget()).
enum class SetResult : uint8_t { Changed, Unchanged, HomeGiven };
// Where Home goes when a change leaves no shown control with it, `changed`
// being the control just changed (or Control::LeftButton for none): the
// bottom button, or bar slot 1 of layout `l` when the bottom button is
// the one that changed.
constexpr Control homeTarget(Control changed, BarLayout l) {
  return changed == Control::BottomButton ? layoutSlot(l, 0) : Control::BottomButton;
}
// Gives control `c` action `a`. Never refused: when that takes Home off
// the last shown control with it, Home goes to homeTarget(c, l), and it
// returns HomeGiven.
SetResult setControlAction(ButtonAction buttons[kAllControlCount], int barSlots, Control c, ButtonAction a,
                           BarLayout l = BarLayout::Slots);
// Shows `count` slots in the bar (kMinBarSlots to kMaxBarSlots). The
// slots it hides keep their actions. Never refused: when the slots it
// hides held the only Home, the bottom button takes Home, and it returns
// HomeGiven.
SetResult setBarSlots(Settings& s, int count);
// Lays the bar out as `l`. The other layout's slots keep their actions.
// Never refused: as setBarSlots, the bottom button takes Home when the
// controls `l` shows would have none (HomeGiven).
SetResult setBarLayout(Settings& s, BarLayout l);
// Holds the screen as `o`; a turned one becomes the one Rotation turns to.
// Returns Unchanged when it already was.
SetResult setOrientation(Settings& s, Orientation o);
// What the Rotation action turns to: Upright when turned, else lastTurned.
Orientation rotated(const Settings& s);
// True when at least one control shown with `barSlots` slots, in layout
// `l`, has Home.
bool hasHome(const ButtonAction buttons[kAllControlCount], int barSlots, BarLayout l = BarLayout::Slots);

// The default clock: 2026-11-29 9:41 am, the time in the design.
constexpr int64_t kDefaultClockSeconds = toSeconds({2026, 11, 29, 9, 41, 0});

// Stored form: "X4OS", format version, fields, then a CRC-32 of the rest.
// Version 14 adds one byte at the end: the appearance, Light (0) or Dark
// (1). Older records load Light.
// Version 13 adds one byte at the end: the clock, 12-hour (0) or 24-hour
// (1). Older records load with the 12-hour clock.
// Version 12 adds five bytes at the end: the bar layout (0 Slots, 1
// Navigator) and the Navigator's four slots' actions, and allows Esc.
// Older records load with Slots and the Navigator's default slots.
// Version 11 adds one byte at the end: developer mode on (1) or off (0).
// Older records load with it off.
// Version 10 puts four bytes in place of version 9's last: the black
// border's width in pixels at the top, bottom, left and right edges (0, 4,
// 8 or 12). A version 9 record with the border on loads 8 px on every
// edge, the frame it drew; off loads off.
// Version 9 adds one byte at the end: the black border on (1) or off (0).
// Older records load with it off.
// Version 8 adds one byte at the end: the system font, now the default
// font (0 Classic, 1 Thin,
// 2 Compact; Compact came later in format 8 without changing its bytes, and was
// named Medium, then Mini, until 2026-12-01: a settings.txt saying
// "system-font: Medium" or "system-font: Mini" loads as Compact).
// Older records load with Classic, the only font they knew.
// Version 7 adds three bytes at the end: the light on (1) or off (0), its
// brightness and its warmth (0 to 4), and allows Light. Older records load
// with the light off, at the middle steps.
// Version 6 adds two bytes at the end: the orientation and the last turned
// one (0 Upright, 1 Right edge up, 2 Right edge down), and allows Rotation.
// Older records load Upright, turning to Right edge up.
// Version 5 stores nine controls (the sixth bar slot added before the
// bottom button), allows Scroll, and adds two bytes at the end: the bar's
// slot count (4 to 6) and the keyboard layout (0 QWERTY, 1 Alphabetical).
// Older records load with 5 slots, slot 6 Nothing, and QWERTY. Full
// refresh, the ninth action, came later in format 5 without changing its
// bytes: a record that uses it is refused by firmware from before it,
// which then starts from the defaults, as for any record it cannot read.
// The auto-sleep byte may hold 3, an "Auto-off" choice before auto-sleep;
// it loads as 5 minutes.
// Version 4 adds one byte after the labels for the Keyboard panel: 1 to show
// lowercase letters, 0 not. Version 3 (v0.2, 30 bytes) is version 4 without
// it, and loads with it off. Version 3 stores the eight controls of the
// Buttons panel. A record with no Home on any control loads with Home on
// the bottom button. Older records still decode:
//   - version 2 (the Text panel, 26 bytes) and version 1 (v0.1, 22 bytes,
//     default labels) stored four controls in v0.1's actions: Applications,
//     Menu bar, Page up, Page down. They become Home, Menu, Up and Down. The
//     side buttons keep theirs. The bottom button takes the old Home pad's,
//     swapped into the default device bar. The old Menu button's is dropped:
//     Menu sits in bar slot 1 unless the swap moved it.
constexpr size_t kSettingsBytesV1 = 4 + 1 + 8 + 1 + 4 + 4;
constexpr size_t kSettingsBytesV2 = kSettingsBytesV1 + kLabelStyleBytes;
constexpr size_t kSettingsBytesV3 = 4 + 1 + 8 + 1 + 8 + kLabelStyleBytes + 4;
constexpr size_t kSettingsBytesV4 = kSettingsBytesV3 + 1;
constexpr size_t kSettingsBytesV5 = 4 + 1 + 8 + 1 + kControlCount + kLabelStyleBytes + 1 + 1 + 1 + 4;
constexpr size_t kSettingsBytesV6 = kSettingsBytesV5 + 2;
constexpr size_t kSettingsBytesV7 = kSettingsBytesV6 + 3;
constexpr size_t kSettingsBytesV8 = kSettingsBytesV7 + 1;
constexpr size_t kSettingsBytesV9 = kSettingsBytesV8 + 1;
constexpr size_t kSettingsBytesV10 = kSettingsBytesV8 + kEdgeCount;
constexpr size_t kSettingsBytesV11 = kSettingsBytesV10 + 1;
constexpr size_t kSettingsBytesV12 = kSettingsBytesV11 + 1 + kNavSlots;
constexpr size_t kSettingsBytesV13 = kSettingsBytesV12 + 1;
constexpr size_t kSettingsBytes = kSettingsBytesV13 + 1;
void encodeSettings(const Settings& s, uint8_t out[kSettingsBytes]);
// False, leaving `out` unchanged, when the bytes are short, damaged, of an
// unknown format version, or hold a value out of range.
bool decodeSettings(const uint8_t* in, size_t len, Settings& out);

// The settings as text, for a snapshot on the card (store/snapshot.h): a
// first line "pxos settings", then one "key: value" line each,
// in the words Preferences shows:
//   auto-sleep: 5 minutes
//   bar-layout: Slots
//   bar-slots: 5
//   left-button: Page up  (then right-button, bar-slot-1 to bar-slot-6,
//                          bottom-button, nav-slot-1 to nav-slot-4)
//   default-font: Classic (system-font until 2026-12-01: read as this)
//   (label-spacing until 2026-12-01, now the launcher's own: a Wide read
//    into LabelStyle, which the App moves to the launcher's preferences;
//    label-size, label-weight and label-rendering: skipped when read)
//   keyboard-layout: QWERTY
//   lowercase-letters: Off
//   orientation: Upright
//   light: Off
//   light-brightness: 3
//   light-warmth: Neutral
//   black-border-top: Off  (then -bottom, -left, -right: Off, 4 px, 8 px,
//                           12 px; a "black-border: On" from before them
//                           reads as 8 px on every edge, Off as off)
//   time-format: 12-hour   (or 24-hour; a snapshot from before it has none,
//                           and leaves the clock as it was)
//   appearance: Light      (or Dark; a snapshot from before it has none,
//                           and leaves the appearance as it was)
// The clock is left out: a restore does not set it back.
// Each app's own preferences follow, one "<app>-<key>: <choice>" line each
// (app_prefs.h, appPrefsText).
constexpr const char* kSettingsFirstLine = "pxos settings";
// The first line builds before the rename to PxOS wrote (until
// 2026-12-01), in the snapshots they took. Read, never written.
constexpr const char* kOldSettingsFirstLine = "x4-pro-organizer settings";
// True for either first line, with or without a trailing "\r".
bool settingsFirstLine(std::string_view line);
std::string settingsText(const Settings& s);
// Applies such a text to `s`: each line with a key and a value it knows;
// anything else is left as `s` has it. Buttons that would leave no control
// with Home are not applied (setControlAction's rule). False when the text
// is not a settings file of ours.
bool applySettingsText(const char* p, size_t n, Settings& s);

}  // namespace ui
