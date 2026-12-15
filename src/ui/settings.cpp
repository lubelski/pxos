#include "settings.h"

#include <cstdio>
#include <algorithm>
#include <cstring>
#include <string_view>

namespace ui {

namespace {

constexpr uint8_t kMagic[4] = {'X', '4', 'O', 'S'};
constexpr uint8_t kFormatVersion = 14;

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
  }
  return "?";
}

const char* barLayoutName(BarLayout l) { return l == BarLayout::Navigator ? "Navigator" : "Slots"; }

const char* appearanceName(Appearance a) { return a == Appearance::Dark ? "Dark" : "Light"; }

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
  return buttonActionName(a);
}

const char* controlLabel(Control c) {
  switch (c) {
    case Control::LeftButton:
      return "Left button:";
    case Control::RightButton:
      return "Right button:";
    case Control::BarSlot1:
      return "Bar slot 1:";
    case Control::BarSlot2:
      return "Bar slot 2:";
    case Control::BarSlot3:
      return "Bar slot 3:";
    case Control::BarSlot4:
      return "Bar slot 4:";
    case Control::BarSlot5:
      return "Bar slot 5:";
    case Control::BarSlot6:
      return "Bar slot 6:";
    case Control::BottomButton:
      return "Bottom button:";
    // The Navigator's slots, numbered from the left as the Slots layout's
    // are: the panel shows one layout's at a time.
    case Control::NavSlot1:
      return "Bar slot 1:";
    case Control::NavSlot2:
      return "Bar slot 2:";
    case Control::NavSlot3:
      return "Bar slot 3:";
    case Control::NavSlot4:
      return "Bar slot 4:";
  }
  return "?";
}

const char* controlLabel(Control c, Orientation o) {
  if (turned(o) && c == Control::LeftButton) return "Upper button:";
  if (turned(o) && c == Control::RightButton) return "Lower button:";
  return controlLabel(c);
}

SetResult setOrientation(Settings& s, Orientation o) {
  if (s.orientation == o) return SetResult::Unchanged;
  s.orientation = o;
  if (turned(o)) s.lastTurned = o;
  return SetResult::Changed;
}

Orientation rotated(const Settings& s) { return turned(s.orientation) ? Orientation::Upright : s.lastTurned; }

bool hasHome(const ButtonAction buttons[kAllControlCount], int barSlots, BarLayout l) {
  for (int k = 0; k < kAllControlCount; ++k)
    if (buttons[k] == ButtonAction::Home && controlShown(static_cast<Control>(k), barSlots, l)) return true;
  return false;
}

SetResult setControlAction(ButtonAction buttons[kAllControlCount], int barSlots, Control c, ButtonAction a,
                           BarLayout l) {
  const int ci = static_cast<int>(c);
  if (buttons[ci] == a) return SetResult::Unchanged;
  const ButtonAction old = buttons[ci];
  buttons[ci] = a;
  if (old == ButtonAction::Home && !hasHome(buttons, barSlots, l)) {
    buttons[static_cast<int>(homeTarget(c, l))] = ButtonAction::Home;
    return SetResult::HomeGiven;
  }
  return SetResult::Changed;
}

namespace {
// After the bar changed shape: Home on the bottom button when no control
// shown has it.
SetResult keepHomeShown(Settings& s) {
  if (hasHome(s.buttons, s.barSlots, s.barLayout)) return SetResult::Changed;
  s.buttons[static_cast<int>(Control::BottomButton)] = ButtonAction::Home;
  return SetResult::HomeGiven;
}
}  // namespace

SetResult setBarSlots(Settings& s, int count) {
  if (count < kMinBarSlots || count > kMaxBarSlots || count == s.barSlots) return SetResult::Unchanged;
  s.barSlots = static_cast<uint8_t>(count);
  return keepHomeShown(s);
}

SetResult setBarLayout(Settings& s, BarLayout l) {
  if (l == s.barLayout) return SetResult::Unchanged;
  s.barLayout = l;
  return keepHomeShown(s);
}

