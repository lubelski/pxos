#include "app.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "fonts.h"

namespace ui {

namespace {

// Launcher grid: 4 x 5 cells of 114 x 131 px under the title row.
constexpr int kCols = 4, kRows = 5, kPerPage = kCols * kRows;
constexpr int kCellW = 114, kCellH = 131;
constexpr int kGridTop = chrome::kTitleH;

// Memos list: rows 62 px tall, 9 to a page, then the New button.
constexpr int kRowH = 62, kRowsPerPage = 9, kListTop = 64;
constexpr const char* kMemos[] = {
    "Grocery list",     "Book ideas",    "Packing for the trip", "Sample memo",   "Gift ideas",
    "Meeting notes",    "Garden plan",   "Recipes to try",       "Car service dates", "Reading list",
    "Birthday reminders", "Weekend chores", "Workout plan",      "Movie picks",   "Project ideas",
    "Travel checklist", "Hardware store", "Quotes",
};
constexpr int kMemoCount = sizeof(kMemos) / sizeof(kMemos[0]);
constexpr Rect kNewButton = {16, 648, 130, 56};

// Preferences.
constexpr int kLabelRight = 228;
constexpr Rect kTimeField = {240, 84, 190, 56};
constexpr Rect kDateField = {240, 166, 190, 56};
constexpr int kAutoOffTop = 260;
// The Buttons panel's eight rows, 68 px apart (v0.2 design).
constexpr int kButtonRowTop[kControlCount] = {80, 148, 216, 284, 352, 420, 488, 556};
constexpr int kTextRowTop[kTextOptionCount] = {96, 178, 260, 342};
constexpr Rect kDefaultButton = {16, 648, 150, 56};
// The Text panel's preview: four launcher cells, as the launcher draws them,
// centered under a rule.
constexpr int kPreviewRuleY = 414;
constexpr int kPreviewTop = 424;
constexpr int kPreviewLeft = (kScreenW - 4 * kCellW) / 2;
constexpr AppId kPreviewApps[4] = {AppId::Calendar, AppId::Security, AppId::Weather, AppId::WorldClock};

// Set Time and Set Date dialogs share a frame, spinners and buttons.
constexpr Rect kDialog = {8, 300, 464, 412};
constexpr Rect kSpinUp = {384, 382, 72, 66};
constexpr Rect kSpinDown = {384, 456, 72, 66};
// The design's boxes are 120 and 160 px wide for "9" and "41"; at 120 px,
// "10" and "00" need a little more, so the hour grows leftward from the
// colon and the minute box is 172 px.
constexpr Rect kHourBox = {12, 382, 146, 140};  // hit area; drawn to fit the hour
constexpr Rect kMinuteBox = {198, 382, 172, 140};
constexpr Rect kAm = {40, 548, 110, 54};
constexpr Rect kPm = {150, 548, 110, 54};
constexpr Rect kOk = {40, 632, 140, 56};
constexpr Rect kCancel = {196, 632, 160, 56};
constexpr Rect kDateBoxes[3] = {{24, 400, 96, 104}, {128, 400, 104, 104}, {240, 400, 132, 104}};

// The alert box ("Keyboard", and menu items not built yet).
constexpr Rect kAlert = {8, 360, 464, 352};
constexpr Rect kAlertDone = {40, 632, 140, 56};

// Menus.
constexpr const char* kLauncherApp[] = {"Delete…", "Category…", "Info…"};
constexpr const char* kLauncherOptions[] = {"Preferences", "About"};
constexpr chrome::Menu kLauncherMenus[] = {{"App", kLauncherApp, 3}, {"Options", kLauncherOptions, 2}};
constexpr const char* kMemosRecord[] = {"New Memo", "Delete Memo…", "Move to Category…"};
constexpr const char* kMemosEdit[] = {"Undo", "Cut", "Copy", "Paste"};
constexpr const char* kMemosOptions[] = {"Preferences", "About"};
constexpr chrome::Menu kMemosMenus[] = {
    {"Record", kMemosRecord, 3}, {"Edit", kMemosEdit, 4}, {"Options", kMemosOptions, 2}};
constexpr const char* kPrefsPanel[] = {"General", "Buttons", "Text"};
constexpr int kPrefsPanelCount = 3;
constexpr chrome::Menu kPrefsMenus[] = {{"Panel", kPrefsPanel, kPrefsPanelCount}};
constexpr const char* kAppOptions[] = {"Preferences", "About"};
constexpr chrome::Menu kAppMenus[] = {{"Options", kAppOptions, 2}};

// Popup choices.
constexpr const char* kCategories[] = {"All"};
constexpr const char* kAutoOffNames[kAutoOffChoiceCount] = {"1 minute", "2 minutes", "3 minutes", "5 minutes",
                                                            "Never"};
// The Buttons panel's choices: the same seven actions on every row, with the
// side buttons' names for Up and Down (see controlActionName).
constexpr const char* kActionNames[kButtonActionCount] = {"Home", "Menu", "Keyboard", "Time", "Up", "Down", "Nothing"};
constexpr const char* kSideActionNames[kButtonActionCount] = {"Home",    "Menu",      "Keyboard", "Time",
                                                              "Page up", "Page down", "Nothing"};

constexpr const char* kNotImplemented = "Not implemented";

void spinnerChevron(Surface& s, const Rect& r, bool up) {
  const float y = r.y + (up ? 28 : 28);
  const float pts[] = {
      static_cast<float>(r.x + 25), up ? y + 10 : y, static_cast<float>(r.x + 36), up ? y : y + 10,
      static_cast<float>(r.x + 47), up ? y + 10 : y,
  };
  s.polyline(pts, 3, 3, kBlack);
}

void spinners(Surface& s) {
  for (const Rect& r : {kSpinUp, kSpinDown}) {
    s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), kWhite);
    s.strokeRoundRect(r.x, r.y, r.w, r.h, Corners::all(8), 3, kBlack);
  }
  spinnerChevron(s, kSpinUp, true);
  spinnerChevron(s, kSpinDown, false);
}

