// What Preferences stores, and its byte format for the device's NVS. Pure C++.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "clock.h"
#include "orientation.h"

namespace ui {

// What a control does: a side button, or a slot of the floating bar the
// home button's hold opens (docs/without-the-device-bar.md). Up and Down
// turn a page. FullRefresh redraws the screen as it is with a full
// refresh, to clear ghosting. Rotation turns the screen between Upright
// and the turned orientation last chosen (docs/orientation.md). Light
// turns the frontlight on or off at the brightness and warmth Preferences
// > Light holds (docs/light.md). DarkMode switches the appearance between
// Light and Dark (docs/display.md). Nothing ignores the press.
// The values are stored, so a new action goes at the end. Time, Scroll and
// Esc served the device bar, which is gone, and are no longer offered: an
// older record's side button with one loads as Nothing, and its bar slots
// with one are left out of the floating bar (decodeSettings()).
enum class ButtonAction : uint8_t {
  Home, Menu, Keyboard, Time, Up, Down, Nothing, Scroll, FullRefresh, Rotation, Light, Esc,
  DarkMode,
};
constexpr int kButtonActionCount = 13;  // the values a record may hold
const char* buttonActionName(ButtonAction a);  // "Home", "Up", "Full refresh"

// The controls the Side Buttons and Floating Bar pages set: the two side
// buttons, the floating bar's slots (1 to 6 from the left), and the home
// button (the capacitive pad below the screen), which is always Home on a
// tap and opens the floating bar on a hold, and is not set anywhere. Its
// byte stays in the record, written Home. The floating bar shows 4, 5 or 6
// of its slots (Settings::floatSlots); the ones it does not show keep
// their actions.
enum class Control : uint8_t {
  LeftButton, RightButton, FloatSlot1, FloatSlot2, FloatSlot3, FloatSlot4, FloatSlot5, FloatSlot6, BottomButton,
};
constexpr int kControlCount = 9;
constexpr int kMinFloatSlots = 4;
constexpr int kMaxFloatSlots = 6;
constexpr int kDefaultFloatSlots = 5;
constexpr Control floatSlot(int i) { return static_cast<Control>(static_cast<int>(Control::FloatSlot1) + i); }
constexpr bool isFloatSlot(Control c) { return c >= Control::FloatSlot1 && c <= Control::FloatSlot6; }
constexpr int floatSlotIndex(Control c) { return static_cast<int>(c) - static_cast<int>(Control::FloatSlot1); }
// The side buttons name Up and Down "Page up" and "Page down".
constexpr bool isSideButton(Control c) { return c == Control::LeftButton || c == Control::RightButton; }
const char* controlLabel(Control c);  // "Left button:", "Floating bar slot 1:"
// The same, held as `o`: turned, the side buttons are named by where they
// are, "Upper button:" and "Lower button:" (sideButtonControl()).
const char* controlLabel(Control c, Orientation o);
// The action's name for control `c`: the side buttons call Up and Down
// "Page up" and "Page down", as in v0.1; the floating bar's labels call
// Rotation "Rotate" and Full refresh "Refresh", the words its mockups
// drew, and Dark mode "Dark"; every other name is the same.
const char* controlActionName(Control c, ButtonAction a);

// The actions each kind of control offers, in the order its action list
// shows them. A side button may also do Nothing; a floating bar slot may
// not, since its count says how many it has.
constexpr ButtonAction kSideButtonActions[] = {
    ButtonAction::Home,        ButtonAction::Menu,     ButtonAction::Keyboard, ButtonAction::Up,      ButtonAction::Down,
    ButtonAction::FullRefresh, ButtonAction::Rotation, ButtonAction::Light,    ButtonAction::Nothing,
};
constexpr int kSideButtonActionCount = 9;
constexpr ButtonAction kFloatSlotActions[] = {
    ButtonAction::Menu,     ButtonAction::Keyboard, ButtonAction::Light, ButtonAction::Rotation,
    ButtonAction::FullRefresh, ButtonAction::Home,  ButtonAction::Up,    ButtonAction::Down,
    ButtonAction::DarkMode,
};
constexpr int kFloatSlotActionCount = 9;
// Control `c`'s action list, and its length.
const ButtonAction* controlActions(Control c, int& count);
// True when control `c` offers `a`. The home button offers nothing.
bool actionOffered(Control c, ButtonAction a);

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

// The order of the keyboard's letters, Preferences > Keyboard and Buttons > Layout:
// QWERTY, or A to Z in rows as Palm OS's keyboard had them. Numbers and
// symbols are the same in both.
enum class KeyboardLayout : uint8_t { Qwerty, Alphabetical };
constexpr int kKeyboardLayoutCount = 2;
const char* keyboardLayoutName(KeyboardLayout l);  // "QWERTY", "Alphabetical"

// Preferences > Screen > Frontlight: five steps of brightness, dimmest first, and five
// of warmth, coolest first (docs/light.md).
constexpr int kLightSteps = 5;
constexpr uint8_t kDefaultLightStep = 2;  // the middle of each
const char* lightBrightnessName(int step);  // "1" to "5"
const char* lightWarmthName(int step);      // "Coolest", "Cool", "Neutral", "Warm", "Warmest"

// Preferences > Screen > Black Border: a black border along each of the panel's four
// edges, each Off, 4, 8 or 12 px wide. The edges are the device's own,
// named as it is held upright, since the bezel that covers them is
// physical: when the screen turns, each edge keeps its width
// (docs/display.md). The values are stored, so the order stays.
enum class Edge : uint8_t { Top, Bottom, Left, Right };
constexpr int kEdgeCount = 4;
constexpr int kBorderChoiceCount = 4;
constexpr uint8_t kBorderWidths[kBorderChoiceCount] = {0, 4, 8, 12};
// The Screen panel's choices and the settings text's values.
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

// Preferences > Screen > Appearance: Light, dark on light as the panel
// has always been, or Dark, the whole interface light on black
// (docs/display.md#appearance). The values are stored.
enum class Appearance : uint8_t { Light, Dark };
constexpr int kAppearanceCount = 2;
const char* appearanceName(Appearance a);  // "Light", "Dark"

// Preferences > Screen > Sleep screen: what the panel shows while the
// device sleeps (docs/power.md#the-sleep-screen). Text, the date and the
// battery white on black, as it has always been; Pictures, one of the
// sleep pictures (src/picture/sleep_pictures.h) at each sleep; or Book
// cover, the cover of the book last open in the Reader, a picture when
// there is none. The values are stored.
enum class SleepScreen : uint8_t { Text, Pictures, BookCover };
constexpr int kSleepScreenCount = 3;
const char* sleepScreenName(SleepScreen s);  // "Text", "Pictures", "Book cover"
extern const char* const kSleepScreenNames[kSleepScreenCount];

struct Settings {
  int64_t clockSeconds;     // the clock when it was last set (see clock.h)
  uint8_t autoSleepMinutes;  // one of kAutoSleepChoices
  ButtonAction buttons[kControlCount];  // by Control; the home button's always Home
  LabelStyle labels;  // an older spacing, until the App moves it to the launcher (LabelStyle)
  bool showLowercase;  // Preferences > Keyboard and Buttons: letter keys in lower case while shift is off
  uint8_t floatSlots;  // Preferences > Screen > Floating Bar: the slots it shows, 4 to 6
  KeyboardLayout keyboardLayout;
  // Preferences > Screen > Orientation, and the turned orientation the
  // Rotation action turns to from Upright: the last one chosen, Right edge
  // up until one has been (never Upright).
  Orientation orientation;
  Orientation lastTurned;
  // Preferences > Screen > Frontlight: the frontlight on or off, its brightness and its
  // warmth, 0 to kLightSteps - 1. Off by default, at the middle steps.
  bool lightOn;
  uint8_t lightBrightness;
  uint8_t lightWarmth;
  // Preferences > Text > Default font. Classic by default.
  FontFamily fontFamily;
  // Preferences > Screen > Black Border: the black border's width at each of the
  // panel's edges, the interface laid out inside it (chrome.h). Off on
  // every edge by default.
  Border border;
  // Preferences > Developer > Developer mode: serial commands may drive the
  // interface (docs/developer-mode.md). Off by default. Not in a
  // snapshot's settings.txt, so a restore never turns it on.
  bool developerMode;
  // Preferences > Date and Time > Set Time's 12-hour or 24-hour clock (clock.h):
  // how every time of day on screen is shown. 12-hour by default.
  TimeFormat timeFormat;
  // Preferences > Screen > Appearance. Light by default.
  Appearance appearance;
  // Preferences > Screen > Sleep screen. Text by default.
  SleepScreen sleepScreen;

