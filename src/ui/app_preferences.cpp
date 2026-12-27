// Preferences' forms and its search (app.h, "Preferences' forms" and
// "Preferences' search"; docs/launcher.md, "Preferences' first screen", and
// docs/layout.md, "Preferences' form").
//
// The eight panels and their pages were drawn row by row until 2026-12-27,
// when the nine panels there were became eight under three groups, with
// two big panels in sections and three pages they open (owner's design,
// approved from a round of mockups). Each panel that is a form is now a
// table of lines here, laid out from the top by kind, so a setting is
// moved or added with a line, not with code, and search finds each row by
// what the table says about it.

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <string>

#include "app.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

using Row = App::PrefsRow;
using Line = App::FormLine;

// The forms, by panel. A line with a heading starts a section.
constexpr Line kScreenForm[] = {
    {"Appearance", Row::Count}, {nullptr, Row::Appearance}, {nullptr, Row::Orientation}, {nullptr, Row::SleepScreen},
    {"Frontlight", Row::Count}, {nullptr, Row::Light},      {nullptr, Row::Brightness},  {nullptr, Row::Warmth},
    {"Layout", Row::Count},     {nullptr, Row::BlackBorder}, {nullptr, Row::FloatingBar},
};
constexpr Line kTextForm[] = {{nullptr, Row::DefaultFont}};
constexpr Line kKeyboardForm[] = {
    {"Keyboard", Row::Count}, {nullptr, Row::KeyboardLayout}, {nullptr, Row::Lowercase},
    {"Buttons", Row::Count},  {nullptr, Row::SideButtons},
};
constexpr Line kDateTimeForm[] = {{nullptr, Row::SetTime}, {nullptr, Row::SetDate}};
constexpr Line kPowerForm[] = {{nullptr, Row::AutoSleep}, {nullptr, Row::Battery}};
constexpr Line kDeveloperForm[] = {{nullptr, Row::DeveloperMode}};
constexpr Line kBorderForm[] = {
    {nullptr, Row::BorderTop}, {nullptr, Row::BorderBottom}, {nullptr, Row::BorderLeft}, {nullptr, Row::BorderRight}};

// Each row's label, by PrefsRow: a stacked row's and a value's end in a
// colon, a one-line control's does not.
constexpr const char* kRowLabels[] = {
    "Appearance", "Orientation:", "Sleep screen:", "Light", "Brightness:", "Warmth:", "Black border", "Floating bar",
    "Default font:", "Layout:", "Show lowercase letters:", "Side buttons", "Set Time:", "Set Date:", "Auto-sleep:",
    "Battery:", "Dev Mode", "Top:", "Bottom:", "Left:", "Right:",
};
static_assert(sizeof(kRowLabels) / sizeof(kRowLabels[0]) == static_cast<int>(Row::Count));

// Where search entries point on the panels drawn their own way: past the
// form rows' numbers.
enum Spot : uint8_t {
  kSpotWifi = 100, kSpotScan, kSpotOther, kSpotForget,                            // Wi-Fi
  kSpotCard, kSpotTestCard, kSpotUseCard, kSpotImport, kSpotRestore, kSpotRestart,  // Storage
  kSpotHomeButton,                                                                  // Buttons
  kSpotSlots, kSpotBar,                                                             // Floating Bar
  kSpotClock,                                                                       // Date and Time
};
constexpr uint8_t row(Row r) { return static_cast<uint8_t>(r); }

// The panels, by number (App::PrefsPanel; checked in prefsSearchEntry()).
enum PanelNumber : uint8_t {
  kWifi, kScreen, kText, kKeyboard, kDateTime, kPower, kStorage, kDeveloper, kButtons, kFloatingBar, kBlackBorder,
};

