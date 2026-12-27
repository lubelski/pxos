#include "settings.h"

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <string_view>

namespace ui {

namespace {

constexpr uint8_t kMagic[4] = {'X', '4', 'O', 'S'};
constexpr uint8_t kFormatVersion = 16;

uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  return c ^ 0xFFFFFFFFu;
}

bool validAutoSleep(int m) {
  for (int c : kAutoSleepChoices)
    if (c == m) return true;
  return false;
}
// Before auto-sleep, the setting offered 3 minutes. It loads as the next
// choice up, so the device never sleeps sooner than the person chose.
constexpr int kOldAutoOffThree = 3;
constexpr int kOldAutoOffThreeBecomes = 5;

constexpr const char* kSpacingNames[] = {"Normal", "Wide"};
constexpr uint8_t kSpacingCount = 2;
constexpr const char* kFontFamilyNames[kFontFamilyCount] = {"Classic", "Thin", "Compact", "Block"};
// The retired label options' bytes (settings.h, kLabelStyleBytes): how
// many choices each had, and what is written for it.
constexpr uint8_t kOldSizeCount = 3, kOldWeightCount = 3, kOldRenderingCount = 3;
constexpr uint8_t kOldSizeWritten = 2, kOldWeightWritten = 0, kOldRenderingWritten = 0;
constexpr const char* kBrightnessNames[kLightSteps] = {"1", "2", "3", "4", "5"};
constexpr const char* kWarmthNames[kLightSteps] = {"Coolest", "Cool", "Neutral", "Warm", "Warmest"};

}  // namespace

const char* fontFamilyName(FontFamily f) {
  const int i = static_cast<int>(f);
  return i < kFontFamilyCount ? kFontFamilyNames[i] : "?";
}

const char* textOptionLabel(TextOption) { return "Default font:"; }

int textOptionChoiceCount(TextOption) { return kFontFamilyCount; }

const char* const* textOptionChoiceNames(TextOption) { return kFontFamilyNames; }

const char* textOptionChoiceName(TextOption o, int i) {
  if (i < 0 || i >= textOptionChoiceCount(o)) return "?";
  return textOptionChoiceNames(o)[i];
}

LabelStyle LabelStyle::defaults() { return {LabelSpacing::Normal}; }

int textOptionValue(const Settings& s, TextOption) { return static_cast<int>(s.fontFamily); }

void setTextOption(Settings& s, TextOption, int choice) { s.fontFamily = static_cast<FontFamily>(choice); }

void setTextDefaults(Settings& s) { s.fontFamily = FontFamily::Classic; }

bool LabelStyle::operator==(const LabelStyle& o) const { return spacing == o.spacing; }

const char* buttonActionName(ButtonAction a) {
  switch (a) {
    case ButtonAction::Home:
      return "Home";
    case ButtonAction::Menu:
      return "Menu";
    case ButtonAction::Keyboard:
      return "Keyboard";
    case ButtonAction::Time:
      return "Time";
    case ButtonAction::Up:
      return "Up";
    case ButtonAction::Down:
      return "Down";
    case ButtonAction::Nothing:
      return "Nothing";
    case ButtonAction::Scroll:
      return "Scroll";
    case ButtonAction::FullRefresh:
      return "Full refresh";
    case ButtonAction::Rotation:
      return "Rotation";
    case ButtonAction::Light:
      return "Light";
    case ButtonAction::Esc:
      return "Esc";
    case ButtonAction::DarkMode:
      return "Dark mode";
  }
  return "?";
}

const char* appearanceName(Appearance a) { return a == Appearance::Dark ? "Dark" : "Light"; }

const char* const kSleepScreenNames[kSleepScreenCount] = {"Text", "Pictures", "Book cover"};
const char* sleepScreenName(SleepScreen s) {
  const int i = static_cast<int>(s);
  return i >= 0 && i < kSleepScreenCount ? kSleepScreenNames[i] : "?";
}

const char* lightBrightnessName(int step) { return step >= 0 && step < kLightSteps ? kBrightnessNames[step] : "?"; }
const char* lightWarmthName(int step) { return step >= 0 && step < kLightSteps ? kWarmthNames[step] : "?"; }