  static Settings defaults();
  // Side buttons Page up and Page down; the floating bar's slots Menu,
  // Keyboard, Light, Rotation, Full refresh, and Home in the sixth; the
  // home button Home.
  static void defaultButtons(ButtonAction out[kControlCount]);
  bool operator==(const Settings& o) const;
};

// The Text panel's choice for row `o` in `s`, and setting it (choice <
// textOptionChoiceCount(o)).
int textOptionValue(const Settings& s, TextOption o);
void setTextOption(Settings& s, TextOption o, int choice);
// The Text panel's Default: Classic.
void setTextDefaults(Settings& s);

// Any control may take any action it offers, and two controls may share
// one (owner's direction, 2026-11-29). The home button takes none: it is
// always Home.
enum class SetResult : uint8_t { Changed, Unchanged };
// Gives control `c` action `a`. Unchanged when it already has it, when `a`
// is not one `c` offers, or for the home button.
SetResult setControlAction(ButtonAction buttons[kControlCount], Control c, ButtonAction a);
// The actions the floating bar's More row holds: those its shown slots do
// not, in the list's order. Fills `out`, and returns how many.
int floatMoreActions(const Settings& s, ButtonAction out[kFloatSlotActionCount]);
// Shows `count` slots in the floating bar (kMinFloatSlots to
// kMaxFloatSlots). The slots it hides keep their actions.
SetResult setFloatSlots(Settings& s, int count);
// The Floating Bar page's Default: five slots and their shipped actions.
void setFloatingBarDefaults(Settings& s);
// The Side Buttons page's Default: the side buttons' shipped actions.
void setSideButtonDefaults(Settings& s);
// Holds the screen as `o`; a turned one becomes the one Rotation turns to.
// Returns Unchanged when it already was.
SetResult setOrientation(Settings& s, Orientation o);
// What the Rotation action turns to: Upright when turned, else lastTurned.
Orientation rotated(const Settings& s);

// The default clock: 2026-11-29 9:41 am, the time in the design.
constexpr int64_t kDefaultClockSeconds = toSeconds({2026, 11, 29, 9, 41, 0});

// Stored form: "X4OS", format version, fields, then a CRC-32 of the rest.
// Version 16 adds one byte at the end: the sleep screen, Text (0),
// Pictures (1) or Book cover (2). Older records load Text.
// Version 15 has version 14's bytes, read anew for the floating bar
// (docs/without-the-device-bar.md): the six bar slots' bytes are the
// floating bar's slots, the slot count its count, the bottom button's byte
// is written Home and read for nothing, and the bar layout's byte and the
// Navigator's four are written 0 and read for nothing. A version 14 or
// older record's side buttons keep their actions (Time, Scroll and Esc
// becoming Nothing); its device bar's slots become the floating bar's when
// they were changed from the shipped ones, less Time, Scroll, Esc and
// Nothing, topped up to four from the floating bar's defaults; a bar left
// as shipped (either layout) gives the floating bar's defaults.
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
// Version 4 adds one byte after the labels for the Keyboard panel (now Keyboard and Buttons): 1 to show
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
// Formats 12 to 14 stored the 5-way Nav layout's four slots; the bytes stay.
constexpr int kOldNavSlots = 4;
constexpr size_t kSettingsBytesV12 = kSettingsBytesV11 + 1 + kOldNavSlots;
constexpr size_t kSettingsBytesV13 = kSettingsBytesV12 + 1;
constexpr size_t kSettingsBytesV14 = kSettingsBytesV13 + 1;
constexpr size_t kSettingsBytesV15 = kSettingsBytesV14;  // version 15: version 14's length
constexpr size_t kSettingsBytesV16 = kSettingsBytesV15 + 1;
constexpr size_t kSettingsBytes = kSettingsBytesV16;
void encodeSettings(const Settings& s, uint8_t out[kSettingsBytes]);
// False, leaving `out` unchanged, when the bytes are short, damaged, of an
// unknown format version, or hold a value out of range.
bool decodeSettings(const uint8_t* in, size_t len, Settings& out);

// The settings as text, for a snapshot on the card (store/snapshot.h): a
// first line "pxos settings", then one "key: value" line each,
// in the words Preferences shows:
//   auto-sleep: 5 minutes
//   floating-bar-slots: 5
//   left-button: Page up  (then right-button, floating-bar-slot-1 to -6;
//                          a snapshot from before the floating bar has
//                          bar-layout, bar-slots, bar-slot-N,
//                          bottom-button and nav-slot-N lines, skipped)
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
//   sleep-screen: Text     (or Pictures, Book cover; a snapshot from
//                           before it has none, and leaves it as it was)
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
// anything else is left as `s` has it, as is an action the control does not
// offer. False when the text is not a settings file of ours.
bool applySettingsText(const char* p, size_t n, Settings& s);

}  // namespace ui