// One setting search finds: the name its result shows (its row's label,
// without a colon), other words it is found by, its panel and section, and
// where it is on the panel. Words are matched where a word of the name or
// of the others starts (prefsWordStarts()), every word typed somewhere.
struct SearchEntry {
  const char* name;
  const char* words;
  uint8_t panel;
  const char* section;  // the section on the panel, or nullptr
  uint8_t spot;         // a PrefsRow, or a Spot
};
// In the order results are listed: the first screen's, panel by panel,
// each panel's pages after it. A setting found by a word that is not in
// its name is here because someone may look for it that way: "brightness"
// finds the frontlight, "font" Text, "sleep" both the sleep time and the
// sleep screen. Never a network's name or anything else personal.
constexpr SearchEntry kPrefsSearch[] = {
    {"Wi-Fi", "wifi wireless wlan network internet radio connect online", kWifi, nullptr, kSpotWifi},
    {"Scan", "networks nearby join connect ssid", kWifi, nullptr, kSpotScan},
    {"Other network", "join hidden network password ssid connect", kWifi, nullptr, kSpotOther},
    {"Forget network", "remove network password", kWifi, nullptr, kSpotForget},
    {"Appearance", "dark light mode theme night invert black white", kScreen, "Appearance", row(Row::Appearance)},
    {"Orientation", "rotate rotation turn landscape portrait upright sideways", kScreen, "Appearance",
     row(Row::Orientation)},
    {"Sleep screen", "screensaver lock picture pictures book cover asleep", kScreen, "Appearance",
     row(Row::SleepScreen)},
    {"Light", "frontlight backlight lamp glow brightness illumination", kScreen, "Frontlight", row(Row::Light)},
    {"Brightness", "frontlight light dim bright backlight", kScreen, "Frontlight", row(Row::Brightness)},
    {"Warmth", "frontlight light warm cool color colour temperature amber night", kScreen, "Frontlight",
     row(Row::Warmth)},
    {"Black border", "border bezel edge edges frame margin inset", kScreen, "Layout", row(Row::BlackBorder)},
    {"Floating bar", "toolbar dock shortcuts slots home button hold", kScreen, "Layout", row(Row::FloatingBar)},
    {"Top", "black border edge", kBlackBorder, nullptr, row(Row::BorderTop)},
    {"Bottom", "black border edge", kBlackBorder, nullptr, row(Row::BorderBottom)},
    {"Left", "black border edge", kBlackBorder, nullptr, row(Row::BorderLeft)},
    {"Right", "black border edge", kBlackBorder, nullptr, row(Row::BorderRight)},
    {"Slots", "floating bar count how many", kFloatingBar, nullptr, kSpotSlots},
    {"Slot actions", "floating bar menu keyboard light rotate refresh home dark", kFloatingBar, nullptr, kSpotBar},
    {"Default font", "font fonts typeface type text letters classic thin compact block", kText, nullptr,
     row(Row::DefaultFont)},
    {"Layout", "keyboard qwerty alphabetical abc keys", kKeyboard, "Keyboard", row(Row::KeyboardLayout)},
    {"Show lowercase letters", "lowercase capitals caps case upper keyboard keys", kKeyboard, "Keyboard",
     row(Row::Lowercase)},
    {"Side buttons", "buttons page turn up down keys hardware press", kKeyboard, "Buttons", row(Row::SideButtons)},
    {"Home button", "tap hold floating bar", kButtons, nullptr, kSpotHomeButton},
    {"Set Time", "time clock hour minute", kDateTime, nullptr, row(Row::SetTime)},
    {"12-hour or 24-hour clock", "24 12 hr am pm military format time", kDateTime, nullptr, kSpotClock},
    {"Set Date", "date day month year calendar today", kDateTime, nullptr, row(Row::SetDate)},
    {"Auto-sleep", "sleep timeout idle off standby power save minutes", kPower, nullptr, row(Row::AutoSleep)},
    {"Battery", "charge charging power percent level", kPower, nullptr, row(Row::Battery)},
    {"Card", "sd microsd memory format size free space", kStorage, nullptr, kSpotCard},
    {"Test card", "sd check write read", kStorage, nullptr, kSpotTestCard},
    {"Eject or use card", "unmount remove sd", kStorage, nullptr, kSpotUseCard},
    {"Import", "backup files card copy", kStorage, nullptr, kSpotImport},
    {"Restore", "snapshot snapshots backup undo", kStorage, nullptr, kSpotRestore},
    {"Restart", "reboot reset start", kStorage, nullptr, kSpotRestart},
    {"Dev Mode", "developer debug serial commands", kDeveloper, nullptr, row(Row::DeveloperMode)},
};
constexpr int kPrefsSearchCount = sizeof(kPrefsSearch) / sizeof(kPrefsSearch[0]);