const char* keyboardLayoutName(KeyboardLayout l) {
  return l == KeyboardLayout::Alphabetical ? "Alphabetical" : "QWERTY";
}

const char* controlActionName(Control c, ButtonAction a) {
  if (isSideButton(c)) {
    if (a == ButtonAction::Up) return "Page up";
    if (a == ButtonAction::Down) return "Page down";
  }
  if (isFloatSlot(c)) {
    if (a == ButtonAction::Rotation) return "Rotate";
    if (a == ButtonAction::FullRefresh) return "Refresh";
    if (a == ButtonAction::DarkMode) return "Dark";
  }
  return buttonActionName(a);
}

const char* controlLabel(Control c) {
  switch (c) {
    case Control::LeftButton:
      return "Left button:";
    case Control::RightButton:
      return "Right button:";
    case Control::FloatSlot1:
      return "Floating bar slot 1:";
    case Control::FloatSlot2:
      return "Floating bar slot 2:";
    case Control::FloatSlot3:
      return "Floating bar slot 3:";
    case Control::FloatSlot4:
      return "Floating bar slot 4:";
    case Control::FloatSlot5:
      return "Floating bar slot 5:";
    case Control::FloatSlot6:
      return "Floating bar slot 6:";
    case Control::BottomButton:
      return "Home button:";
  }
  return "?";
}

const char* controlLabel(Control c, Orientation o) {
  if (turned(o) && c == Control::LeftButton) return "Upper button:";
  if (turned(o) && c == Control::RightButton) return "Lower button:";
  return controlLabel(c);
}

const ButtonAction* controlActions(Control c, int& count) {
  if (isSideButton(c)) {
    count = kSideButtonActionCount;
    return kSideButtonActions;
  }
  if (isFloatSlot(c)) {
    count = kFloatSlotActionCount;
    return kFloatSlotActions;
  }
  count = 0;
  return nullptr;
}

bool actionOffered(Control c, ButtonAction a) {
  int n = 0;
  const ButtonAction* list = controlActions(c, n);
  for (int i = 0; i < n; ++i)
    if (list[i] == a) return true;
  return false;
}

SetResult setOrientation(Settings& s, Orientation o) {
  if (s.orientation == o) return SetResult::Unchanged;
  s.orientation = o;
  if (turned(o)) s.lastTurned = o;
  return SetResult::Changed;
}

Orientation rotated(const Settings& s) { return turned(s.orientation) ? Orientation::Upright : s.lastTurned; }

SetResult setControlAction(ButtonAction buttons[kControlCount], Control c, ButtonAction a) {
  const int ci = static_cast<int>(c);
  if (!actionOffered(c, a) || buttons[ci] == a) return SetResult::Unchanged;
  buttons[ci] = a;
  return SetResult::Changed;
}

int floatMoreActions(const Settings& s, ButtonAction out[kFloatSlotActionCount]) {
  int n = 0;
  for (const ButtonAction a : kFloatSlotActions) {
    bool shown = false;
    for (int k = 0; k < s.floatSlots; ++k) shown = shown || s.buttons[static_cast<int>(floatSlot(k))] == a;
    if (!shown) out[n++] = a;
  }
  return n;
}

SetResult setFloatSlots(Settings& s, int count) {
  if (count < kMinFloatSlots || count > kMaxFloatSlots || count == s.floatSlots) return SetResult::Unchanged;
  s.floatSlots = static_cast<uint8_t>(count);
  return SetResult::Changed;
}

void setFloatingBarDefaults(Settings& s) {
  ButtonAction d[kControlCount];
  Settings::defaultButtons(d);
  for (int k = 0; k < kMaxFloatSlots; ++k) s.buttons[static_cast<int>(floatSlot(k))] = d[static_cast<int>(floatSlot(k))];
  s.floatSlots = kDefaultFloatSlots;
}

void setSideButtonDefaults(Settings& s) {
  ButtonAction d[kControlCount];
  Settings::defaultButtons(d);
  for (Control c : {Control::LeftButton, Control::RightButton}) s.buttons[static_cast<int>(c)] = d[static_cast<int>(c)];
}

void formatAutoSleep(int minutes, char* out, size_t len) {
  if (minutes == 0) {
    std::snprintf(out, len, "Never");
  } else {
    std::snprintf(out, len, "%d minute%s", minutes, minutes == 1 ? "" : "s");
  }
}