// A value box in Set Time or Set Date: black with white digits when
// selected, plain digits when not.
void valueBox(Surface& s, const Rect& r, const Font& f, int textTop, const char* text, bool selected) {
  if (selected) s.fillRoundRect(r.x, r.y, r.w, r.h, Corners::all(10), kBlack);
  s.textCentered(f, r.x, r.w, textTop, text, selected ? kWhite : kBlack);
}

}  // namespace

const Font& labelFont(const LabelStyle& style) {
  return *fonts::kLabelFonts[static_cast<int>(style.size)][static_cast<int>(style.weight)]
                            [static_cast<int>(style.rendering)];
}

int labelTracking(const LabelStyle& style) { return style.spacing == LabelSpacing::Wide ? 1 : 0; }

void drawLauncherCell(Surface& s, AppId id, int cx, int cy, const DateTime& now, const LabelStyle& style) {
  drawAppIcon(s, id, cx, cy, now);
  const Font& f = labelFont(style);
  const int tr = labelTracking(style);
  const char* name = appName(id);
  if (Surface::textWidth(f, name, tr) <= kCellW - 6 || !std::strchr(name, ' ')) {
    s.textCentered(f, cx, kCellW, cy + 90, name, kBlack, tr);
    return;
  }
  char first[24];
  const char* sp = std::strrchr(name, ' ');
  std::snprintf(first, sizeof(first), "%.*s", static_cast<int>(sp - name), name);
  s.textCentered(f, cx, kCellW, cy + 90, first, kBlack, tr);
  s.textCentered(f, cx, kCellW, cy + 90 + f.lineHeight, sp + 1, kBlack, tr);
}

const char* refreshName(Refresh r) {
  switch (r) {
    case Refresh::None:
      return "none";
    case Refresh::Fast:
      return "fast";
    case Refresh::Full:
      return "full";
  }
  return "?";
}

App::App(const Settings& settings, uint32_t nowMs, LogFn log, const char* buildId)
    : settings_(settings),
      log_(log),
      buildId_(buildId),
      nowMs_(nowMs),
      clockBase_(settings.clockSeconds),
      clockBaseMs_(nowMs) {}