// The words of `query`, lower case.
std::vector<std::string> queryWords(const std::string& query) {
  std::vector<std::string> out;
  std::string w;
  for (char c : query + " ") {
    if (c == ' ') {
      if (!w.empty()) out.push_back(w);
      w.clear();
    } else {
      w.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c));
    }
  }
  return out;
}

bool entryMatches(const SearchEntry& e, const std::vector<std::string>& words) {
  for (const std::string& w : words)
    if (!prefsWordStarts(e.name, w) && !prefsWordStarts(e.words, w)) return false;
  return !words.empty();
}

// A rect `d` larger each way.
Rect outset(const Rect& r, int d) { return {r.x - d, r.y - d, r.w + 2 * d, r.h + 2 * d}; }

// The longest search kept: more than any setting's name and its section's.
constexpr size_t kPrefsSearchMax = 32;

}  // namespace

App::FormKind App::formKind(PrefsRow r) {
  switch (r) {
    case PrefsRow::Appearance:
    case PrefsRow::Light:
    case PrefsRow::DeveloperMode:
      return FormKind::Toggle;
    case PrefsRow::BlackBorder:
    case PrefsRow::FloatingBar:
    case PrefsRow::SideButtons:
      return FormKind::Opens;
    case PrefsRow::SetTime:
      return FormKind::TimeField;
    case PrefsRow::SetDate:
      return FormKind::DateField;
    case PrefsRow::Battery:
      return FormKind::Value;
    default:
      return FormKind::Picker;
  }
}

const App::FormLine* App::prefsForm(int& n) const {
  n = 0;
  if (screen_ != Screen::Prefs || prefsIndex_) return nullptr;
  switch (prefsPanel_) {
    case PrefsPanel::Screen: n = static_cast<int>(std::size(kScreenForm)); return kScreenForm;
    case PrefsPanel::Text: n = static_cast<int>(std::size(kTextForm)); return kTextForm;
    case PrefsPanel::Keyboard: n = static_cast<int>(std::size(kKeyboardForm)); return kKeyboardForm;
    case PrefsPanel::DateTime: n = static_cast<int>(std::size(kDateTimeForm)); return kDateTimeForm;
    case PrefsPanel::Power: n = static_cast<int>(std::size(kPowerForm)); return kPowerForm;
    case PrefsPanel::Developer: n = static_cast<int>(std::size(kDeveloperForm)); return kDeveloperForm;
    case PrefsPanel::BlackBorder: n = static_cast<int>(std::size(kBorderForm)); return kBorderForm;
    default: return nullptr;
  }
}

std::vector<int> App::formTops() const {
  int n = 0;
  const FormLine* f = prefsForm(n);
  std::vector<int> tops;
  int y = formBlockTop();
  for (int i = 0; i < n; ++i) {
    tops.push_back(y);
    if (f[i].heading) {
      y += formHeadingH();
      continue;
    }
    switch (formKind(f[i].row)) {
      case FormKind::Picker:
      case FormKind::TimeField:
      case FormKind::DateField:
        y += formPitch();
        break;
      default:
        y += formValueH();
        break;
    }
  }
  tops.push_back(y);
  return tops;
}

int App::formTopOf(PrefsRow r) const {
  int n = 0;
  const FormLine* f = prefsForm(n);
  const std::vector<int> tops = formTops();
  for (int i = 0; i < n; ++i)
    if (!f[i].heading && f[i].row == r) return tops[static_cast<size_t>(i)];
  return -1;
}

Rect App::formRowBox(PrefsRow r, int top) const {
  switch (formKind(r)) {
    case FormKind::Picker:
    case FormKind::DateField:
      return formBox(formBoxTop(top));
    case FormKind::TimeField:
      return setTimeBox();
    case FormKind::Toggle:
      return toggleRow(r == PrefsRow::Appearance ? Toggle::Appearance
                       : r == PrefsRow::Light    ? Toggle::Light
                                                 : Toggle::DeveloperMode)
          .band;
    case FormKind::Value:
    case FormKind::Opens:
      break;
  }
  // A one-line row's band: the area's width, its line in the middle.
  return {0, top + fonts::kBold.lineHeight / 2 - formValueH() / 2, formW(), formValueH()};
}