void Settings::defaultButtons(ButtonAction out[kControlCount]) {
  constexpr ButtonAction kDefaults[kControlCount] = {
      ButtonAction::Up,    ButtonAction::Down,     ButtonAction::Menu,        ButtonAction::Keyboard, ButtonAction::Light,
      ButtonAction::Rotation, ButtonAction::FullRefresh, ButtonAction::Home, ButtonAction::Home,
  };
  for (int c = 0; c < kControlCount; ++c) out[c] = kDefaults[c];
}

Settings Settings::defaults() {
  Settings s{};
  s.clockSeconds = kDefaultClockSeconds;
  s.autoSleepMinutes = 2;
  defaultButtons(s.buttons);
  s.labels = LabelStyle::defaults();
  s.showLowercase = false;
  s.floatSlots = kDefaultFloatSlots;
  s.keyboardLayout = KeyboardLayout::Qwerty;
  s.orientation = Orientation::Upright;
  s.lastTurned = Orientation::RightEdgeUp;
  s.lightOn = false;
  s.lightBrightness = kDefaultLightStep;
  s.lightWarmth = kDefaultLightStep;
  s.fontFamily = FontFamily::Classic;
  s.border = Border::all(0);
  s.developerMode = false;
  s.timeFormat = TimeFormat::TwelveHour;
  s.appearance = Appearance::Light;
  s.sleepScreen = SleepScreen::Text;
  return s;
}

bool Settings::operator==(const Settings& o) const {
  if (clockSeconds != o.clockSeconds || autoSleepMinutes != o.autoSleepMinutes) return false;
  for (int i = 0; i < kControlCount; ++i)
    if (buttons[i] != o.buttons[i]) return false;
  return labels == o.labels && showLowercase == o.showLowercase && floatSlots == o.floatSlots &&
         keyboardLayout == o.keyboardLayout && orientation == o.orientation && lastTurned == o.lastTurned &&
         lightOn == o.lightOn && lightBrightness == o.lightBrightness && lightWarmth == o.lightWarmth &&
         fontFamily == o.fontFamily && border == o.border && developerMode == o.developerMode &&
         timeFormat == o.timeFormat && appearance == o.appearance && sleepScreen == o.sleepScreen;
}

void encodeSettings(const Settings& s, uint8_t out[kSettingsBytes]) {
  size_t i = 0;
  std::memcpy(out, kMagic, 4);
  i += 4;
  out[i++] = kFormatVersion;
  const uint64_t clock = static_cast<uint64_t>(s.clockSeconds);
  for (int b = 0; b < 8; ++b) out[i++] = static_cast<uint8_t>(clock >> (8 * b));
  out[i++] = s.autoSleepMinutes;
  for (int c = 0; c < kControlCount; ++c)
    out[i++] = static_cast<uint8_t>(c == static_cast<int>(Control::BottomButton) ? ButtonAction::Home : s.buttons[c]);
  out[i++] = kOldSizeWritten;
  out[i++] = kOldWeightWritten;
  out[i++] = static_cast<uint8_t>(s.labels.spacing);
  out[i++] = kOldRenderingWritten;
  out[i++] = s.showLowercase ? 1 : 0;
  out[i++] = s.floatSlots;
  out[i++] = static_cast<uint8_t>(s.keyboardLayout);
  out[i++] = static_cast<uint8_t>(s.orientation);
  out[i++] = static_cast<uint8_t>(s.lastTurned);
  out[i++] = s.lightOn ? 1 : 0;
  out[i++] = s.lightBrightness;
  out[i++] = s.lightWarmth;
  out[i++] = static_cast<uint8_t>(s.fontFamily);
  for (int e = 0; e < kEdgeCount; ++e) out[i++] = s.border.px[e];
  out[i++] = s.developerMode ? 1 : 0;
  // The device bar's layout and the Navigator's four slots, until format
  // 15: written 0, read for nothing.
  for (int k = 0; k < 1 + kOldNavSlots; ++k) out[i++] = 0;
  out[i++] = static_cast<uint8_t>(s.timeFormat);
  out[i++] = static_cast<uint8_t>(s.appearance);
  out[i++] = static_cast<uint8_t>(s.sleepScreen);
  const uint32_t crc = crc32(out, i);
  for (int b = 0; b < 4; ++b) out[i++] = static_cast<uint8_t>(crc >> (8 * b));
}