void formatAutoSleep(int minutes, char* out, size_t len) {
  if (minutes == 0) {
    std::snprintf(out, len, "Never");
  } else {
    std::snprintf(out, len, "%d minute%s", minutes, minutes == 1 ? "" : "s");
  }
}

void Settings::defaultButtons(ButtonAction out[kAllControlCount]) {
  constexpr ButtonAction kDefaults[kAllControlCount] = {
      ButtonAction::Up,   ButtonAction::Down, ButtonAction::Menu,    ButtonAction::Keyboard, ButtonAction::Time,
      ButtonAction::Up,   ButtonAction::Down, ButtonAction::Nothing, ButtonAction::Home,
      // The Navigator's: Menu, Keyboard | the control | Esc, Time.
      ButtonAction::Menu, ButtonAction::Keyboard, ButtonAction::Esc, ButtonAction::Time,
  };
  for (int c = 0; c < kAllControlCount; ++c) out[c] = kDefaults[c];
}

Settings Settings::defaults() {
  Settings s{};
  s.clockSeconds = kDefaultClockSeconds;
  s.autoSleepMinutes = 2;
  defaultButtons(s.buttons);
  s.labels = LabelStyle::defaults();
  s.showLowercase = false;
  s.barSlots = kDefaultBarSlots;
  s.keyboardLayout = KeyboardLayout::Qwerty;
  s.orientation = Orientation::Upright;
  s.lastTurned = Orientation::RightEdgeUp;
  s.lightOn = false;
  s.lightBrightness = kDefaultLightStep;
  s.lightWarmth = kDefaultLightStep;
  s.fontFamily = FontFamily::Classic;
  s.border = Border::all(0);
  s.developerMode = false;
  s.barLayout = BarLayout::Slots;
  s.timeFormat = TimeFormat::TwelveHour;
  s.appearance = Appearance::Light;
  return s;
}

bool Settings::operator==(const Settings& o) const {
  if (clockSeconds != o.clockSeconds || autoSleepMinutes != o.autoSleepMinutes) return false;
  for (int i = 0; i < kAllControlCount; ++i)
    if (buttons[i] != o.buttons[i]) return false;
  return labels == o.labels && showLowercase == o.showLowercase && barSlots == o.barSlots &&
         keyboardLayout == o.keyboardLayout && orientation == o.orientation && lastTurned == o.lastTurned &&
         lightOn == o.lightOn && lightBrightness == o.lightBrightness && lightWarmth == o.lightWarmth &&
         fontFamily == o.fontFamily && border == o.border && developerMode == o.developerMode &&
         barLayout == o.barLayout && timeFormat == o.timeFormat && appearance == o.appearance;
}

void encodeSettings(const Settings& s, uint8_t out[kSettingsBytes]) {
  size_t i = 0;
  std::memcpy(out, kMagic, 4);
  i += 4;
  out[i++] = kFormatVersion;
  const uint64_t clock = static_cast<uint64_t>(s.clockSeconds);
  for (int b = 0; b < 8; ++b) out[i++] = static_cast<uint8_t>(clock >> (8 * b));
  out[i++] = s.autoSleepMinutes;
  for (int c = 0; c < kControlCount; ++c) out[i++] = static_cast<uint8_t>(s.buttons[c]);
  out[i++] = kOldSizeWritten;
  out[i++] = kOldWeightWritten;
  out[i++] = static_cast<uint8_t>(s.labels.spacing);
  out[i++] = kOldRenderingWritten;
  out[i++] = s.showLowercase ? 1 : 0;
  out[i++] = s.barSlots;
  out[i++] = static_cast<uint8_t>(s.keyboardLayout);
  out[i++] = static_cast<uint8_t>(s.orientation);
  out[i++] = static_cast<uint8_t>(s.lastTurned);
  out[i++] = s.lightOn ? 1 : 0;
  out[i++] = s.lightBrightness;
  out[i++] = s.lightWarmth;
  out[i++] = static_cast<uint8_t>(s.fontFamily);
  for (int e = 0; e < kEdgeCount; ++e) out[i++] = s.border.px[e];
  out[i++] = s.developerMode ? 1 : 0;
  out[i++] = static_cast<uint8_t>(s.barLayout);
  for (int k = 0; k < kNavSlots; ++k) out[i++] = static_cast<uint8_t>(s.buttons[static_cast<int>(navSlot(k))]);
  out[i++] = static_cast<uint8_t>(s.timeFormat);
  out[i++] = static_cast<uint8_t>(s.appearance);
  const uint32_t crc = crc32(out, i);
  for (int b = 0; b < 4; ++b) out[i++] = static_cast<uint8_t>(crc >> (8 * b));
}