Rect App::formRowMark(PrefsRow r, int top) const {
  const LineLayout l = layout();
  const int left = l.px(8), right = formBox(0).right() + l.px(8);
  switch (formKind(r)) {
    case FormKind::Picker:
    case FormKind::TimeField:
    case FormKind::DateField: {
      // The label's line and the box under it, in the gaps above and below.
      const Rect box = formBox(formBoxTop(top));
      return {left, top - l.px(8), right - left, box.bottom() + l.px(8) - (top - l.px(8))};
    }
    default: {
      const Rect band = formRowBox(r, top);
      return {left, band.y + 2, right - left, band.h - 4};
    }
  }
}

std::string App::prefsRowValue(PrefsRow r) const {
  char buf[48];
  switch (r) {
    case PrefsRow::Appearance: return appearanceName(settings_.appearance);
    case PrefsRow::Orientation: return orientationName(orientation());
    case PrefsRow::SleepScreen: return sleepScreenName(settings_.sleepScreen);
    case PrefsRow::Light: return settings_.lightOn ? "On" : "Off";
    case PrefsRow::Brightness: return lightBrightnessName(settings_.lightBrightness);
    case PrefsRow::Warmth: return lightWarmthName(settings_.lightWarmth);
    case PrefsRow::BlackBorder: {
      // Off, one width on every edge, or Custom.
      const Border& b = settings_.border;
      if (!b.any()) return "Off";
      if (b.px[0] == b.px[1] && b.px[1] == b.px[2] && b.px[2] == b.px[3])
        return kBorderWidthNames[std::max(0, borderChoice(b.px[0]))];
      return "Custom";
    }
    case PrefsRow::FloatingBar:
      std::snprintf(buf, sizeof(buf), "%d slots", settings_.floatSlots);
      return buf;
    case PrefsRow::DefaultFont: return fontFamilyName(settings_.fontFamily);
    case PrefsRow::KeyboardLayout: return keyboardLayoutName(settings_.keyboardLayout);
    case PrefsRow::Lowercase: return settings_.showLowercase ? "Yes" : "No";
    case PrefsRow::SideButtons: {
      // As shipped, or not: two actions' names do not fit beside the label.
      const Settings d = Settings::defaults();
      return settings_.buttons[0] == d.buttons[0] && settings_.buttons[1] == d.buttons[1] ? "Default" : "Custom";
    }
    case PrefsRow::SetTime:
    case PrefsRow::SetDate:
      // The clock moves: a value shown here would go stale.
      return clockKnown_ ? "" : "Not set";
    case PrefsRow::AutoSleep:
      formatAutoSleep(settings_.autoSleepMinutes, buf, sizeof(buf));
      return buf;
    case PrefsRow::Battery:
      formatBattery(batteryPercent_, batteryCharging_, buf, sizeof(buf));
      return buf;
    case PrefsRow::DeveloperMode: return settings_.developerMode ? "On" : "Off";
    case PrefsRow::BorderTop:
    case PrefsRow::BorderBottom:
    case PrefsRow::BorderLeft:
    case PrefsRow::BorderRight: {
      const int e = static_cast<int>(r) - static_cast<int>(PrefsRow::BorderTop);
      return kBorderWidthNames[std::max(0, borderChoice(settings_.border.px[e]))];
    }
    case PrefsRow::Count: break;
  }
  return "";
}