namespace {

// The controls as format 14 and older stored them: the side buttons, the
// device bar's six slots, the bottom button, then (format 12 on) the 5-way
// Nav layout's four slots. Read into this, then moved to today's controls
// (fromOldControls()).
enum OldControl : int { kOldLeft, kOldRight, kOldBarSlot1, kOldBottom = 8, kOldNavSlot1 = 9, kOldControlCount = 13 };
constexpr ButtonAction kOldDefaults[kOldControlCount] = {
    ButtonAction::Up,   ButtonAction::Down,     ButtonAction::Menu, ButtonAction::Keyboard, ButtonAction::Time,
    ButtonAction::Up,   ButtonAction::Down,     ButtonAction::Nothing, ButtonAction::Home,
    ButtonAction::Menu, ButtonAction::Keyboard, ButtonAction::Esc,  ButtonAction::Time,
};
constexpr int kOldBarLayoutCount = 2;  // Slots ("Button Bar"), Navigator ("5-way Nav")
constexpr int kOldDefaultBarSlots = 5;

// v0.1's actions (format 1 and 2): Applications, Menu bar, Page up, Page down.
constexpr int kOldActionCount = 4;
constexpr ButtonAction kFromOldAction[kOldActionCount] = {ButtonAction::Home, ButtonAction::Menu, ButtonAction::Up,
                                                          ButtonAction::Down};

// How v0.2 loaded an old record: the bottom button took the Home pad's
// action, and the device bar slot that had it took the bottom button's
// Home. v0.2's swap rule is gone, but old records load as they did.
void swapIntoBar(ButtonAction old[kOldControlCount], ButtonAction a) {
  for (int k = 0; k < kOldDefaultBarSlots; ++k) {
    ButtonAction& slot = old[kOldBarSlot1 + k];
    if (slot == a) slot = old[kOldBottom];
  }
  old[kOldBottom] = a;
}

// A record from before the floating bar (format 14 and older): the side
// buttons keep theirs, less the actions no longer offered; the device
// bar's slots as shown (`barSlots` of them, or the 5-way Nav's four)
// become the floating bar's, unless they were as shipped. The bottom
// button's is dropped: it is the home button now.
void fromOldControls(Settings& s, const ButtonAction old[kOldControlCount], int barSlots, int layout) {
  for (Control c : {Control::LeftButton, Control::RightButton}) {
    const ButtonAction a = old[static_cast<int>(c)];
    s.buttons[static_cast<int>(c)] = actionOffered(c, a) ? a : ButtonAction::Nothing;
  }
  const bool nav = layout == 1;
  const int shown = nav ? kOldNavSlots : barSlots;
  const int first = nav ? kOldNavSlot1 : kOldBarSlot1;
  bool asShipped = nav || barSlots == kOldDefaultBarSlots;
  for (int k = 0; k < shown && asShipped; ++k) asShipped = old[first + k] == kOldDefaults[first + k];
  setFloatingBarDefaults(s);
  if (asShipped) return;
  ButtonAction kept[kMaxFloatSlots];
  int n = 0;
  for (int k = 0; k < shown && n < kMaxFloatSlots; ++k)
    if (actionOffered(Control::FloatSlot1, old[first + k])) kept[n++] = old[first + k];
  // Fewer than four: the floating bar's defaults it lacks, in order.
  for (int k = 0; k < kMaxFloatSlots && n < kMinFloatSlots; ++k) {
    const ButtonAction d = s.buttons[static_cast<int>(floatSlot(k))];
    if (std::find(kept, kept + n, d) == kept + n) kept[n++] = d;
  }
  for (int k = 0; k < n; ++k) s.buttons[static_cast<int>(floatSlot(k))] = kept[k];
  s.floatSlots = static_cast<uint8_t>(n);
}

}  // namespace