void App::log(const char* fmt, ...) const {
  if (!log_) return;
  char buf[160];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

bool App::takeSettingsChanged() {
  const bool c = settingsChanged_;
  settingsChanged_ = false;
  return c;
}

DateTime App::now(uint32_t nowMs) const {
  return fromSeconds(clockBase_ + static_cast<int64_t>(static_cast<uint32_t>(nowMs - clockBaseMs_) / 1000));
}

void App::setClock(int64_t seconds) {
  clockBase_ = seconds;
  clockBaseMs_ = nowMs_;
  settings_.clockSeconds = seconds;
  settingsChanged_ = true;
}

void App::describe(char* out, size_t len) const {
  static const char* const kOverlays[] = {"none", "menu", "popup", "set_time", "set_date", "alert"};
  char screen[32];
  switch (screen_) {
    case Screen::Launcher:
      std::snprintf(screen, sizeof(screen), "launcher");
      break;
    case Screen::Memos:
      std::snprintf(screen, sizeof(screen), "memos");
      break;
    case Screen::Prefs:
      std::snprintf(screen, sizeof(screen), "prefs:%s",
                    prefsPanel_ == PrefsPanel::General   ? "general"
                    : prefsPanel_ == PrefsPanel::Buttons ? "buttons"
                                                         : "text");
      break;
    case Screen::Placeholder:
      std::snprintf(screen, sizeof(screen), "app:%s", appName(placeholder_));
      break;
  }
  std::snprintf(out, len, "screen=%s page=%d/%d overlay=%s", screen, currentPage() + 1, pageCount(),
                kOverlays[static_cast<int>(overlay_)]);
}

// --- Navigation ---------------------------------------------------------------

int App::pageCount() const {
  switch (screen_) {
    case Screen::Launcher:
      return (kAppCount + kPerPage - 1) / kPerPage;
    case Screen::Memos:
      return (kMemoCount + kRowsPerPage - 1) / kRowsPerPage;
    default:
      return 1;
  }
}

int App::currentPage() const {
  switch (screen_) {
    case Screen::Launcher:
      return launcherPage_;
    case Screen::Memos:
      return memosPage_;
    default:
      return 0;
  }
}

const char* App::screenTitle() const {
  switch (screen_) {
    case Screen::Launcher:
      return nullptr;  // the launcher's tab shows the time
    case Screen::Memos:
      return "Memos";
    case Screen::Prefs:
      return "Preferences";
    case Screen::Placeholder:
      return appName(placeholder_);
  }
  return "";
}

const chrome::Menu* App::menus(int& count) const {
  switch (screen_) {
    case Screen::Launcher:
      count = 2;
      return kLauncherMenus;
    case Screen::Memos:
      count = 3;
      return kMemosMenus;
    case Screen::Prefs:
      count = 1;
      return kPrefsMenus;
    case Screen::Placeholder:
      count = 1;
      return kAppMenus;
  }
  count = 0;
  return nullptr;
}

Refresh App::goHome() {
  const bool hadOverlay = overlay_ != Overlay::None;
  const bool leavingApp = screen_ != Screen::Launcher;
  if (!hadOverlay && !leavingApp) {
    log("ui: home already_launcher");
    return Refresh::None;
  }
  overlay_ = Overlay::None;
  screen_ = Screen::Launcher;
  pressedCell_ = -1;
  log("ui: home");
  // Leaving an app clears the panel; closing an overlay on the launcher is a close.
  return leavingApp ? fullRefresh() : closeRefresh();
}

Refresh App::page(int delta) {
  if (overlay_ != Overlay::None) return Refresh::None;
  const int next = currentPage() + delta;
  if (next < 0 || next >= pageCount()) {
    log("ui: page unchanged at=%d/%d", currentPage() + 1, pageCount());
    return Refresh::None;
  }
  if (screen_ == Screen::Launcher) launcherPage_ = next;
  if (screen_ == Screen::Memos) memosPage_ = next;
  log("ui: page to=%d/%d", next + 1, pageCount());
  return Refresh::Fast;
}

Refresh App::toggleMenu() {
  if (overlay_ == Overlay::Menu) return closeOverlay("menu_button");
  if (overlay_ != Overlay::None) return Refresh::None;
  overlay_ = Overlay::Menu;
  openMenu_ = 0;
  int n;
  log("ui: menu open title=%s", menus(n)[0].title);
  return Refresh::Fast;
}

Refresh App::runAction(ButtonAction a, bool fromBar) {
  switch (a) {
    case ButtonAction::Nothing:
      return Refresh::None;  // a blank slot ignores taps
    case ButtonAction::Home:
      return goHome();
    case ButtonAction::Menu:
      return toggleMenu();
    default:
      break;
  }
  if (fromBar && (overlay_ == Overlay::Menu || overlay_ == Overlay::Popup)) return closeOverlay("tap_outside");
  if (overlay_ != Overlay::None) return Refresh::None;  // dialogs are modal
  switch (a) {
    case ButtonAction::Keyboard:
      return openAlert("Keyboard", kNotImplemented, "The keyboard comes in a later version.");
    case ButtonAction::Up:
      return page(-1);
    case ButtonAction::Down:
      return page(+1);
    default:
      return Refresh::None;  // Time shows the clock and does nothing
  }
}

Refresh App::openApp(AppId id) {
  pressedCell_ = -1;
  overlay_ = Overlay::None;
  switch (id) {
    case AppId::Memos:
      screen_ = Screen::Memos;
      memosPage_ = 0;
      break;
    case AppId::Prefs:
      screen_ = Screen::Prefs;
      prefsPanel_ = PrefsPanel::General;
      break;
    default:
      screen_ = Screen::Placeholder;
      placeholder_ = id;
      break;
  }
  log("ui: open app=%s", appName(id));
  return Refresh::Fast;
}

Refresh App::openAlert(const char* title, const char* headline, const char* body) {
  // The title drops a trailing ellipsis: "Delete Memo…" opens "Delete Memo".
  std::snprintf(alertTitle_, sizeof(alertTitle_), "%s", title);
  const size_t n = std::strlen(alertTitle_);
  if (n >= 3 && std::strcmp(alertTitle_ + n - 3, "…") == 0) alertTitle_[n - 3] = '\0';
  alertHeadline_ = headline;
  alertBody_ = body;
  overlay_ = Overlay::Alert;
  log("ui: alert open title=\"%s\"", alertTitle_);
  return Refresh::Fast;
}

Refresh App::closeOverlay(const char* why) {
  static const char* const kOverlays[] = {"none", "menu", "popup", "set_time", "set_date", "alert"};
  log("ui: close overlay=%s why=%s", kOverlays[static_cast<int>(overlay_)], why);
  overlay_ = Overlay::None;
  return closeRefresh();
}

Refresh App::closeRefresh() {
  if (++closesSinceFull_ >= kFullRefreshEveryNthClose) return fullRefresh();
  return Refresh::Fast;
}

Refresh App::fullRefresh() {
  closesSinceFull_ = 0;
  return Refresh::Full;
}

Refresh App::menuItem(int menu, int item) {
  int n;
  const chrome::Menu& m = menus(n)[menu];
  const char* name = m.items[item];
  log("ui: menu item=\"%s\"", name);
  overlay_ = Overlay::None;
  if (std::strcmp(name, "Preferences") == 0) {
    // Preferences from another app leaves that app: a full refresh.
    const bool leavingApp = screen_ != Screen::Launcher && screen_ != Screen::Prefs;
    openApp(AppId::Prefs);
    if (leavingApp) return fullRefresh();
  } else if (screen_ == Screen::Prefs && menu == 0) {
    prefsPanel_ = static_cast<PrefsPanel>(item);  // the Panel menu lists the panels in order
  } else if (std::strcmp(name, "About") == 0) {
    openAlert("About", "x4-pro-organizer", "Version 0.2. MIT License.");
  } else {
    openAlert(name, kNotImplemented, "This comes in a later version.");
  }
  // The menu closed, whatever opens.
  return closeRefresh();
}

int App::popupItems(const char* const** items) const {
  switch (popupKind_) {
    case PopupKind::Category:
      *items = kCategories;
      return 1;
    case PopupKind::PrefsPanel:
      *items = kPrefsPanel;
      return kPrefsPanelCount;
    case PopupKind::AutoOff:
      *items = kAutoOffNames;
      return kAutoOffChoiceCount;
    case PopupKind::Button:
      *items = sharesActions(static_cast<Control>(popupControl_)) ? kActionNames : kSideActionNames;
      return kButtonActionCount;
    case PopupKind::TextOption: {
      const auto o = static_cast<TextOption>(popupControl_);
      *items = textOptionChoiceNames(o);
      return textOptionChoiceCount(o);
    }
  }
  return 0;
}

int App::popupSelected() const {
  switch (popupKind_) {
    case PopupKind::Category:
      return 0;
    case PopupKind::PrefsPanel:
      return static_cast<int>(prefsPanel_);
    case PopupKind::AutoOff:
      for (int i = 0; i < kAutoOffChoiceCount; ++i)
        if (kAutoOffChoices[i] == settings_.autoOffMinutes) return i;
      return 0;
    case PopupKind::Button:
      return static_cast<int>(settings_.buttons[popupControl_]);
    case PopupKind::TextOption:
      return settings_.labels.get(static_cast<TextOption>(popupControl_));
  }
  return 0;
}

// `anchor` is where the current value's text starts (x, top). The popup opens
// with the current choice over it, as Palm's popup lists did.
Refresh App::openPopup(PopupKind kind, int control, const Rect& anchor) {
  popupKind_ = kind;
  popupControl_ = control;
  const char* const* items;
  const int n = popupItems(&items);
  const int sel = popupSelected();
  popupBox_ = chrome::popupRect(anchor.x - 24, anchor.y - 21 - 60 * sel, items, n);
  overlay_ = Overlay::Popup;
  static const char* const kKinds[] = {"category", "prefs_panel", "auto_off", "button", "text"};
  log("ui: popup open kind=%s control=%d", kKinds[static_cast<int>(kind)], control);
  return Refresh::Fast;
}

Refresh App::popupChosen(int index) {
  const char* const* items;
  popupItems(&items);
  log("ui: popup choose=\"%s\"", items[index]);
  switch (popupKind_) {
    case PopupKind::Category:
      break;
    case PopupKind::PrefsPanel:
      prefsPanel_ = static_cast<PrefsPanel>(index);
      break;
    case PopupKind::AutoOff:
      if (settings_.autoOffMinutes != kAutoOffChoices[index]) {
        settings_.autoOffMinutes = static_cast<uint8_t>(kAutoOffChoices[index]);
        settingsChanged_ = true;
      }
      break;
    case PopupKind::Button:
      // An action already on another slot or the bottom button swaps with it.
      if (setControlAction(settings_.buttons, static_cast<Control>(popupControl_), static_cast<ButtonAction>(index)))
        settingsChanged_ = true;
      break;
    case PopupKind::TextOption: {
      const auto o = static_cast<TextOption>(popupControl_);
      if (settings_.labels.get(o) != index) {
        settings_.labels.set(o, index);
        settingsChanged_ = true;
      }
      break;
    }
  }
  return closeOverlay("chosen");
}

// --- Input --------------------------------------------------------------------

Refresh App::key(Key k, uint32_t nowMs) {
  nowMs_ = nowMs;
  static const char* const kKeys[] = {"bottom", "left", "right"};
  const Control c = k == Key::BottomButton ? Control::BottomButton
                    : k == Key::LeftButton ? Control::LeftButton
                                           : Control::RightButton;
  const ButtonAction a = settings_.buttons[static_cast<int>(c)];
  log("ui: key %s action=\"%s\"", kKeys[static_cast<int>(k)], controlActionName(c, a));
  return runAction(a, false);
}

Refresh App::tap(int x, int y, uint32_t nowMs) {
  nowMs_ = nowMs;
  const int slot = chrome::deviceBarSlotAt(x, y);
  if (slot >= 0) {
    const ButtonAction a = settings_.buttons[static_cast<int>(barSlot(slot))];
    log("ui: bar slot=%d action=\"%s\"", slot + 1, buttonActionName(a));
    return runAction(a, true);
  }
  if (overlay_ != Overlay::None) return tapOverlay(x, y);
  return tapScreen(x, y);
}

Refresh App::tapScreen(int x, int y) {
  const char* title = screenTitle();
  char time[8];
  formatShortTime(now(nowMs_), time, sizeof(time));
  const Rect tab = {0, 0, chrome::titleTabWidth(title ? title : time), chrome::kTitleH};
  if (tab.contains(x, y)) return toggleMenu();

  if (screen_ == Screen::Launcher || screen_ == Screen::Memos || screen_ == Screen::Prefs) {
    const char* value = screen_ == Screen::Prefs ? kPrefsPanel[static_cast<int>(prefsPanel_)] : kCategories[0];
    const Rect picker = chrome::titlePickerRect(value);
    if (picker.contains(x, y)) {
      const int textX = 465 - Surface::textWidth(fonts::kSemiBold28, value);
      return openPopup(screen_ == Screen::Prefs ? PopupKind::PrefsPanel : PopupKind::Category, 0, {textX, 11, 0, 0});
    }
  }
  if (pageCount() > 1) {
    if (chrome::kScrollUpArrow.contains(x, y)) return page(-1);
    if (chrome::kScrollDownArrow.contains(x, y)) return page(+1);
  }
  switch (screen_) {
    case Screen::Launcher:
      return tapLauncher(x, y);
    case Screen::Memos:
      return tapMemos(x, y);
    case Screen::Prefs:
      return tapPrefs(x, y);
    case Screen::Placeholder:
      return Refresh::None;
  }
  return Refresh::None;
}

Refresh App::tapLauncher(int x, int y) {
  if (x < 0 || x >= kCols * kCellW || y < kGridTop || y >= kGridTop + kRows * kCellH) return Refresh::None;
  const int cell = launcherPage_ * kPerPage + (y - kGridTop) / kCellH * kCols + x / kCellW;
  if (cell >= kAppCount) return Refresh::None;
  pressedCell_ = cell;
  log("ui: press app=%s", appName(static_cast<AppId>(cell)));
  return Refresh::Fast;
}

Refresh App::afterRefresh(uint32_t nowMs) {
  nowMs_ = nowMs;
  if (pressedCell_ < 0) return Refresh::None;
  return openApp(static_cast<AppId>(pressedCell_));
}

Refresh App::tapMemos(int x, int y) {
  if (kNewButton.contains(x, y)) return openAlert("New Memo", kNotImplemented, "Editing memos comes in a later version.");
  if (y >= kListTop && y < kListTop + kRowsPerPage * kRowH && x < 452) {
    const int i = memosPage_ * kRowsPerPage + (y - kListTop) / kRowH;
    if (i < kMemoCount) {
      log("ui: memo tap index=%d", i + 1);
      return openAlert(kMemos[i], kNotImplemented, "Editing memos comes in a later version.");
    }
  }
  return Refresh::None;
}

Refresh App::tapPrefs(int x, int y) {
  if (prefsPanel_ == PrefsPanel::General) {
    const DateTime t = now(nowMs_);
    if (kTimeField.contains(x, y)) {
      editHour_ = t.hour;
      editMinute_ = t.minute;
      editField_ = 1;
      overlay_ = Overlay::SetTime;
      log("ui: dialog open name=set_time");
      return Refresh::Fast;
    }
    if (kDateField.contains(x, y)) {
      editDay_ = t.day;
      editMonth_ = t.month;
      editYear_ = t.year;
      editField_ = 0;
      overlay_ = Overlay::SetDate;
      log("ui: dialog open name=set_date");
      return Refresh::Fast;
    }
    char value[16];
    formatAutoOff(settings_.autoOffMinutes, value, sizeof(value));
    if (chrome::pickerRowRect(kLabelRight, kAutoOffTop, value).contains(x, y))
      return openPopup(PopupKind::AutoOff, 0, {kLabelRight + 48, kAutoOffTop, 0, 0});
    return Refresh::None;
  }
  if (prefsPanel_ == PrefsPanel::Text) {
    for (int o = 0; o < kTextOptionCount; ++o) {
      const auto opt = static_cast<TextOption>(o);
      const char* value = textOptionChoiceName(opt, settings_.labels.get(opt));
      if (chrome::pickerRowRect(kLabelRight, kTextRowTop[o], value).contains(x, y))
        return openPopup(PopupKind::TextOption, o, {kLabelRight + 48, kTextRowTop[o], 0, 0});
    }
    if (kDefaultButton.contains(x, y)) {
      const bool changed = settings_.labels != LabelStyle::defaults();
      settings_.labels = LabelStyle::defaults();
      settingsChanged_ |= changed;
      log("ui: text default changed=%d", changed ? 1 : 0);
      return changed ? Refresh::Fast : Refresh::None;
    }
    return Refresh::None;
  }
  for (int c = 0; c < kControlCount; ++c) {
    const char* value = controlActionName(static_cast<Control>(c), settings_.buttons[c]);
    if (chrome::pickerRowRect(kLabelRight, kButtonRowTop[c], value).contains(x, y))
      return openPopup(PopupKind::Button, c, {kLabelRight + 48, kButtonRowTop[c], 0, 0});
  }
  if (kDefaultButton.contains(x, y)) {
    ButtonAction d[kControlCount];
    Settings::defaultButtons(d);
    bool changed = false;
    for (int c = 0; c < kControlCount; ++c) {
      changed |= settings_.buttons[c] != d[c];
      settings_.buttons[c] = d[c];
    }
    settingsChanged_ |= changed;
    log("ui: buttons default changed=%d", changed ? 1 : 0);
    return changed ? Refresh::Fast : Refresh::None;
  }
  return Refresh::None;
}

Refresh App::tapOverlay(int x, int y) {
  switch (overlay_) {
    case Overlay::Menu: {
      int n;
      const chrome::Menu* m = menus(n);
      for (int i = 0; i < n; ++i) {
        if (!chrome::menuTitleRect(m, n, i).contains(x, y)) continue;
        if (i == openMenu_) return Refresh::None;
        openMenu_ = i;
        log("ui: menu open title=%s", m[i].title);
        return Refresh::Fast;
      }
      const int item = chrome::dropdownItemAt(m, n, openMenu_, x, y);
      if (item >= 0) return menuItem(openMenu_, item);
      return closeOverlay("tap_outside");
    }
    case Overlay::Popup: {
      const char* const* items;
      const int n = popupItems(&items);
      const int i = chrome::popupItemAt(popupBox_, n, x, y);
      if (i >= 0) return popupChosen(i);
      return closeOverlay("tap_outside");
    }
    case Overlay::SetTime:
      return tapSetTime(x, y);
    case Overlay::SetDate:
      return tapSetDate(x, y);
    case Overlay::Alert:
      if (kAlertDone.contains(x, y)) return closeOverlay("done");
      return Refresh::None;
    case Overlay::None:
      break;
  }
  return Refresh::None;
}

Refresh App::tapSetTime(int x, int y) {
  const bool pm = editHour_ >= 12;
  if (kHourBox.contains(x, y) || kMinuteBox.contains(x, y)) {
    const int f = kHourBox.contains(x, y) ? 0 : 1;
    if (f == editField_) return Refresh::None;
    editField_ = f;
    return Refresh::Fast;
  }
  if (kSpinUp.contains(x, y) || kSpinDown.contains(x, y)) {
    const int d = kSpinUp.contains(x, y) ? 1 : -1;
    if (editField_ == 0) {
      const int h12 = (hour12(editHour_) - 1 + d + 12) % 12 + 1;  // 1..12
      editHour_ = h12 % 12 + (pm ? 12 : 0);
    } else {
      editMinute_ = (editMinute_ + d + 60) % 60;
    }
    return Refresh::Fast;
  }
  if (kAm.contains(x, y) || kPm.contains(x, y)) {
    const bool wantPm = kPm.contains(x, y);
    if (wantPm == pm) return Refresh::None;
    editHour_ = (editHour_ + 12) % 24;
    return Refresh::Fast;
  }
  if (kOk.contains(x, y)) {
    DateTime t = now(nowMs_);
    t.hour = editHour_;
    t.minute = editMinute_;
    t.second = 0;
    setClock(toSeconds(t));
    char buf[16];
    formatTime(t, buf, sizeof(buf));
    log("ui: set_time %s", buf);
    return closeOverlay("ok");
  }
  if (kCancel.contains(x, y)) return closeOverlay("cancel");
  return Refresh::None;
}

Refresh App::tapSetDate(int x, int y) {
  for (int f = 0; f < 3; ++f) {
    if (!kDateBoxes[f].contains(x, y)) continue;
    if (f == editField_) return Refresh::None;
    editField_ = f;
    return Refresh::Fast;
  }
  if (kSpinUp.contains(x, y) || kSpinDown.contains(x, y)) {
    const int d = kSpinUp.contains(x, y) ? 1 : -1;
    if (editField_ == 0) {
      const int dim = daysInMonth(editYear_, editMonth_);
      editDay_ = (editDay_ - 1 + d + dim) % dim + 1;
    } else if (editField_ == 1) {
      editMonth_ = (editMonth_ - 1 + d + 12) % 12 + 1;
    } else {
      const int span = kMaxYear - kMinYear + 1;
      editYear_ = (editYear_ - kMinYear + d + span) % span + kMinYear;
    }
    editDay_ = std::min(editDay_, daysInMonth(editYear_, editMonth_));
    return Refresh::Fast;
  }
  if (kOk.contains(x, y)) {
    DateTime t = now(nowMs_);
    t.year = editYear_;
    t.month = editMonth_;
    t.day = editDay_;
    setClock(toSeconds(t));
    char buf[16];
    formatDate(t, buf, sizeof(buf));
    log("ui: set_date %s", buf);
    return closeOverlay("ok");
  }
  if (kCancel.contains(x, y)) return closeOverlay("cancel");
  return Refresh::None;
}

// --- Drawing ------------------------------------------------------------------

void App::draw(Surface& s, uint32_t nowMs) const {
  s.clear(kWhite);
  const DateTime t = now(nowMs);
  drawScreen(s, t);
  drawOverlay(s);
}

void App::drawScreen(Surface& s, const DateTime& now) const {
  switch (screen_) {
    case Screen::Launcher:
      drawLauncher(s, now);
      break;
    case Screen::Memos:
      drawMemos(s);
      break;
    case Screen::Prefs:
      drawPrefs(s, now);
      break;
    case Screen::Placeholder:
      drawPlaceholder(s);
      break;
  }
  if (pageCount() > 1) chrome::scrollBar(s, currentPage(), pageCount());
  char time[8];
  formatShortTime(now, time, sizeof(time));
  const char* title = screenTitle();
  const Rect tab = chrome::titleTab(s, title ? title : time);
  if (screen_ == Screen::Launcher) {
    drawBattery(s, tab.right() + 18);
    // The build id, small, after the battery (49 px wide), centered on its
    // middle at y 28.
    s.text(fonts::kRegular20, tab.right() + 18 + 49 + 14, 28 - fonts::kRegular20.lineHeight / 2, buildId_, kBlack);
  }
  if (screen_ == Screen::Prefs) {
    chrome::titlePicker(s, kPrefsPanel[static_cast<int>(prefsPanel_)]);
  } else if (screen_ != Screen::Placeholder) {
    chrome::titlePicker(s, kCategories[0]);
  }
  chrome::deviceBar(s, &settings_.buttons[static_cast<int>(Control::BarSlot1)], time);
}

void App::drawLauncher(Surface& s, const DateTime& now) const {
  for (int i = 0; i < kPerPage; ++i) {
    const int app = launcherPage_ * kPerPage + i;
    if (app >= kAppCount) break;
    const int cx = (i % kCols) * kCellW, cy = kGridTop + (i / kCols) * kCellH;
    drawLauncherCell(s, static_cast<AppId>(app), cx, cy, now, settings_.labels);
    if (app == pressedCell_) s.invertRoundRect(cx + 4, cy + 8, 106, 127, 8);
  }
}

void App::drawMemos(Surface& s) const {
  for (int r = 0; r < kRowsPerPage; ++r) {
    const int i = memosPage_ * kRowsPerPage + r;
    if (i >= kMemoCount) break;
    const int top = kListTop + 14 + r * kRowH;
    char num[8];
    std::snprintf(num, sizeof(num), "%d.", i + 1);
    s.textRight(fonts::kBold26, 60, top, num, kBlack);
    s.text(fonts::kMedium26, 72, top, kMemos[i], kBlack);
  }
  chrome::commandButton(s, kNewButton, "New", false);
}

void App::drawPrefs(Surface& s, const DateTime& now) const {
  if (prefsPanel_ == PrefsPanel::General) {
    char buf[16];
    formatTime(now, buf, sizeof(buf));
    chrome::fieldRow(s, kLabelRight, 96, "Set Time:", kTimeField, buf);
    formatDate(now, buf, sizeof(buf));
    chrome::fieldRow(s, kLabelRight, 178, "Set Date:", kDateField, buf);
    formatAutoOff(settings_.autoOffMinutes, buf, sizeof(buf));
    chrome::pickerRow(s, kLabelRight, kAutoOffTop, "Auto-off after:", buf);
    return;
  }
  if (prefsPanel_ == PrefsPanel::Text) {
    for (int o = 0; o < kTextOptionCount; ++o) {
      const auto opt = static_cast<TextOption>(o);
      chrome::pickerRow(s, kLabelRight, kTextRowTop[o], textOptionLabel(opt),
                        textOptionChoiceName(opt, settings_.labels.get(opt)));
    }
    s.fill({16, kPreviewRuleY, kScreenW - 32, 2}, kBlack);
    for (int i = 0; i < 4; ++i)
      drawLauncherCell(s, kPreviewApps[i], kPreviewLeft + i * kCellW, kPreviewTop, now, settings_.labels);
    chrome::commandButton(s, kDefaultButton, "Default", false);
    return;
  }
  for (int c = 0; c < kControlCount; ++c)
    chrome::pickerRow(s, kLabelRight, kButtonRowTop[c], controlLabel(static_cast<Control>(c)),
                      controlActionName(static_cast<Control>(c), settings_.buttons[c]));
  chrome::commandButton(s, kDefaultButton, "Default", false);
}

void App::drawPlaceholder(Surface& s) const {
  char line[48];
  std::snprintf(line, sizeof(line), "%s is a placeholder.", appName(placeholder_));
  s.textCentered(fonts::kMedium26, 0, kScreenW, 330, line, kBlack);
  s.textCentered(fonts::kRegular20, 0, kScreenW, 376, "It comes in a later version.", kBlack);
}

void App::drawOverlay(Surface& s) const {
  switch (overlay_) {
    case Overlay::None:
      return;
    case Overlay::Menu: {
      int n;
      const chrome::Menu* m = menus(n);
      chrome::menuBar(s, m, n, openMenu_);
      return;
    }
    case Overlay::Popup: {
      const char* const* items;
      const int n = popupItems(&items);
      chrome::popupList(s, popupBox_, items, n, popupSelected());
      return;
    }
    case Overlay::SetTime:
      drawSetTime(s);
      return;
    case Overlay::SetDate:
      drawSetDate(s);
      return;
    case Overlay::Alert:
      drawAlert(s);
      return;
  }
}

void App::drawSetTime(Surface& s) const {
  chrome::dialogFrame(s, kDialog, "Set Time");
  char h[4], m[4];
  std::snprintf(h, sizeof(h), "%d", hour12(editHour_));
  std::snprintf(m, sizeof(m), "%02d", editMinute_);
  // The hour sits right-aligned against the colon, so "12" fits as "9" does.
  const int hw = std::max(120, Surface::textWidth(fonts::kBold120Digits, h) + 12);
  const Rect hourBox = {kHourBox.right() - hw, 382, hw, 140};
  valueBox(s, hourBox, fonts::kBold120Digits, 374, h, editField_ == 0);
  s.textCentered(fonts::kBold120Digits, kHourBox.right(), kMinuteBox.x - kHourBox.right(), 368, ":", kBlack);
  valueBox(s, kMinuteBox, fonts::kBold120Digits, 374, m, editField_ == 1);
  spinners(s);

  const bool pm = editHour_ >= 12;
  const Rect seg[2] = {kAm, kPm};
  const Corners corner[2] = {{8, 0, 0, 8}, {0, 8, 8, 0}};
  const char* label[2] = {"am", "pm"};
  for (int i = 0; i < 2; ++i) {
    const bool sel = (i == 1) == pm;
    const Rect& r = seg[i];
    if (sel) {
      s.fillRoundRect(r.x, r.y, r.w, r.h, corner[i], kBlack);
    } else {
      s.strokeRoundRect(r.x, r.y, r.w, r.h, corner[i], 3, kBlack);
    }
    s.textCentered(fonts::kSemiBold26, r.x, r.w, r.y + 12, label[i], sel ? kWhite : kBlack);
  }
  chrome::commandButton(s, kOk, "OK", true);
  chrome::commandButton(s, kCancel, "Cancel", false);
}

void App::drawSetDate(Surface& s) const {
  chrome::dialogFrame(s, kDialog, "Set Date");
  char v[3][8];
  std::snprintf(v[0], sizeof(v[0]), "%d", editDay_);
  std::snprintf(v[1], sizeof(v[1]), "%s", monthAbbrev(editMonth_));
  std::snprintf(v[2], sizeof(v[2]), "%d", editYear_);
  for (int f = 0; f < 3; ++f) {
    const Rect& r = kDateBoxes[f];
    valueBox(s, r, fonts::kBold48, r.y + (r.h - fonts::kBold48.lineHeight) / 2, v[f], editField_ == f);
  }
  spinners(s);
  chrome::commandButton(s, kOk, "OK", true);
  chrome::commandButton(s, kCancel, "Cancel", false);
}

void App::drawAlert(Surface& s) const {
  chrome::dialogFrame(s, kAlert, alertTitle_);
  s.dashedRect({32, 440, 416, 160}, 3, 9, 6, kBlack);
  s.textCentered(fonts::kBold28, 32, 416, 476, alertHeadline_, kBlack);
  s.textCentered(fonts::kRegular20, 32, 416, 534, alertBody_, kBlack);
  chrome::commandButton(s, kAlertDone, "Done", true);
}

}  // namespace ui