void App::drawForm(Surface& s, const DateTime& now) const {
  int n = 0;
  const FormLine* f = prefsForm(n);
  const std::vector<int> tops = formTops();
  const LineLayout l = layout();
  for (int i = 0; i < n; ++i) {
    const int top = tops[static_cast<size_t>(i)];
    if (f[i].heading) {
      // Bold from the margin, a 2 px rule under it across the panel, as
      // the Buttons page's groups are.
      s.text(fonts::kBold, l.px(16), top, f[i].heading, kBlack);
      s.fill({l.px(16), top + fonts::kBold.lineHeight + l.px(4), formW() - 2 * l.px(16), 2}, kBlack);
      continue;
    }
    const PrefsRow r = f[i].row;
    const char* label = kRowLabels[static_cast<int>(r)];
    switch (formKind(r)) {
      case FormKind::Picker: {
        const int boxTop = formBoxTop(top);
        formRowLabel(s, boxTop, label);
        chrome::formPickerRow(s, boxTop, formBox(boxTop), prefsRowValue(r).c_str(), l);
        break;
      }
      case FormKind::Toggle:
        drawToggle(s, r == PrefsRow::Appearance ? Toggle::Appearance
                      : r == PrefsRow::Light    ? Toggle::Light
                                                : Toggle::DeveloperMode);
        break;
      case FormKind::Value:
        formValueRow(s, top, label, prefsRowValue(r).c_str());
        break;
      case FormKind::TimeField: {
        char buf[24];
        if (clockKnown_) {
          formatTime(now, timeFormat(), buf, sizeof(buf));
        } else {
          std::snprintf(buf, sizeof(buf), "Not set");
        }
        const int boxTop = formBoxTop(top);
        formRowLabel(s, boxTop, label);
        chrome::fieldRow(s, 0, boxTop, "", setTimeBox(), buf);
        drawToggle(s, Toggle::Clock);
        break;
      }
      case FormKind::DateField: {
        char buf[24] = "Not set";
        if (clockKnown_) formatDate(now, buf, sizeof(buf));
        const int boxTop = formBoxTop(top);
        formRowLabel(s, boxTop, label);
        chrome::fieldRow(s, 0, boxTop, "", formBox(boxTop), buf);
        break;
      }
      case FormKind::Opens:
        chrome::opensRow(s, formControlX(), formBox(0).right(), top, fonts::kBold, label, prefsRowValue(r).c_str());
        break;
    }
  }
}

int App::formControls(Rect* out, int max) const {
  int n = 0, k = 0;
  const FormLine* f = prefsForm(n);
  const std::vector<int> tops = formTops();
  bool clock = false;
  for (int i = 0; i < n && k < max; ++i) {
    if (f[i].heading || formKind(f[i].row) == FormKind::Value) continue;
    out[k++] = formRowBox(f[i].row, tops[static_cast<size_t>(i)]);
    clock = clock || formKind(f[i].row) == FormKind::TimeField;
  }
  // The clock's toggle after the rows, as it was on General.
  if (clock && k < max) out[k++] = toggleRow(Toggle::Clock).band;
  return k;
}