bool decodeSettings(const uint8_t* in, size_t len, Settings& out) {
  if (len < 5 || std::memcmp(in, kMagic, 4) != 0) return false;
  const uint8_t version = in[4];
  const bool v1 = version == 1 && len == kSettingsBytesV1;
  const bool v2 = version == 2 && len == kSettingsBytesV2;
  const bool v3 = version == 3 && len == kSettingsBytesV3;
  const bool v4 = version == 4 && len == kSettingsBytesV4;
  const bool v16 = version == kFormatVersion && len == kSettingsBytes;
  const bool v15 = (version == 15 && len == kSettingsBytesV15) || v16;  // v14's bytes, read anew; v16 is v15 and one byte
  const bool v14 = (version == 14 && len == kSettingsBytesV14) || v15;
  const bool v13 = (version == 13 && len == kSettingsBytesV13) || v14;  // v14 is v13 and one byte
  const bool v12 = (version == 12 && len == kSettingsBytesV12) || v13;  // v13 is v12 and one byte
  const bool v11 = (version == 11 && len == kSettingsBytesV11) || v12;  // v12 is v11 and five bytes
  const bool v10 = (version == 10 && len == kSettingsBytesV10) || v11;  // v11 is v10 and one byte
  const bool v9 = version == 9 && len == kSettingsBytesV9;
  const bool v8 = (version == 8 && len == kSettingsBytesV8) || v9 || v10;  // v9 is v8 and one byte, v10 four
  const bool v7 = (version == 7 && len == kSettingsBytesV7) || v8;  // v8 is v7 and one byte
  const bool v6 = (version == 6 && len == kSettingsBytesV6) || v7;  // v7 is v6 and three bytes
  const bool v5 = (version == 5 && len == kSettingsBytesV5) || v6;  // v6 is v5 and two bytes
  if (!v1 && !v2 && !v3 && !v4 && !v5) return false;
  const size_t body = len - 4;
  uint32_t stored = 0;
  for (int b = 0; b < 4; ++b) stored |= static_cast<uint32_t>(in[body + b]) << (8 * b);
  if (stored != crc32(in, body)) return false;
  Settings s = Settings::defaults();
  ButtonAction old[kOldControlCount];
  std::copy(kOldDefaults, kOldDefaults + kOldControlCount, old);
  int oldBarSlots = kOldDefaultBarSlots, oldLayout = 0;
  size_t i = 5;
  uint64_t clock = 0;
  for (int b = 0; b < 8; ++b) clock |= static_cast<uint64_t>(in[i++]) << (8 * b);
  s.clockSeconds = static_cast<int64_t>(clock);
  s.autoSleepMinutes = in[i++];
  if (s.autoSleepMinutes == kOldAutoOffThree) s.autoSleepMinutes = kOldAutoOffThreeBecomes;
  if (!validAutoSleep(s.autoSleepMinutes)) return false;
  if (v15) {
    // The side buttons and the floating bar's slots, each an action it
    // offers; the home button's byte is read for nothing.
    for (int c = 0; c < kControlCount; ++c) {
      if (in[i] >= kButtonActionCount) return false;
      const auto a = static_cast<ButtonAction>(in[i++]);
      if (static_cast<Control>(c) == Control::BottomButton) continue;
      if (!actionOffered(static_cast<Control>(c), a)) return false;
      s.buttons[c] = a;
    }
  } else if (v5) {
    // Format 5 knew nine actions: Rotation came with format 6, Light with
    // 7, Esc with 12; DarkMode came after the device bar went.
    const int actions = v12  ? static_cast<int>(ButtonAction::DarkMode)
                        : v7 ? static_cast<int>(ButtonAction::Esc)
                        : v6 ? static_cast<int>(ButtonAction::Light)
                             : static_cast<int>(ButtonAction::Rotation);
    for (int c = 0; c < kControlCount; ++c) {
      if (in[i] >= actions) return false;
      old[c] = static_cast<ButtonAction>(in[i++]);
    }
  } else if (v3 || v4) {
    // Eight controls: the side buttons, five bar slots, the bottom button,
    // in the seven actions before Scroll. Slot 6 keeps its default.
    constexpr int kOldControls = 8, kOldActions = 7;
    for (int c = 0; c < kOldControls; ++c) {
      if (in[i] >= kOldActions) return false;
      old[c == kOldControls - 1 ? kOldBottom : c] = static_cast<ButtonAction>(in[i++]);
    }
  } else {
    // Left button, Right button, Home pad, Menu button, in v0.1's actions.
    ButtonAction v01[4];
    for (int c = 0; c < 4; ++c) {
      if (in[i] >= kOldActionCount) return false;
      v01[c] = kFromOldAction[in[i++]];
    }
    old[kOldLeft] = v01[0];
    old[kOldRight] = v01[1];
    swapIntoBar(old, v01[2]);
  }
  if (!v1) {
    // Size, weight, spacing, rendering: only spacing is kept.
    if (in[i] >= kOldSizeCount || in[i + 1] >= kOldWeightCount ||
        in[i + 2] >= kSpacingCount || in[i + 3] >= kOldRenderingCount)
      return false;
    s.labels.spacing = static_cast<LabelSpacing>(in[i + 2]);
    i += kLabelStyleBytes;
  }
  if (v4 || v5) {
    if (in[i] > 1) return false;
    s.showLowercase = in[i++] == 1;
  }
  if (v5) {
    // The device bar's slot count, the floating bar's from format 15.
    if (in[i] < kMinFloatSlots || in[i] > kMaxFloatSlots) return false;
    oldBarSlots = in[i];
    if (v15) s.floatSlots = in[i];
    ++i;
    if (in[i] >= kKeyboardLayoutCount) return false;
    s.keyboardLayout = static_cast<KeyboardLayout>(in[i++]);
  }
  if (v6) {
    if (in[i] >= kOrientationCount) return false;
    s.orientation = static_cast<Orientation>(in[i++]);
    if (in[i] >= kOrientationCount || in[i] == static_cast<uint8_t>(Orientation::Upright)) return false;
    s.lastTurned = static_cast<Orientation>(in[i++]);
  }
  if (v7) {
    if (in[i] > 1 || in[i + 1] >= kLightSteps || in[i + 2] >= kLightSteps) return false;
    s.lightOn = in[i++] == 1;
    s.lightBrightness = in[i++];
    s.lightWarmth = in[i++];
  }
  if (v8) {
    if (in[i] >= kFontFamilyCount) return false;
    s.fontFamily = static_cast<FontFamily>(in[i++]);
  }
  if (v9) {
    // The single switch: on was an 8 px frame on every edge.
    if (in[i] > 1) return false;
    s.border = Border::all(in[i++] == 1 ? 8 : 0);
  }
  if (v10) {
    for (int e = 0; e < kEdgeCount; ++e) {
      if (borderChoice(in[i]) < 0) return false;
      s.border.px[e] = in[i++];
    }
  }
  if (v11) {
    if (in[i] > 1) return false;
    s.developerMode = in[i++] == 1;
  }
  if (v15) {
    i += 1 + kOldNavSlots;  // the bar's layout and the 5-way Nav's slots, until format 15
  } else if (v12) {
    if (in[i] >= kOldBarLayoutCount) return false;
    oldLayout = in[i++];
    for (int k = 0; k < kOldNavSlots; ++k) {
      if (in[i] >= kButtonActionCount) return false;
      old[kOldNavSlot1 + k] = static_cast<ButtonAction>(in[i++]);
    }
  }
  if (v13) {
    if (in[i] >= kTimeFormatCount) return false;
    s.timeFormat = static_cast<TimeFormat>(in[i++]);
  }
  if (v14) {
    if (in[i] >= kAppearanceCount) return false;
    s.appearance = static_cast<Appearance>(in[i++]);
  }
  if (v16) {
    if (in[i] >= kSleepScreenCount) return false;
    s.sleepScreen = static_cast<SleepScreen>(in[i++]);
  }
  if (!v15) fromOldControls(s, old, oldBarSlots, oldLayout);
  const DateTime t = fromSeconds(s.clockSeconds);
  if (t.year < kMinYear || t.year > kMaxYear) return false;
  out = s;
  return true;
}