namespace {

// v0.1's actions (format 1 and 2): Applications, Menu bar, Page up, Page down.
constexpr int kOldActionCount = 4;
constexpr ButtonAction kFromOldAction[kOldActionCount] = {ButtonAction::Home, ButtonAction::Menu, ButtonAction::Up,
                                                          ButtonAction::Down};

// How v0.2 loaded an old record: the bottom button took the Home pad's
// action, and the device bar slot that had it took the bottom button's
// Home. v0.2's swap rule is gone, but old records load as they did.
void swapIntoBar(ButtonAction buttons[kAllControlCount], ButtonAction a) {
  const int bottom = static_cast<int>(Control::BottomButton);
  for (int k = 0; k < kDefaultBarSlots; ++k) {
    ButtonAction& slot = buttons[static_cast<int>(barSlot(k))];
    if (slot == a) slot = buttons[bottom];
  }
  buttons[bottom] = a;
}

}  // namespace

bool decodeSettings(const uint8_t* in, size_t len, Settings& out) {
  if (len < 5 || std::memcmp(in, kMagic, 4) != 0) return false;
  const uint8_t version = in[4];
  const bool v1 = version == 1 && len == kSettingsBytesV1;
  const bool v2 = version == 2 && len == kSettingsBytesV2;
  const bool v3 = version == 3 && len == kSettingsBytesV3;
  const bool v4 = version == 4 && len == kSettingsBytesV4;
  const bool v14 = version == kFormatVersion && len == kSettingsBytes;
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
  size_t i = 5;
  uint64_t clock = 0;
  for (int b = 0; b < 8; ++b) clock |= static_cast<uint64_t>(in[i++]) << (8 * b);
  s.clockSeconds = static_cast<int64_t>(clock);
  s.autoSleepMinutes = in[i++];
  if (s.autoSleepMinutes == kOldAutoOffThree) s.autoSleepMinutes = kOldAutoOffThreeBecomes;
  if (!validAutoSleep(s.autoSleepMinutes)) return false;
  if (v5) {
    // Format 5 knew nine actions: Rotation came with format 6, Light with
    // 7, Esc with 12.
    const int actions = v12  ? kButtonActionCount
                        : v7 ? static_cast<int>(ButtonAction::Esc)
                        : v6 ? static_cast<int>(ButtonAction::Light)
                             : static_cast<int>(ButtonAction::Rotation);
    for (int c = 0; c < kControlCount; ++c) {
      if (in[i] >= actions) return false;
      s.buttons[c] = static_cast<ButtonAction>(in[i++]);
    }
  } else if (v3 || v4) {
    // Eight controls: the side buttons, five bar slots, the bottom button,
    // in the seven actions before Scroll. Slot 6 keeps its default.
    constexpr int kOldControls = 8, kOldActions = 7;
    for (int c = 0; c < kOldControls; ++c) {
      if (in[i] >= kOldActions) return false;
      const Control to = c == kOldControls - 1 ? Control::BottomButton : static_cast<Control>(c);
      s.buttons[static_cast<int>(to)] = static_cast<ButtonAction>(in[i++]);
    }
  } else {
    // Left button, Right button, Home pad, Menu button, in v0.1's actions.
    ButtonAction old[4];
    for (int c = 0; c < 4; ++c) {
      if (in[i] >= kOldActionCount) return false;
      old[c] = kFromOldAction[in[i++]];
    }
    s.buttons[static_cast<int>(Control::LeftButton)] = old[0];
    s.buttons[static_cast<int>(Control::RightButton)] = old[1];
    swapIntoBar(s.buttons, old[2]);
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
    if (in[i] < kMinBarSlots || in[i] > kMaxBarSlots) return false;
    s.barSlots = in[i++];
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
  if (v12) {
    if (in[i] >= kBarLayoutCount) return false;
    s.barLayout = static_cast<BarLayout>(in[i++]);
    for (int k = 0; k < kNavSlots; ++k) {
      if (in[i] >= kButtonActionCount) return false;
      s.buttons[static_cast<int>(navSlot(k))] = static_cast<ButtonAction>(in[i++]);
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
  // v0.2 let Home be dropped. Home now stays on at least one control the
  // device shows.
  if (!hasHome(s.buttons, s.barSlots, s.barLayout)) s.buttons[static_cast<int>(Control::BottomButton)] = ButtonAction::Home;
  const DateTime t = fromSeconds(s.clockSeconds);
  if (t.year < kMinYear || t.year > kMaxYear) return false;
  out = s;
  return true;
}

namespace {

constexpr const char* kControlKeys[kAllControlCount] = {
    "left-button", "right-button", "bar-slot-1", "bar-slot-2", "bar-slot-3", "bar-slot-4", "bar-slot-5",
    "bar-slot-6",  "bottom-button", "nav-slot-1", "nav-slot-2", "nav-slot-3", "nav-slot-4"};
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
// Preferences > General's 12-hour or 24-hour clock.
constexpr const char* kTimeFormatKey = "time-format";
// Preferences > Display's appearance.
constexpr const char* kAppearanceKey = "appearance";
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
  line("bar-layout", barLayoutName(s.barLayout));
  std::snprintf(buf, sizeof(buf), "%d", s.barSlots);
  line("bar-slots", buf);
  for (int c = 0; c < kAllControlCount; ++c)
    line(kControlKeys[c], controlActionName(static_cast<Control>(c), s.buttons[c]));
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
  ButtonAction buttons[kAllControlCount];
  for (int c = 0; c < kAllControlCount; ++c) buttons[c] = s.buttons[c];
  int barSlots = s.barSlots;
  BarLayout layout = s.barLayout;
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
    } else if (key == "bar-layout") {
      for (int k = 0; k < kBarLayoutCount; ++k)
        if (value == barLayoutName(static_cast<BarLayout>(k))) layout = static_cast<BarLayout>(k);
    } else if (key == "bar-slots") {
      for (int k = kMinBarSlots; k <= kMaxBarSlots; ++k)
        if (value.size() == 1 && value[0] == '0' + k) barSlots = k;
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
    } else if (key == "orientation") {
      for (int k = 0; k < kOrientationCount; ++k)
        if (value == orientationName(static_cast<Orientation>(k))) setOrientation(out, static_cast<Orientation>(k));
    } else {
      for (int c = 0; c < kAllControlCount; ++c) {
        if (key != kControlKeys[c]) continue;
        for (int a = 0; a < kButtonActionCount; ++a) {
          const auto act = static_cast<ButtonAction>(a);
          if (value == controlActionName(static_cast<Control>(c), act) || value == buttonActionName(act))
            buttons[c] = act;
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
  // The buttons and the bar's slots only as a whole that keeps Home on a
  // control the device shows.
  if (hasHome(buttons, barSlots, layout)) {
    for (int c = 0; c < kAllControlCount; ++c) out.buttons[c] = buttons[c];
    out.barSlots = static_cast<uint8_t>(barSlots);
    out.barLayout = layout;
  }
  s = out;
  return true;
}

}  // namespace ui