Refresh App::tapForm(int x, int y) {
  // A popup's anchor, from where the panel lays it out to where it is drawn.
  const auto formAnchor = [this](int ax, int top) { return Rect{ax + prefsDx(), top - prefsShift(), 0, 0}; };
  int n = 0;
  const FormLine* f = prefsForm(n);
  const std::vector<int> tops = formTops();
  for (int i = 0; i < n; ++i) {
    if (f[i].heading) continue;
    const PrefsRow r = f[i].row;
    const int top = tops[static_cast<size_t>(i)];
    const int boxTop = formBoxTop(top);
    switch (formKind(r)) {
      case FormKind::Picker: {
        if (!formBox(boxTop).contains(x, y)) break;
        const Rect at = formAnchor(formValueX(), boxTop);
        switch (r) {
          case PrefsRow::Orientation: return openPopup(PopupKind::Orientation, 0, at);
          case PrefsRow::SleepScreen: return openPopup(PopupKind::SleepScreen, 0, at);
          case PrefsRow::Brightness: return openPopup(PopupKind::LightBrightness, 0, at);
          case PrefsRow::Warmth: return openPopup(PopupKind::LightWarmth, 0, at);
          case PrefsRow::DefaultFont: return openPopup(PopupKind::TextOption, static_cast<int>(TextOption::DefaultFont), at);
          case PrefsRow::KeyboardLayout: return openPopup(PopupKind::KeyboardLayout, 0, at);
          case PrefsRow::Lowercase: return openPopup(PopupKind::Lowercase, 0, at);
          case PrefsRow::AutoSleep: return openPopup(PopupKind::AutoSleep, 0, at);
          case PrefsRow::BorderTop:
          case PrefsRow::BorderBottom:
          case PrefsRow::BorderLeft:
          case PrefsRow::BorderRight:
            return openPopup(PopupKind::BlackBorder, static_cast<int>(r) - static_cast<int>(PrefsRow::BorderTop), at);
          default: return Refresh::None;
        }
      }
      case FormKind::Toggle: {
        const Toggle t = r == PrefsRow::Appearance ? Toggle::Appearance
                         : r == PrefsRow::Light    ? Toggle::Light
                                                   : Toggle::DeveloperMode;
        if (toggleRow(t).band.contains(x, y)) return tapToggle(t, x);
        break;
      }
      case FormKind::TimeField: {
        if (toggleRow(Toggle::Clock).band.contains(x, y)) return tapToggle(Toggle::Clock, x);
        if (!setTimeBox().contains(x, y)) break;
        // A clock that is not known is set whole: the time, then the date.
        if (!clockKnown_) return askForClock("prefs");
        const DateTime t = this->now(nowMs_);
        editHour_ = t.hour;
        editMinute_ = t.minute;
        editField_ = 1;
        overlay_ = Overlay::SetTime;
        log("ui: dialog open name=set_time");
        return Refresh::Fast;
      }
      case FormKind::DateField: {
        if (!formBox(boxTop).contains(x, y)) break;
        if (!clockKnown_) return askForClock("prefs");
        const DateTime t = this->now(nowMs_);
        editDay_ = t.day;
        editMonth_ = t.month;
        editYear_ = t.year;
        editField_ = 0;
        dueFor_ = DueFor::None;
        overlay_ = Overlay::SetDate;
        log("ui: dialog open name=set_date");
        return Refresh::Fast;
      }
      case FormKind::Opens: {
        if (!formRowBox(r, top).contains(x, y)) break;
        const PrefsPanel to = r == PrefsRow::BlackBorder ? PrefsPanel::BlackBorder
                              : r == PrefsRow::FloatingBar ? PrefsPanel::FloatingBar
                                                           : PrefsPanel::Buttons;
        return openPrefsPanel(static_cast<int>(to), "row");
      }
      case FormKind::Value:
        break;
    }
  }
  return Refresh::None;
}

// --- Search ----------------------------------------------------------------------------

Rect App::prefsSearchField() const {
  const LineLayout l = layout();
  const int x = l.px(16);
  const int top = l.titleH() + l.px(8) + l.px(12) + l.tapPad(56);
  return chrome::fieldRect(x, top, area().w - kIndexRightGap - x, l);
}

Rect App::prefsSearchClear() const {
  if (prefsSearch_.empty()) return {};
  const Rect f = prefsSearchField();
  return {f.right() - f.h, f.y, f.h, f.h};
}

int App::prefsSearchBottom() const { return prefsSearchField().bottom() + layout().px(4); }

void App::drawPrefsSearchField(Surface& s) const {
  const Rect f = prefsSearchField();
  const LineLayout l = layout();
  chrome::buttonBorder(s, f);
  const Font& font = fonts::kStandard;
  const int top = f.y + (f.h - font.lineHeight) / 2;
  // A magnifier at the left: a ring and its handle.
  const int d = 14, cx = f.x + 12, cy = f.y + f.h / 2 - 3;
  s.strokeEllipse(static_cast<float>(cx), static_cast<float>(cy - d / 2), d, d, 2.5f, kBlack);
  const float handle[] = {cx + d - 3.0f, cy + d / 2.0f - 3.0f, cx + d + 3.0f, cy + d / 2.0f + 3.0f};
  s.polyline(handle, 2, 3, kBlack);
  const int textX = f.x + 16 + 24;
  const Rect clear = prefsSearchClear();
  const int room = (clear.w ? clear.x : f.right() - l.px(16)) - textX - 8;
  if (prefsSearch_.empty() && !kbOpen_) {
    s.text(font, textX, top, "Search", kBlack);
  } else {
    const std::string shown = tail(font, prefsSearch_, room);
    const int end = s.text(font, textX, top, shown.c_str(), kBlack);
    if (kbOpen_) s.fill({end + 2, top + 2, 2, font.lineHeight - 4}, kBlack);
  }
  if (clear.w) {
    // ×, 12 px across in 3 px strokes, in its square's middle.
    const float mx = clear.x + clear.w / 2.0f, my = clear.y + clear.h / 2.0f;
    const float a[] = {mx - 6, my - 6, mx + 6, my + 6}, b[] = {mx - 6, my + 6, mx + 6, my - 6};
    s.polyline(a, 2, 3, kBlack);
    s.polyline(b, 2, 3, kBlack);
  }
}