namespace {

// The controls' keys, by Control; the home button has none, since it is
// set nowhere. A settings.txt from before the floating bar has bar-layout,
// bar-slots, bar-slot-1 to -6, bottom-button and nav-slot-1 to -4 lines;
// they name nothing now and are skipped, so a restore leaves the floating
// bar as it was.
constexpr const char* kControlKeys[kControlCount] = {
    "left-button",         "right-button",        "floating-bar-slot-1", "floating-bar-slot-2", "floating-bar-slot-3",
    "floating-bar-slot-4", "floating-bar-slot-5", "floating-bar-slot-6", nullptr};
constexpr const char* kFloatSlotsKey = "floating-bar-slots";
// A settings.txt from before 2026-12-01 also has label-size, label-weight
// and label-rendering lines; they name nothing now and are skipped.
constexpr const char* kTextKeys[kTextOptionCount] = {"default-font"};
// The launcher labels' spacing until 2026-12-01, now the launcher's own
// (launcher-spacing, app_prefs.h): read into LabelStyle, never written.
constexpr const char* kOldSpacingKey = "label-spacing";
// The default font's key until 2026-12-01, when it was the system font.
constexpr const char* kOldDefaultFontKey = "system-font";
// The Compact family's earlier names, Medium and then Mini (both 2026-12-01),
// still read from settings.txt.
constexpr const char* kOldCompactNames[] = {"Medium", "Mini"};
// The black border's width at each edge, by Edge.
constexpr const char* kBorderKeys[kEdgeCount] = {"black-border-top", "black-border-bottom", "black-border-left",
                                                 "black-border-right"};
// Preferences > Date and Time's 12-hour or 24-hour clock.
constexpr const char* kTimeFormatKey = "time-format";
// Preferences > Screen's appearance.
constexpr const char* kAppearanceKey = "appearance";
// Preferences > Screen's sleep screen.
constexpr const char* kSleepScreenKey = "sleep-screen";
int borderKey(std::string_view key) {
  for (int e = 0; e < kEdgeCount; ++e)
    if (key == kBorderKeys[e]) return e;
  return -1;
}

}  // namespace