Refresh App::tapPrefsSearchField(int x, int y) {
  if (prefsSearchClear().contains(x, y)) {
    prefsSearch_.clear();
    prefsPage_ = 0;
    log("ui: prefs search clear");
    return Refresh::Fast;
  }
  if (!prefsSearchField().contains(x, y) || kbOpen_) return Refresh::None;
  setKeyboardOpen(true);
  kbLayout_ = lettersLayout();
  kbShift_ = keyboard::Shift::Off;
  log("ui: keyboard open why=prefs_search");
  return Refresh::Fast;
}

Refresh App::prefsSearchKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
    case KeyKind::Hide:
      return modeKey(k);
    case KeyKind::Return:
      // Done typing: the results stay, the keyboard goes.
      return closeKeyboard("return");
    case KeyKind::Tab:
      return Refresh::None;
    case KeyKind::Delete:
      if (prefsSearch_.empty()) return Refresh::None;
      dropLastCharacter(prefsSearch_);
      break;
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      if (prefsSearch_.size() >= kPrefsSearchMax || (c == ' ' && prefsSearch_.empty())) return Refresh::None;
      prefsSearch_.push_back(c);
      if (kbShift_ == keyboard::Shift::Once && k.kind == KeyKind::Char) kbShift_ = keyboard::Shift::Off;
      break;
    }
  }
  // Each key a fast refresh, as typing in every other field (the Browser's
  // Go to…, Wi-Fi's password, a card's field): the list under the field
  // changes with it. Never what was typed: how many it finds.
  prefsPage_ = 0;
  findPrefsResults();
  log("ui: prefs search results=%d", prefsResultsCatalog_.count);
  return Refresh::Fast;
}

void App::findPrefsResults() const {
  if (prefsResultsFor_ == prefsSearch_) return;
  prefsResultsFor_ = prefsSearch_;
  prefsResultHeadings_.clear();
  prefsResultHeadingPtrs_.clear();
  prefsResults_.clear();
  const std::vector<std::string> words = queryWords(prefsSearch_);
  for (int i = 0; i < kPrefsSearchCount; ++i) {
    const SearchEntry& e = kPrefsSearch[i];
    if (!entryMatches(e, words)) continue;
    // Its heading: the panel, and its section or page.
    const auto panel = static_cast<PrefsPanel>(e.panel);
    const PrefsPanel parent = prefsParent(panel);
    std::string heading = prefsPanelName(parent);
    if (parent != panel) heading += std::string(" > ") + prefsPanelName(panel);
    if (e.section) heading += std::string(" > ") + e.section;
    if (prefsResultHeadings_.empty() || prefsResultHeadings_.back() != heading) prefsResultHeadings_.push_back(heading);
    prefsResults_.push_back({e.name, static_cast<uint8_t>(prefsResultHeadings_.size() - 1), static_cast<uint8_t>(i)});
  }
  for (const std::string& h : prefsResultHeadings_) prefsResultHeadingPtrs_.push_back(h.c_str());
  prefsResultsCatalog_ = {prefsResultHeadingPtrs_.data(), static_cast<int>(prefsResultHeadingPtrs_.size()),
                          prefsResults_.data(), static_cast<int>(prefsResults_.size())};
}

const PrefsCatalog& App::prefsListCatalog() const {
  if (queryWords(prefsSearch_).empty()) return *prefsCatalog_;
  findPrefsResults();
  return prefsResultsCatalog_;
}