std::string settingsText(const Settings& s) {
  std::string out = std::string(kSettingsFirstLine) + "\n";
  const auto line = [&](const char* key, const char* value) {
    out += key;
    out += ": ";
    out += value;
    out += "\n";
  };
  char buf[24];
  formatAutoSleep(s.autoSleepMinutes, buf, sizeof(buf));
  line("auto-sleep", buf);
  std::snprintf(buf, sizeof(buf), "%d", s.floatSlots);
  line(kFloatSlotsKey, buf);
  for (int c = 0; c < kControlCount; ++c)
    if (kControlKeys[c]) line(kControlKeys[c], controlActionName(static_cast<Control>(c), s.buttons[c]));
  for (int o = 0; o < kTextOptionCount; ++o) {
    const auto opt = static_cast<TextOption>(o);
    line(kTextKeys[o], textOptionChoiceName(opt, textOptionValue(s, opt)));
  }
  line("keyboard-layout", keyboardLayoutName(s.keyboardLayout));
  line("lowercase-letters", s.showLowercase ? "On" : "Off");
  line("orientation", orientationName(s.orientation));
  line("light", s.lightOn ? "On" : "Off");
  line("light-brightness", lightBrightnessName(s.lightBrightness));
  line("light-warmth", lightWarmthName(s.lightWarmth));
  for (int e = 0; e < kEdgeCount; ++e)
    line(kBorderKeys[e], kBorderWidthNames[std::max(0, borderChoice(s.border.px[e]))]);
  line(kTimeFormatKey, timeFormatName(s.timeFormat));
  line(kAppearanceKey, appearanceName(s.appearance));
  line(kSleepScreenKey, sleepScreenName(s.sleepScreen));
  return out;
}

bool settingsFirstLine(std::string_view line) {
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  return line == kSettingsFirstLine || line == kOldSettingsFirstLine;
}