Refresh App::openPrefsResult(int e) {
  if (e < 0 || e >= kPrefsSearchCount) return Refresh::None;
  static_assert(kWifi == static_cast<int>(PrefsPanel::Wifi) && kDeveloper == static_cast<int>(PrefsPanel::Developer) &&
                kBlackBorder == static_cast<int>(PrefsPanel::BlackBorder));
  // The keyboard was for the search: the panel takes the screen.
  if (kbOpen_) setKeyboardOpen(false);
  openPrefsPanel(kPrefsSearch[e].panel, "search");
  // The first page that shows the setting whole.
  const Rect r = prefsSpotRect(e);
  const int pages = prefsPages();
  for (int p = 0; p < pages; ++p) {
    prefsPage_ = p;
    const int shift = prefsShift();
    if (r.y - shift >= layout().titleH() && r.bottom() - shift <= prefsWindowBottom()) break;
  }
  prefsMark_ = e;
  log("ui: prefs search open setting=%d page=%d/%d", e, prefsPage_ + 1, pages);
  return Refresh::Fast;
}

Rect App::prefsSpotRect(int e) const {
  if (e < 0 || e >= kPrefsSearchCount) return {};
  const uint8_t spot = kPrefsSearch[e].spot;
  if (spot < static_cast<uint8_t>(PrefsRow::Count)) {
    const auto r = static_cast<PrefsRow>(spot);
    const int top = formTopOf(r);
    return top < 0 ? Rect{} : formRowMark(r, top);
  }
  const LineLayout l = layout();
  const int pad = l.px(4);
  switch (spot) {
    case kSpotClock: {
      const int top = formTopOf(PrefsRow::SetTime);
      return top < 0 ? Rect{} : formRowMark(PrefsRow::SetTime, top);
    }
    case kSpotWifi: {
      const Rect band = toggleRow(Toggle::Wifi).band;
      return {l.px(8), band.y + 2, formBox(0).right(), band.h - 4};
    }
    case kSpotScan: return outset(wifiButton(0), pad);
    case kSpotOther: return outset(wifiButton(1), pad);
    case kSpotForget: return outset(wifiButton(2), pad);
    case kSpotCard: {
      const int top = formBlockTop();
      return {l.px(8), top - l.px(8), formBox(0).right(), fonts::kBold.lineHeight + 2 * l.px(8)};
    }
    case kSpotTestCard: return outset(storageButton(0), pad);
    case kSpotUseCard: return outset(storageButton(1), pad);
    case kSpotImport: return outset(storeButton(0), pad);
    case kSpotRestore: return outset(storeButton(1), pad);
    case kSpotRestart: return outset(storeButton(2), pad);
    case kSpotHomeButton: return outset(buttonsLayout().homeRow, pad);
    case kSpotSlots: {
      const FloatingBarLayout b = floatingBarLayout();
      const Rect& a = b.slotsButton[0];
      const Rect& z = b.slotsButton[kMaxFloatSlots - kMinFloatSlots];
      return outset({a.x, a.y, z.right() - a.x, a.h}, pad);
    }
    case kSpotBar: return outset(floatingBarLayout().bar, pad);
    default: return {};
  }
}

std::string App::prefsSpotValue(int e) const {
  if (e < 0 || e >= kPrefsSearchCount) return "";
  const uint8_t spot = kPrefsSearch[e].spot;
  if (spot < static_cast<uint8_t>(PrefsRow::Count)) return prefsRowValue(static_cast<PrefsRow>(spot));
  switch (spot) {
    case kSpotWifi: return prefsPanelValue(PrefsPanel::Wifi);
    case kSpotCard: return cardStateName();
    case kSpotSlots: return prefsRowValue(PrefsRow::FloatingBar);
    case kSpotClock: return settings_.timeFormat == TimeFormat::TwentyFourHour ? "24-hour" : "12-hour";
    default: return "";
  }
}

std::string App::prefsTitleName() const {
  const chrome::TitleRow row = titleRow();
  const Font& f = row.bold ? *row.bold : fonts::kBold;
  // Right of the tab, which keeps 18 px clear of its title, less the
  // picker's chevron and its gaps (chrome::titlePickerRect()).
  const int room = area().w - chrome::kTitleValueInset - 29 - 12 - chrome::titleTabWidth(screenTitle(), false, row);
  std::string name = prefsPanelName(prefsPanel_);
  if (Surface::textWidth(f, name.c_str()) <= room) return name;
  while (!name.empty() && Surface::textWidth(f, (name + "…").c_str()) > room) dropLastCharacter(name);
  while (!name.empty() && name.back() == ' ') name.pop_back();
  return name + "…";
}

}  // namespace ui