bool applySettingsText(const char* p, size_t n, Settings& s) {
  const std::string_view text(p, n);
  const size_t first = text.find('\n');
  if (!settingsFirstLine(text.substr(0, first))) return false;
  Settings out = s;
  size_t pos = first == std::string_view::npos ? text.size() : first + 1;
  while (pos < text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string_view::npos) end = text.size();
    std::string_view l = text.substr(pos, end - pos);
    pos = end + 1;
    if (!l.empty() && l.back() == '\r') l.remove_suffix(1);
    const size_t colon = l.find(": ");
    if (colon == std::string_view::npos) continue;
    const std::string_view key = l.substr(0, colon), value = l.substr(colon + 2);
    char buf[24];
    if (key == "auto-sleep") {
      for (int m : kAutoSleepChoices) {
        formatAutoSleep(m, buf, sizeof(buf));
        if (value == buf) out.autoSleepMinutes = static_cast<uint8_t>(m);
      }
    } else if (key == kFloatSlotsKey) {
      for (int k = kMinFloatSlots; k <= kMaxFloatSlots; ++k)
        if (value.size() == 1 && value[0] == '0' + k) out.floatSlots = static_cast<uint8_t>(k);
    } else if (key == "keyboard-layout") {
      for (int k = 0; k < kKeyboardLayoutCount; ++k)
        if (value == keyboardLayoutName(static_cast<KeyboardLayout>(k))) out.keyboardLayout = static_cast<KeyboardLayout>(k);
    } else if (key == "lowercase-letters") {
      if (value == "On" || value == "Off") out.showLowercase = value == "On";
    } else if (key == "black-border") {
      // The single switch, before each edge had its own width.
      if (value == "On" || value == "Off") out.border = Border::all(value == "On" ? 8 : 0);
    } else if (const int e = borderKey(key); e >= 0) {
      for (int k = 0; k < kBorderChoiceCount; ++k)
        if (value == kBorderWidthNames[k]) out.border.px[e] = kBorderWidths[k];
    } else if (key == "light") {
      if (value == "On" || value == "Off") out.lightOn = value == "On";
    } else if (key == "light-brightness" || key == "light-warmth") {
      for (int k = 0; k < kLightSteps; ++k) {
        if (key == "light-brightness" && value == lightBrightnessName(k)) out.lightBrightness = static_cast<uint8_t>(k);
        if (key == "light-warmth" && value == lightWarmthName(k)) out.lightWarmth = static_cast<uint8_t>(k);
      }
    } else if (key == kTimeFormatKey) {
      for (int k = 0; k < kTimeFormatCount; ++k)
        if (value == timeFormatName(static_cast<TimeFormat>(k))) out.timeFormat = static_cast<TimeFormat>(k);
    } else if (key == kAppearanceKey) {
      for (int k = 0; k < kAppearanceCount; ++k)
        if (value == appearanceName(static_cast<Appearance>(k))) out.appearance = static_cast<Appearance>(k);
    } else if (key == kSleepScreenKey) {
      for (int k = 0; k < kSleepScreenCount; ++k)
        if (value == kSleepScreenNames[k]) out.sleepScreen = static_cast<SleepScreen>(k);
    } else if (key == "orientation") {
      for (int k = 0; k < kOrientationCount; ++k)
        if (value == orientationName(static_cast<Orientation>(k))) setOrientation(out, static_cast<Orientation>(k));
    } else {
      for (int c = 0; c < kControlCount; ++c) {
        if (!kControlKeys[c] || key != kControlKeys[c]) continue;
        const auto ctl = static_cast<Control>(c);
        for (int a = 0; a < kButtonActionCount; ++a) {
          const auto act = static_cast<ButtonAction>(a);
          if (value == controlActionName(ctl, act) || value == buttonActionName(act)) setControlAction(out.buttons, ctl, act);
        }
      }
      if (key == kOldSpacingKey)
        for (uint8_t k = 0; k < kSpacingCount; ++k)
          if (value == kSpacingNames[k]) out.labels.spacing = static_cast<LabelSpacing>(k);
      for (int o = 0; o < kTextOptionCount; ++o) {
        const bool oldKey = o == static_cast<int>(TextOption::DefaultFont) && key == kOldDefaultFontKey;
        if (key != kTextKeys[o] && !oldKey) continue;
        const auto opt = static_cast<TextOption>(o);
        for (int k = 0; k < textOptionChoiceCount(opt); ++k)
          if (value == textOptionChoiceName(opt, k)) setTextOption(out, opt, k);
      }
      // Compact was named Medium, then Mini, until 2026-12-01; a settings.txt
      // from then says so.
      if (key == kTextKeys[static_cast<int>(TextOption::DefaultFont)] || key == kOldDefaultFontKey)
        for (const char* old : kOldCompactNames)
          if (value == old) out.fontFamily = FontFamily::Compact;
    }
  }
  s = out;
  return true;
}

}  // namespace ui
