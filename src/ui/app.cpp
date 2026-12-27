#include "app.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

#include "app_layout.h"
#include "fonts.h"
#include "text_fit.h"
#include "../storage/card.h"

namespace ui {

namespace {

// Launcher grid (docs/launcher.md, "The grid"): cells under the launcher's
// bar, as many rows as fit above the area's bottom or the keyboard, the
// cells sharing the area's width and the rows spreading the height left
// over evenly above, between and below them: upright 4 across of 120 px,
// 6 rows; turned 6 across of 133 px, 3 rows. A cell's icon is drawn for a
// 114 px cell (kCellW) and centered in a wider one.
constexpr int kCellW = 114, kCellIconH = 98;
constexpr int kTurnedCols = 6;
// A launcher cell: its icon's band and one line of its label, which is
// always Compact, whatever the default font: 120 px.
constexpr FontFamily kLauncherLabelFont = FontFamily::Compact;
int launcherCellH() { return kCellIconH + fonts::family(kLauncherLabelFont).layoutLine; }

// Memos list: rows as many as fit above the New button, their height set
// by Memos' Font (MemoType): at Medium 62 px, 9 upright, 5 turned or above
// the keyboard. A row shows the memo's first line, cut with an ellipsis to
// fit. Restore's list of snapshots keeps 62 px rows. The buttons in a
// screen's lower left (New, Done, Details) sit on the action bar: 8 px
// above the area's bottom or the keyboard's rule, 44 px tall in every font,
// under the bar's 2 px rule 8 px above them.
constexpr int kRowTextInset = 36;  // the text ends this far in from the area's right edge
// The action bar's rule, and the paper above and below its buttons, in
// px in every font (Datebook's trial of 2026-12-12 had the same 8 px).
constexpr int kActionRuleH = 2, kActionPad = 8;

// A memo on screen (design page "Keyboard and Memos"): lines of text on
// dotted rules, as many as fit above Done; in Classic 52 px apart, 11 when
// reading upright, 6 turned or above the keyboard (MemoType). Down pages
// one line less, so the last line shows again at the top. Lines run to
// 44 px from the area's right edge, past which the scroll bar sits.
constexpr int kTextLeft = 16, kTextInset = 44;
constexpr int kMaxEditRows = 12;  // EditorView keeps this many rows

}  // namespace

// Memos' Font sizes: MemoType, in app_layout.h.
namespace {

// The sizes follow the font's line (line_layout.h): at Classic's, a 52 px
// pitch, the dotted rule 38 px under the line's top, the cursor 31 px tall,
// 62 px list rows from y 64, and the first line at y 80. A line's band
// starts at the multiple of 8 at or above 4 px over the line, so up to
// 11 px over it, and is the multiple of 8 that reaches past its rule (56 px
// at Classic's line). The numbers end 60 px in, the titles start at 72.
MemoType memoTypeIn(FontFamily f) {
  const fonts::Family& fam = fonts::family(f);
  const LineLayout l = fonts::lineLayout(f);
  MemoType t;
  t.text = t.list = fam.standard;
  t.number = fam.bold;
  t.pitch = l.pitch();
  t.ruleBelow = l.ruleBelow();
  t.cursorH = l.px(31);
  t.bandH = (t.ruleBelow + 13 + 7) / 8 * 8;
  t.rowH = l.rowH();
  t.numberRight = 60;
  t.titleLeft = 72;
  t.listTop = l.listTop();
  t.textTop = l.below(64);
  t.lineTop = l.below(80);
  return t;
}

// Where each app was left (app_prefs.h, kind Unsaved): kept on the device
// under "as-<app>", never in a snapshot, written when the person leaves
// the app and read when it opens again.
//   Memos: the memo open (its id, 0 for the list); in it, the cursor's
//   place while typing, else the first line shown, each as a byte offset
//   so it survives a new wrap; whether it was being typed in; and the
//   list's page.
//   Preferences: the panel last open, and whether its index was showing.
// The launcher keeps its page in memory, as before.
//   The category the list showed: 0 for All, else its number plus one
//   (Memos and Tasks alike), so a record from before categories is All.
enum MemosState : int { kMemosStateMemo, kMemosStateOffset, kMemosStateTyping, kMemosStateListPage, kMemosStateCategory };
constexpr AppPref kMemosStateList[] = {
    {"memo", nullptr, nullptr, 0, 0}, {"offset", nullptr, nullptr, 0, 0},
    {"typing", nullptr, nullptr, 0, 0}, {"list-page", nullptr, nullptr, 0, 0},
    {"category", nullptr, nullptr, 0, 0}};
const AppPrefsSpec kMemosState = {"memos", nullptr, 1, kMemosStateList, 5, AppPrefsKind::Unsaved};
enum PrefsState : int { kPrefsStatePanel, kPrefsStateIndex };
constexpr AppPref kPrefsStateList[] = {{"panel", nullptr, nullptr, 0, 0}, {"index", nullptr, nullptr, 0, 1}};
const AppPrefsSpec kPrefsState = {"prefs", nullptr, 1, kPrefsStateList, 2, AppPrefsKind::Unsaved};
// The launcher: the category it shows, 0 for All, else its number plus
// one, as Memos' and Tasks'. Kept at every change, so a restart or a deep
// sleep comes back to it.
enum LauncherState : int { kLauncherStateCategory };
constexpr AppPref kLauncherStateList[] = {{"category", nullptr, nullptr, 0, 0}};
const AppPrefsSpec kLauncherState = {"launcher", nullptr, 1, kLauncherStateList, 1, AppPrefsKind::Unsaved};
// The launcher's own preferences, Options > Display Options… (as Palm's
// launcher had): the labels' Spacing, which was Preferences > Text's until
// 2026-12-01 (settings.h, LabelSpacing). Its Font (2026-12-01 to
// 2026-12-04) is retired: the labels are always Compact (owner,
// 2026-12-04: "the launcher icons should use compact for now without
// customization"). It keeps its place in the record, so Spacing keeps its
// own, and a stored Font is ignored.
constexpr const char* kSpacingChoices[] = {"Normal", "Wide"};
constexpr uint8_t kLauncherFontInitial = static_cast<uint8_t>(FontFamily::Compact) + 1;
constexpr AppPref kLauncherPrefList[] = {
    {"font", "Font:", fonts::kAppFontChoices, fonts::kAppFontChoiceCount, kLauncherFontInitial, nullptr, 0, true},
    {"spacing", "Spacing:", kSpacingChoices, 2, static_cast<uint8_t>(LabelSpacing::Normal)},
};

// The launcher's apps, A to Z: their labels and their keys in the
// launcher's categories.
const std::vector<LauncherApp> kLauncherApps = [] {
  std::vector<LauncherApp> v;
  for (AppId id : kApps) v.push_back({id, appName(id), appKey(id), appTitle(id)});
  return v;
}();
// The launcher's categories as they start (owner agreed, 2026-12-01):
// Main for the apps opened most, Utilities for the small tools, System
// for Preferences. An app a later build adds is filed by its seed too, on
// a device whose categories were seeded before it: in the category of
// that name if there is one, else Unfiled (store/categories.h). Fonts
// came so, on 2026-12-01.
const std::vector<std::string> kLauncherSeeds = {"Main", "System", "Utilities"};
const std::vector<std::pair<std::string, std::string>> kLauncherMemberSeeds = {
    {"calc", "Utilities"}, {"clock", "Utilities"}, {"fonts", "Utilities"}, {"memos", "Main"},
    {"prefs", "System"},   {"reader", "Main"},     {"datebook", "Main"},     {"sync", "Main"},       {"tasks", "Main"},
    {"timer", "Utilities"}, {"drive", "System"},    {"files", "System"},   {"browser", "Main"},
};

// The apps with preferences of their own (app_prefs.h), then the apps'
// state.
// New apps go at the end, so an app's place (its bit in
// takeAppPrefsChanged()) stays the same.
const AppPrefsSpec* const kAppPrefsSpecs[] = {&kMemosPrefs, &kMemosState, &kPrefsState, &kTasksPrefs, &kTasksState,
                                              &kCalcState, &kTimerState, &kLauncherState, &kFontsState,
                                              &kSyncState, &kLauncherPrefs, &kReaderPrefs, &kReaderState,
                                              &kDatebookPrefs, &kDatebookState, &kCardState, &kBrowserPrefs,
                                              &kBrowserState};
constexpr int kAppPrefsSpecCount = sizeof(kAppPrefsSpecs) / sizeof(kAppPrefsSpecs[0]);

// An app's Preferences dialog: a 56 px title row, picker rows 72 px
// apart from 96 px down, and OK and Cancel along its foot, standing where
// every dialog does (App::dialogPlace()).
constexpr int kAppPrefsFirstRow = 96, kAppPrefsRowPitch = 72;
constexpr int kAppPrefsLabelRight = 176;  // from the dialog's left
constexpr int kAppPrefsLabelLeft = 16;    // the least room left of the widest label
constexpr int kAppPrefsCompactFirstRow = 72, kAppPrefsCompactPitch = 46;

// The Delete and Restart alerts (kConfirm): app_layout.h.

// Preferences. Every panel but Buttons is a stacked form laid out by
// App::formTop() and the sizes beside it (docs/layout.md, "Preferences'
// form"): each label over its control, both from the left margin, each
// size Classic's scaled by the line; a group (the Display panel's Black
// border) has a heading with a 2 px rule under it, as the Buttons panel's
// groups do. kFormRowGap is the room after a stacked row's box and
// kFormLineH a one-line row's height, Classic's: 14 and 52 until the owner
// asked, 2026-12-09, for "more space between form nodes". They are as large
// as they can be with General still one page upright at Classic's line.
constexpr int kFormRowGap = 22, kFormLineH = 60;
constexpr const char* kDeveloperModeLabel = "Dev Mode";
constexpr const char* kLightLabel = "Light";
// General's clock, beside Set Time's field: off is the 12-hour clock.
constexpr const char* kClockWords[2] = {"12-hr", "24-hr"};
constexpr const char* kLightRowLabels[2] = {"Brightness:", "Warmth:"};
constexpr const char* kBorderHeading = "Black border";
// Display's Appearance: off is Light.
constexpr const char* kAppearanceLabel = "Appearance";
// Display's Sleep screen: what the panel shows while the device sleeps. No
// colon, as Appearance's line has none.
constexpr const char* kSleepScreenLabel = "Sleep screen";
constexpr const char* kAppearanceWords[2] = {"Light", "Dark"};
constexpr const char* kBorderRowLabels[kEdgeCount] = {"Top:", "Bottom:", "Left:", "Right:"};
const char* borderValue(const Border& b, int e) { return kBorderWidthNames[std::max(0, borderChoice(b.px[e]))]; }
constexpr const char* kLowercaseLabel = "Show lowercase letters:";
constexpr const char* kWifiLabel = "Wi-Fi";
// How far left of a toggle its first word's target reaches.
constexpr int kToggleSlack = 16;
// A panel's buttons in its lower left, as a memo's Done and Details are:
// Done, 130 px at Classic's line, and the Buttons and Text panels' Default
// beside it, 150 px (LineLayout::buttonW()).
constexpr int kPrefsDoneW = 130, kPrefsDefaultW = 150;
// A panel shows through a window from the title row (its foot, the
// layout's titleH()) to 8 px above its Done, scrolled when it is taller
// (above the keyboard, turned).
// The Storage panel, in two parts, a page each, on the form's rows. The
// card: its four rows (Card, Format, Size, Free), the last Test card's
// three (Last test, Write, Read), and Test card beside Eject (Use card when
// no card is in use). Under a rule, the store: each app's records, the
// card copy, the internal flash's use and the newest snapshot, then Import
// and Restore, and Restart. With the keyboard open, the panel scrolls
// through its window as the others do.
constexpr int kTestCardW = 170, kEjectW = 150;
constexpr int kStoreAppRows = 3;  // apps with records shown: Memos, Tasks and Datebook's events
// The store's page, with the keyboard closed, shows the panel from its
// first row as the card's page shows its own (App::prefsShift()).
// Under the store's rows: Import and Restore, then Restart.
constexpr int kImportW = 150, kRestoreW = 160, kRestartW = 150;
// Restore's list of snapshots: rows as the memo list's.
constexpr int kSnapshotNumberRight = 92;
constexpr int kSnapshotDateLeft = 116;
constexpr int kSnapshotCountInset = 40;  // from the area's right edge
constexpr int kSnapshotsCancelW = 150;
// Import's and Restore's alert while they work: no button.
constexpr Rect kBusy = {8, 330, 464, 220};
// Import's and Restore's questions: a taller alert than Delete's, with
// Restore's settings checkbox above its buttons.
constexpr Rect kQuestion = {8, 190, 464, 440};
constexpr int kQuestionTextTop = 282;
constexpr Rect kQuestionCheck = {32, 470, 40, 40};
constexpr Rect kQuestionCheckRow = {24, 462, 432, 56};

// Set Time and Set Date dialogs share a frame (kDialog, app_layout.h),
// spinners and buttons (kOk, kCancel).
constexpr Rect kSpinUp = {376, 382, 72, 66};
constexpr Rect kSpinDown = {376, 456, 72, 66};
// The design's boxes are 120 and 160 px wide for "9" and "41"; at 120 px,
// "10" and "00" need a little more, so the hour grows leftward from the
// colon and the minute box is 172 px.
constexpr Rect kHourBox = {20, 382, 138, 140};  // hit area; drawn to fit the hour
constexpr Rect kMinuteBox = {198, 382, 164, 140};
constexpr Rect kAm = {40, 548, 110, 54};
constexpr Rect kPm = {150, 548, 110, 54};
constexpr Rect kDateBoxes[3] = {{24, 400, 96, 104}, {128, 400, 104, 104}, {240, 400, 124, 104}};

// The alert box (About, Battery low, a store that is not available).
constexpr Rect kAlert = {8, 360, 464, 352};
constexpr int kAlertDoneW = 140;

// Menus.
// The launcher's App menu: Category…, which files each app under one of
// the launcher's categories. Delete… and Info… went with the placeholder
// apps (2026-12-01): there is nothing to delete, and About gives the
// version.
constexpr const char* kLauncherApp[] = {"Category…"};
// Options: the Preferences app, the launcher's own Display Options (a
// dialog, so an ellipsis), and About, as Palm's launcher had them.
constexpr const char* kLauncherOptions[] = {"Preferences", "Display Options…", "About"};
constexpr chrome::Menu kLauncherMenus[] = {{"App", kLauncherApp, 1}, {"Options", kLauncherOptions, 3}};
constexpr const char* kMemosRecord[] = {"New Memo", "Delete Memo…"};
// No Edit menu (Undo, Cut, Copy, Paste) until the organizer has a
// clipboard: every item it held opened "Not implemented" (2026-12-01).
// Memos' own Preferences dialog (app_prefs.h). An ellipsis, since it opens
// a dialog; the launcher's Preferences opens the Preferences app.
constexpr const char* kMemosOptions[] = {"Preferences…", "About"};
// The list's Record menu has only New Memo; a memo's adds Delete Memo….
constexpr chrome::Menu kMemosMenus[] = {{"Record", kMemosRecord, 1}, {"Options", kMemosOptions, 2}};
constexpr chrome::Menu kMemoViewMenus[] = {{"Record", kMemosRecord, 2}, {"Options", kMemosOptions, 2}};
// Tasks (design page "Tasks", row 5): Delete Task… acts on the task last
// tapped, so it is offered once there is one; the note's Record menu
// deletes the note.
constexpr const char* kTasksRecord[] = {"New Task", "Delete Task…", "Purge…"};
constexpr const char* kTasksRecordNoTask[] = {"New Task", "Purge…"};
constexpr const char* kNoteRecord[] = {"New Task", "Delete Note…"};
constexpr chrome::Menu kTasksMenus[] = {{"Record", kTasksRecord, 3}, {"Options", kMemosOptions, 2}};
constexpr chrome::Menu kTasksMenusNoTask[] = {{"Record", kTasksRecordNoTask, 2}, {"Options", kMemosOptions, 2}};
constexpr chrome::Menu kNoteMenus[] = {{"Record", kNoteRecord, 2}, {"Options", kMemosOptions, 2}};
constexpr const char* kTaskPriorityNames[kTaskPriorities] = {"1", "2", "3", "4", "5"};
constexpr const char* kTaskDueNames[5] = {"Today", "Tomorrow", "One week later", "No date", "Choose date…"};
// Preferences' index (prefs_index.h): its sections, and each panel by its
// number (App::PrefsPanel, which the sleep record stores) with its
// section. The index and the panel picker list them section by section,
// alphabetical in each: Device (Display, General, Light, Storage, Wi-Fi),
// then Personal (Buttons, Keyboard, Text). Device is the device itself,
// Personal how it is used, as Palm grouped its own; Display, the screen's
// black border, sits with Light, the screen's other panel.
constexpr const char* kPrefsSections[] = {"Device", "Personal"};
constexpr PrefsEntry kPrefsEntries[] = {
    {"General", 0, 0}, {"Buttons", 1, 1}, {"Text", 1, 2}, {"Storage", 0, 3}, {"Keyboard", 1, 4}, {"Light", 0, 5},
    {"Wi-Fi", 0, 6}, {"Display", 0, 7}, {"Floating Bar", 1, 8},
};
constexpr PrefsCatalog kPrefsCatalog = {kPrefsSections, 2, kPrefsEntries, 9};
// The log's names for the panels, by number.
constexpr const char* kPrefsPanelLogNames[] = {"general", "buttons", "text",  "storage",     "keyboard",
                                               "light",   "wifi",    "display", "floating_bar"};
// Preferences, Restore's list, Timer and Drive have only About. None has
// preferences of its own, so no Preferences item: one would open somewhere unexpected (design axiom 1).
// The launcher's Options > Preferences opens the Preferences app.
constexpr const char* kAppOptions[] = {"About"};
// Calc (docs/calc.md): no Edit menu, since the organizer has no clipboard
// yet.
constexpr const char* kCalcOptions[] = {"Recent Calculations…", "About"};
constexpr chrome::Menu kCalcMenus[] = {{"Options", kCalcOptions, 2}};
// Clock (docs/clock.md): Preferences' own Set Time and Set Date.
constexpr const char* kClockOptions[] = {"Set Time…", "Set Date…", "About"};
constexpr chrome::Menu kClockMenus[] = {{"Options", kClockOptions, 3}};
constexpr chrome::Menu kAppMenus[] = {{"Options", kAppOptions, 1}};
// Fonts (docs/fonts-app.md): the test card of round 2's questions.
constexpr const char* kFontsOptions[] = {"Test Card", "About"};
constexpr chrome::Menu kFontsMenus[] = {{"Options", kFontsOptions, 2}};
// Sync (docs/sync-app.md): the Mac kept can be forgotten, so the next sync
// finds one again (and asks, when several answer).
constexpr const char* kSyncOptions[] = {"Forget This Mac…", "About"};
constexpr chrome::Menu kSyncMenus[] = {{"Options", kSyncOptions, 2}};
// The Reader (docs/reader.md): its Font, and its Preferences…; the
// library and the book's contents from a book.
constexpr const char* kReaderBook[] = {"Library", "Contents"};
constexpr const char* kReaderOptions[] = {"Font…", "Preferences…", "About"};
constexpr chrome::Menu kReaderMenus[] = {{"Book", kReaderBook, 2}, {"Options", kReaderOptions, 3}};
constexpr chrome::Menu kReaderLibraryMenus[] = {{"Options", kReaderOptions, 3}};
// The Browser (docs/browser.md): Go to… from its lists and from a page; on
// a page, Save Page and Add Bookmark, or their undoing. Instapaper… from
// its lists (docs/instapaper.md).
constexpr const char* kBrowserListOptions[] = {"Go to…", "Font…", "Preferences…", "Instapaper…", "About"};
constexpr chrome::Menu kBrowserListMenus[] = {{"Options", kBrowserListOptions, 5}};
constexpr const char* kBrowserPage[2][2][4] = {
    {{"Save Page", "Add Bookmark", "Reload", "Go to…"}, {"Save Page", "Remove Bookmark", "Reload", "Go to…"}},
    {{"Remove from Saved", "Add Bookmark", "Reload", "Go to…"},
     {"Remove from Saved", "Remove Bookmark", "Reload", "Go to…"}}};
constexpr chrome::Menu kBrowserPageMenus[2][2][2] = {
    {{{"Page", kBrowserPage[0][0], 4}, {"Options", kReaderOptions, 3}},
     {{"Page", kBrowserPage[0][1], 4}, {"Options", kReaderOptions, 3}}},
    {{{"Page", kBrowserPage[1][0], 4}, {"Options", kReaderOptions, 3}},
     {{"Page", kBrowserPage[1][1], 4}, {"Options", kReaderOptions, 3}}}};
// Files (docs/files.md).
constexpr const char* kFilesShow[] = {"Show Hidden Files"};
constexpr const char* kFilesHide[] = {"Hide Hidden Files"};
constexpr chrome::Menu kFilesShowMenus[] = {{"Options", kFilesShow, 1}};
constexpr chrome::Menu kFilesHideMenus[] = {{"Options", kFilesHide, 1}};
// Datebook (design page "Datebook", row 3c): Delete Event… acts on the
// event last tapped, so it is offered once there is one; the note's
// Record menu deletes the note. Options goes to today or to a date.
constexpr const char* kDatebookRecord[] = {"New Event", "Delete Event…"};
constexpr const char* kDatebookOptions[] = {"Go to Today", "Go to Date…", "Preferences…", "About"};
constexpr const char* kEventNoteRecord[] = {"New Event", "Delete Note…"};
constexpr chrome::Menu kDatebookMenus[] = {{"Record", kDatebookRecord, 2}, {"Options", kDatebookOptions, 4}};
constexpr chrome::Menu kDatebookMenusNoEvent[] = {{"Record", kDatebookRecord, 1}, {"Options", kDatebookOptions, 4}};
constexpr chrome::Menu kEventNoteMenus[] = {{"Record", kEventNoteRecord, 2}, {"Options", kMemosOptions, 2}};

// Popup choices.
constexpr const char* kYesNo[] = {"Yes", "No"};
constexpr const char* kAutoSleepNames[kAutoSleepChoiceCount] = {"1 minute", "2 minutes", "5 minutes",
                                                                "10 minutes", "Never"};
// The action lists' names (Preferences > Buttons and Floating Bar), in
// each list's order, as controlActionName() names them for that kind of
// control.
struct ActionListNames {
  const char* side[kSideButtonActionCount];
  const char* slot[kFloatSlotActionCount];
};
const ActionListNames& actionListNames() {
  static const ActionListNames names = [] {
    ActionListNames n{};
    for (int i = 0; i < kSideButtonActionCount; ++i) n.side[i] = controlActionName(Control::LeftButton, kSideButtonActions[i]);
    for (int i = 0; i < kFloatSlotActionCount; ++i) n.slot[i] = controlActionName(Control::FloatSlot1, kFloatSlotActions[i]);
    return n;
  }();
  return names;
}
// The Light panel's choices.
constexpr const char* kLightBrightnessNames[kLightSteps] = {"1", "2", "3", "4", "5"};
constexpr const char* kLightWarmthNames[kLightSteps] = {"Coolest", "Cool", "Neutral", "Warm", "Warmest"};
constexpr const char* kOrientationNames[kOrientationCount] = {orientationName(Orientation::Upright),
                                                              orientationName(Orientation::RightEdgeUp),
                                                              orientationName(Orientation::RightEdgeDown)};
constexpr const char* kKeyboardLayoutNames[kKeyboardLayoutCount] = {"QWERTY", "Alphabetical"};

// The sleep screen's date: "Sunday, 29 November 2026".
constexpr const char* kWeekdays[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
constexpr const char* kMonths[12] = {"January", "February", "March",     "April",   "May",      "June",
                                     "July",    "August",   "September", "October", "November", "December"};

constexpr const char* kOverlayNames[] = {"none",          "menu",           "popup",          "set_time",
                                         "set_date",      "alert",          "confirm_delete", "confirm_restart",
                                         "busy",          "confirm_import", "confirm_restore", "app_prefs",
                                         "task_details",  "confirm_purge",  "edit_categories", "name_category",
                                         "category_question", "memo_details",  "calc_tape",  "timer_done",
                                         "app_category",  "wifi_text",      "confirm_forget_mac", "event_details",
                                         "event_time",    "confirm_mac_restore", "file_details", "reader_font",
                                         "floating_bar",  "web_address",    "instapaper",     "instapaper_token",
                                         "instapaper_unavailable"};

// "2026-11-29T09:41:00", or "none".
void isoTime(bool valid, int64_t seconds, char* out, size_t len) {
  if (!valid) {
    std::snprintf(out, len, "none");
    return;
  }
  const DateTime t = fromSeconds(seconds);
  std::snprintf(out, len, "%04d-%02d-%02dT%02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

// The memo's first line, cut with an ellipsis to fit `width`.
std::string titleLine(const Font& f, const std::string& text, int width) {
  std::string line = text.substr(0, text.find('\n'));
  if (Surface::textWidth(f, line.c_str()) <= width) return line;
  while (!line.empty() && Surface::textWidth(f, (line + "…").c_str()) > width) dropLastCharacter(line);
  while (!line.empty() && line.back() == ' ') line.pop_back();
  return line + "…";
}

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

// "1 memo", "3 memos": the app's noun for `n` records when `app` names the
// one app concerned (or the store has one app), else "records".
std::string recordsWord(const store::Backups& b, int n, int app = -1) {
  if (app < 0 && b.apps() == 1) app = 0;
  if (app < 0) return n == 1 ? "record" : "records";
  return n == 1 ? b.rules(app).one : b.rules(app).many;
}

// The one app an Import's plans concern (files changed, added or skipped
// in its folder), or -1 for none or more than one.
int importApp(const store::Backups& b) {
  int app = -1;
  for (size_t i = 0; i < b.plans().size(); ++i) {
    const store::ImportPlan& p = b.plans()[i];
    if (p.changed + p.added + static_cast<int>(p.skipped.size()) == 0) continue;
    if (app >= 0) return -1;
    app = static_cast<int>(i);
  }
  return app;
}

// The one app whose records a snapshot holds, or -1 for none or more than
// one.
int snapshotApp(const store::Backups& b, const store::SnapshotInfo& info) {
  int app = -1;
  for (int i = 0; i < b.apps(); ++i) {
    bool holds = false;
    for (const auto& a : info.apps) holds = holds || (a.name == b.appName(i) && a.records > 0);
    if (!holds) continue;
    if (app >= 0) return -1;
    app = i;
  }
  return app;
}

// What Import or Restore did with category names the device did not
// know: "New category: Garden." "2 filed Unfiled: no room." or "".
std::string categoriesSummary(const store::Backups::Outcome& o) {
  std::string out;
  if (o.categoriesMade.size() == 1) out += "New category: " + o.categoriesMade[0] + ".";
  if (o.categoriesMade.size() > 1) out += std::to_string(o.categoriesMade.size()) + " new categories.";
  if (o.categoriesUnfiled > 0)
    out += std::string(out.empty() ? "" : " ") + std::to_string(o.categoriesUnfiled) + " filed Unfiled: no room.";
  return out;
}

// "Skipped 3: 2 too large, 1 not text." or "".
std::string skippedSummary(const std::vector<std::pair<std::string, store::Skip>>& skipped) {
  if (skipped.empty()) return "";
  std::string out = "Skipped " + std::to_string(skipped.size()) + ":";
  int kinds = 0;
  for (int k = 0; k < store::kSkipKinds; ++k)
    for (const auto& sk : skipped)
      if (static_cast<int>(sk.second) == k) {
        ++kinds;
        break;
      }
  bool first = true;
  for (int k = 0; k < store::kSkipKinds; ++k) {
    int n = 0;
    for (const auto& sk : skipped) n += static_cast<int>(sk.second) == k ? 1 : 0;
    if (!n) continue;
    out += first ? " " : ", ";
    if (kinds > 1) out += std::to_string(n) + " ";
    out += store::skipWords(static_cast<store::Skip>(k));
    first = false;
  }
  return out + ".";
}

// The one app that holds records now, or -1.
int storeApp(const store::Backups& b) {
  int app = -1;
  for (int i = 0; i < b.apps(); ++i) {
    if (b.collectionCount(i) == 0) continue;
    if (app >= 0) return -1;
    app = i;
  }
  return app;
}

std::string importQuestion(const store::Backups& b) {
  const int changed = b.importChanged(), added = b.importAdded();
  const std::string noun = recordsWord(b, changed + added, importApp(b));
  std::string q = "Import ";
  if (changed && added) {
    q += std::to_string(changed) + " changed and " + std::to_string(added) + " new " + noun + "?";
  } else if (changed) {
    q += std::to_string(changed) + " changed " + noun + "?";
  } else {
    q += std::to_string(added) + " new " + noun + "?";
  }
  q += " A snapshot is taken first.";
  const int skipped = b.importSkipped();
  if (skipped) q += " " + std::to_string(skipped) + (skipped == 1 ? " file is" : " files are") + " skipped.";
  return q;
}

std::string snapshotName(const store::SnapshotInfo& info) {
  char buf[48];
  std::snprintf(buf, sizeof(buf), "%04u", static_cast<unsigned>(info.number));
  return buf;
}

std::string restoreQuestion(const store::Backups& b, int index) {
  if (index < 0 || index >= static_cast<int>(b.snapshots().size())) return "";
  const store::SnapshotInfo& info = b.snapshots()[static_cast<size_t>(index)];
  std::string q = "Restore snapshot " + snapshotName(info);
  if (info.taken != store::kNoTime) {
    char date[16];
    formatDate(fromSeconds(info.taken), date, sizeof(date));
    q += std::string(" of ") + date;
  }
  // The app the restore changes, when only one has records, here or in
  // the snapshot.
  int app = snapshotApp(b, info);
  for (int i = 0; i < b.apps() && app >= 0; ++i)
    if (i != app && b.collectionCount(i) > 0) app = -1;
  const std::string many = recordsWord(b, 2, app);
  std::string cap = many;
  if (!cap.empty() && cap[0] >= 'a' && cap[0] <= 'z') cap[0] = static_cast<char>(cap[0] - 'a' + 'A');
  q += "? " + cap + " not in it are removed; a snapshot taken first keeps them.";
  return q;
}

}  // namespace

int labelTracking(LabelSpacing spacing) { return spacing == LabelSpacing::Wide ? 1 : 0; }

void drawLauncherCell(Surface& s, AppId id, int cx, int cy, const Font& f, int tr, int cellW, const char* label,
                      bool icon) {
  // The icons are drawn for a kCellW cell: centered in a wider one.
  if (icon) drawAppIcon(s, id, cx + (cellW - kCellW) / 2, cy);
  const char* name = label ? label : appName(id);
  if (Surface::textWidth(f, name, tr) <= cellW - 6 || !std::strchr(name, ' ')) {
    s.textCentered(f, cx, cellW, cy + 90, name, kBlack, tr);
    return;
  }
  char first[24];
  const char* sp = std::strrchr(name, ' ');
  std::snprintf(first, sizeof(first), "%.*s", static_cast<int>(sp - name), name);
  s.textCentered(f, cx, cellW, cy + 90, first, kBlack, tr);
  s.textCentered(f, cx, cellW, cy + 90 + f.lineHeight, sp + 1, kBlack, tr);
}

Refresh moreRefresh(Refresh a, Refresh b) { return static_cast<uint8_t>(a) >= static_cast<uint8_t>(b) ? a : b; }

const char* refreshName(Refresh r) {
  switch (r) {
    case Refresh::None:
      return "none";
    case Refresh::CursorLine:
      return "line";
    case Refresh::Fast:
      return "fast";
    case Refresh::Full:
      return "full";
  }
  return "?";
}

App::App(const Settings& settings, uint32_t nowMs, LogFn log, const char* buildId, store::Collection* store,
         Storage* storage, RecordStore* legacyMemos, store::Collection* tasks, store::Collection* categories,
         store::Collection* events, store::Collection* cardStates)
    : settings_(settings),
      log_(log),
      buildId_(buildId),
      nowMs_(nowMs),
      clockBase_(settings.clockSeconds),
      clockBaseMs_(nowMs),
      appPrefs_(organizerAppPrefs()),
      storage_(storage),
      book_(store, legacyMemos, log),
      tasks_(tasks),
      cats_(categories, log),
      events_(events),
      cardStates_(cardStates) {
  // The default font is the screens' from the first draw.
  fonts::useFamily(settings_.fontFamily);
  memosPrefs_ = appPrefs_.find(kMemosPrefs.app);
  memosState_ = appPrefs_.find(kMemosState.app, AppPrefsKind::Unsaved);
  prefsState_ = appPrefs_.find(kPrefsState.app, AppPrefsKind::Unsaved);
  tasksPrefs_ = appPrefs_.find(kTasksPrefs.app);
  tasksState_ = appPrefs_.find(kTasksState.app, AppPrefsKind::Unsaved);
  calcState_ = appPrefs_.find(kCalcState.app, AppPrefsKind::Unsaved);
  timerState_ = appPrefs_.find(kTimerState.app, AppPrefsKind::Unsaved);
  launcherState_ = appPrefs_.find(kLauncherState.app, AppPrefsKind::Unsaved);
  launcherPrefs_ = appPrefs_.find(kLauncherPrefs.app);
  // An older record's Wide spacing is the launcher's now, at once; it is
  // kept for setAppPrefs, which replaces the preferences with those stored.
  movedSpacing_ = moveOldSpacing(settings_, appPrefs_, "boot");
  if (movedSpacing_) settingsChanged_ = true;
  fontsState_ = appPrefs_.find(kFontsState.app, AppPrefsKind::Unsaved);
  syncState_ = appPrefs_.find(kSyncState.app, AppPrefsKind::Unsaved);
  readerPrefs_ = appPrefs_.find(kReaderPrefs.app);
  readerState_ = appPrefs_.find(kReaderState.app, AppPrefsKind::Unsaved);
  datebookPrefs_ = appPrefs_.find(kDatebookPrefs.app);
  datebookState_ = appPrefs_.find(kDatebookState.app, AppPrefsKind::Unsaved);
  cardState_ = appPrefs_.find(kCardState.app, AppPrefsKind::Unsaved);
  browserPrefs_ = appPrefs_.find(kBrowserPrefs.app);
  browserState_ = appPrefs_.find(kBrowserState.app, AppPrefsKind::Unsaved);
  setPrefsCatalog(kPrefsCatalog);
  launcherApps_ = ownApps_ = &kLauncherApps;
  // Categories first: the collections' card forms name each record's
  // category on the card (store/categories.h).
  cats_.add("memos");
  cats_.add("tasks");
  cats_.add("launcher", kLauncherSeeds, "app-", kLauncherMemberSeeds);
  catsStoreOk_ = cats_.load().usable || !categories;
  formMemos_ = store;
  formTasks_ = tasks;
  if (store) store->setCardForm(cats_.form(kCatMemos));
  if (tasks) tasks->setCardForm(cats_.form(kCatTasks));
  book_.setOrder(memoSort());
  const MemoBook::LoadReport r = book_.load();
  storeOk_ = r.storeOk || !store;
  this->log("ui: memos loaded=%d damaged=%d seeded=%d store=%s count=%d", r.loaded, r.damaged, r.seeded ? 1 : 0,
      store ? (r.storeOk ? "ok" : "unavailable") : "memory", book_.count());
  const TaskBook::LoadReport tr = tasks_.load();
  tasksStoreOk_ = tr.storeOk || !tasks;
  this->log("ui: tasks loaded=%d damaged=%d store=%s", tr.loaded, tr.damaged,
            tasks ? (tr.storeOk ? "ok" : "unavailable") : "memory");
  const EventBook::LoadReport er = events_.load();
  eventsStoreOk_ = er.storeOk || !events;
  this->log("ui: events loaded=%d damaged=%d undated=%d store=%s", er.loaded, er.damaged, er.undated,
            events ? (er.storeOk ? "ok" : "unavailable") : "memory");
  const store::LoadReport cr = cardStates_.load();
  this->log("ui: card states loaded=%d damaged=%d store=%s", cr.records, cr.damaged,
            cardStates ? (cr.usable ? "ok" : "unavailable") : "memory");
  // The data partition did not mount and the firmware left it as it was
  // (src/storage/data_mount.h). Memos then live in memory until a restart.
  if (storage_ && storage_->internalUnreadable()) openAlert("Storage", "Storage can't be read.", "Nothing was erased.");
  // How the screen is held, from the start: the simulator reads this line
  // to save its screens as the reader sees them (docs/simulator.md).
  this->log("ui: orientation=%s why=boot", orientationLogName(orientation()));
}

App::~App() {
  if (formMemos_ && formMemos_->cardForm() == cats_.form(kCatMemos)) formMemos_->setCardForm(nullptr);
  if (formTasks_ && formTasks_->cardForm() == cats_.form(kCatTasks)) formTasks_->setCardForm(nullptr);
}

void App::log(const char* fmt, ...) const {
  if (!log_) return;
  char buf[224];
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

const AppPrefsSpec kLauncherPrefs = {"launcher", "Display Options", 1, kLauncherPrefList, kLauncherPrefCount};

AppPrefs organizerAppPrefs() { return AppPrefs(kAppPrefsSpecs, kAppPrefsSpecCount); }

const PrefsCatalog& organizerPrefsCatalog() { return kPrefsCatalog; }

const std::vector<LauncherApp>& organizerLauncherApps() { return kLauncherApps; }

void App::setLauncherApps(const std::vector<LauncherApp>& apps) {
  ownApps_ = &apps;
  mergeLauncherApps();
  launcherPage_ = 0;
}

void App::setPrefsCatalog(const PrefsCatalog& c) {
  prefsCatalog_ = &c;
  prefsPickerItems_.clear();
  prefsPickerPanels_.clear();
  for (int i : prefsIndexOrder(c)) {
    prefsPickerItems_.push_back(c.entries[i].name);
    prefsPickerPanels_.push_back(c.entries[i].panel);
  }
  prefsPage_ = 0;
}

const char* App::prefsPanelName(PrefsPanel p) const {
  for (int i = 0; i < prefsCatalog_->count; ++i)
    if (prefsCatalog_->entries[i].panel == static_cast<int>(p)) return prefsCatalog_->entries[i].name;
  return kPrefsEntries[static_cast<int>(p)].name;
}

PrefsIndexLayout App::prefsIndexLayout() const {
  // Two names to a line upright, three turned, beside the strip too.
  return layoutPrefsIndex(*prefsCatalog_, area().w, turned(orientation()) ? 3 : 2, layout().titleH(), contentBottom(),
                          layout());
}

int App::prefsIndexFirstLine() const {
  const PrefsIndexLayout l = prefsIndexLayout();
  return l.pageStarts[static_cast<size_t>(std::min(prefsPage_, l.pages() - 1))];
}

void App::showPrefsIndexLine(int line) { prefsPage_ = prefsIndexLayout().pageOfLine(line); }

// Done and Default, a row of lower-left buttons from the panel's left.
Rect App::prefsDoneButton() const {
  static constexpr int kW[2] = {kPrefsDoneW, kPrefsDefaultW};
  static constexpr const char* kLabels[2] = {"Done", "Default"};
  return lowerLeftRow(0, kW, kLabels, prefsDx());
}
Rect App::prefsDefaultButton() const {
  static constexpr int kW[2] = {kPrefsDoneW, kPrefsDefaultW};
  static constexpr const char* kLabels[2] = {"Done", "Default"};
  return lowerLeftRow(1, kW, kLabels, prefsDx());
}

Refresh App::openPrefsPanel(int panel, const char* from) {
  if (panel < 0 || panel >= kPrefsPanelCount) return Refresh::None;
  prefsPanel_ = static_cast<PrefsPanel>(panel);
  prefsIndex_ = false;
  prefsPage_ = 0;
  log("ui: prefs panel=%s from=%s", kPrefsPanelLogNames[panel], from);
  return Refresh::Fast;
}

Refresh App::prefsDone() {
  prefsIndex_ = true;
  prefsPage_ = 0;
  log("ui: prefs done panel=%s", kPrefsPanelLogNames[static_cast<int>(prefsPanel_)]);
  return Refresh::Fast;
}

void App::setAppPrefs(const AppPrefs& p) {
  // As loaded: nothing to save, unless an older settings record's spacing
  // moved into the launcher's preferences.
  AppPrefs loaded = p;
  if (movedSpacing_ && launcherPrefs_ >= 0 && loaded.apps() == appPrefs_.apps())
    loaded.set(launcherPrefs_, kLauncherPrefSpacing, static_cast<uint32_t>(LabelSpacing::Wide));
  changeAppPrefs(loaded, "boot");
  appPrefsChanged_ = movedSpacing_ && launcherPrefs_ >= 0 ? 1u << launcherPrefs_ : 0;
  movedSpacing_ = false;
  // The timer runs wherever the person is: it is taken up at once.
  loadTimerState();
  loadSyncState();
  // The category the launcher showed.
  loadLauncherState();
}

uint32_t App::takeAppPrefsChanged() {
  const uint32_t c = appPrefsChanged_;
  appPrefsChanged_ = 0;
  return c;
}

std::string App::settingsFileText() const { return settingsText(settings_) + appPrefsText(appPrefs_); }

FontFamily App::memosFont() const {
  const uint32_t choice = memosPrefs_ < 0 ? fonts::kAppFontSystem : appPrefs_.get(memosPrefs_, kMemosPrefFont);
  return fonts::appFont(choice, settings_.fontFamily);
}

FontFamily App::tasksFont() const { return fonts::appFont(taskPref(kTasksPrefFont), settings_.fontFamily); }

MemoSort App::memoSort() const {
  return memosPrefs_ < 0 ? MemoSort::Created : static_cast<MemoSort>(appPrefs_.get(memosPrefs_, kMemosPrefSortBy));
}

// The editor's and the list's sizes: Tasks' Font in Tasks and a task's
// note, Memos' elsewhere.
MemoType App::memoType() const {
  if (screen_ == Screen::Tasks || screen_ == Screen::TaskNote) return memoTypeIn(tasksFont());
  if (screen_ == Screen::EventNote) return memoTypeIn(datebookFont());
  if (screen_ == Screen::RecordNote) return memoTypeIn(settings_.fontFamily);
  return memoTypeIn(memosFont());
}

size_t App::draftLimit() const {
  if (screen_ == Screen::EventNote) {
    Event e;
    const size_t title = events_.find(evNote_, e) ? e.title.size() + 2 : 2;
    return title >= kEventMaxBytes ? 0 : kEventMaxBytes - title;
  }
  if (screen_ != Screen::TaskNote) return kMemoMaxBytes;
  Task t;
  const size_t desc = tasks_.find(noteTask_, t) ? t.description.size() + 2 : 2;
  return desc >= kTaskMaxBytes ? 0 : kTaskMaxBytes - desc;
}

// The Memos list's rows, at Memos' Font whatever screen asks.
int App::memoRowH() const { return memoTypeIn(memosFont()).rowH; }

LineLayout App::layout() const {
  switch (screen_) {
    case Screen::Memos:
    case Screen::MemoView:
      return fonts::lineLayout(memosFont());
    case Screen::Tasks:
    case Screen::TaskNote:
      return fonts::lineLayout(tasksFont());
    case Screen::Prefs:
    case Screen::Snapshots:
    case Screen::Script:
    case Screen::Records:
    case Screen::RecordPage:
    case Screen::RecordEdit:
    case Screen::RecordNote:
      return fonts::lineLayout(settings_.fontFamily);
    case Screen::Launcher:
    case Screen::Files:
      return fonts::lineLayout(settings_.fontFamily);
    case Screen::Reader:
    case Screen::Browser:
      return fonts::lineLayout(readerFont());
    case Screen::Datebook:
    case Screen::EventNote:
      return fonts::lineLayout(datebookFont());
    default:
      return kClassicLayout;
  }
}

FontFamily App::screenFont() const {
  switch (screen_) {
    case Screen::Memos:
    case Screen::MemoView:
      return memosFont();
    case Screen::Tasks:
    case Screen::TaskNote:
      return tasksFont();
    case Screen::Reader:
    case Screen::Browser:
      return readerFont();
    case Screen::Datebook:
    case Screen::EventNote:
      return datebookFont();
    default:
      return settings_.fontFamily;
  }
}

App::UseFont::UseFont(const App& app, FontFamily f, bool backToScreen) : app_(app), backToScreen_(backToScreen) {
  fonts::useFamily(f);
}

App::UseFont::~UseFont() { fonts::useFamily(backToScreen_ ? app_.screenFont() : app_.settings_.fontFamily); }

chrome::TitleRow App::titleRow() const {
  switch (screen_) {
    case Screen::Memos:
    case Screen::MemoView:
      return chrome::titleRow(layout(), fonts::family(memosFont()).bold);
    case Screen::Tasks:
    case Screen::TaskNote:
      return chrome::titleRow(layout(), fonts::family(tasksFont()).bold);
    case Screen::Prefs:
    case Screen::Snapshots:
    case Screen::Script:
    case Screen::Records:
    case Screen::RecordPage:
    case Screen::RecordEdit:
    case Screen::RecordNote:
      return chrome::titleRow(layout(), nullptr);
    case Screen::Launcher:
    case Screen::Files:
      return chrome::titleRow(layout(), nullptr);
    case Screen::Reader:
    case Screen::Browser:
      return chrome::titleRow(layout(), fonts::family(readerFont()).bold);
    case Screen::Datebook:
    case Screen::EventNote:
      return chrome::titleRow(layout(), fonts::family(datebookFont()).bold);
    default:
      return {};
  }
}

// The form. A row with a picker or a framed field is stacked: its label on
// its own line from the left margin, in Bold, its control under it from the
// same margin, `px(4)` between, the control running to 8 px short of the
// scroll bar's place. Such a row is the label's line, that gap, the box and
// kFormRowGap: 115 px at Classic's line (33, 4, 56, 22), 84 at Compact's
// (22, 3, 44, 15). A row that only shows a value is one line, its label from
// the margin and its value at formValueColumn(); so is a two-state
// setting's, its label and its toggle. The next row is kFormLineH under
// either: 60 px at Classic's line, 44 (the touch floor) at Compact's. The
// first row is `px(16)` under the title row. The owner chose stacked forms
// on 2026-12-08 ("let's try stacked forms for prefs. the columns just keeps
// being a pain"), then the same day asked for stacking "specifically for
// picker controls" and values on one line ("Storage for example looks
// pretty rough right now"); until then labels ended in a column at 228
// with their controls beside them.
int App::formLabelH() const { return fonts::kBold.lineHeight + layout().px(4); }
int App::formControlX() const { return layout().px(16); }
int App::formPitch() const { return formLabelH() + layout().tapH(56) + layout().px(kFormRowGap); }
int App::formValueH() const { return layout().tapH(kFormLineH); }
int App::formBlockTop(int stacked, int values) const {
  return layout().titleH() + layout().px(16) + stacked * formPitch() + values * formValueH();
}
int App::formBoxTop(int blockTop) const {
  const LineLayout l = layout();
  return blockTop + formLabelH() + l.px(12) + l.tapPad(56);
}
// Every panel's value labels: the column starts after the widest, so it is
// one place on every panel and does not move with the rows shown.
int App::formValueColumn() const {
  static constexpr const char* kLabels[] = {"Battery:", "Network:",  "Card:",    "Format:",   "Size:",
                                            "Free:",    "Last test:", "Write:",   "Read:",     "Memos:",
                                            "Tasks:",   "Events:",   "Card copy:", "Internal:", "Snapshot:"};
  int w = 0;
  for (const char* label : kLabels) w = std::max(w, Surface::textWidth(fonts::kBold, label));
  return formControlX() + w + layout().px(16);
}
void App::formValueRow(Surface& s, int top, const char* label, const char* value) const {
  s.text(fonts::kBold, formControlX(), top, label, kBlack);
  // A label wider than the column's (an app's name not in the list) pushes
  // its value along rather than under it.
  const int x = std::max(formValueColumn(), formControlX() + Surface::textWidth(fonts::kBold, label) + layout().px(16));
  const int right = formBox(top).right();
  s.text(fonts::kStandard, x, top, fitted(fonts::kStandard, value, std::max(0, right - x)).c_str(), kBlack);
}
// The rows with a toggle.
App::ToggleRow App::toggleRow(Toggle t) const {
  ToggleRow r{};
  switch (t) {
    case Toggle::DeveloperMode: r.top = generalTop(5), r.label = kDeveloperModeLabel; break;
    case Toggle::Light: r.top = lightTop(0), r.label = kLightLabel; break;
    case Toggle::Wifi: r.top = formBlockTop(), r.label = kWifiLabel; break;
    case Toggle::Appearance: r.top = formBlockTop(), r.label = kAppearanceLabel, r.words = kAppearanceWords; break;
    case Toggle::Clock: {
      // Beside Set Time's field, in its height, its right edge the
      // field's would have; tapped from just short of it to the area's
      // right, as the other toggles' words are.
      const Rect box = formBox(generalTop(0));
      const Size c = chrome::toggleSize(layout(), kClockWords);
      r.top = generalTop(0), r.label = nullptr, r.words = kClockWords;
      r.control = {box.right() - c.w, box.y + (box.h - c.h) / 2, c.w, c.h};
      const int from = r.control.x - kToggleSlack;
      r.band = {from, box.y, formW() - from, box.h};
      return r;
    }
  }
  const Font& f = fonts::kBold;
  const Size c = chrome::toggleSize(layout(), r.words);
  // The control's middle is the label's capitals'.
  const Glyph* cap = findGlyph(f, 'H');
  const int middle = r.top + (cap ? f.ascent + cap->top + cap->h / 2 : f.lineHeight / 2);
  r.control = {formBox(r.top).right() - c.w, middle - c.h / 2, c.w, c.h};
  r.band = {0, r.top + f.lineHeight / 2 - formValueH() / 2, formW(), formValueH()};
  return r;
}
Rect App::ToggleRow::word(int i) const {
  const int middle = control.x + control.w / 2;
  const int from = i == 0 ? control.x - kToggleSlack : middle, to = i == 0 ? middle : band.right();
  return {from, band.y, to - from, band.h};
}
int App::ToggleRow::wordAt(int x) const { return x < word(0).x ? -1 : x < word(1).x ? 0 : 1; }
bool App::toggleOn(Toggle t) const {
  switch (t) {
    case Toggle::DeveloperMode: return settings_.developerMode;
    case Toggle::Light: return settings_.lightOn;
    case Toggle::Wifi: return wifiOn();
    case Toggle::Clock: return settings_.timeFormat == TimeFormat::TwentyFourHour;
    case Toggle::Appearance: return dark();
  }
  return false;
}
void App::drawToggle(Surface& s, Toggle t) const {
  const ToggleRow r = toggleRow(t);
  if (r.label) s.text(fonts::kBold, formControlX(), r.top, r.label, kBlack);
  chrome::toggle(s, r.control, toggleOn(t) ? 1 : 0, r.words);
}
// Display: Appearance's line, then the Black border group, its heading and
// a row for each edge.
int App::sleepScreenTop() const { return formBlockTop(0, 1); }
// A picker on its label's line, as Appearance's toggle is on its own: the
// toggle's left edge, or further left for the widest choice, to the
// form's right.
Rect App::sleepScreenBox() const {
  const LineLayout l = layout();
  const int top = sleepScreenTop();
  int widest = 0;
  for (const char* n : kSleepScreenNames) widest = std::max(widest, Surface::textWidth(fonts::kStandard, n));
  const int right = formBox(top).right();
  const int x = std::min(toggleRow(Toggle::Appearance).control.x, right - (16 + widest + 16 + l.px(16) + 16));
  return chrome::fieldRect(x, top, right - x, l);
}
int App::borderRowTop(int e) const { return formBoxTop(formBlockTop(e, 2)) + formHeadingH(); }
// A row's label, on its own line above the row's box.
void App::formRowLabel(Surface& s, int top, const char* label) const {
  if (!*label) return;
  s.text(fonts::kBold, layout().px(16), formBox(top).y - layout().px(4) - fonts::kBold.lineHeight, label, kBlack);
}
Rect App::prefsControlAt(int i) const {
  if (screen_ != Screen::Prefs || prefsIndex_) return {};
  Rect r{};
  switch (prefsPanel_) {
    case PrefsPanel::Count:
      break;
    case PrefsPanel::General: {
      if (i >= 0 && i < 4) r = i == 0 ? setTimeBox() : formBox(generalTop(i));
      if (i == 4) r = toggleRow(Toggle::DeveloperMode).band;
      if (i == 5) r = toggleRow(Toggle::Clock).band;
      break;
    }
    case PrefsPanel::Text:
      if (i >= 0 && i < kTextOptionCount) r = formBox(formTop(i));
      break;
    case PrefsPanel::Light:
      if (i == 0) r = toggleRow(Toggle::Light).band;
      if (i == 1 || i == 2) r = formBox(lightTop(i));
      break;
    case PrefsPanel::Keyboard:
      if (i >= 0 && i < 2) r = formBox(formTop(i));
      break;
    case PrefsPanel::Display:
      if (i >= 0 && i < kEdgeCount) r = formBox(borderRowTop(i));
      if (i == kEdgeCount) r = toggleRow(Toggle::Appearance).band;
      if (i == kEdgeCount + 1) r = sleepScreenBox();
      break;
    case PrefsPanel::Storage:
      if (i == 0 || i == 1) r = storageButton(i);
      if (i >= 2 && i < 5) r = storeButton(i - 2);
      break;
    case PrefsPanel::Wifi:
      if (i == 0) r = toggleRow(Toggle::Wifi).band;
      if (i >= 1 && i < 4) r = wifiButton(i - 1);
      if (i >= 4 && wifiOn() && i - 4 < static_cast<int>(wifi_->state().networks.size())) r = wifiRow(i - 4);
      break;
    case PrefsPanel::Buttons:
    case PrefsPanel::FloatingBar:
      break;
  }
  if (r.w == 0) return r;
  return {r.x + prefsDx(), r.y - prefsShift(), r.w, r.h};
}

// The open panel's toggle when its control `i` is one.
bool App::prefsToggle(int i, ToggleRow& row) const {
  if (screen_ != Screen::Prefs || prefsIndex_) return false;
  if (prefsPanel_ == PrefsPanel::General && i == 4) return row = toggleRow(Toggle::DeveloperMode), true;
  if (prefsPanel_ == PrefsPanel::General && i == 5) return row = toggleRow(Toggle::Clock), true;
  if (prefsPanel_ == PrefsPanel::Light && i == 0) return row = toggleRow(Toggle::Light), true;
  if (prefsPanel_ == PrefsPanel::Wifi && i == 0) return row = toggleRow(Toggle::Wifi), true;
  if (prefsPanel_ == PrefsPanel::Display && i == kEdgeCount) return row = toggleRow(Toggle::Appearance), true;
  return false;
}
Rect App::prefsToggleWordAt(int i, int w) const {
  ToggleRow row;
  if (!prefsToggle(i, row)) return {};
  const Rect r = row.word(w);
  return {r.x, r.y - prefsShift(), r.w, r.h};
}
Rect App::prefsToggleAt(int i) const {
  ToggleRow row;
  if (!prefsToggle(i, row)) return {};
  return {row.control.x, row.control.y - prefsShift(), row.control.w, row.control.h};
}

int App::formHeadingH() const { return fonts::kBold.lineHeight + layout().px(4) + 2 + layout().px(14); }
Rect App::formBox(int top) const {
  // Controls end 8 px (Classic's) short of the scroll bar's place, which a
  // panel taller than its window shows at the area's right.
  return chrome::fieldRect(formControlX(), top, formW() - chrome::scrollUpArrow().w - layout().px(8) - formControlX(),
                           layout());
}

// General's rows: Set Time, Set Date, Auto-sleep, Orientation (stacked),
// Battery (a value's line), Dev Mode (a toggle's line). The clock's toggle
// shares Set Time's row.
int App::generalTop(int row) const {
  if (row < 4) return formTop(row);
  return formBlockTop(4, row - 4);
}
Rect App::setTimeBox() const {
  const Rect box = formBox(generalTop(0));
  const int right = toggleRow(Toggle::Clock).band.x - std::max(0, layout().px(16) - kToggleSlack);
  return {box.x, box.y, right - box.x, box.h};
}
// The Light panel's: Light (a toggle's line), Brightness, Warmth.
int App::lightTop(int row) const { return row == 0 ? formBlockTop() : formBoxTop(formBlockTop(row - 1, 1)); }

// Storage: values' lines. The card's seven (Write and Read kept for, so
// Test card does not move when a test ends), Test card and Eject on the
// line after; the rule, then the store's rows, Import and Restore, and
// Restart.

Rect App::storageButton(int i) const {
  static constexpr int kW[2] = {kTestCardW, kEjectW};
  static constexpr const char* kLabels[2] = {"Test card", "Use card"};
  const LineLayout l = layout();
  return chrome::rowButton(l, l.px(16), formBlockTop(0, 7), l.tapH(56), kW, kLabels, i);
}

int App::storageRuleY() const { return storageButton(0).bottom() + layout().px(14); }
int App::storeTop() const { return storageRuleY() + 2 + layout().px(14); }
int App::storeStep() const { return formValueH(); }

int App::storeButtonsTop() const {
  Storage::AppRecords apps[kStoreAppRows];
  const int napps = storeAppRows(apps);
  return storeTop() + (napps + 3) * storeStep();
}

Rect App::storeButton(int i) const {
  static constexpr int kW[2] = {kImportW, kRestoreW};
  static constexpr const char* kLabels[2] = {"Import…", "Restore…"};
  static constexpr int kRestart[1] = {kRestartW};
  static constexpr const char* kRestartLabel[1] = {"Restart…"};
  const LineLayout l = layout();
  if (i == 2) return chrome::rowButton(l, l.px(16), storeRestartTop(), l.tapH(56), kRestart, kRestartLabel, 0);
  return chrome::rowButton(l, l.px(16), storeButtonsTop(), l.tapH(56), kW, kLabels, i);
}

// Restart under Import and Restore: a button and 16 px (72 px at Classic's
// line).
int App::storeRestartTop() const { return storeButtonsTop() + layout().tapH(56) + layout().px(16); }

bool App::changeAppPrefs(const AppPrefs& next, const char* why) {
  // Only the organizer's own list of apps (organizerAppPrefs()).
  if (next.apps() != appPrefs_.apps() || next == appPrefs_) return false;
  // Where the screen is, in terms that survive a new layout: the list's
  // first memo, and a memo's first line by its place in the text.
  const int firstMemo = memosPage_ * listRowsPerPage();
  const int firstText = inEditor() ? firstShownOffset() : 0;
  const MemoSort sortWas = memoSort();
  const uint32_t taskSortWas = taskPref(kTasksPrefSortBy);
  for (int a = 0; a < next.apps(); ++a) {
    bool differs = false;
    for (int i = 0; i < next.spec(a).count; ++i) differs = differs || next.get(a, i) != appPrefs_.get(a, i);
    if (differs) appPrefsChanged_ |= 1u << a;
    if (!differs) continue;
    // "ui: app prefs app=memos font=Large sort-by=Title why=ok"
    std::string line = std::string("ui: app prefs app=") + next.spec(a).app;
    for (int i = 0; i < next.spec(a).count; ++i) {
      const AppPref& p = next.spec(a).prefs[i];
      if (p.retired) continue;
      line += std::string(" ") + p.key + "=";
      const std::string v = isNumber(p) ? std::to_string(next.get(a, i)) : std::string(p.choices[next.get(a, i)]);
      line += v.find(' ') == std::string::npos ? v : "\"" + v + "\"";
    }
    log("%s why=%s", line.c_str(), why);
  }
  appPrefs_ = next;
  book_.setOrder(memoSort());
  wrapValid_ = false;
  // A new order starts the list at its top; a new size keeps its first
  // memo on screen.
  memosPage_ = memoSort() != sortWas ? 0 : firstMemo / listRowsPerPage();
  memosPage_ = std::min(memosPage_, std::max(1, (book_.count() + listRowsPerPage() - 1) / listRowsPerPage()) - 1);
  if (inEditor()) showFromOffset(firstText);
  // Tasks: a new order starts the list at its top.
  if (taskPref(kTasksPrefSortBy) != taskSortWas) tasksPage_ = 0;
  tasksPage_ = std::min(tasksPage_, taskPages() - 1);
  redrawAll_ = true;
  return true;
}

DateTime App::now(uint32_t nowMs) const {
  return fromSeconds(clockBase_ + static_cast<int64_t>(static_cast<uint32_t>(nowMs - clockBaseMs_) / 1000));
}

void App::setClock(int64_t seconds) {
  clockBase_ = seconds;
  clockBaseMs_ = nowMs_;
  settings_.clockSeconds = seconds;
  settingsChanged_ = true;
  clockKnown_ = true;
  clockVouched_ = true;
  if (!chip_) return;
  const bool ok = chip_->write(seconds);
  char when[24];
  isoTime(true, seconds, when, sizeof(when));
  log("ui: clock chip_write ok=%d clock=%s", ok ? 1 : 0, when);
}

bool App::clockFromChip(uint32_t nowMs, ChipTime& got, int64_t& chipSeconds) {
  got = ChipTime::NoAnswer;
  chipSeconds = 0;
  if (!chip_) return false;
  got = chip_->read(chipSeconds);
  if (got == ChipTime::Good) {
    clockBase_ = chipSeconds;
    clockBaseMs_ = nowMs;
    clockKnown_ = true;
    clockVouched_ = true;
    return true;
  }
  if (got == ChipTime::NotSet) clockKnown_ = clockVouched_ = false;
  return false;
}

void App::useClockChip(ClockChip* chip, uint32_t nowMs) {
  chip_ = chip;
  nowMs_ = nowMs;
  ChipTime got;
  int64_t chipSeconds;
  clockFromChip(nowMs, got, chipSeconds);
  char chipText[24], clockText[24];
  isoTime(got == ChipTime::Good, chipSeconds, chipText, sizeof(chipText));
  isoTime(clockKnown_, clockBase_, clockText, sizeof(clockText));
  log("ui: clock boot read=%s chip=%s clock=%s source=%s", chipTimeName(got), chipText, clockText,
      got == ChipTime::Good ? "chip" : clockKnown_ ? "settings" : "none");
  if (!clockKnown_) askForClock("clock_not_set");
}

void App::syncClock(uint32_t nowMs) {
  if (!chip_ || asleep_ || !clockKnown_) return;
  int64_t chipSeconds = 0;
  const ChipTime got = chip_->read(chipSeconds);
  if (got != lastChipRead_) {
    lastChipRead_ = got;
    if (got != ChipTime::Good) log("ui: clock sync read=%s", chipTimeName(got));
  }
  if (got != ChipTime::Good) return;
  int64_t shown = clockMs(nowMs);
  shown = (shown - ((shown % 1000) + 1000) % 1000) / 1000;
  const int64_t diff = chipSeconds - shown;
  if (diff == 0) return;
  if (diff > 1 || diff < -1) {
    char chipText[24], clockText[24];
    isoTime(true, chipSeconds, chipText, sizeof(chipText));
    isoTime(true, shown, clockText, sizeof(clockText));
    log("ui: clock sync chip=%s clock=%s diff_s=%lld", chipText, clockText, static_cast<long long>(diff));
  }
  clockBase_ = chipSeconds;
  clockBaseMs_ = nowMs;
}

Refresh App::askForClock(const char* why) {
  if (asleep_ || overlay_ != Overlay::None || pressedCell_ >= 0) {
    clockAskWaiting_ = true;
    return Refresh::None;
  }
  clockAskWaiting_ = false;
  const DateTime t = now(nowMs_);
  editHour_ = t.hour;
  editMinute_ = t.minute;
  editField_ = 1;
  settingClock_ = true;
  overlay_ = Overlay::SetTime;
  log("ui: dialog open name=set_time why=%s", why);
  return Refresh::Fast;
}

Refresh App::openWaiting() {
  if (asleep_ || overlay_ != Overlay::None || pressedCell_ >= 0) return Refresh::None;
  if (timerDoneWaiting_) {
    // The timer went off while something else was open, or before a sleep.
    timerDoneWaiting_ = false;
    overlay_ = Overlay::TimerDone;
    log("ui: alert open title=\"Timer\"");
    return Refresh::Fast;
  }
  if (clockAskWaiting_) return askForClock("clock_not_set");
  if (lowBatteryWaiting_) {
    lowBatteryWaiting_ = false;
    return openAlert("Battery", "Battery low", "Plug in soon.");
  }
  return Refresh::None;
}

void App::shownTime(const DateTime& t, char* out, size_t len) const {
  if (clockKnown_) {
    formatShortTime(t, timeFormat(), out, len);
  } else {
    std::snprintf(out, len, "--:--");
  }
}

LabelSpacing App::launcherSpacing() const {
  return launcherPrefs_ < 0 ? LabelSpacing::Normal
                            : static_cast<LabelSpacing>(appPrefs_.get(launcherPrefs_, kLauncherPrefSpacing));
}

bool App::moveOldSpacing(Settings& s, AppPrefs& p, const char* why) const {
  if (s.labels.spacing != LabelSpacing::Wide) return false;
  s.labels = LabelStyle::defaults();
  const int a = p.find(kLauncherPrefs.app);
  if (a < 0) return false;
  p.set(a, kLauncherPrefSpacing, static_cast<uint32_t>(LabelSpacing::Wide));
  log("ui: label spacing moved to=launcher spacing=Wide why=%s", why);
  return true;
}

void App::useFontFamily(const char* why) {
  fonts::useFamily(settings_.fontFamily);
  log("ui: default font font=%s why=%s", fontFamilyName(settings_.fontFamily), why);
}

void App::logLight(const char* why) const {
  log("ui: light set on=%d brightness=%s warmth=%s why=%s", settings_.lightOn ? 1 : 0,
      kLightBrightnessNames[settings_.lightBrightness], kLightWarmthNames[settings_.lightWarmth], why);
}

Refresh App::toggleLight(const char* why, uint32_t nowMs) {
  nowMs_ = nowMs;
  settings_.lightOn = !settings_.lightOn;
  settingsChanged_ = true;
  logLight(why);
  if (asleep_ || !onPanel(PrefsPanel::Light) || overlay_ != Overlay::None) return Refresh::None;
  return noteRefresh(Refresh::Fast);
}

Refresh App::setBattery(int percent, bool charging) {
  if (percent < -1 || percent > 100) percent = -1;
  const bool iconChanged = batteryBars(percent) != batteryBars(batteryPercent_) || charging != batteryCharging_;
  const bool rowChanged = percent != batteryPercent_ || charging != batteryCharging_;
  batteryPercent_ = percent;
  batteryCharging_ = charging;
  if (asleep_) return Refresh::None;
  const Refresh waited = openWaiting();
  if (waited != Refresh::None) return noteRefresh(waited);
  if (overlay_ != Overlay::None || pressedCell_ >= 0) return Refresh::None;
  const bool shown = (screen_ == Screen::Launcher && iconChanged) ||
                     (onPanel(PrefsPanel::General) && rowChanged);
  return shown ? noteRefresh(Refresh::Fast) : Refresh::None;
}

Refresh App::lowBattery() {
  lowBatteryWaiting_ = true;
  return noteRefresh(openWaiting());
}

void App::setClockAt(int64_t clockMs, uint32_t nowMs) {
  // The clock counts whole seconds from clockBaseMs_: the part of a second
  // moves the base back.
  int64_t ms = clockMs % 1000;
  if (ms < 0) ms += 1000;
  clockBase_ = (clockMs - ms) / 1000;
  clockBaseMs_ = nowMs - static_cast<uint32_t>(ms);
}

int64_t App::clockMs(uint32_t nowMs) const {
  return clockBase_ * 1000 + static_cast<int64_t>(static_cast<uint32_t>(nowMs - clockBaseMs_));
}

void App::describe(char* out, size_t len) const {
  if (asleep_) {
    std::snprintf(out, len, "screen=sleep page=1/1 overlay=none");
    return;
  }
  char screen[32] = "";
  switch (screen_) {
    case Screen::Count:
      break;
    case Screen::Launcher:
      std::snprintf(screen, sizeof(screen), "launcher");
      break;
    case Screen::Memos:
      std::snprintf(screen, sizeof(screen), "memos");
      break;
    case Screen::MemoView:
      std::snprintf(screen, sizeof(screen), "memo:%d/%d", memoNumber(), memoCount());
      break;
    case Screen::Prefs:
      std::snprintf(screen, sizeof(screen), "prefs:%s",
                    prefsIndex_ ? "index" : kPrefsPanelLogNames[static_cast<int>(prefsPanel_)]);
      break;
    case Screen::Snapshots:
      std::snprintf(screen, sizeof(screen), "restore");
      break;
    case Screen::Tasks:
      std::snprintf(screen, sizeof(screen), "tasks");
      break;
    case Screen::TaskNote:
      std::snprintf(screen, sizeof(screen), "note");
      break;
    case Screen::Calc:
      std::snprintf(screen, sizeof(screen), "calc");
      break;
    case Screen::Script:
    case Screen::Records:
      std::snprintf(screen, sizeof(screen), "card:%s", card_->app.key.c_str());
      break;
    case Screen::RecordPage:
    case Screen::RecordEdit:
    case Screen::RecordNote: {
      static const char* const kParts[] = {"page", "edit", "note"};
      std::snprintf(screen, sizeof(screen), "card:%s:%s", card_->app.key.c_str(),
                    kParts[static_cast<int>(screen_) - static_cast<int>(Screen::RecordPage)]);
      break;
    }
    case Screen::Clock:
      std::snprintf(screen, sizeof(screen), "clock");
      break;
    case Screen::Timer:
      std::snprintf(screen, sizeof(screen), "timer");
      break;
    case Screen::Fonts: {
      static const char* const kViews[] = {"characters", "glyph", "samples", "sizes", "card"};
      std::snprintf(screen, sizeof(screen), "fonts:%s", kViews[static_cast<int>(fontsView_)]);
      break;
    }
    case Screen::Sync: {
      std::snprintf(screen, sizeof(screen), "sync:%s",
                    syncRunning_ ? "session" : !syncChoices_.empty() ? "choose" : "idle");
      break;
    }
    case Screen::Drive:
      std::snprintf(screen, sizeof(screen), "drive:%s",
                    driveStarting_ ? "starting" : driveHasResult_ ? "result" : "idle");
      break;
    case Screen::Files:
      // How deep, not which: the owner's names are not for the log.
      if (filesFolder_) {
        std::snprintf(screen, sizeof(screen), "files:depth%d", folderDepth(filesPath_));
      } else {
        std::snprintf(screen, sizeof(screen), "files:card");
      }
      break;
    case Screen::Reader: {
      static const char* const kViews[] = {"library", "page", "contents"};
      std::snprintf(screen, sizeof(screen), "reader:%s", readerPicture_ >= 0 ? "picture" : kViews[static_cast<int>(readerView_)]);
      break;
    }
    case Screen::Browser: {
      static const char* const kLists[] = {"recent", "saved", "bookmarks", "instapaper"};
      std::snprintf(screen, sizeof(screen), "browser:%s",
                    browser().page ? "page" : kLists[static_cast<int>(browser().shown)]);
      break;
    }
    case Screen::Datebook: {
      static const char* const kViews[] = {"day", "week", "month"};
      std::snprintf(screen, sizeof(screen), "datebook:%s:%s", kViews[static_cast<int>(dbView_)],
                    eventDayText(dbDay_).c_str());
      break;
    }
    case Screen::EventNote:
      std::snprintf(screen, sizeof(screen), "event_note");
      break;
  }
  const int n = std::snprintf(out, len, "screen=%s page=%d/%d overlay=%s", screen, currentPage() + 1, pageCount(),
                              kOverlayNames[static_cast<int>(overlay_)]);
  int m = n;
  // A list showing one category says which, by its number; All says nothing.
  if ((screen_ == Screen::Memos || screen_ == Screen::Tasks || screen_ == Screen::Launcher ||
       (screen_ == Screen::Records && titlePickerTaps())) &&
      showing(catApp()) != kAllCategories && m > 0 && static_cast<size_t>(m) < len)
    m += std::snprintf(out + m, len - static_cast<size_t>(m), " category=%s", categoryLogName(showing(catApp())).c_str());
  // Full screen, whether its bars are shown over it.
  if ((fullScreen() || readerStripShown()) && m > 0 && static_cast<size_t>(m) < len)
    m += std::snprintf(out + m, len - static_cast<size_t>(m), " bars=%s", fullScreenBars_ ? "shown" : "hidden");
  if ((inEditor() || kbOpen_) && m > 0 && static_cast<size_t>(m) < len)
    m += std::snprintf(out + m, len - static_cast<size_t>(m), " kb=%s",
                       kbOpen_ ? keyboard::layoutName(kbLayout_, kbShift_) : "off");
  // Turned, the way it is held; upright says nothing, as before.
  if (turned(orientation()) && m > 0 && static_cast<size_t>(m) < len)
    std::snprintf(out + m, len - static_cast<size_t>(m), " held=%s", orientationLogName(orientation()));
}

// --- Navigation ---------------------------------------------------------------

int App::pageCount() const {
  switch (screen_) {
    case Screen::Launcher:
      return std::max(1, (static_cast<int>(launcherShown().size()) + launcherPerPage() - 1) / launcherPerPage());
    case Screen::Memos:
      return std::max(1, (book_.count() + listRowsPerPage() - 1) / listRowsPerPage());
    case Screen::MemoView:
    case Screen::TaskNote:
    case Screen::EventNote:
    case Screen::RecordNote:
      return kbOpen_ ? 1 : memoPages();
    case Screen::Records:
      return std::max(1, (static_cast<int>(recordList().size()) + recordRowsPerPage() - 1) / recordRowsPerPage());
    case Screen::RecordPage:
    case Screen::RecordEdit:
      return recordPages();
    case Screen::Tasks:
      return taskPages();
    case Screen::Datebook:
      return dbView_ == DateView::Day ? dayPageCount() : 1;
    case Screen::Prefs:
      return prefsPages();
    case Screen::Snapshots: {
      const store::Backups* b = storage_ ? storage_->backups() : nullptr;
      const int n = b ? static_cast<int>(b->snapshots().size()) : 0;
      return std::max(1, (n + snapshotRowsPerPage() - 1) / snapshotRowsPerPage());
    }
    case Screen::Fonts:
      return fontsPages();
    case Screen::Reader:
      return readerPageCount();
    case Screen::Browser:
      return browserPageCount();
    case Screen::Files:
      return filesPageCount();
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
    case Screen::MemoView:
    case Screen::TaskNote:
    case Screen::EventNote:
    case Screen::RecordNote:
      return kbOpen_ ? 0 : viewPage_;
    case Screen::Records:
      return records()->page;
    case Screen::RecordPage:
    case Screen::RecordEdit:
      return std::min(records()->rowsPage, recordPages() - 1);
    case Screen::Tasks:
      return tasksPage_;
    case Screen::Datebook:
      return dbView_ == DateView::Day ? std::min(dbPage_, dayPageCount() - 1) : 0;
    case Screen::Prefs:
      return prefsPage_;
    case Screen::Snapshots:
      return snapshotsPage_;
    case Screen::Fonts:
      return fontsView_ == FontsView::Glyph ? 0 : std::min(fontsPage_, fontsPages() - 1);
    case Screen::Reader:
      return readerCurrentPage();
    case Screen::Browser:
      return browserCurrentPage();
    case Screen::Files:
      return std::min(filesPage_, filesPageCount() - 1);
    default:
      return 0;
  }
}

Rect App::wholeAreaRect() const { return chrome::borderedAreaRect(orientation(), border()); }

Border App::border() const {
  Border b = settings_.border;
  if (!readerOnPage()) return b;
  // Turned, the screen's sides are the device's top and bottom.
  const bool t = turned(orientation());
  for (const Edge e : {t ? Edge::Top : Edge::Left, t ? Edge::Bottom : Edge::Right}) b.px[static_cast<int>(e)] = 0;
  return b;
}

Rect App::fullScreenRect() const {
  const Rect f = chrome::borderedScreenRect(orientation(), border());
  const Rect a = areaRect();
  return {f.x - a.x, f.y - a.y, f.w, f.h};
}

Size App::area() const {
  const Rect r = wholeAreaRect();
  return stripOpen() ? Size{r.w - keyboard::kStripW, r.h} : Size{r.w, r.h};
}

Rect App::areaRect() const {
  const Rect r = wholeAreaRect();
  if (!stripOpen()) return r;
  // Right edge down the strip is at the area's left, by the device's
  // bottom edge, as right edge up it is at the right.
  const int x = orientation() == Orientation::RightEdgeDown ? r.x + keyboard::kStripW : r.x;
  return {x, r.y, r.w - keyboard::kStripW, r.h};
}

Rect App::stripKeysRect() const {
  // Its keys are the screen's height, 480 px, and keep their place on it;
  // inside the black border their ends' blank parts go under it.
  const Rect r = wholeAreaRect();
  const int x = orientation() == Orientation::RightEdgeDown ? r.x : r.right() - keyboard::kStripKeysW;
  return {x, 0, keyboard::kStripKeysW, kScreenW};
}

bool App::touchOnKeyboard(int x, int y) const {
  if (!kbOpen_) return false;
  const Point p = portraitToScreen(orientation(), x, y);
  // Upright, from the rule down: the keys reach the area's foot, and a tap
  // on the border at either side or below is taken on the edge key.
  if (!turned(orientation())) return p.y >= areaRect().y + kbRuleY();
  // Turned, the strip's keys and the border between them and the edge.
  const Rect k = stripKeysRect();
  return orientation() == Orientation::RightEdgeDown ? p.x < k.right() : p.x >= k.x;
}

// Six across where the turned area is whole; four upright, and beside the
// strip (468 px). The cells share the area's width.
int App::launcherCols() const { return area().w >= kTurnedCols * kCellW ? kTurnedCols : kScreenW / kCellW; }
int App::launcherCellW() const { return area().w / launcherCols(); }
int App::launcherRows() const { return std::max(1, (contentBottom() - chrome::kLauncherTop) / launcherCellH()); }

// The height the rows leave, shared evenly: as much above the first row,
// between rows and under the last (upright 3 px, turned 16).
int App::launcherGapY() const {
  const int spare = contentBottom() - chrome::kLauncherTop - launcherRows() * launcherCellH();
  return std::max(0, spare) / (launcherRows() + 1);
}

int App::launcherPerPage() const { return launcherCols() * launcherRows(); }

Point App::launcherCellOrigin(int i) const {
  const int cols = launcherCols(), cellW = launcherCellW(), gap = launcherGapY();
  return {(area().w - cols * cellW) / 2 + i % cols * cellW,
          chrome::kLauncherTop + gap + i / cols * (launcherCellH() + gap)};
}

int App::launcherCellAt(int x, int y) const {
  // A row's taps run half a gap above and below it, so a tap between rows
  // goes to the nearer one.
  const int cols = launcherCols(), cellW = launcherCellW(), gap = launcherGapY();
  const int left = (area().w - cols * cellW) / 2, top = chrome::kLauncherTop + gap - gap / 2;
  const int pitch = launcherCellH() + gap;
  if (x < left || x >= left + cols * cellW || y < top || y >= top + launcherRows() * pitch) return -1;
  return (y - top) / pitch * cols + (x - left) / cellW;
}

// The lower-left buttons sit 8 px above the area's bottom, or above the
// keyboard's rule, the touch floor tall in every font
// (chrome::kActionButtonH); the action bar's rule 8 px above them.
int App::buttonsTop() const { return contentBottom() - kActionPad - chrome::kActionButtonH; }

int App::actionBarTop() const {
  // Script's buttons may stand in more than one row: the bar holds them all.
  const int top = screen_ == Screen::Script ? scriptButtonsTop() : buttonsTop();
  return top - kActionPad - kActionRuleH;
}

// Every screen with command buttons along its foot. Datebook's and the
// Reader's Contents are among them; the Reader's page, the launcher, Calc,
// Clock and Files have none. Sync's Wi-Fi… stays in its page, under the
// sentence it answers, beside the log when turned.
bool App::actionBarShown() const {
  switch (screen_) {
    case Screen::Memos:
    case Screen::MemoView:
    case Screen::TaskNote:
    case Screen::EventNote:
    case Screen::RecordNote:
    case Screen::Records:
    case Screen::RecordPage:
    case Screen::RecordEdit:
    case Screen::Tasks:
    case Screen::Datebook:
    case Screen::Snapshots:
    case Screen::Timer:
    case Screen::Fonts:
      return true;
    case Screen::Prefs:
      return !prefsIndex_;
    case Screen::Reader:
      return readerView_ == ReaderView::Contents;
    case Screen::Browser:
      return !browser().page;  // the lists' Go to…
    case Screen::Script:
      return !card_->view.buttons.empty();
    case Screen::Sync:  // its Wi-Fi… is in the page, under the sentence it answers
    case Screen::Launcher:
    case Screen::Calc:
    case Screen::Clock:
    case Screen::Drive:
    case Screen::Files:
    case Screen::Count:
      return false;
  }
  return false;
}

Rect App::lowerLeftButton(int x, int w) const {
  return {x, buttonsTop(), w, chrome::kActionButtonH};
}

Rect App::lowerLeftRow(int i, const int* widths, const char* const* labels, int dx) const {
  const LineLayout l = layout();
  return chrome::rowButton(l, dx + l.px(16), buttonsTop(), chrome::kActionButtonH, widths,
                           labels, i);
}

namespace {
constexpr int kLowerLeftW[2] = {130, 150};  // New or Done, then Details…, Delete… or Default
constexpr const char* kNewDetails[2] = {"New", "Details…"};
}  // namespace

Rect App::memoButton(int i) const {
  const char* const labels[2] = {"Done", inNote() ? "Delete…" : "Details…"};
  return lowerLeftRow(i, kLowerLeftW, labels);
}

Rect App::tasksDetailsButton() const { return lowerLeftRow(1, kLowerLeftW, kNewDetails); }

Point App::tapPoint(const Rect& r) const {
  const Rect a = areaRect();
  return screenToPortrait(orientation(), a.x + r.x + r.w / 2, a.y + r.y + r.h / 2);
}

Rect App::lowerLeftButtonAt(int i) const {
  const UseFont use(*this, screenFont());
  switch (screen_) {
    case Screen::Memos:
      return newButton();
    case Screen::Tasks:
      return i == 0 ? newButton() : tasksDetailsButton();
    case Screen::MemoView:
    case Screen::TaskNote:
    case Screen::EventNote:
    case Screen::RecordNote:
      return memoButton(i);
    case Screen::Records:
      return newButton();
    case Screen::RecordPage:
    case Screen::RecordEdit:
      return recordButton(i);
    case Screen::Datebook:
      return i == 0 ? datebookNewButton() : datebookViewButton(i - 1);
    case Screen::Prefs:
      return i == 0 ? prefsDoneButton() : prefsDefaultButton();
    case Screen::Snapshots:
      return snapshotsCancel();
    case Screen::Reader:
      return readerView_ == ReaderView::Contents ? readerDoneButton() : Rect{0, 0, 0, 0};
    case Screen::Browser:
      return browser().page ? Rect{0, 0, 0, 0} : i == 0 ? browserGoButton() : browserRefreshButton();
    case Screen::Script:
      return scriptButton(i);
    default:
      return {};
  }
}

namespace {
Rect shifted(const Rect& r, Point d) { return r.h > 0 ? Rect{r.x + d.x, r.y + d.y, r.w, r.h} : r; }
}  // namespace

// An alert drawn at a fixed place is shifted on from there turned
// (overlayShift()); so are its parts.
Rect App::overlayButtonAt(int i) const {
  const UseFont use(*this, screenFont());
  return shifted(overlayButtonIn(i), overlayShift());
}
Rect App::overlayRowAt(int i) const {
  const UseFont use(*this, screenFont());
  return shifted(overlayRowIn(i), overlayShift());
}

Point App::overlayPoint(int x, int y) const {
  const Point d = overlayShift();
  return {x + d.x, y + d.y};
}

Rect App::overlayButtonIn(int i) const {
  const Overlay o = overlay_ == Overlay::Popup ? popupDialog() : overlay_;
  switch (o) {
    case Overlay::AppPrefs:
      return i < 2 ? appPrefsButton(i) : Rect{};
    case Overlay::TaskDetails:
      return i < 3 ? taskDetailsButton(i) : Rect{};
    case Overlay::EventDetails:
      return i < 3 ? eventDetailsButton(i) : Rect{};
    case Overlay::EventTime:
      return i == 0 ? kEventTimeOk : i == 1 ? kEventTimeCancel : Rect{};
    case Overlay::MemoDetails:
      return i < 3 ? memoDetailsButton(i) : Rect{};
    case Overlay::EditCategories:
      return i < 4 ? editCatsButton(i) : Rect{};
    case Overlay::NameCategory:
      return i < 2 ? nameCatButton(i) : Rect{};
    case Overlay::CategoryQuestion:
      return i < 2 ? catAskButton(i) : Rect{};
    case Overlay::AppCategory:
      return i < 2 ? appCatButton(i) : Rect{};
    case Overlay::WifiText:
      return i < 2 ? wifiDialogButton(i) : Rect{};
    case Overlay::WebAddress:
      return i < 2 ? webAddressButton(i) : Rect{};
    case Overlay::Instapaper:
      return i < 4 ? instapaperButton(i) : Rect{};
    case Overlay::InstapaperToken:
      return i < 2 ? instapaperTokenButton(i) : Rect{};
    case Overlay::ConfirmDelete:
    case Overlay::ConfirmRestart:
    case Overlay::ConfirmPurge:
    case Overlay::ConfirmForgetMac:
      return i < 2 ? confirmButton(i) : Rect{};
    case Overlay::ConfirmImport:
    case Overlay::ConfirmRestore:
    case Overlay::ConfirmMacRestore:
    case Overlay::InstapaperUnavailable:
      return i < 2 ? questionButton(i) : Rect{};
    case Overlay::Alert:
      return i == 0 ? alertDone() : Rect{};
    case Overlay::SetTime:
      return i == 0 ? kOk : i == 1 ? kCancel : Rect{};
    case Overlay::SetDate:
      if (dateFor_ == DateFor::GoTo) return i == 0 ? kGoToOk : i == 1 ? kGoToCancel : i == 2 ? kGoToToday : Rect{};
      return i == 0 ? kOk : i == 1 ? kCancel : Rect{};
    case Overlay::CalcTape:
      return i == 0 ? calcTapeOk() : Rect{};
    case Overlay::TimerDone:
      return i == 0 ? timerDoneOk() : Rect{};
    case Overlay::FileDetails:
      return i == 0 ? fileDetailsBox().done : Rect{};
    case Overlay::ReaderFont:
      return i < 2 ? readerFontButton(i) : Rect{};
    default:
      return {};
  }
}

Rect App::overlayRowIn(int i) const {
  const Overlay o = overlay_ == Overlay::Popup ? popupDialog() : overlay_;
  switch (o) {
    case Overlay::AppPrefs: {
      int rows[kMaxAppPrefs];
      const int n = appPrefsRows(rows);
      if (i >= n) return {};
      const AppPref& p = prefsSpec().prefs[rows[i]];
      return chrome::pickerRowRect(appPrefsLabelRight(), appPrefsRowTop(i),
                                   appPrefChoices(p)[prefsDraft_[static_cast<size_t>(rows[i])]], layout());
    }
    case Overlay::ReaderFont:
      return i < fonts::kAppFontChoiceCount ? readerFontBox(i) : Rect{};
    case Overlay::MemoDetails:
      return i == 0 ? memoDetailsCategory() : Rect{};
    case Overlay::TaskDetails:
      return i == 0 ? taskDetailsDue() : i == 1 ? taskDetailsCategory() : i == 2 ? taskDetailsNote()
                                                                         : taskDetailsPriority(i - 3);
    case Overlay::EventDetails:
      return i == 0 ? eventDetailsDate() : i == 1 ? eventDetailsTime() : i == 2 ? eventDetailsNote() : Rect{};
    case Overlay::EventTime:
      return i >= 0 && i < kEventTimeRows ? kEventTimeRowRects[i] : Rect{};
    case Overlay::EditCategories: {
      const Rect box = editCatsListRect();
      const int rowH = (box.h - 8) / std::max(1, editCatsRows());
      return {box.x + 4, box.y + 4 + i * rowH, box.w - 8, rowH};
    }
    case Overlay::AppCategory:
      return appCatRow(i);
    case Overlay::ConfirmRestore:
    case Overlay::ConfirmMacRestore:
      return i == 0 ? questionCheckRow() : Rect{};
    default:
      return {};
  }
}

Rect App::popupItemRect(int i) const {
  if (overlay_ != Overlay::Popup) return {};
  const char* const* items;
  const int n = popupItems(&items);
  const Rect& box = popupBox_;
  const int rows = (box.h - 12) / popupItemH_;
  const int columns = (n + rows - 1) / rows;
  const int colW = box.w / columns;
  return {box.x + colW * (i / rows), box.y + 6 + popupItemH_ * (i % rows), colW, popupItemH_};
}

Rect App::menuItemRect(int i) const {
  if (overlay_ != Overlay::Menu) return {};
  const UseFont use(*this, screenFont());
  int n;
  const chrome::Menu* m = menus(n);
  const chrome::TitleRow row = titleRow();
  const Rect d = chrome::dropdownRect(m, n, openMenu_, area(), row);
  const int itemH = row.type.popupItemH();
  return {d.x, row.h - 2 + 6 + itemH * i, d.w, itemH};
}

Rect App::openListRect() const {
  if (overlay_ == Overlay::Popup) return popupBox_;
  if (overlay_ != Overlay::Menu) return {};
  const UseFont use(*this, screenFont());
  int n;
  const chrome::Menu* m = menus(n);
  return chrome::dropdownRect(m, n, openMenu_, area(), titleRow());
}

Point App::screenPoint(const Rect& r) const {
  const Rect a = areaRect();
  return {a.x + r.x + r.w / 2, a.y + r.y + r.h / 2};
}

Rect App::snapshotsCancel() const {
  static constexpr int kW[1] = {kSnapshotsCancelW};
  static constexpr const char* kLabels[1] = {"Cancel"};
  return lowerLeftRow(0, kW, kLabels);
}

int App::listRowsPerPage() const { return std::max(1, (actionBarTop() - memoTypeIn(memosFont()).listTop) / memoRowH()); }

int App::readRows() const {
  // The action bar's rule with the keyboard closed.
  const int barTop = area().h - kActionPad - chrome::kActionButtonH - kActionPad - kActionRuleH;
  return (barTop - memoType().textTop) / memoType().pitch;
}

int App::editRows() const {
  // Beside the strip the text keeps the full height, as when reading.
  if (!kbBelow()) return std::min(kMaxEditRows, readRows());
  return std::max(1, std::min(kMaxEditRows, (actionBarTop() - memoType().textTop) / memoType().pitch));
}

int App::textWidth() const { return area().w - kTextInset; }

Rect App::newButton() const { return lowerLeftRow(0, kLowerLeftW, kNewDetails); }

int App::scrollTop() const {
  if (screen_ == Screen::Launcher) return chrome::kLauncherTop;
  return screen_ == Screen::Files ? filesLayout().scrollTop() : titleRow().h;
}

int App::scrollBottom() const {
  if (screen_ == Screen::Files) return filesLayout().bottom();
  // Contents' list ends above its Done.
  // A screen with an action bar: down to its rule.
  if (actionBarShown()) return actionBarTop();
  return contentBottom();
}

int App::snapshotRowsPerPage() const { return std::max(1, (actionBarTop() - layout().listTop()) / layout().rowH()); }

int App::prefsPanelBottom() const {
  switch (prefsPanel_) {
    case PrefsPanel::Count:
      break;
    case PrefsPanel::General:
      return toggleRow(Toggle::DeveloperMode).band.bottom();
    case PrefsPanel::Keyboard:
      return formBox(formTop(1)).bottom() + layout().px(8);
    case PrefsPanel::Light:
      return formBox(lightTop(2)).bottom() + layout().px(8);
    case PrefsPanel::Display:
      return formBox(borderRowTop(kEdgeCount - 1)).bottom() + layout().px(8);
    case PrefsPanel::Wifi:
      return wifiPanelBottom();
    case PrefsPanel::Storage:
      return storeRestartTop() + layout().tapH(56) + layout().px(8);
    case PrefsPanel::Text:
      return formBox(formTop(kTextOptionCount - 1)).bottom() + layout().px(8);
    case PrefsPanel::Buttons:
      return buttonsLayout().bottom;
    case PrefsPanel::FloatingBar:
      return floatingBarLayout().bottom;
  }
  return 0;
}

// The Storage panel pages by its two parts, the card and the store, when
// it is taller than its window and the window holds each part whole:
// upright, with the keyboard closed.
bool App::storagePaged() const {
  return !prefsIndex_ && prefsPanel_ == PrefsPanel::Storage && prefsPanelBottom() > prefsWindowBottom() &&
         storageRuleY() <= prefsWindowBottom() &&
         prefsPanelBottom() - (storeTop() - formBlockTop()) <= prefsWindowBottom();
}

// A panel taller than its window pages: each page moves it up by the
// window less one row, and the last shows its bottom.
int App::prefsPages() const {
  if (prefsIndex_) return prefsIndexLayout().pages();
  if (storagePaged()) return 2;
  const int over = prefsPanelBottom() - prefsWindowBottom();
  if (over <= 0) return 1;
  const int step = prefsWindowBottom() - layout().titleH() - layout().px(52);  // a page keeps 52 px of the last
  return 1 + (over + step - 1) / step;
}

int App::prefsShift() const {
  if (screen_ != Screen::Prefs || prefsIndex_ || prefsPage_ == 0) return 0;
  if (storagePaged()) return storeTop() - formBlockTop();
  const int over = std::max(0, prefsPanelBottom() - prefsWindowBottom());
  const int step = prefsWindowBottom() - layout().titleH() - layout().px(52);  // a page keeps 52 px of the last
  return std::min(prefsPage_ * step, over);
}

int App::dialogMostH(const LineLayout& l) const {
  return chrome::dialogMostH(area(), l, kbBelow() ? kbRuleY() : -1);
}

Rect App::dialogPlace(int h, const LineLayout& l, int w) const {
  return chrome::dialogPlace(area(), h, l, kbBelow() ? kbRuleY() : -1, w);
}

int App::dialogRoom(const LineLayout& l) const { return chrome::dialogRoom(area(), l, kbBelow() ? kbRuleY() : -1); }

Point App::dialogShift(const Rect& r) const {
  const Rect at = dialogPlace(r.h, kClassicLayout, r.w);
  return {at.x - r.x, at.y - r.y};
}

// The alerts' buttons: the action (or Done) 150 px wide at Classic's line,
// at the right, Cancel to its left. In Classic's design they stood 30 px
// above the alert's foot (Delete's, Import's) or 24 (Done's), which sets
// how much of it is above them.
namespace {
constexpr int kConfirmBelow = 30, kAlertBelow = 24;
constexpr int kConfirmW[2] = {150, 150};
}  // namespace

chrome::DialogBox App::alertBox(const Rect& c, int below) const {
  return {dialogPlace(layout().dialogH(c.h, below), layout()), layout()};
}

const char* App::confirmAction() const {
  return overlay_ == Overlay::ConfirmRestart     ? "Restart"
         : overlay_ == Overlay::ConfirmPurge     ? "Purge"
         : overlay_ == Overlay::ConfirmForgetMac ? "Forget"
                                                 : "Delete";
}

Rect App::confirmButton(int i) const {
  const char* const labels[2] = {confirmAction(), "Cancel"};
  return alertBox(kConfirm, kConfirmBelow).button(kConfirmW, labels, i);
}

Rect App::alertDone() const {
  static constexpr int kW[1] = {kAlertDoneW};
  static constexpr const char* kLabels[1] = {"Done"};
  return alertBox(alertRect(), kAlertBelow).button(kW, kLabels, 0);
}

Rect App::questionButton(int i) const {
  const char* const labels[2] = {overlay_ == Overlay::ConfirmImport           ? "Import"
                                 : overlay_ == Overlay::InstapaperUnavailable ? "Open Page"
                                                                              : "Restore",
                                 "Cancel"};
  return alertBox(kQuestion, kConfirmBelow).button(kConfirmW, labels, i);
}

Rect App::questionCheckRow() const {
  const chrome::DialogBox d = alertBox(kQuestion, kConfirmBelow);
  const LineLayout& l = d.type;
  const Rect& c = kQuestionCheckRow;
  return {d.x(c.x - kQuestion.x), d.y(c.y - kQuestion.y) - l.tapPad(c.h), l.px(c.w), l.tapH(c.h)};
}

Point App::overlayShift() const {
  switch (overlay_) {
    case Overlay::SetTime:
    case Overlay::SetDate:
      return dialogShift(kDialog);
    case Overlay::EventTime:
      return dialogShift(kEventTimeDialog);
    default:
      return {0, 0};
  }
}

Rect App::overlayDialogRect() const {
  const UseFont use(*this, screenFont());
  const Overlay o = overlay_ == Overlay::Popup ? popupDialog() : overlay_;
  switch (o) {
    case Overlay::AppPrefs:
      return appPrefsRect();
    case Overlay::TaskDetails:
      return taskDetailsRect();
    case Overlay::EventDetails:
      return eventDetailsRect();
    case Overlay::EventTime:
      return shifted(kEventTimeDialog, dialogShift(kEventTimeDialog));
    case Overlay::SetTime:
    case Overlay::SetDate:
      return shifted(kDialog, dialogShift(kDialog));
    case Overlay::MemoDetails:
      return memoDetailsRect();
    case Overlay::EditCategories:
      return editCatsRect();
    case Overlay::NameCategory:
      return nameCatRect();
    case Overlay::CategoryQuestion:
      return catAskRect();
    case Overlay::AppCategory:
      return appCatRect();
    case Overlay::WifiText:
      return wifiDialogRect();
    case Overlay::WebAddress:
      return webAddressRect();
    case Overlay::Instapaper:
      return instapaperRect();
    case Overlay::InstapaperToken:
      return instapaperTokenRect();
    case Overlay::ConfirmDelete:
    case Overlay::ConfirmRestart:
    case Overlay::ConfirmPurge:
    case Overlay::ConfirmForgetMac:
      return alertBox(kConfirm, kConfirmBelow).r;
    case Overlay::ConfirmImport:
    case Overlay::ConfirmRestore:
    case Overlay::ConfirmMacRestore:
    case Overlay::InstapaperUnavailable:
      return alertBox(kQuestion, kConfirmBelow).r;
    case Overlay::Alert:
      return alertBox(alertRect(), kAlertBelow).r;
    case Overlay::Busy:
      return dialogPlace(layout().px(kBusy.h), layout());
    case Overlay::CalcTape:
      return calcTapeRect();
    case Overlay::TimerDone:
      return timerDoneRect();
    case Overlay::FileDetails:
      return fileDetailsBox().r;
    case Overlay::ReaderFont:
      return readerFontRect();
    default:
      return {};
  }
}

LineLayout App::overlayDialogLayout() const {
  const UseFont use(*this, screenFont());
  switch (overlay_ == Overlay::Popup ? popupDialog() : overlay_) {
    case Overlay::SetTime:
    case Overlay::SetDate:
    case Overlay::EventTime:
    case Overlay::CalcTape:
    case Overlay::TimerDone:
      return kClassicLayout;
    default:
      return layout();
  }
}

int App::keyboardRuleY() const { return kbBelow() ? kbRuleY() : -1; }

const char* App::screenTitle() const {
  switch (screen_) {
    case Screen::Count:
      break;
    case Screen::Launcher:
      return nullptr;  // the launcher has its bar, which shows the time
    case Screen::Memos:
      return "Memos";
    case Screen::MemoView:
      std::snprintf(memoTitle_, sizeof(memoTitle_), "Memo %d of %d", memoNumber(), memoCount());
      return memoTitle_;
    case Screen::Prefs:
      return "Preferences";
    case Screen::Snapshots:
      return "Restore";
    case Screen::Tasks:
      return "Tasks";
    case Screen::TaskNote:
      return "Note";
    case Screen::Calc:
      return "Calc";
    case Screen::Script:
    case Screen::Records:
      return card_->app.name.c_str();
    case Screen::RecordPage:
    case Screen::RecordEdit: {
      const CardAppRecords& r = *records();
      r.title = screen_ == Screen::RecordPage ? recordWord() : (r.draft.id ? "Edit " : "New ") + recordWord();
      return r.title.c_str();
    }
    case Screen::Clock:
      return "Clock";
    case Screen::Timer:
      return "Timer";
    case Screen::Fonts:
      return "Fonts";
    case Screen::Sync:
      return "Sync";
    case Screen::Drive:
      return "Drive";
    case Screen::Files:
      return "Files";
    case Screen::Reader:
      return readerTitle();
    case Screen::Browser:
      return browserTitle();
    case Screen::Datebook: {
      static char title[32];
      std::snprintf(title, sizeof(title), "%s", datebookTitle().c_str());
      return title;
    }
    case Screen::EventNote:
    case Screen::RecordNote:
      return "Note";
  }
  return "";
}

const chrome::Menu* App::menus(int& count) const {
  switch (screen_) {
    case Screen::Count:
      break;
    case Screen::Launcher:
      count = 2;
      return kLauncherMenus;
    case Screen::Memos:
      count = 2;
      return kMemosMenus;
    case Screen::MemoView:
      count = 2;
      return kMemoViewMenus;
    case Screen::Prefs:
    case Screen::Snapshots:
      count = 1;
      return kAppMenus;
    case Screen::Tasks:
      count = 2;
      return taskSel_ && tasks_.indexOf(taskSel_) >= 0 ? kTasksMenus : kTasksMenusNoTask;
    case Screen::TaskNote:
      count = 2;
      return kNoteMenus;
    case Screen::Calc:
      count = 1;
      return kCalcMenus;
    case Screen::Script:
      count = static_cast<int>(card_->menus.size());
      return card_->menus.data();
    case Screen::Records:
    case Screen::RecordPage:
    case Screen::RecordEdit:
    case Screen::RecordNote:
      return recordMenus(count);
    case Screen::Clock:
      count = 1;
      return kClockMenus;
    case Screen::Timer:
      count = 1;
      return kAppMenus;
    case Screen::Fonts:
      count = 1;
      return kFontsMenus;
    case Screen::Sync:
      count = 1;
      return kSyncMenus;
    case Screen::Drive:
      count = 1;
      return kAppMenus;
    case Screen::Datebook:
      count = 2;
      return dbSel_ && events_.indexOf(dbSel_) >= 0 ? kDatebookMenus : kDatebookMenusNoEvent;
    case Screen::EventNote:
      count = 2;
      return kEventNoteMenus;
    case Screen::Files:
      count = 1;
      return filesHidden_ ? kFilesHideMenus : kFilesShowMenus;
    case Screen::Reader:
      // The library has no book to go about in.
      count = readerView_ == ReaderView::Library ? 1 : 2;
      return readerView_ == ReaderView::Library ? kReaderLibraryMenus : kReaderMenus;
    case Screen::Browser:
      if (!browser().page) {
        count = 1;
        return kBrowserListMenus;
      }
      count = 2;
      return kBrowserPageMenus[browserSaved() ? 1 : 0][browserBookmarked() ? 1 : 0];
  }
  count = 0;
  return nullptr;
}

Refresh App::goHome() {
  if (overlay_ == Overlay::Busy) {
    // Import or Restore at work: it ends with its own alert.
    log("ui: home busy");
    return Refresh::None;
  }
  const bool hadOverlay = overlay_ != Overlay::None;
  const bool leavingApp = screen_ != Screen::Launcher;
  // On the launcher, Home steps through its categories, as Palm's did.
  if (!hadOverlay && !leavingApp) return homeStep();
  // Home over the timer's alert is its OK, and clears its blinks with a
  // full refresh.
  const bool timerDismissed = overlay_ == Overlay::TimerDone;
  if (timerDismissed) dismissTimer("home");
  leaveMemo();
  if (leavingApp) saveAppState("home");
  if (leavingApp && screen_ == Screen::Reader) leaveReader();
  if (leavingApp && screen_ == Screen::Browser) leaveBrowser();
  if (leavingApp && screen_ == Screen::Files) fileList_ = FileList();
  leaveSnapshots();
  dropImportQuestion();
  wipeInstapaperField();
  if (catKbOpened_ || webKbOpened_) {
    // The name dialog's keyboard goes with it, and Go to…'s.
    catKbOpened_ = webKbOpened_ = false;
    setKeyboardOpen(false);
  }
  overlay_ = Overlay::None;
  dueFor_ = DueFor::None;
  dateFor_ = DateFor::None;
  screen_ = Screen::Launcher;
  pressedCell_ = -1;
  log("ui: home");
  // Leaving an app clears the panel; closing an overlay on the launcher is a close.
  return leavingApp || timerDismissed ? fullRefresh() : closeRefresh();
}

Refresh App::page(int delta) {
  if (overlay_ == Overlay::EditCategories) {
    // Its list, when it holds more than it shows.
    const int n = catList().count(), rows = editCatsRows();
    const int top = std::max(0, std::min(std::max(0, n - rows), catTop_ + delta * rows));
    if (top == catTop_) return Refresh::None;
    catTop_ = top;
    log("ui: categories page top=%d", catTop_);
    return Refresh::Fast;
  }
  if (overlay_ != Overlay::None) return Refresh::None;
  if (editing()) {
    // Above the keyboard, Up and Down move all the lines but one (5 of 6).
    wrapDraft();
    const int maxTop = std::max(0, static_cast<int>(lines_.size()) - editRows());
    const int top = std::max(0, std::min(maxTop, editTop_ + delta * std::max(1, editStep())));
    if (top == editTop_) {
      log("ui: page unchanged top=%d", editTop_);
      return Refresh::None;
    }
    editTop_ = top;
    log("ui: page top=%d", editTop_);
    return Refresh::Fast;
  }
  // Fonts' glyph view: the previous or next glyph.
  if (screen_ == Screen::Fonts && fontsView_ == FontsView::Glyph) return fontsStep(delta, "key");
  // The Reader's page: the next or previous page, across chapters.
  if (screen_ == Screen::Reader && readerView_ == ReaderView::Page) return readerTurn(delta, "key");
  // The Browser's page: the same.
  if (screen_ == Screen::Browser && browser().page) return readerTurn(delta, "key");
  // Datebook: a day's pages, then the next or previous day; a week; a month.
  if (screen_ == Screen::Datebook) return datebookPage(delta, "key");
  const int next = currentPage() + delta;
  if (next < 0 || next >= pageCount()) {
    log("ui: page unchanged at=%d/%d", currentPage() + 1, pageCount());
    return Refresh::None;
  }
  return showPage(next);
}

Refresh App::showPage(int next) {
  if (screen_ == Screen::Datebook) {
    if (!commitEventEdit("page")) return openAlert("Event", "Not saved", "The event store is full or not available.");
    weekShown_ = 0;
    weekStripOpen_ = false;
    dbPage_ = next;
  }
  if (screen_ == Screen::Launcher) launcherPage_ = next;
  if (screen_ == Screen::Memos) memosPage_ = next;
  if (inEditor()) viewPage_ = next;
  if (screen_ == Screen::Tasks) tasksPage_ = next;
  if (screen_ == Screen::Records) records()->page = next;
  if (onRecord()) records()->rowsPage = next;
  if (screen_ == Screen::Prefs) prefsPage_ = next;
  if (screen_ == Screen::Snapshots) snapshotsPage_ = next;
  if (screen_ == Screen::Fonts) fontsPage_ = next;
  if (screen_ == Screen::Files) filesPage_ = next;
  if (screen_ == Screen::Browser && !browser().page) browser().listPage = next;
  if (screen_ == Screen::Reader && readerView_ == ReaderView::Library) readerListPage_ = next;
  if (screen_ == Screen::Reader && readerView_ == ReaderView::Contents) readerContentsPage_ = next;
  log("ui: page to=%d/%d", next + 1, pageCount());
  return Refresh::Fast;
}

Refresh App::toggleMenu() {
  if (overlay_ == Overlay::Menu) return closeOverlay("menu_button");
  if (overlay_ != Overlay::None) return Refresh::None;
  // A screen with no menus (a card app may have none): nothing.
  int n = 0;
  const chrome::Menu* m = menus(n);
  if (!m || n == 0) {
    log("ui: menu none");
    return Refresh::None;
  }
  // Full screen, the menus open from the title row: the bars show first.
  if (barsHidden()) readerShowBars(true, "menu");
  overlay_ = Overlay::Menu;
  openMenu_ = 0;
  log("ui: menu open title=%s", m[0].title);
  return Refresh::Fast;
}

Refresh App::runAction(ButtonAction a, bool fromBar) {
  switch (a) {
    case ButtonAction::Nothing:
    case ButtonAction::Time:  // no longer offered (settings.h)
    case ButtonAction::Scroll:
    case ButtonAction::Esc:
      return Refresh::None;
    case ButtonAction::Home:
      return goHome();
    case ButtonAction::Menu:
      return toggleMenu();
    case ButtonAction::FullRefresh:
      // The screen as it is, whatever is open over it: only the refresh
      // changes, so the ghosts of earlier screens clear.
      log("ui: full refresh asked");
      return fullRefresh();
    case ButtonAction::Rotation:
      // Whatever is open: a menu or popup closes, a dialog turns with the
      // screen.
      return turnTo(rotated(settings_), "rotation");
    case ButtonAction::Light:
      // Whatever is open: only the light changes.
      return toggleLight(fromBar ? "bar" : "button", nowMs_);
    case ButtonAction::DarkMode:
      return setAppearance(!dark(), fromBar ? "bar" : "button");
    default:
      break;
  }
  // Edit Categories' list pages with Up and Down, as a list does.
  if (overlay_ == Overlay::EditCategories && (a == ButtonAction::Up || a == ButtonAction::Down))
    return page(a == ButtonAction::Up ? -1 : +1);
  // App > Category… turns a page of apps.
  if (overlay_ == Overlay::AppCategory && (a == ButtonAction::Up || a == ButtonAction::Down))
    return appCatPage(a == ButtonAction::Up ? -1 : +1);
  if (overlay_ != Overlay::None) return Refresh::None;  // dialogs are modal
  switch (a) {
    case ButtonAction::Keyboard:
      // The control that opens the keyboard closes it too, on any screen.
      if (kbOpen_) return closeKeyboard("keyboard_button");
      if (inEditor()) return openKeyboard(static_cast<int>(draft_.size()));
      return showKeyboard();
    case ButtonAction::Up:
      return page(-1);
    case ButtonAction::Down:
      return page(+1);
    default:
      return Refresh::None;
  }
}

Refresh App::openApp(AppId id) {
  pressedCell_ = -1;
  overlay_ = Overlay::None;
  log("ui: open app=%s", appName(id));
  switch (id) {
    case AppId::Memos:
      return openMemosWhereLeft();
    case AppId::Tasks:
      return openTasksWhereLeft();
    case AppId::Calc:
      return openCalc();
    case AppId::Clock:
      screen_ = Screen::Clock;
      return Refresh::Fast;
    case AppId::Timer:
      return openTimer();
    case AppId::Fonts:
      return openFonts();
    case AppId::Sync:
      return openSync();
    case AppId::Drive:
      return openDrive();
    case AppId::Reader:
      return openReader("launcher");
    case AppId::Files:
      return openFiles("launcher");
    case AppId::Browser:
      return openBrowser("launcher");
    case AppId::Datebook:
      return openDatebook("launcher");
    case AppId::Prefs:
      // Where it was left: the panel last open, or the index.
      screen_ = Screen::Prefs;
      prefsIndex_ = appPrefs_.get(prefsState_, kPrefsStateIndex) != 0;
      prefsPanel_ = static_cast<PrefsPanel>(
          std::min<uint32_t>(appPrefs_.get(prefsState_, kPrefsStatePanel), kPrefsPanelCount - 1));
      prefsPage_ = 0;
      log("ui: app state load app=prefs panel=%s index=%d", kPrefsPanelLogNames[static_cast<int>(prefsPanel_)],
          prefsIndex_ ? 1 : 0);
      break;
  }
  return Refresh::Fast;
}

Refresh App::openMemosWhereLeft() {
  const uint32_t id = appPrefs_.get(memosState_, kMemosStateMemo);
  const uint32_t offset = appPrefs_.get(memosState_, kMemosStateOffset);
  const bool typing = appPrefs_.get(memosState_, kMemosStateTyping) != 0;
  // The category the list showed; one deleted since shows All.
  const uint32_t cat = appPrefs_.get(memosState_, kMemosStateCategory);
  setShowing(kCatMemos, cat == 0 ? kAllCategories : cat - 1);
  screen_ = Screen::Memos;
  const int listPages = std::max(1, (book_.count() + listRowsPerPage() - 1) / listRowsPerPage());
  memosPage_ = static_cast<int>(std::min<uint32_t>(appPrefs_.get(memosState_, kMemosStateListPage),
                                                   static_cast<uint32_t>(listPages - 1)));
  // A memo deleted since, or gone after Import or Restore: the list. One
  // moved to another category from inside it opens all the same.
  Memo found;
  const bool there = id && book_.find(id, found);
  const char* result = !id ? "list" : !there ? "missing" : "memo";
  log("ui: app state load app=memos memo=%08lx offset=%lu typing=%d list_page=%d result=%s",
      static_cast<unsigned long>(id), static_cast<unsigned long>(offset), typing ? 1 : 0, memosPage_ + 1, result);
  if (!there) return Refresh::Fast;
  openMemoId(id);
  // The text may have changed since (Import, Restore): an offset past its
  // end is its end.
  const int at = static_cast<int>(std::min<uint32_t>(offset, static_cast<uint32_t>(draft_.size())));
  if (kbOpen_) {
    // Typed in again where the cursor was, or at the end as any memo
    // opened with the keyboard up.
    startEditing(typing ? at : static_cast<int>(draft_.size()));
  } else if (typing) {
    // Reading, on the page with the cursor's line, as closing the
    // keyboard leaves it.
    wrapDraft();
    const int line = lineOfOffset(lines_, at);
    viewPage_ = line < readRows() ? 0 : (line - readRows() + readStep()) / readStep();
    viewPage_ = std::min(viewPage_, memoPages() - 1);
  } else {
    showFromOffset(at);
  }
  return Refresh::Fast;
}

bool App::setAppState(int app, const uint32_t* values) {
  if (app < 0) return false;
  bool changed = false;
  for (int k = 0; k < appPrefs_.spec(app).count; ++k) changed |= appPrefs_.set(app, k, values[k]);
  if (changed) appPrefsChanged_ |= 1u << app;
  return changed;
}

void App::saveAppState(const char* why) {
  switch (screen_) {
    case Screen::Memos:
    case Screen::MemoView: {
      // In a memo: where it was, unless it was a new one left empty.
      const bool inMemo = screen_ == Screen::MemoView && draftId_ != 0;
      const bool typing = inMemo && editing();
      const uint32_t cat = showing(kCatMemos);
      const uint32_t v[5] = {inMemo ? draftId_ : 0,
                             static_cast<uint32_t>(!inMemo ? 0 : typing ? cursor_ : firstShownOffset()),
                             typing ? 1u : 0u, static_cast<uint32_t>(memosPage_),
                             cat == kAllCategories ? 0u : cat + 1};
      const bool changed = setAppState(memosState_, v);
      log("ui: app state save app=memos memo=%08lx offset=%lu typing=%d list_page=%d changed=%d why=%s",
          static_cast<unsigned long>(v[0]), static_cast<unsigned long>(v[1]), typing ? 1 : 0, memosPage_ + 1,
          changed ? 1 : 0, why);
      return;
    }
    case Screen::Tasks:
    case Screen::TaskNote: {
      // In the note: where it was. On the list: the task being typed (as
      // it was when the list was left, the typing ended by then), or none.
      const bool note = screen_ == Screen::TaskNote && tasks_.indexOf(noteTask_) >= 0;
      uint32_t task = 0, offset = 0;
      bool typing = false;
      if (note) {
        task = noteTask_;
        typing = editing();
        offset = static_cast<uint32_t>(typing ? cursor_ : firstShownOffset());
      } else if (taskEditing_ && taskEdit_.id) {
        task = taskEdit_.id;
        offset = static_cast<uint32_t>(taskCursor_);
        typing = true;
      } else if (taskResume_.valid && taskResume_.task) {
        task = taskResume_.task;
        offset = taskResume_.offset;
        typing = taskResume_.typing;
      }
      taskResume_.valid = false;
      const uint32_t v[6] = {task, offset, typing ? 1u : 0u, static_cast<uint32_t>(tasksPage_), note ? 1u : 0u,
                             tasksShowing_ == kAllTasks ? 0u : tasksShowing_ + 1};
      const bool changed = setAppState(tasksState_, v);
      log("ui: app state save app=tasks task=%08lx offset=%lu typing=%d note=%d list_page=%d changed=%d why=%s",
          static_cast<unsigned long>(task), static_cast<unsigned long>(offset), typing ? 1 : 0, note ? 1 : 0,
          tasksPage_ + 1, changed ? 1 : 0, why);
      return;
    }
    case Screen::Prefs:
    case Screen::Snapshots: {
      // Restore's list belongs to the Storage panel.
      const bool index = screen_ == Screen::Prefs && prefsIndex_;
      const PrefsPanel panel = screen_ == Screen::Snapshots ? PrefsPanel::Storage : prefsPanel_;
      const uint32_t v[2] = {static_cast<uint32_t>(panel), index ? 1u : 0u};
      const bool changed = setAppState(prefsState_, v);
      log("ui: app state save app=prefs panel=%s index=%d changed=%d why=%s",
          kPrefsPanelLogNames[static_cast<int>(panel)], index ? 1 : 0, changed ? 1 : 0, why);
      return;
    }
    case Screen::Calc:
      saveCalcState(why);
      return;
    case Screen::Fonts:
      saveFontsState(why);
      return;
    case Screen::Reader:
      saveReaderState(why);
      return;
    case Screen::Browser:
      saveBrowserState(why);
      return;
    case Screen::Datebook:
    case Screen::EventNote:
      saveDatebookState(why);
      return;
    default:
      return;  // the launcher keeps its page in memory, and its category at every change
  }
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
  log("ui: close overlay=%s why=%s", kOverlayNames[static_cast<int>(overlay_)], why);
  if (overlay_ == Overlay::SetTime || overlay_ == Overlay::SetDate) settingClock_ = false;
  // The timer's alert closed by anything but its OK (a sleep) opens again
  // once the screen is free.
  if (overlay_ == Overlay::TimerDone && timer_.state() == TimerState::Done) timerDoneWaiting_ = true;
  wipeInstapaperField();
  if (catKbOpened_ || webKbOpened_) {
    // The keyboard the name dialog (or Go to…) opened closes with it.
    catKbOpened_ = webKbOpened_ = false;
    setKeyboardOpen(false);
  }
  overlay_ = Overlay::None;
  dueFor_ = DueFor::None;
  dateFor_ = DateFor::None;
  const Refresh close = closeRefresh();
  // What waited for the screen: not while going to sleep.
  if (std::strcmp(why, "sleep") == 0) return close;
  return moreRefresh(close, openWaiting());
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
  // A script's own items are told apart by their place, the rest by name.
  if (isScriptItem(menu, item)) return scriptItem(menu, item);
  if (onRecords() && menu == 0) return moreRefresh(recordMenuItem(item), closeRefresh());
  if (std::strcmp(name, "Preferences") == 0) {
    // Preferences from another app leaves that app: a full refresh.
    const bool leavingApp = screen_ != Screen::Launcher && screen_ != Screen::Prefs && screen_ != Screen::Snapshots;
    leaveMemo();
    if (leavingApp) saveAppState("app");
    if (leavingApp && screen_ == Screen::Reader) leaveReader();
    if (leavingApp && screen_ == Screen::Browser) leaveBrowser();
    leaveSnapshots();
    openApp(AppId::Prefs);
    if (leavingApp) return fullRefresh();
  } else if (std::strcmp(name, "Preferences…") == 0) {
    // The app's own Preferences dialog, over the screen as it is.
    openAppPrefs(screenAppPrefs());
  } else if (std::strcmp(name, "Display Options…") == 0) {
    // The launcher's own preferences, the same kind of dialog.
    openAppPrefs(launcherPrefs_);
  } else if (std::strcmp(name, "New Memo") == 0) {
    leaveMemo();
    newMemo();
  } else if (std::strcmp(name, "Delete Memo…") == 0) {
    deleting_ = Deleting::Memo;
    deleteReturn_ = Overlay::None;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Memo\"");
  } else if (std::strcmp(name, "New Task") == 0) {
    leaveMemo();
    screen_ = Screen::Tasks;
    newTask();
  } else if (std::strcmp(name, "Delete Task…") == 0 && !commitTaskEdit("menu")) {
    notSaved();
  } else if (std::strcmp(name, "Delete Task…") == 0) {
    deleting_ = Deleting::Task;
    deleteId_ = taskSel_;
    deleteReturn_ = Overlay::None;
    if (deleteId_ && tasks_.indexOf(deleteId_) >= 0) {
      overlay_ = Overlay::ConfirmDelete;
      log("ui: alert open title=\"Delete Task\"");
    }
  } else if (std::strcmp(name, "Delete Note…") == 0 && screen_ == Screen::EventNote) {
    deleting_ = Deleting::EventNote;
    deleteId_ = evNote_;
    deleteReturn_ = Overlay::None;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Note\"");
  } else if (std::strcmp(name, "Delete Note…") == 0) {
    deleting_ = Deleting::Note;
    deleteId_ = noteTask_;
    deleteReturn_ = Overlay::None;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Note\"");
  } else if (std::strcmp(name, "Purge…") == 0) {
    askPurge();
  } else if (std::strcmp(name, "New Event") == 0) {
    leaveMemo();
    screen_ = Screen::Datebook;
    newEvent("menu");
  } else if ((std::strcmp(name, "Delete Event…") == 0 || std::strcmp(name, "Go to Today") == 0 ||
              std::strcmp(name, "Go to Date…") == 0) &&
             !commitEventEdit("menu")) {
    notSaved();
  } else if (std::strcmp(name, "Delete Event…") == 0) {
    deleting_ = Deleting::Event;
    deleteId_ = dbSel_;
    deleteReturn_ = Overlay::None;
    if (deleteId_ && events_.indexOf(deleteId_) >= 0) {
      overlay_ = Overlay::ConfirmDelete;
      log("ui: alert open title=\"Delete Event\"");
    }
  } else if (std::strcmp(name, "Go to Today") == 0) {
    datebookShow(dbView_, today(), "menu");
  } else if (std::strcmp(name, "Go to Date…") == 0) {
    openDatebookDate(true);
  } else if (std::strcmp(name, "Recent Calculations…") == 0) {
    openCalcTape();
  } else if (std::strcmp(name, "Set Time…") == 0) {
    openSetTime("menu");
  } else if (std::strcmp(name, "Set Date…") == 0) {
    openSetDate("menu");
  } else if (std::strcmp(name, "Forget This Mac…") == 0) {
    overlay_ = Overlay::ConfirmForgetMac;
    log("ui: alert open title=\"Forget This Mac\"");
  } else if (std::strcmp(name, "Test Card") == 0) {
    fontsShowView(FontsView::Card, "menu");
  } else if (std::strcmp(name, "Library") == 0) {
    readerShowView(ReaderView::Library, "menu");
  } else if (std::strcmp(name, "Contents") == 0) {
    readerShowView(ReaderView::Contents, "menu");
  } else if (Refresh b = Refresh::None; screen_ == Screen::Browser && browserMenuItem(name, b)) {
    return moreRefresh(b, closeRefresh());
  } else if (std::strcmp(name, "Font…") == 0) {
    openReaderFont();
  } else if (std::strcmp(name, "Show Hidden Files") == 0 || std::strcmp(name, "Hide Hidden Files") == 0) {
    filesShowHidden(name[0] == 'S');
  } else if (std::strcmp(name, "Category…") == 0) {
    openAppCategory();
  } else if (std::strcmp(name, "About") == 0) {
    if (!cardIconAlert()) openAlert("About", "PxOS", "Version 0.2. MIT License.");
  } else {
    // Every item in a menu does what it says (2026-12-01): none reaches
    // here. The host tests check that no item logs this.
    log("ui: menu item unhandled name=\"%s\"", name);
  }
  // The menu closed, whatever opens.
  return closeRefresh();
}

const Font* const* App::popupItemFonts() const {
  static const Font* kItemFonts[fonts::kShownFamilyCount];
  // The Default font picker draws each font's name in that font, as a font
  // menu does; Fonts' family picker is the same list with the drafts after
  // it. An app's Font picker draws Default in the default font, then each
  // font in itself.
  const bool families = popupKind_ == PopupKind::FontFamily ||
                        (popupKind_ == PopupKind::TextOption &&
                         static_cast<TextOption>(popupControl_) == TextOption::DefaultFont);
  if (families) {
    for (int i = 0; i < fonts::kShownFamilyCount; ++i) kItemFonts[i] = fonts::shownFamily(i).standard;
    return kItemFonts;
  }
  if (popupKind_ == PopupKind::AppPref && prefsSpec().prefs[popupControl_].choices == fonts::kAppFontChoices) {
    for (int i = 0; i < fonts::kAppFontChoiceCount; ++i)
      kItemFonts[i] = fonts::family(fonts::appFont(static_cast<uint32_t>(i), settings_.fontFamily)).standard;
    return kItemFonts;
  }
  return nullptr;
}

int App::popupItems(const char* const** items) const {
  switch (popupKind_) {
    case PopupKind::AutoSleep:
      *items = kAutoSleepNames;
      return kAutoSleepChoiceCount;
    case PopupKind::Button:
      *items = isSideButton(static_cast<Control>(popupControl_)) ? actionListNames().side : actionListNames().slot;
      return isSideButton(static_cast<Control>(popupControl_)) ? kSideButtonActionCount : kFloatSlotActionCount;
    case PopupKind::TextOption: {
      const auto o = static_cast<TextOption>(popupControl_);
      *items = textOptionChoiceNames(o);
      return textOptionChoiceCount(o);
    }
    case PopupKind::Lowercase:
      *items = kYesNo;
      return 2;
    case PopupKind::KeyboardLayout:
      *items = kKeyboardLayoutNames;
      return kKeyboardLayoutCount;
    case PopupKind::Orientation:
      *items = kOrientationNames;
      return kOrientationCount;
    case PopupKind::BlackBorder:
      *items = kBorderWidthNames;
      return kBorderChoiceCount;
    case PopupKind::SleepScreen:
      *items = kSleepScreenNames;
      return kSleepScreenCount;
    case PopupKind::LightBrightness:
      *items = kLightBrightnessNames;
      return kLightSteps;
    case PopupKind::LightWarmth:
      *items = kLightWarmthNames;
      return kLightSteps;
    case PopupKind::AppPref: {
      const AppPref& p = prefsSpec().prefs[popupControl_];
      *items = appPrefChoices(p);
      return p.count;
    }
    case PopupKind::TaskPriority:
      *items = kTaskPriorityNames;
      return kTaskPriorities;
    case PopupKind::TaskDue:
      *items = kTaskDueNames;
      return 5;
    case PopupKind::ListCategory:
    case PopupKind::RecordCategory:
    case PopupKind::DetailsCategory:
    case PopupKind::AppCategory: {
      const int n = categoryChoices(popupKind_ == PopupKind::ListCategory);
      *items = catItems_.data();
      return n;
    }
    case PopupKind::FontFamily:
      *items = fonts::shownFamilyNames();
      return fonts::kShownFamilyCount;
    case PopupKind::FontStyle:
      *items = kFontsStyleNames;
      return fontsStyleCount();
    case PopupKind::ReaderOrder: {
      int n = 0;
      *items = readerOrders(n);
      return n;
    }
    case PopupKind::BrowserList: {
      int n = 0;
      *items = browserListNames(n);
      return n;
    }
    case PopupKind::PrefsPanel:
      *items = prefsPickerItems_.data();
      return static_cast<int>(prefsPickerItems_.size());
    case PopupKind::RecordField: {
      // A date's three, or the choices, and the one it has that is no
      // longer among them.
      const CardAppRecords& r = *records();
      const CardField& f = r.fields.fields[static_cast<size_t>(popupControl_)];
      const store::Text& v = r.draft.values[static_cast<size_t>(popupControl_)];
      r.items = {"Today", "Choose date…", "No date"};
      if (f.type == FieldType::Choice) {
        r.items.clear();
        for (const std::string& c : f.choices) r.items.push_back(c.c_str());
        if (!v.empty() && std::find(f.choices.begin(), f.choices.end(), std::string_view(v)) == f.choices.end())
          r.items.push_back(v.c_str());
      }
      *items = r.items.data();
      return static_cast<int>(r.items.size());
    }
  }
  return 0;
}

int App::popupSelected() const {
  switch (popupKind_) {
    case PopupKind::AutoSleep:
      for (int i = 0; i < kAutoSleepChoiceCount; ++i)
        if (kAutoSleepChoices[i] == settings_.autoSleepMinutes) return i;
      return 0;
    case PopupKind::Button: {
      int n = 0;
      const ButtonAction* list = controlActions(static_cast<Control>(popupControl_), n);
      for (int i = 0; i < n; ++i)
        if (list[i] == settings_.buttons[popupControl_]) return i;
      return 0;
    }
    case PopupKind::TextOption:
      return textOptionValue(settings_, static_cast<TextOption>(popupControl_));
    case PopupKind::Lowercase:
      return settings_.showLowercase ? 0 : 1;
    case PopupKind::KeyboardLayout:
      return static_cast<int>(settings_.keyboardLayout);
    case PopupKind::Orientation:
      return static_cast<int>(orientation());
    case PopupKind::BlackBorder:
      return std::max(0, borderChoice(settings_.border.px[popupControl_]));
    case PopupKind::SleepScreen:
      return static_cast<int>(settings_.sleepScreen);
    case PopupKind::LightBrightness:
      return settings_.lightBrightness;
    case PopupKind::LightWarmth:
      return settings_.lightWarmth;
    case PopupKind::AppPref:
      return static_cast<int>(prefsDraft_[static_cast<size_t>(popupControl_)]);
    case PopupKind::TaskPriority: {
      Task t;
      return tasks_.find(taskPopupId_, t) ? t.priority - 1 : 0;
    }
    case PopupKind::TaskDue: {
      // The choice that says the date the task has: Choose date… for any
      // other.
      Task t;
      const int32_t due = popupInDetails_ ? detailsDraft_.due : tasks_.find(taskPopupId_, t) ? t.due : kNoDate;
      const int32_t d = today();
      return due == d ? 0 : due == d + 1 ? 1 : due == d + 7 ? 2 : due == kNoDate ? 3 : 4;
    }
    case PopupKind::ListCategory:
    case PopupKind::RecordCategory:
    case PopupKind::DetailsCategory:
    case PopupKind::AppCategory: {
      // The category the list shows, the memo is in, Details holds, or
      // App > Category… holds for the row's app.
      const int app = catApp();
      const uint32_t v = popupKind_ == PopupKind::ListCategory     ? showing(app)
                         : onRecords()                             ? records()->draft.category
                         : popupKind_ == PopupKind::RecordCategory ? draftCategory_
                         : popupKind_ == PopupKind::AppCategory    ? appCatDraft_[static_cast<size_t>(appCatRow_)]
                         : app == kCatTasks                        ? detailsDraft_.category
                                                                   : memoDetailsCat_;
      // Its place among the choices (categoryChoices()), worked out from
      // the list rather than by making them again, which would move the
      // names a caller holds from popupItems().
      const bool all = popupKind_ == PopupKind::ListCategory;
      const store::CategoryList& l = catList();
      if (all && v == kAllCategories) return 0;
      for (int i = 0; i < l.count(); ++i)
        if (l.at(i).number == v) return i + (all ? 1 : 0);
      return l.count() + (all ? 1 : 0);  // Unfiled, and a number gone, which shows as Unfiled
    }
    case PopupKind::FontFamily:
      return fontsFamily_;
    case PopupKind::FontStyle:
      return fontsStyle_;
    case PopupKind::ReaderOrder:
      return readerOrder();
    case PopupKind::BrowserList:
      return static_cast<int>(browser().shown);
    case PopupKind::PrefsPanel:
      for (size_t i = 0; i < prefsPickerPanels_.size(); ++i)
        if (prefsPickerPanels_[i] == static_cast<int>(prefsPanel_)) return static_cast<int>(i);
      return 0;
    case PopupKind::RecordField: {
      const CardField& f = records()->fields.fields[static_cast<size_t>(popupControl_)];
      const std::string_view v(records()->draft.values[static_cast<size_t>(popupControl_)]);
      if (f.type == FieldType::Date) return v.empty() ? 2 : v == isoDay(today()) ? 0 : 1;
      const auto at = std::find(f.choices.begin(), f.choices.end(), v);
      return v.empty() ? 0 : static_cast<int>(at - f.choices.begin());
    }
  }
  return 0;
}

App::Overlay App::popupDialog() const {
  if (popupKind_ == PopupKind::AppPref) return Overlay::AppPrefs;
  if (popupKind_ == PopupKind::TaskDue && popupInDetails_) return Overlay::TaskDetails;
  if (popupKind_ == PopupKind::DetailsCategory) return catApp() == kCatTasks ? Overlay::TaskDetails : Overlay::MemoDetails;
  if (popupKind_ == PopupKind::AppCategory) return Overlay::AppCategory;
  return Overlay::None;
}

// `anchor` is where the current value's text starts (x, top), in the area's
// coordinates, where the screen draws it: Preferences is drawn shifted by
// prefsDx() and scrolled by prefsShift(). The popup opens with the current
// choice over it, as Palm's popup lists did; in a list of two columns, the
// choice's column is over it.
Refresh App::openPopup(PopupKind kind, int control, const Rect& anchor) {
  popupKind_ = kind;
  popupControl_ = control;
  const char* const* items;
  const int n = popupItems(&items);
  const int sel = popupSelected();
  // A dialog's picker keeps its list above the keyboard, as the dialog is;
  // a dialog too tall for that sits over the keys, and its list may too.
  const Overlay under = popupDialog();
  const bool inDialog = under != Overlay::None;
  const Rect dialog = under == Overlay::AppPrefs      ? appPrefsRect()
                      : under == Overlay::MemoDetails ? memoDetailsRect()
                      : under == Overlay::AppCategory ? appCatRect()
                                                      : taskDetailsRect();
  const Size fit = inDialog && dialog.bottom() <= contentBottom() ? Size{area().w, contentBottom()} : area();
  // Its items laid out for the screen's line, the chosen one's text over
  // the picker's.
  const LineLayout l = layout();
  // The Buttons panel's action list shows each action's icon on a tile
  // (kIconTileH tall) before its name, so its rows are at least that and
  // 4 px each side.
  const bool icons = kind == PopupKind::Button;
  popupItemH_ = chrome::popupItemHeight(n, fit, l);
  if (icons) popupItemH_ = std::max(popupItemH_, chrome::kIconTileH + 8);
  // Two columns too wide for the area (a wide font's names): one column of
  // the shortest rows the tiles allow, when it fits.
  if (icons && chrome::popupRect(0, 0, items, n, fit, popupItemH_, popupItemFonts(), l, icons).w > fit.w - 16 &&
      chrome::popupColumnRows(n, fit, chrome::kIconTileH + 8) == n)
    popupItemH_ = chrome::kIconTileH + 8;
  const int rows = chrome::popupColumnRows(n, fit, popupItemH_);
  const Rect box = chrome::popupRect(0, 0, items, n, fit, popupItemH_, popupItemFonts(), l, icons);
  const int colW = box.w / ((n + rows - 1) / rows);
  const int textIn = icons ? 8 + chrome::kIconTileW + 6 : l.px(24);
  popupBox_ = chrome::popupRect(anchor.x - textIn - colW * (sel / rows),
                                anchor.y - 6 - l.popupTextTop(popupItemH_) - popupItemH_ * (sel % rows), items, n, fit,
                                popupItemH_, popupItemFonts(), l, icons);
  overlay_ = Overlay::Popup;
  static const char* const kKinds[] = {"auto_sleep",      "button",
                                       "text",          "lowercase",       "keyboard_layout",
                                       "orientation",   "light_brightness", "light_warmth",
                                       "app_pref",      "task_priority",   "task_due",        "list_category",
                                       "record_category", "details_category", "app_category",  "font_family",
                                       "font_style",    "black_border",
                                       "prefs_panel",   "record_field",    "reader_order",
                                       "sleep_screen",  "browser_list"};
  log("ui: popup open kind=%s control=%d", kKinds[static_cast<int>(kind)], control);
  return Refresh::Fast;
}

Refresh App::popupChosen(int index) {
  const char* const* items;
  popupItems(&items);
  switch (popupKind_) {
    case PopupKind::ListCategory:
    case PopupKind::RecordCategory:
    case PopupKind::DetailsCategory:
    case PopupKind::AppCategory:
    case PopupKind::RecordField:
      // The owner's words: which, by its place.
      log("ui: popup choose item=%d", index + 1);
      break;
    case PopupKind::AppPref:
      // The stored word, as settings.txt has it, whatever the popup shows
      // (Datebook's hours, on the 12-hour clock).
      log("ui: popup choose=\"%s\"", prefsSpec().prefs[popupControl_].choices[index]);
      break;
    default:
      log("ui: popup choose=\"%s\"", items[index]);
  }
  switch (popupKind_) {
    case PopupKind::ListCategory:
    case PopupKind::RecordCategory:
    case PopupKind::DetailsCategory:
    case PopupKind::AppCategory:
      return categoryChosen(index);
    case PopupKind::AppPref:
      // Into the dialog's copy; OK applies it. Back to the dialog.
      prefsDraft_[static_cast<size_t>(popupControl_)] = static_cast<uint32_t>(index);
      overlay_ = Overlay::AppPrefs;
      return Refresh::Fast;
    case PopupKind::TaskPriority: {
      Task t;
      if (tasks_.find(taskPopupId_, t) && t.priority != index + 1) {
        t.priority = static_cast<uint8_t>(index + 1);
        log("ui: task priority id=%08lx priority=%d", static_cast<unsigned long>(t.id), index + 1);
        const Refresh r = saveTask(t, "priority");
        if (overlay_ == Overlay::Alert) return moreRefresh(r, closeRefresh());
      }
      break;
    }
    case PopupKind::TaskDue:
      return chooseDue(index);
    case PopupKind::RecordField:
      return fieldChosen(index);
    case PopupKind::FontFamily:
      fontsChoose(index, fontsStyle_, "picker");
      break;
    case PopupKind::FontStyle:
      fontsChoose(fontsFamily_, index, "picker");
      break;
    case PopupKind::AutoSleep:
      if (settings_.autoSleepMinutes != kAutoSleepChoices[index]) {
        settings_.autoSleepMinutes = static_cast<uint8_t>(kAutoSleepChoices[index]);
        settingsChanged_ = true;
      }
      break;
    case PopupKind::Button: {
      // Any control may take any action, but Home stays on at least one.
      // Never refused: taking Home off the last control moves it
      // (homeTarget()), and the panel's Home line says where.
      const auto c = static_cast<Control>(popupControl_);
      int n = 0;
      const ButtonAction* list = controlActions(c, n);
      if (index >= 0 && index < n && setControlAction(settings_.buttons, c, list[index]) != SetResult::Unchanged)
        settingsChanged_ = true;
      break;
    }
    case PopupKind::TextOption: {
      const auto o = static_cast<TextOption>(popupControl_);
      if (textOptionValue(settings_, o) != index) {
        setTextOption(settings_, o, index);
        settingsChanged_ = true;
        // A new default font shows at once, on the panel and its preview.
        if (o == TextOption::DefaultFont) useFontFamily("preferences");
      }
      break;
    }
    case PopupKind::Orientation: {
      // A new orientation closes the popup and turns the screen, with one
      // full refresh; the one already held closes it as any choice does.
      const Refresh r = turnTo(static_cast<Orientation>(index), "preferences");
      if (r != Refresh::None) return r;
      break;
    }
    case PopupKind::BlackBorder: {
      // A new width closes the popup and lays the screen out again, with
      // one full refresh; the one already set closes it as any choice does.
      Border b = settings_.border;
      b.px[popupControl_] = kBorderWidths[index];
      const Refresh r = setBorder(b, "preferences");
      if (r != Refresh::None) return r;
      break;
    }
    case PopupKind::ReaderOrder:
      readerChooseOrder(index);
      break;
    case PopupKind::BrowserList:
      browserChooseList(index);
      break;
    case PopupKind::SleepScreen:
      if (settings_.sleepScreen != static_cast<SleepScreen>(index)) {
        settings_.sleepScreen = static_cast<SleepScreen>(index);
        settingsChanged_ = true;
        log("ui: sleep_screen choice=%s why=preferences", sleepScreenKey(settings_.sleepScreen));
        if (settings_.sleepScreen != SleepScreen::BookCover) dropSleepCover("choice");
      }
      break;
    case PopupKind::PrefsPanel: {
      // Straight to the panel chosen, from its first page; the one shown
      // closes the popup as any choice does.
      const int p = prefsPickerPanels_[static_cast<size_t>(index)];
      if (p != static_cast<int>(prefsPanel_)) openPrefsPanel(p, "picker");
      break;
    }
    case PopupKind::Lowercase:
      if (settings_.showLowercase != (index == 0)) {
        settings_.showLowercase = index == 0;
        settingsChanged_ = true;
      }
      break;
    case PopupKind::KeyboardLayout: {
      const auto l = static_cast<KeyboardLayout>(index);
      if (settings_.keyboardLayout != l) {
        settings_.keyboardLayout = l;
        settingsChanged_ = true;
        if (keyboard::isLetters(kbLayout_)) kbLayout_ = lettersLayout();
      }
      break;
    }
    case PopupKind::LightBrightness:
    case PopupKind::LightWarmth: {
      // A brightness or a warmth turns the light on too, so the choice is
      // seen at once.
      Settings was = settings_;
      (popupKind_ == PopupKind::LightBrightness ? settings_.lightBrightness : settings_.lightWarmth) =
          static_cast<uint8_t>(index);
      settings_.lightOn = true;
      if (!(settings_ == was)) {
        settingsChanged_ = true;
        logLight("preferences");
      }
      break;
    }
  }
  return closeOverlay("chosen");
}

// --- Input --------------------------------------------------------------------

Refresh App::noteRefresh(Refresh r) {
  // What was typed on a screen now left, by whatever way, and not saved.
  if (notSavedWaiting_.second && overlay_ == Overlay::None && !asleep_ && pressedCell_ < 0) {
    r = moreRefresh(r, openAlert(notSavedWaiting_.first.c_str(), "Not saved", notSavedWaiting_.second));
    notSavedWaiting_.second = nullptr;
  }
  // A card app left, the same.
  if (card_ && screen_ != Screen::Script && !onRecords()) closeCardApp("left");
  // One about to be drawn, with nothing over it: as of now.
  if (records()) {
    if (screen_ == Screen::Records && r != Refresh::None && overlay_ == Overlay::None) updateFoot();
  } else if (card_) {
    if (r != Refresh::None && overlay_ == Overlay::None && !card_->fresh && updateScript() && screen_ != Screen::Script)
      r = fullRefresh();
    card_->fresh = false;
  }
  // What a drag near the right edge began on is drawn again.
  if (r != Refresh::None) r = moreRefresh(r, dropScroll("redraw"));
  if (r != Refresh::None && r != Refresh::CursorLine) redrawAll_ = true;
  return r;
}

Refresh App::storageChanged() {
  if (asleep_) return Refresh::None;
  const Refresh op = followOp();
  if (op != Refresh::None) return noteRefresh(op);
  if (!onPanel(PrefsPanel::Storage) || overlay_ != Overlay::None) return Refresh::None;
  log("ui: storage changed");
  return noteRefresh(Refresh::Fast);
}

// A key, a tap or a release is taken in the screen's font, as the screen
// is drawn in it: what it measures (a picker's width, a popup's) is what
// was drawn.
Refresh App::key(Key k, uint32_t nowMs) {
  nowMs_ = nowMs;
  const UseFont use(*this, screenFont());
  // A picture's view: any key goes back to the page, and does nothing else.
  if (readerPicture_ >= 0) return noteRefresh(closeReaderPicture("key"));
  dropContent("key");
  const Refresh was = dropScroll("key");
  return noteRefresh(moreRefresh(was, keyAny(k)));
}

Refresh App::tap(int x, int y, uint32_t nowMs) {
  nowMs_ = nowMs;
  const UseFont use(*this, screenFont());
  // A picture's view: a tap anywhere goes back to the page.
  if (readerPicture_ >= 0) return noteRefresh(closeReaderPicture("tap"));
  dropContent("touch");  // the last one's lift was missed
  const Refresh was = dropScroll("touch");
  const Point p = portraitToScreen(orientation(), x, y);
  return noteRefresh(moreRefresh(was, tapAny(p.x, p.y)));
}

Refresh App::release(int x, int y, uint32_t heldMs, uint32_t nowMs) {
  nowMs_ = nowMs;
  const UseFont use(*this, screenFont());
  if (scroll_.on()) return liftScroll(x, y, heldMs);
  if (content_.on()) return liftContent(x, y, heldMs);
  return Refresh::None;
}

Control controlForKey(Key k, Orientation o) {
  if (k == Key::BottomButton) return Control::BottomButton;
  // The one rule for the side buttons when turned (docs/orientation.md):
  // held right edge up, the two trade, so the upper one (the Right button,
  // if they sit on the long edges as the design assumed) runs what the Left
  // button's row sets, Page up by default, and the lower one Page down.
  // Right edge down puts the Left button on top already. Turned, the
  // Buttons panel names the rows Upper button and Lower button.
  const bool left = k == Key::LeftButton;
  const bool trade = o == Orientation::RightEdgeUp;
  return left != trade ? Control::LeftButton : Control::RightButton;
}

Refresh App::keyAny(Key k) {
  static const char* const kKeys[] = {"bottom", "left", "right"};
  const Control c = controlForKey(k, orientation());
  // The home button is Home, whatever its byte in the record says.
  const ButtonAction a = c == Control::BottomButton ? ButtonAction::Home : settings_.buttons[static_cast<int>(c)];
  log("ui: key %s action=\"%s\"", kKeys[static_cast<int>(k)], controlActionName(c, a));
  return runAction(a, false);
}

Refresh App::holdHome(uint32_t nowMs) {
  nowMs_ = nowMs;
  const UseFont use(*this, screenFont());
  if (readerPicture_ >= 0) return noteRefresh(closeReaderPicture("key"));
  dropContent("key");
  const Refresh was = dropScroll("key");
  log("ui: key bottom hold");
  return noteRefresh(moreRefresh(was, openFloatingBar()));
}

Refresh App::tapAny(int x, int y) {
  // A tap on the black border is taken where the area meets it, so what
  // is drawn along the area's edge keeps the border's reach as well.
  if (border().any()) {
    const Rect a = fullScreen() ? chrome::borderedScreenRect(orientation(), border()) : wholeAreaRect();
    x = std::clamp(x, a.x, a.right() - 1);
    y = std::clamp(y, a.y, a.bottom() - 1);
  }
  // The keyboard strip, turned: a key, wherever the screen is.
  // With anything open over the screen, it is a tap outside that.
  if (stripOpen() && overlay_ != Overlay::FloatingBar &&
      (overlay_ == Overlay::None || overlay_ == Overlay::NameCategory || overlay_ == Overlay::WifiText ||
       overlay_ == Overlay::WebAddress || overlay_ == Overlay::InstapaperToken) &&
      stripKeysRect().contains(x, y)) {
    const Rect k = stripKeysRect();
    const keyboard::Key* key = keyboard::stripKeyHit(kbLayout_, x - k.x, y - k.y);
    if (!key) return Refresh::None;
    if (overlay_ == Overlay::NameCategory) return nameCategoryKey(*key);
    if (overlay_ == Overlay::WifiText) return wifiDialogKey(*key);
    if (overlay_ == Overlay::WebAddress) return webAddressKey(*key);
    if (overlay_ == Overlay::InstapaperToken) return instapaperTokenKey(*key);
    return editing() ? pressKey(*key) : keyOnScreen(*key);
  }
  // Everything else is in the app area, in its coordinates.
  x -= areaRect().x;
  y -= areaRect().y;
  if (overlay_ != Overlay::None) return tapOverlay(x, y);
  // Near the right edge, or on a book's line, nothing yet: a drag there
  // scrolls.
  if (beginScroll(x, y) || beginReaderLine(x, y)) return Refresh::None;
  // On a paged screen's content, nothing yet either: a flick there turns a
  // page, and a tap is taken when it lifts or keeps still (flick.h).
  if (beginContentFlick(x, y)) return Refresh::None;
  return tapArea(x, y);
}

Refresh App::tapArea(int x, int y) { return tapScreen(x, y); }

Refresh App::tapScreen(int x, int y) {
  // Full screen with its bars hidden: the whole screen is the page's.
  if (barsHidden()) return tapReader(x, y);
  // The category picker, or a Preferences panel's picker of panels, and
  // Datebook's arrows; then anywhere else on the title row opens the menu
  // bar, as on Palm OS 3.5
  // (docs/without-the-device-bar.md, "An app's title row").
  // The launcher's bar: its category pill (a finger's room round it), then
  // anywhere else on the bar's band opens the menus, as an app's title row.
  if (screen_ == Screen::Launcher) {
    if (chrome::launcherCategoryTap(titlePickerValue().c_str(), area()).contains(x, y)) return tapTitlePicker();
    if (y >= 0 && y < chrome::kLauncherTop) return toggleMenu();
  }
  const chrome::TitleRow row = titleRow();
  if (titlePickerTaps()) {
    const std::string value = titlePickerValue();
    const Rect picker = chrome::titlePickerRect(value.c_str(), area(), row);
    if (picker.contains(x, y)) return tapTitlePicker();
  }
  // Datebook's previous and next arrows keep the title row's right.
  if (screen_ == Screen::Datebook && (datebookArrow(0).contains(x, y) || datebookArrow(1).contains(x, y)))
    return tapDatebook(x, y);
  // The Browser's Back keeps the title row's left, on a page, and Save its
  // place before the page's number.
  if (screen_ == Screen::Browser && browser().page && browserBackRect().contains(x, y)) return browserBack();
  if (screen_ == Screen::Browser && browser().page && browserSaveRect().contains(x, y)) {
    browserSetSaved(!browserSaved());
    return Refresh::Fast;
  }
  if (y >= 0 && y < row.h) return toggleMenu();
  if (inEditor()) return tapMemoView(x, y);
  if (kbBelow() && y >= kbRuleY()) {
    const keyboard::Key* k = keyboard::keyHit(kbLayout_, x - kbShiftX(), y - kbShiftY());
    if (k && k->kind == keyboard::KeyKind::Hide) return hideKey();
    return k ? keyOnScreen(*k) : Refresh::None;
  }
  if (scrollBarShown()) {
    if (chrome::scrollUpArrow(area().w, scrollTop()).contains(x, y)) return page(-1);
    if (chrome::scrollDownArrow(scrollBottom(), area().w).contains(x, y)) return page(+1);
  }
  switch (screen_) {
    case Screen::Count:
      break;
    case Screen::Launcher:
      return tapLauncher(x, y);
    case Screen::Memos:
      return tapMemos(x, y);
    case Screen::MemoView:
    case Screen::TaskNote:
    case Screen::EventNote:
    case Screen::RecordNote:
      return tapMemoView(x, y);
    case Screen::Records:
      return tapRecords(x, y);
    case Screen::RecordPage:
    case Screen::RecordEdit:
      return tapRecord(x, y);
    case Screen::Tasks:
      return tapTasks(x, y);
    case Screen::Datebook:
      return tapDatebook(x, y);
    case Screen::Prefs: {
      if (prefsIndex_) {
        const int e = prefsIndexLayout().entryAt(prefsPage_, x, y);
        return e < 0 ? Refresh::None : openPrefsPanel(prefsCatalog_->entries[e].panel, "index");
      }
      // Done and Default, under the panel's window.
      if (prefsDoneButton().contains(x, y)) return prefsDone();
      if (prefsHasDefault() && prefsDefaultButton().contains(x, y)) return prefsDefault();
      if (y >= prefsWindowBottom()) return Refresh::None;
      // The panel is drawn shifted across, and scrolled when it is taller
      // than the window: a tap is where the panel lays it out.
      return tapPrefs(x - prefsDx(), y + prefsShift());
    }
    case Screen::Snapshots:
      return tapSnapshots(x, y);
    case Screen::Calc:
      return tapCalc(x, y);
    case Screen::Script:
      return tapScript(x, y);
    case Screen::Clock:
      return Refresh::None;  // the face takes no tap: Options sets the time
    case Screen::Timer:
      return tapTimer(x, y);
    case Screen::Fonts:
      return tapFonts(x, y);
    case Screen::Sync:
      return tapSync(x, y);
    case Screen::Drive:
      return tapDrive(x, y);
    case Screen::Reader:
      return tapReader(x, y);
    case Screen::Browser:
      return tapBrowser(x, y);
    case Screen::Files:
      return tapFiles(x, y);
  }
  return Refresh::None;
}

Refresh App::tapLauncher(int x, int y) {
  const int at = launcherCellAt(x, y);
  if (at < 0) return Refresh::None;
  const int cell = launcherPage_ * launcherPerPage() + at;
  const std::vector<int> shown = launcherShown();
  if (cell >= static_cast<int>(shown.size())) return Refresh::None;
  // The cell on screen, which afterRefresh() opens.
  pressedCell_ = cell;
  log("ui: press app=%s", (*launcherApps_)[static_cast<size_t>(shown[static_cast<size_t>(cell)])].name);
  return Refresh::Fast;
}

Refresh App::afterRefresh(uint32_t nowMs) {
  nowMs_ = nowMs;
  if (pressedCell_ < 0) return Refresh::None;
  const std::vector<int> shown = launcherShown();
  if (pressedCell_ >= static_cast<int>(shown.size())) {
    pressedCell_ = -1;
    return Refresh::None;
  }
  return noteRefresh(openLauncherApp(shown[static_cast<size_t>(pressedCell_)]));
}

Refresh App::openLauncherApp(int i) {
  const LauncherApp& a = (*launcherApps_)[static_cast<size_t>(i)];
  return a.card >= 0 ? openCardApp(a.card) : openApp(a.id);
}

// --- The launcher's categories (docs/launcher.md) ----------------------------------

uint32_t App::launcherAppCategory(int i) const {
  return cats_.memberOf(kCatLauncher, (*launcherApps_)[static_cast<size_t>(i)].key);
}

std::vector<int> App::launcherShown() const {
  std::vector<int> out;
  const int n = static_cast<int>(launcherApps_->size());
  for (int i = 0; i < n; ++i)
    if (launcherShowing_ == kAllCategories || launcherAppCategory(i) == launcherShowing_) out.push_back(i);
  return out;
}

int App::launcherAppsIn(uint32_t category) const {
  int count = 0;
  const int n = static_cast<int>(launcherApps_->size());
  for (int i = 0; i < n; ++i) count += launcherAppCategory(i) == category ? 1 : 0;
  return count;
}

void App::showLauncherCategory(uint32_t category, const char* why) {
  setShowing(kCatLauncher, category);
  launcherPage_ = 0;
  const uint32_t c = launcherShowing_;
  const uint32_t v[1] = {c == kAllCategories ? 0u : c + 1};
  setAppState(launcherState_, v);
  log("ui: launcher category=%s apps=%d why=%s", categoryLogName(c).c_str(), static_cast<int>(launcherShown().size()),
      why);
}

void App::loadLauncherState() {
  if (launcherState_ < 0) return;
  const uint32_t c = appPrefs_.get(launcherState_, kLauncherStateCategory);
  // One deleted since shows All.
  setShowing(kCatLauncher, c == 0 ? kAllCategories : c - 1);
  const int pages = (static_cast<int>(launcherShown().size()) + launcherPerPage() - 1) / launcherPerPage();
  launcherPage_ = std::max(0, std::min(launcherPage_, pages - 1));
}

Refresh App::homeStep() {
  // The categories A to Z, then Unfiled, then All, and round again; one
  // with no apps is passed by. All always has them.
  const store::CategoryList& l = cats_.list(kCatLauncher);
  std::vector<uint32_t> order;
  for (int i = 0; i < l.count(); ++i) order.push_back(l.at(i).number);
  order.push_back(store::kUnfiled);
  order.push_back(kAllCategories);
  size_t at = order.size() - 1;
  for (size_t i = 0; i < order.size(); ++i)
    if (order[i] == launcherShowing_) at = i;
  for (size_t step = 1; step <= order.size(); ++step) {
    const uint32_t c = order[(at + step) % order.size()];
    if (c != kAllCategories && launcherAppsIn(c) == 0) continue;
    if (c == launcherShowing_) {
      log("ui: home already_launcher");
      return Refresh::None;
    }
    showLauncherCategory(c, "home");
    return Refresh::Fast;
  }
  return Refresh::None;
}

Refresh App::tapMemos(int x, int y) {
  if (newButton().contains(x, y)) return newMemo();
  const int listTop = memoTypeIn(memosFont()).listTop;
  if (y >= listTop && y < listTop + listRowsPerPage() * memoRowH() && x < area().w - 28) {
    const int i = memosPage_ * listRowsPerPage() + (y - listTop) / memoRowH();
    if (i < book_.count()) {
      log("ui: memo tap index=%d", i + 1);
      return openMemo(i);
    }
  }
  return Refresh::None;
}

Refresh App::tapPrefs(int x, int y) {
  // A popup's anchor, from where the panel lays it out to where it is drawn.
  const auto formAnchor = [this](int ax, int top) { return Rect{ax + prefsDx(), top - prefsShift(), 0, 0}; };
  if (prefsPanel_ == PrefsPanel::General) {
    const DateTime t = now(nowMs_);
    if (toggleRow(Toggle::Clock).band.contains(x, y)) return tapToggle(Toggle::Clock, x);
    const Rect timeField = setTimeBox();
    const Rect dateField = formBox(generalTop(1));
    // A clock that is not known is set whole: the time, then the date.
    if (!clockKnown_ && (timeField.contains(x, y) || dateField.contains(x, y))) return askForClock("prefs");
    if (timeField.contains(x, y)) {
      editHour_ = t.hour;
      editMinute_ = t.minute;
      editField_ = 1;
      overlay_ = Overlay::SetTime;
      log("ui: dialog open name=set_time");
      return Refresh::Fast;
    }
    if (dateField.contains(x, y)) {
      editDay_ = t.day;
      editMonth_ = t.month;
      editYear_ = t.year;
      editField_ = 0;
      dueFor_ = DueFor::None;
      overlay_ = Overlay::SetDate;
      log("ui: dialog open name=set_date");
      return Refresh::Fast;
    }
    if (formBox(generalTop(2)).contains(x, y))
      return openPopup(PopupKind::AutoSleep, 0, formAnchor(formValueX(), generalTop(2)));
    if (formBox(generalTop(3)).contains(x, y))
      return openPopup(PopupKind::Orientation, 0, formAnchor(formValueX(), generalTop(3)));
    if (toggleRow(Toggle::DeveloperMode).band.contains(x, y)) return tapToggle(Toggle::DeveloperMode, x);
    return Refresh::None;
  }
  if (prefsPanel_ == PrefsPanel::Storage) return tapStorage(x, y);
  if (prefsPanel_ == PrefsPanel::Wifi) return tapWifi(x, y);
  if (prefsPanel_ == PrefsPanel::Light) {
    if (toggleRow(Toggle::Light).band.contains(x, y)) return tapToggle(Toggle::Light, x);
    const PopupKind kinds[2] = {PopupKind::LightBrightness, PopupKind::LightWarmth};
    for (int row = 1; row < 3; ++row)
      if (formBox(lightTop(row)).contains(x, y))
        return openPopup(kinds[row - 1], 0, formAnchor(formValueX(), lightTop(row)));
    return Refresh::None;
  }
  if (prefsPanel_ == PrefsPanel::Display) {
    if (toggleRow(Toggle::Appearance).band.contains(x, y)) return tapToggle(Toggle::Appearance, x);
    if (const Rect box = sleepScreenBox(); box.contains(x, y))
      return openPopup(PopupKind::SleepScreen, 0, formAnchor(box.x + 16, sleepScreenTop()));
    for (int e = 0; e < kEdgeCount; ++e) {
      const int top = borderRowTop(e);
      if (formBox(top).contains(x, y)) return openPopup(PopupKind::BlackBorder, e, formAnchor(formValueX(), top));
    }
    return Refresh::None;
  }
  if (prefsPanel_ == PrefsPanel::Keyboard) {
    if (formBox(formTop(0)).contains(x, y))
      return openPopup(PopupKind::KeyboardLayout, 0, formAnchor(formValueX(), formTop(0)));
    if (formBox(formTop(1)).contains(x, y))
      return openPopup(PopupKind::Lowercase, 0, formAnchor(formValueX(), formTop(1)));
    return Refresh::None;
  }
  if (prefsPanel_ == PrefsPanel::Text) {
    for (int o = 0; o < kTextOptionCount; ++o) {
      const auto opt = static_cast<TextOption>(o);
      (void)opt;
      if (formBox(formTop(o)).contains(x, y))
        return openPopup(PopupKind::TextOption, o, formAnchor(formValueX(), formTop(o)));
    }
    return Refresh::None;
  }
  if (prefsPanel_ == PrefsPanel::FloatingBar) return tapFloatingBarPanel(x, y);
  return tapButtonsPanel(x, y);
}

// A toggle's row tapped at `x`: a word selects its state, and the one
// already selected does nothing; the label flips it.
Refresh App::tapToggle(Toggle t, int x) {
  static constexpr const char* kNames[] = {"developer_mode", "light", "wifi", "clock", "appearance"};
  const bool was = toggleOn(t);
  const int word = toggleRow(t).wordAt(x);
  const bool on = word < 0 ? !was : word == 1;
  if (on == was || (t == Toggle::Wifi && !wifi_)) return Refresh::None;
  log("ui: toggle name=%s on=%d", kNames[static_cast<int>(t)], on ? 1 : 0);
  switch (t) {
    case Toggle::DeveloperMode:
      settings_.developerMode = on;
      settingsChanged_ = true;
      log("ui: developer_mode %s why=preferences", on ? "on" : "off");
      break;
    case Toggle::Light:
      settings_.lightOn = on;
      settingsChanged_ = true;
      logLight("preferences");
      break;
    case Toggle::Wifi:
      wifi_->setEnabled(on);
      // On: the networks in range at once.
      if (on) wifi_->scan();
      break;
    case Toggle::Clock:
      settings_.timeFormat = on ? TimeFormat::TwentyFourHour : TimeFormat::TwelveHour;
      settingsChanged_ = true;
      log("ui: time_format %s why=preferences", timeFormatName(settings_.timeFormat));
      break;
    case Toggle::Appearance:
      return setAppearance(on, "preferences");
  }
  return Refresh::Fast;
}

Refresh App::setAppearance(bool dark, const char* why) {
  // Every pixel of the area changes: a full refresh, so the panel leaves no
  // ghost of the other appearance.
  settings_.appearance = dark ? Appearance::Dark : Appearance::Light;
  settingsChanged_ = true;
  log("ui: appearance %s why=%s", dark ? "dark" : "light", why);
  return Refresh::Full;
}

Refresh App::prefsDefault() {
  if (prefsPanel_ == PrefsPanel::Text) {
    const Settings was = settings_;
    setTextDefaults(settings_);
    const bool changed = !(settings_ == was);
    settingsChanged_ |= changed;
    log("ui: text default changed=%d", changed ? 1 : 0);
    if (settings_.fontFamily != was.fontFamily) useFontFamily("default");
    return changed ? Refresh::Fast : Refresh::None;
  }
  const Settings was = settings_;
  const bool floating = prefsPanel_ == PrefsPanel::FloatingBar;
  if (floating)
    setFloatingBarDefaults(settings_);
  else
    setSideButtonDefaults(settings_);
  const bool changed = !(settings_ == was);
  settingsChanged_ |= changed;
  log("ui: %s default changed=%d", floating ? "floating_bar" : "buttons", changed ? 1 : 0);
  return changed ? Refresh::Fast : Refresh::None;
}

Refresh App::tapOverlay(int x, int y) {
  // A dialog is drawn shifted (dialogShift()): a tap is where it lays out.
  const Point d = overlayShift();
  x -= d.x;
  y -= d.y;
  switch (overlay_) {
    case Overlay::Menu: {
      int n;
      const chrome::Menu* m = menus(n);
      for (int i = 0; i < n; ++i) {
        if (!chrome::menuTitleRect(m, n, i, titleRow()).contains(x, y)) continue;
        if (i == openMenu_) return Refresh::None;
        openMenu_ = i;
        log("ui: menu open title=%s", m[i].title);
        return Refresh::Fast;
      }
      const int item = chrome::dropdownItemAt(m, n, openMenu_, x, y, area(), titleRow());
      if (item >= 0) return menuItem(openMenu_, item);
      return closeOverlay("tap_outside");
    }
    case Overlay::Popup: {
      const char* const* items;
      const int n = popupItems(&items);
      const int i = chrome::popupItemAt(popupBox_, n, x, y, popupItemH_);
      if (i >= 0) return popupChosen(i);
      if (popupDialog() != Overlay::None) {
        // Back to the dialog, which stays open under its list.
        log("ui: close overlay=popup why=tap_outside");
        overlay_ = popupDialog();
        return Refresh::Fast;
      }
      return closeOverlay("tap_outside");
    }
    case Overlay::EditCategories:
      return tapEditCategories(x, y);
    case Overlay::AppCategory:
      return tapAppCategory(x, y);
    case Overlay::NameCategory:
      return tapNameCategory(x, y);
    case Overlay::WifiText:
      return tapWifiDialog(x, y);
    case Overlay::WebAddress:
      return tapWebAddress(x, y);
    case Overlay::Instapaper:
      return tapInstapaper(x, y);
    case Overlay::InstapaperToken:
      return tapInstapaperToken(x, y);
    case Overlay::InstapaperUnavailable:
      return tapInstapaperUnavailable(x, y);
    case Overlay::CategoryQuestion:
      return tapCategoryQuestion(x, y);
    case Overlay::MemoDetails:
      return tapMemoDetails(x, y);
    case Overlay::AppPrefs:
      return tapAppPrefs(x, y);
    case Overlay::TaskDetails:
      return tapTaskDetails(x, y);
    case Overlay::EventDetails:
      return tapEventDetails(x, y);
    case Overlay::EventTime:
      return tapEventTime(x, y);
    case Overlay::CalcTape:
      return tapCalcTape(x, y);
    case Overlay::FileDetails:
      return tapFileDetails(x, y);
    case Overlay::ReaderFont:
      return tapReaderFont(x, y);
    case Overlay::FloatingBar:
      return tapFloatingBar(x, y);
    case Overlay::TimerDone:
      if (timerDoneOk().contains(x, y)) return dismissTimer("ok");
      return Refresh::None;
    case Overlay::ConfirmPurge: {
      if (confirmButton(1).contains(x, y)) return closeOverlay("cancel");
      if (!confirmButton(0).contains(x, y)) return Refresh::None;
      log("ui: purge confirmed done=%d", purgeCount_);
      store::Backups* b = storage_ ? storage_->backups() : nullptr;
      if (!b) {
        // No card copy at all (memory only): nothing to snapshot to.
        overlay_ = Overlay::None;
        purgeDone();
        return closeRefresh();
      }
      b->dismiss();
      b->snapshotFirst("purge");
      return startOp(Waiting::Purge);
    }
    case Overlay::SetTime:
      return tapSetTime(x, y);
    case Overlay::SetDate:
      return tapSetDate(x, y);
    case Overlay::Alert:
      if (alertDone().contains(x, y)) return closeOverlay("done");
      return Refresh::None;
    case Overlay::ConfirmDelete:
      return tapConfirmDelete(x, y);
    case Overlay::ConfirmRestart:
      return tapConfirmRestart(x, y);
    case Overlay::ConfirmForgetMac:
      if (confirmButton(1).contains(x, y)) return closeOverlay("cancel");
      if (!confirmButton(0).contains(x, y)) return Refresh::None;
      syncForgetMac_ = true;
      syncPaired_ = false;
      syncMac_.clear();
      syncChoices_.clear();
      return closeOverlay("forget");
    case Overlay::ConfirmImport:
      return tapConfirmImport(x, y);
    case Overlay::ConfirmRestore:
      return tapConfirmRestore(x, y);
    case Overlay::ConfirmMacRestore:
      return tapConfirmMacRestore(x, y);
    case Overlay::Busy:
      return Refresh::None;  // no button: it ends with its own alert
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
    if (editField_ == 0 && timeFormat() == TimeFormat::TwentyFourHour) {
      editHour_ = (editHour_ + d + 24) % 24;
    } else if (editField_ == 0) {
      const int h12 = (hour12(editHour_) - 1 + d + 12) % 12 + 1;  // 1..12
      editHour_ = h12 % 12 + (pm ? 12 : 0);
    } else {
      editMinute_ = (editMinute_ + d + 60) % 60;
    }
    return Refresh::Fast;
  }
  // am and pm are the 12-hour clock's: the 24-hour one's hour says which.
  if (timeFormat() == TimeFormat::TwelveHour && (kAm.contains(x, y) || kPm.contains(x, y))) {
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
    char buf[16];
    formatTime(t, TimeFormat::TwelveHour, buf, sizeof(buf));  // the log's form, whatever the clock shown
    log("ui: set_time %s", buf);
    if (settingClock_) {
      // The clock is not known: the date next, then both are set.
      editDay_ = t.day;
      editMonth_ = t.month;
      editYear_ = t.year;
      editField_ = 0;
      overlay_ = Overlay::SetDate;
      log("ui: dialog open name=set_date why=clock_not_set");
      return Refresh::Fast;
    }
    setClock(toSeconds(t));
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
  if (dateFor_ == DateFor::RecordField) return tapFieldDate(x, y);
  if (dateFor_ != DateFor::None) return tapDatebookDate(x, y);
  if (dueFor_ != DueFor::None && (kOk.contains(x, y) || kCancel.contains(x, y))) {
    // Due Date: the task's due date, not the clock.
    const bool ok = kOk.contains(x, y);
    const bool details = dueFor_ == DueFor::Details;
    if (ok) {
      const int32_t day = static_cast<int32_t>(daysFromCivil(editYear_, editMonth_, editDay_));
      log("ui: due_date %s", isoDay(day).c_str());
      setDueDate(day);
    }
    dueFor_ = DueFor::None;
    if (details) {
      log("ui: close overlay=set_date why=%s", ok ? "ok" : "cancel");
      overlay_ = Overlay::TaskDetails;
      return Refresh::Fast;
    }
    if (overlay_ == Overlay::Alert) return closeRefresh();  // not saved: the alert says so
    return closeOverlay(ok ? "ok" : "cancel");
  }
  if (kOk.contains(x, y)) {
    DateTime t = now(nowMs_);
    t.year = editYear_;
    t.month = editMonth_;
    t.day = editDay_;
    if (settingClock_) {
      // The time chosen a moment ago, from its minute.
      t.hour = editHour_;
      t.minute = editMinute_;
      t.second = 0;
    }
    char buf[16];
    formatDate(t, buf, sizeof(buf));
    log("ui: set_date %s", buf);
    setClock(toSeconds(t));
    return closeOverlay("ok");
  }
  if (kCancel.contains(x, y)) return closeOverlay("cancel");
  return Refresh::None;
}

// --- Drawing ------------------------------------------------------------------

Rect App::draw(Surface& s, uint32_t nowMs, bool keepUnchanged) const {
  s.setOrientation(orientation());
  const Rect screen = {0, 0, s.width(), s.height()};
  if (asleep_ && drawSleepPicture(s)) {
    // Upright: the surface stays so, and is presented so.
    changedRow_ = -2;
    redrawAll_ = true;  // the screen after it is drawn whole
    return {0, 0, s.width(), s.height()};
  }
  if (asleep_) {
    s.setOrientation(orientation());  // a picture that failed left it upright
    // White on black, the whole screen. Turned, the 480 px column of lines
    // is centered across the screen; drawSleep centers it down it.
    s.clear(kBlack);
    if (turned(orientation())) s.setShiftX((s.width() - kScreenW) / 2);
    drawSleep(s);
    s.setShiftX(0);
    changedRow_ = -2;
    redrawAll_ = true;  // the screen after it is drawn whole
    return screen;
  }
  if (readerPicture_ >= 0) {
    // A picture of a book's on the whole screen, over everything, as
    // itself in Dark (docs/reader.md#pictures-in-the-text).
    drawReaderPictureView(s);
    changedRow_ = -2;
    redrawAll_ = true;  // the screen after it is drawn whole
    return screen;
  }
  // Dark: the parts draw by dark mode's rules, still dark on light, and
  // what was drawn is turned over below (darkRect()).
  const chrome::DarkDrawing darkDrawing(dark());
  // Only a drag's wide bar moved: it covers all that is under it. Dark, the
  // part it redraws is turned back to light first and over again after, so
  // what it leaves as it was stays as it was.
  if (keepUnchanged && !redrawAll_ && changedRow_ == -2 && !blinkInverted_ && scroll_.shown()) {
    const UseFont use(*this, screenFont());
    if (readerLineShown()) {
      const Rect a = areaRect();
      const Rect step = {a.x, a.y, area().w, readerStrip().all.bottom()};
      if (dark()) s.invert(step);
      s.setShiftX(a.x);
      s.setShiftY(a.y);
      const Rect b = drawReaderLineStep(s);
      s.setShiftX(0);
      s.setShiftY(0);
      const Rect drawn = {a.x + b.x, a.y + b.y, b.w, b.h};
      if (dark()) s.invert(step);
      return drawn;
    }
    if (wideBarShown()) {
      const Rect a = areaRect();
      const WideBar b = scroll_.bar();
      const Rect drawn = {a.x + b.all.x, a.y + b.all.y, b.all.w, b.all.h};
      if (dark()) s.invert(drawn);
      s.setShiftX(a.x);
      s.setShiftY(a.y);
      chrome::wideScrollBar(s, b);
      s.setShiftX(0);
      s.setShiftY(0);
      if (dark()) s.invert(drawn);
      return drawn;
    }
  }
  const DateTime t = now(nowMs);
  // Only the cursor's line changed: redraw just its band. The whole screen
  // is drawn clipped to the band, so every pixel in it ends as a whole draw
  // would leave it, and every change since the last draw lies inside it.
  const bool lineOnly = keepUnchanged && !redrawAll_ && changedRow_ >= 0 && editing() && overlay_ == Overlay::None &&
                        changedRow_ == cursorRow();
  const Rect drawn = lineOnly ? cursorLineBand() : screen;
  changedRow_ = -2;  // whatever changed is on the panel after this draw
  redrawAll_ = false;
  s.setClip(drawn);
  s.clear(kWhite);
  drawScreen(s, t);
  // Overlays draw in the area's coordinates; a dialog shifted on from there.
  // In the screen's font, as the screen.
  const Point d = overlayShift();
  s.setShiftX(areaRect().x + d.x);
  s.setShiftY(areaRect().y + d.y);
  {
    const UseFont use(*this, screenFont());
    drawOverlay(s);
  }
  s.setShiftX(0);
  s.setShiftY(0);
  // Dark: everything drawn turned over, in one place, so each app draws as
  // it always has; the floating bar alone comes out white on black, having
  // drawn itself turned over (chrome::floatingBarIn()). Only what was drawn: the clip is
  // `drawn`, and the rest of the screen holds an earlier draw, turned over
  // already. Gray4's levels go to their mirrors, dark to light.
  if (dark()) s.invert(darkRect());
  // The black border over everything, inside what was drawn.
  if (border().any()) chrome::blackBorder(s, chrome::heldBorder(border(), orientation()));
  s.clearClip();
  // The timer's blink: the whole screen inverted (docs/timer.md).
  if (blinkInverted_) {
    s.invert(screen);
    // The black border stays black.
    if (border().any()) chrome::blackBorder(s, chrome::heldBorder(border(), orientation()));
    redrawAll_ = true;  // the next draw is of the whole screen, the right way round
  }
  return drawn;
}

Rect App::darkRect() const {
  return {0, 0, turned(orientation()) ? kScreenH : kScreenW, turned(orientation()) ? kScreenW : kScreenH};
}

namespace {

Rect intersect(const Rect& a, const Rect& b) {
  const int x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
  const int x1 = std::min(a.right(), b.right()), y1 = std::min(a.bottom(), b.bottom());
  return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

}  // namespace

// The keyboard, drawn as upright and moved to the area's bottom.
void App::drawKeyboard(Surface& s) const {
  // In the default font, whatever the screen's.
  const UseFont use(*this, settings_.fontFamily, true);
  const int shiftX = s.shiftX(), shiftY = s.shiftY();
  s.setShiftX(shiftX + kbShiftX());
  s.setShiftY(shiftY + kbShiftY());
  keyboard::draw(s, kbLayout_, kbShift_, settings_.showLowercase, kbHasHide());
  s.setShiftX(shiftX);
  s.setShiftY(shiftY);
}

void App::drawScreen(Surface& s, const DateTime& now) const {
  // Everything but the keyboard strip draws in the area's coordinates. The
  // clip is in the screen's.
  const Rect whole = s.clip();
  const Rect ar = areaRect();
  const Size sz = area();
  s.setShiftX(ar.x);
  s.setShiftY(ar.y);
  // Full screen, the screen draws inside the border alone; turned with the
  // keyboard open, beside its strip, which has no ground of its own.
  const bool full = fullScreen();
  s.setClip(intersect(whole, full && !stripOpen() ? chrome::borderedScreenRect(orientation(), border()) : ar));
  // With the keyboard open, a screen other than a memo (which lays itself
  // out around the keyboard) draws nothing below the keyboard's rule.
  const bool aboveKeyboard = kbBelow() && !inEditor();
  if (aboveKeyboard) s.setClip(intersect(whole, {ar.x, ar.y, sz.w, kbRuleY()}));
  const Rect above = s.clip();  // in drawing coordinates, the area's
  const Rect aboveOnScreen = {above.x + ar.x, above.y + ar.y, above.w, above.h};
  // The screen in its font; the strip after it in the default font.
  const UseFont use(*this, screenFont());
  switch (screen_) {
    case Screen::Count:
      break;
    case Screen::Launcher:
      drawLauncher(s, now);
      break;
    case Screen::Memos:
      drawMemos(s);
      break;
    case Screen::MemoView:
    case Screen::TaskNote:
    case Screen::EventNote:
    case Screen::RecordNote:
      drawMemoView(s);
      break;
    case Screen::Records:
      drawRecords(s);
      break;
    case Screen::RecordPage:
    case Screen::RecordEdit:
      drawRecord(s);
      break;
    case Screen::Tasks:
      drawTasks(s);
      break;
    case Screen::Datebook:
      drawDatebook(s);
      break;
    case Screen::Prefs: {
      if (prefsIndex_) {
        drawPrefsIndex(s, *prefsCatalog_, prefsIndexLayout(), prefsPage_);
        break;
      }
      // Shifted across to the area's middle, between the title row and the
      // window's bottom above Done, and scrolled when the panel is taller.
      // The Storage panel's first page ends at its rule.
      s.setShiftX(ar.x + prefsDx());
      const int shift = prefsShift();
      const int bottom = storagePaged() && prefsPage_ == 0 ? storageRuleY() : prefsWindowBottom();
      const int top = shift > 0 ? layout().titleH() : 0;
      s.setClip(intersect(aboveOnScreen, {ar.x, ar.y + top, sz.w, bottom - top}));
      s.setShiftY(ar.y - shift);
      drawPrefs(s, now);
      s.setShiftX(ar.x);
      s.setShiftY(ar.y);
      s.setClip(aboveOnScreen);
      chrome::actionButton(s, prefsDoneButton(), "Done");
      if (prefsHasDefault()) chrome::actionButton(s, prefsDefaultButton(), "Default");
      break;
    }
    case Screen::Snapshots:
      drawSnapshots(s);
      break;
    case Screen::Calc:
      drawCalc(s);
      break;
    case Screen::Script:
      drawScript(s);
      break;
    case Screen::Clock:
      drawClock(s, now);
      break;
    case Screen::Timer:
      drawTimer(s);
      break;
    case Screen::Fonts:
      drawFonts(s);
      break;
    case Screen::Sync:
      drawSync(s);
      break;
    case Screen::Drive:
      drawDrive(s);
      break;
    case Screen::Reader:
      drawReader(s);
      break;
    case Screen::Browser:
      drawBrowser(s);
      break;
    case Screen::Files:
      drawFiles(s);
      break;
  }
  // The action bar's rule across the area, over its buttons.
  if (actionBarShown()) s.fill({0, actionBarTop(), sz.w, kActionRuleH}, kBlack);
  const chrome::TitleRow row = titleRow();
  const Font& titleBold = row.bold ? *row.bold : fonts::kBold;
  char time[8];
  shownTime(now, time, sizeof(time));
  if (full) {
    // Full screen: nothing over the page, or the bars over it where they
    // always are, the title row on a white band of its own height. The
    // keyboard brings the title row with it.
    if (barsHidden()) {
      s.setClip(whole);
      s.setShiftX(0);
      s.setShiftY(0);
      return;
    }
    s.setClip(intersect(whole, ar));
    s.fill({0, 0, sz.w, row.h}, kWhite);
  }
  if (wideBarShown()) {
    chrome::wideScrollBar(s, scroll_.bar());
  } else if (scrollBarShown()) {
    chrome::scrollBar(s, currentPage(), pageCount(), scrollBottom(), sz.w, scrollTop());
  }
  if (aboveKeyboard) {
    s.setClip(intersect(whole, ar));
    drawKeyboard(s);
  }
  const char* title = screenTitle();
  // The launcher has its own bar in place of a title row.
  const Rect tab = screen_ == Screen::Launcher ? Rect{} : chrome::titleTab(s, title ? title : time, sz, !title, row);
  if (screen_ == Screen::Launcher) drawLauncherBar(s, now, time);
  if (screen_ == Screen::Prefs) {
    // A panel's name at the right of the title row, as a picker of panels
    // (owner, 2026-12-08: "the upper right should be a dropdown picker to
    // allow switching between pref panes"); the tab keeps "Preferences"
    // (owner's direction, 2026-11-30). The index has none.
    if (!prefsIndex_) chrome::titlePicker(s, prefsPanelName(prefsPanel_), sz, row);
  } else if (inNote()) {
    // The note's task, event or record, where Memos has its picker (design page
    // "Tasks", row 4; "Datebook", row 4), cut to fit beside the tab.
    Task t;
    Event e;
    const bool found = screen_ == Screen::RecordNote || (screen_ == Screen::TaskNote ? tasks_.find(noteTask_, t) : events_.find(evNote_, e));
    if (found) {
      std::string d = screen_ == Screen::TaskNote    ? t.description
                      : screen_ == Screen::EventNote ? e.title
                                                     : recordItemTitle(records()->fields, records()->draft);
      const int room = sz.w - tab.right() - 15 - 24;
      if (Surface::textWidth(titleBold, d.c_str()) > room) {
        while (!d.empty() && Surface::textWidth(titleBold, (d + "…").c_str()) > room) dropLastCharacter(d);
        while (!d.empty() && d.back() == ' ') d.pop_back();
        d += "…";
      }
      chrome::titleValue(s, d.c_str(), sz, row);
    }
  } else if (screen_ == Screen::Reader) {
    // A book's page: its place in its chapter, "3 of 12", at the right.
    // Contents: the book's title.
    if (titlePickerTaps()) chrome::titlePicker(s, titlePickerValue().c_str(), sz, row);
    drawReaderTitleValue(s, tab.right());
    if (readerStripShown()) drawReaderStrip(s);
  } else if (screen_ == Screen::Browser) {
    // The lists: which, as a picker. A page: Back, its title and its place.
    if (titlePickerTaps()) chrome::titlePicker(s, titlePickerValue().c_str(), sz, row);
    drawBrowserTitle(s);
  } else if (screen_ != Screen::Launcher && screen_ != Screen::Snapshots && screen_ != Screen::Calc &&
             screen_ != Screen::Clock && screen_ != Screen::Timer && screen_ != Screen::Fonts &&
             screen_ != Screen::Sync && screen_ != Screen::Drive && screen_ != Screen::Files &&
             screen_ != Screen::Datebook && screen_ != Screen::Script && (!onRecords() || titlePickerTaps())) {
    chrome::titlePicker(s, titlePickerValue().c_str(), sz, row);
  }
  // The keyboard strip, turned, on the screen, in the default font.
  const UseFont system(*this, settings_.fontFamily);
  s.setClip(whole);
  if (stripOpen()) {
    const Rect k = stripKeysRect();
    s.setShiftX(k.x);
    s.setShiftY(k.y);
    keyboard::drawStrip(s, kbLayout_, kbShift_, settings_.showLowercase, orientation() == Orientation::RightEdgeUp);
  }
  s.setShiftX(0);
  s.setShiftY(0);
}

chrome::WifiLook App::barWifi(int& bands) const {
  bands = 0;
  if (!wifiOn()) return chrome::WifiLook::Off;
  // Joined: the last join worked, for the network remembered, and no other
  // is under way. Its signal's four words in three bands: weak one, fair
  // two, good and excellent all three.
  const WifiState& st = wifi_->state();
  if (st.job == WifiState::Job::Joining || st.joined != WifiState::Joined::Ok || wifi_->network().empty() ||
      st.joinedName != wifi_->network())
    return chrome::WifiLook::NotJoined;
  bands = std::min(3, signalBars(st.joinedRssi));
  return chrome::WifiLook::Joined;
}

int App::barWifiKey() const {
  int bands = 0;
  const chrome::WifiLook look = barWifi(bands);
  return static_cast<int>(look) * 4 + bands;
}

void App::drawLauncherBar(Surface& s, const DateTime& now, const char* time) const {
  chrome::LauncherBar b;
  b.time = time;
  b.ampm = clockKnown_ && timeFormat() == TimeFormat::TwelveHour ? amPm(now.hour) : "";
  b.batteryPercent = batteryPercent_;
  b.charging = batteryCharging_;
  b.wifi = barWifi(b.wifiBands);
  const std::string category = titlePickerValue();
  b.category = category.c_str();
  // Which build is running, for Developer Mode only: the bar's design
  // leaves it out.
  b.note = settings_.developerMode ? buildId_ : nullptr;
  chrome::launcherBar(s, b, area());
  barWifiShown_ = barWifiKey();
}

void App::drawLauncher(Surface& s, const DateTime&) const {
  // The apps in the category shown, A to Z, from the grid's top left; a
  // category with none says so.
  const int perPage = launcherPerPage();
  const int cellW = launcherCellW();
  const std::vector<int> shown = launcherShown();
  if (shown.empty())
    drawEmptyList(s, contentBottom(), noneShown("apps"), "To add one, choose Category… in the App menu.");
  if (stippleSampler()) {
    // The sampler build: Clock's fill variants, then Clock as it is.
    const Font& f = *fonts::family(kLauncherLabelFont).standard;
    for (int i = 0; i <= kClockVariantCount && i < perPage; ++i) {
      const Point c = launcherCellOrigin(i);
      const int cx = c.x, cy = c.y;
      if (i < kClockVariantCount) {
        drawClockVariant(s, kClockVariants[i], cx + (cellW - kCellW) / 2, cy);
        drawLauncherCell(s, AppId::Clock, cx, cy, f, 0, cellW, kClockVariants[i].label, false);
      } else {
        drawLauncherCell(s, AppId::Clock, cx, cy, f, 0, cellW, "9 Solid");
      }
    }
    return;
  }
  for (int i = 0; i < perPage; ++i) {
    const int cell = launcherPage_ * perPage + i;
    if (cell >= static_cast<int>(shown.size())) break;
    const LauncherApp& a = (*launcherApps_)[static_cast<size_t>(shown[static_cast<size_t>(cell)])];
    const int cellH = launcherCellH();
    const Point c = launcherCellOrigin(i);
    const int cx = c.x, cy = c.y;
    const int ix = cx + (cellW - kCellW) / 2;  // a card's icon, as drawLauncherCell() centers the others
    const Font& labelFont = *fonts::family(kLauncherLabelFont).standard;
    const int tracking = labelTracking(launcherSpacing());
    if (a.card >= 0) {
      // One of the card's: an icon of its own or its initial, and a name of
      // any length.
      const CardIcon& icon = cardApps_[static_cast<size_t>(a.card)].icon;
      if (icon.empty()) {
        drawInitialIcon(s, a.name, ix, cy);
      } else {
        drawCardIcon(s, icon.data(), ix, cy);
      }
      std::string label = a.name;
      for (int w = cellW - 6; Surface::textWidth(labelFont, label.c_str(), tracking) > cellW - 6; --w)
        label = fitted(labelFont, a.name, w);
      drawLauncherCell(s, a.id, cx, cy, labelFont, tracking, cellW, label.c_str(), false);
    } else {
      drawLauncherCell(s, a.id, cx, cy, labelFont, tracking, cellW, a.name);
    }
    if (cell == pressedCell_) s.invertRoundRect(cx + 4 + (cellW - kCellW) / 2.0f, cy + 8, 106, cellH - 4, 8);
  }
}

void App::drawEmptyList(Surface& s, int bottom, const std::string& what, const char* then) const {
  const LineLayout l = layout();
  // Under the title row, or the launcher's bar.
  const int top = screen_ == Screen::Launcher ? chrome::kLauncherTop : l.titleH();
  const Rect room = {0, top, area().w, bottom - top};
  // One line of Bold, whatever a category is called.
  chrome::emptyState(s, room, fitted(fonts::kBold, what, room.w - 2 * l.px(16)).c_str(), then, l);
}

std::string App::noneShown(const char* things) const {
  const uint32_t category = showing(catApp());
  if (category == kAllCategories) return std::string("No ") + things;
  if (category == store::kUnfiled) return std::string("No unfiled ") + things;
  return std::string("No ") + things + " in " + catList().nameOf(category);
}

void App::drawMemos(Surface& s) const {
  if (book_.count() == 0) {
    // With none in any category, whatever the one shown; and a store that
    // could not be read does not say that there are none.
    if (book_.total() > 0) {
      drawEmptyList(s, actionBarTop(), noneShown("memos"), "Tap New to write one.");
    } else if (storeOk_) {
      drawEmptyList(s, actionBarTop(), "No memos", "Tap New to write one.");
    } else {
      drawEmptyList(s, actionBarTop(), "Can't read the memos", "They were left as they are.");
    }
  }
  const int rows = listRowsPerPage();
  for (int r = 0; r < rows; ++r) {
    const int i = memosPage_ * rows + r;
    if (i >= book_.count()) break;
    // The text sits a pixel above the row's middle: 13 px down in Classic.
    const MemoType& t = memoType();
    const int top = t.listTop + (t.rowH - t.list->lineHeight) / 2 - 1 + r * t.rowH;
    char num[8];
    std::snprintf(num, sizeof(num), "%d.", i + 1);
    s.textRight(*t.number, t.numberRight, top, num, kBlack);
    const std::string title = titleLine(*t.list, book_.at(i).text, area().w - kRowTextInset - t.titleLeft);
    s.text(*t.list, t.titleLeft, top, title.c_str(), kBlack);
  }
  chrome::actionButton(s, newButton(), "New");
}

void App::drawPrefs(Surface& s, const DateTime& now) const {
  if (prefsPanel_ == PrefsPanel::General) {
    char buf[24];
    if (clockKnown_) {
      formatTime(now, timeFormat(), buf, sizeof(buf));
    } else {
      std::snprintf(buf, sizeof(buf), "Not set");
    }
    const LineLayout l = layout();
    formRowLabel(s, generalTop(0), "Set Time:");
    chrome::fieldRow(s, 0, generalTop(0), "", setTimeBox(), buf);
    drawToggle(s, Toggle::Clock);
    if (clockKnown_) formatDate(now, buf, sizeof(buf));
    formRowLabel(s, generalTop(1), "Set Date:");
    chrome::fieldRow(s, 0, generalTop(1), "", formBox(generalTop(1)), buf);
    formatAutoSleep(settings_.autoSleepMinutes, buf, sizeof(buf));
    formRowLabel(s, generalTop(2), "Auto-sleep:");
    chrome::formPickerRow(s, generalTop(2), formBox(generalTop(2)), buf, l);
    formRowLabel(s, generalTop(3), "Orientation:");
    chrome::formPickerRow(s, generalTop(3), formBox(generalTop(3)), orientationName(orientation()), l);
    formatBattery(batteryPercent_, batteryCharging_, buf, sizeof(buf));
    formValueRow(s, generalTop(4), "Battery:", buf);
    drawToggle(s, Toggle::DeveloperMode);
    return;
  }
  if (prefsPanel_ == PrefsPanel::Text) {
    for (int o = 0; o < kTextOptionCount; ++o) {
      const auto opt = static_cast<TextOption>(o);
      formRowLabel(s, formTop(o), textOptionLabel(opt));
      chrome::formPickerRow(s, formTop(o), formBox(formTop(o)),
                              textOptionChoiceName(opt, textOptionValue(settings_, opt)), layout());
    }
    return;
  }
  if (prefsPanel_ == PrefsPanel::Keyboard) {
    const LineLayout l = layout();
    formRowLabel(s, formTop(0), "Layout:");
    chrome::formPickerRow(s, formTop(0), formBox(formTop(0)),
                            keyboardLayoutName(settings_.keyboardLayout), l);
    formRowLabel(s, formTop(1), kLowercaseLabel);
    chrome::formPickerRow(s, formTop(1), formBox(formTop(1)), kYesNo[settings_.showLowercase ? 0 : 1], l);
    return;
  }
  if (prefsPanel_ == PrefsPanel::Storage) {
    drawStorage(s);
    return;
  }
  if (prefsPanel_ == PrefsPanel::Wifi) {
    drawWifi(s);
    return;
  }
  if (prefsPanel_ == PrefsPanel::Light) {
    drawToggle(s, Toggle::Light);
    const char* values[2] = {kLightBrightnessNames[settings_.lightBrightness], kLightWarmthNames[settings_.lightWarmth]};
    for (int row = 1; row < 3; ++row) {
      formRowLabel(s, lightTop(row), kLightRowLabels[row - 1]);
      chrome::formPickerRow(s, lightTop(row), formBox(lightTop(row)), values[row - 1], layout());
    }
    return;
  }
  if (prefsPanel_ == PrefsPanel::Display) {
    // A group's heading, as the Buttons panel's: Bold from the margin, a
    // 2 px rule under it across the panel.
    const LineLayout l = layout();
    drawToggle(s, Toggle::Appearance);
    s.text(fonts::kBold, formControlX(), sleepScreenTop(), kSleepScreenLabel, kBlack);
    chrome::formPickerRow(s, sleepScreenTop(), sleepScreenBox(), sleepScreenName(settings_.sleepScreen), l);
    const int headingTop = formBlockTop(0, 2);
    s.text(fonts::kBold, l.px(16), headingTop, kBorderHeading, kBlack);
    s.fill({l.px(16), headingTop + fonts::kBold.lineHeight + l.px(4), formW() - 2 * l.px(16), 2}, kBlack);
    for (int e = 0; e < kEdgeCount; ++e) {
      const int top = borderRowTop(e);
      formRowLabel(s, top, kBorderRowLabels[e]);
      chrome::formPickerRow(s, top, formBox(top), borderValue(settings_.border, e), l);
    }
    return;
  }
  if (prefsPanel_ == PrefsPanel::FloatingBar) {
    drawFloatingBarPanel(s);
    return;
  }
  drawButtonsPanel(s);
}

// The store's page's rows of records, one per app: the Storage's, or,
// without one (memory only), Memos' and Tasks'.
int App::storeAppRows(Storage::AppRecords* apps) const {
  const int n = storage_ ? storage_->appRecords(apps, kStoreAppRows) : 0;
  if (n > 0) return n;
  apps[0] = {"Memos", book_.total()};
  apps[1] = {"Tasks", tasks_.count()};
  apps[2] = {"Events", events_.count()};
  return 3;
}

// Preferences > Storage. Rows that do not apply are left out: with no card
// there is no format or size to show.
void App::drawStorage(Surface& s) const {
  static const storage::CardStatus kNoStatus;
  static const storage::CardTest kNoTest;
  const storage::CardStatus& c = storage_ ? storage_->card() : kNoStatus;
  const storage::CardTest& t = storage_ ? storage_->lastCardTest() : kNoTest;
  const bool ejected = storage_ && storage_->ejected();
  const bool other = storage_ && storage_->otherDevice();
  char buf[32];

  // A row of a label and its value, on one line.
  const auto valueRow = [&](int top, const char* label, const char* value) { formValueRow(s, top, label, value); };
  // The card's line `row`.
  const auto line = [&](int row) { return formBlockTop(0, row); };
  // The card.
  const char* state = ejected                                     ? "Ejected"
                      : !c.checked                                ? "Not checked"
                      : c.mounted                                 ? "Ready"
                      : std::strcmp(c.reason, "host_failed") == 0 ? "Slot failed"
                      : !c.present                                ? "No card"
                                                                  : "Not usable";
  // The card's rows, one under another; rows that do not apply are left out.
  int row = 0;
  valueRow(line(row++), "Card:", state);
  if (ejected) {
    s.text(fonts::kStandard, layout().px(16), line(row), "Safe to remove the card.", kBlack);
  } else {
    if (c.present && c.fs != storage::FsType::None && c.fs != storage::FsType::Unknown)
      valueRow(line(row++), "Format:", storage::fsTypeName(c.fs));
    if (c.mounted) {
      // A check that ran out of time before the free-space count leaves both
      // at 0 (storage::kCheckLimitMs); Test card counts them again.
      const bool known = c.sizeBytes > 0;
      if (known) storage::formatBytes(c.sizeBytes, buf, sizeof(buf));
      valueRow(line(row++), "Size:", known ? buf : "Not read");
      if (known) storage::formatBytes(c.freeBytes, buf, sizeof(buf));
      valueRow(line(row++), "Free:", known ? buf : "Not read");
    } else if (c.present) {
      if (c.cardBytes) {
        storage::formatBytes(c.cardBytes, buf, sizeof(buf));
        valueRow(line(row++), "Size:", buf);
      }
      // Why the card cannot be used, in a line across the panel.
      static const struct {
        const char* reason;
        const char* words;
      } kWhy[] = {
          {"read_failed", "The card did not read."},
          {"no_filesystem", "The card has no file system."},
          {"exfat_unsupported", "exFAT cards cannot be read yet."},
          {"ntfs_unsupported", "NTFS cards cannot be read."},
          {"gpt_unsupported", "GPT cards cannot be read yet."},
          {"unknown_filesystem", "The file system is unknown."},
          {"mount_failed", "The FAT volume did not mount."},
          {"folder_move_failed", "Its old folder did not move."},
      };
      for (const auto& w : kWhy)
        if (std::strcmp(c.reason, w.reason) == 0) s.text(fonts::kStandard, layout().px(16), line(row), w.words, kBlack);
    }
  }
  if (!t.ran) {
    valueRow(line(4), "Last test:", "Not run");
  } else if (t.pass) {
    valueRow(line(4), "Last test:", "Passed");
    storage::formatSpeed(t.writeKBps(), buf, sizeof(buf));
    valueRow(line(5), "Write:", buf);
    storage::formatSpeed(t.readKBps(), buf, sizeof(buf));
    valueRow(line(6), "Read:", buf);
  } else if (std::strcmp(t.reason, "no_card") == 0) {
    valueRow(line(4), "Last test:", "No card");
  } else if (std::strcmp(t.reason, "not_mounted") == 0) {
    valueRow(line(4), "Last test:", "Not usable");
  } else {
    std::snprintf(buf, sizeof(buf), "Failed: %s", t.reason);
    valueRow(line(4), "Last test:", buf);
  }
  const LineLayout l = layout();
  chrome::commandButton(s, storageButton(0), "Test card", false, l);
  chrome::commandButton(s, storageButton(1), c.mounted && !ejected ? "Eject" : "Use card", false, l);

  // The store. Where the window holds each part whole it is a page of its
  // own (storagePaged()); else the panel scrolls, and a rule parts the two.
  if (!storagePaged()) s.fill({layout().px(16), storageRuleY(), formW() - 2 * layout().px(16), 2}, kBlack);
  const bool unreadable = storage_ && storage_->internalUnreadable();
  int top = storeTop();
  Storage::AppRecords apps[kStoreAppRows];
  const int napps = storeAppRows(apps);
  for (int i = 0; i < napps; ++i) {
    char label[24];
    std::snprintf(label, sizeof(label), "%s:", apps[i].label);
    std::snprintf(buf, sizeof(buf), "%d record%s", apps[i].count, apps[i].count == 1 ? "" : "s");
    valueRow(top, label, buf);
    top += storeStep();
  }
  const int waiting = storage_ ? storage_->cardCopyWaiting() : -1;
  if (unreadable || waiting < 0) {
    std::snprintf(buf, sizeof(buf), "Not available");
  } else if (other) {
    std::snprintf(buf, sizeof(buf), "Other device's card");
  } else if (waiting == 0) {
    std::snprintf(buf, sizeof(buf), "Up to date");
  } else {
    std::snprintf(buf, sizeof(buf), "%d waiting", waiting);
  }
  valueRow(top, "Card copy:", buf);
  top += storeStep();
  size_t used = 0, total = 0;
  if (storage_ && storage_->internalSpace(used, total)) {
    char u[16], of[16];
    storage::formatBytes(used, u, sizeof(u));
    storage::formatBytes(total, of, sizeof(of));
    std::snprintf(buf, sizeof(buf), "%s of %s", u, of);
  } else {
    std::snprintf(buf, sizeof(buf), "%s", unreadable ? "Can't be read" : "Not available");
  }
  valueRow(top, "Internal:", buf);
  top += storeStep();
  // The newest snapshot on the card.
  const store::Backups* b = storage_ ? storage_->backups() : nullptr;
  if (!b || unreadable) {
    std::snprintf(buf, sizeof(buf), "Not available");
  } else if (ejected || !c.mounted) {
    std::snprintf(buf, sizeof(buf), "No card");
  } else if (other) {
    std::snprintf(buf, sizeof(buf), "Not read");
  } else if (b->newestState() == store::Backups::Newest::Unknown) {
    std::snprintf(buf, sizeof(buf), "Not read yet");
  } else if (b->newestState() == store::Backups::Newest::None) {
    std::snprintf(buf, sizeof(buf), "None yet");
  } else if (b->newest().taken == store::kNoTime) {
    std::snprintf(buf, sizeof(buf), "%04u", static_cast<unsigned>(b->newest().number));
  } else {
    char date[16];
    formatDate(fromSeconds(b->newest().taken), date, sizeof(date));
    std::snprintf(buf, sizeof(buf), "%04u, %s", static_cast<unsigned>(b->newest().number), date);
  }
  valueRow(top, "Snapshot:", buf);
  chrome::commandButton(s, storeButton(0), "Import…", false, l);
  chrome::commandButton(s, storeButton(1), "Restore…", false, l);
  chrome::commandButton(s, storeButton(2), "Restart…", false, l);
}

void App::drawOverlay(Surface& s) const {
  switch (overlay_) {
    case Overlay::None:
      return;
    case Overlay::Menu: {
      int n;
      const chrome::Menu* m = menus(n);
      chrome::menuBar(s, m, n, openMenu_, area(), titleRow());
      return;
    }
    case Overlay::Popup: {
      const Overlay under = popupDialog();
      if (under == Overlay::AppPrefs) drawAppPrefs(s);
      if (under == Overlay::TaskDetails) drawTaskDetails(s);
      if (under == Overlay::MemoDetails) drawMemoDetails(s);
      if (under == Overlay::AppCategory) drawAppCategory(s);
      const char* const* items;
      const int n = popupItems(&items);
      // A category picker's Edit Categories… sits under a rule.
      const bool cats = popupKind_ == PopupKind::ListCategory || popupKind_ == PopupKind::RecordCategory ||
                        popupKind_ == PopupKind::DetailsCategory || popupKind_ == PopupKind::AppCategory;
      // The Buttons and Floating Bar panels' action lists: each action's
      // icon, as the floating bar draws it.
      chrome::PopupIcons icons;
      if (popupKind_ == PopupKind::Button) {
        int count = 0;
        icons = {controlActions(static_cast<Control>(popupControl_), count), barState()};
      }
      chrome::popupList(s, popupBox_, items, n, popupSelected(), cats ? n - 1 : -1, popupItemH_, popupItemFonts(),
                        layout(), icons);
      return;
    }
    case Overlay::EditCategories:
      drawEditCategories(s);
      return;
    case Overlay::AppCategory:
      drawAppCategory(s);
      return;
    case Overlay::NameCategory:
      drawNameCategory(s);
      return;
    case Overlay::WifiText:
      drawWifiDialog(s);
      return;
    case Overlay::WebAddress:
      drawWebAddress(s);
      return;
    case Overlay::Instapaper:
      drawInstapaper(s);
      return;
    case Overlay::InstapaperToken:
      drawInstapaperToken(s);
      return;
    case Overlay::InstapaperUnavailable:
      drawQuestion(s, "Instapaper", "Instapaper has no text for this article. Open its own page instead?", "Open Page",
                   nullptr, false);
      return;
    case Overlay::CategoryQuestion:
      drawCategoryQuestion(s);
      return;
    case Overlay::MemoDetails:
      drawMemoDetails(s);
      return;
    case Overlay::AppPrefs:
      drawAppPrefs(s);
      return;
    case Overlay::TaskDetails:
      drawTaskDetails(s);
      return;
    case Overlay::EventDetails:
      drawEventDetails(s);
      return;
    case Overlay::EventTime:
      drawEventTime(s);
      return;
    case Overlay::CalcTape:
      drawCalcTape(s);
      return;
    case Overlay::ReaderFont:
      drawReaderFont(s);
      return;
    case Overlay::FloatingBar:
      drawFloatingBar(s);
      return;
    case Overlay::FileDetails:
      drawFileDetails(s);
      return;
    case Overlay::TimerDone:
      drawTimerDone(s);
      return;
    case Overlay::ConfirmPurge: {
      char q[96];
      std::snprintf(q, sizeof(q), "Delete the %d done task%s and %s note%s? It cannot be undone.", purgeCount_,
                    purgeCount_ == 1 ? "" : "s", purgeCount_ == 1 ? "its" : "their", purgeCount_ == 1 ? "" : "s");
      drawConfirm(s, "Purge", q, "Purge");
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
    case Overlay::ConfirmDelete:
      if (deleting_ == Deleting::Record) {
        drawConfirm(s, ("Delete " + recordWord()).c_str(),
                    ("Delete this " + records()->fields.one + "? It cannot be undone.").c_str(), "Delete");
      } else if (deleting_ == Deleting::RecordNote) {
        drawConfirm(s, "Delete Note", ("Delete this note? The " + records()->fields.one + " stays. It cannot be undone.").c_str(),
                    "Delete");
      } else if (deleting_ == Deleting::Event) {
        drawConfirm(s, "Delete Event", "Delete this event? It cannot be undone.", "Delete");
      } else if (deleting_ == Deleting::EventNote) {
        drawConfirm(s, "Delete Note", "Delete this note? The event stays. It cannot be undone.", "Delete");
      } else if (deleting_ == Deleting::Task) {
        drawConfirm(s, "Delete Task", "Delete this task? It cannot be undone.", "Delete");
      } else if (deleting_ == Deleting::Note) {
        drawConfirm(s, "Delete Note", "Delete this note? The task stays. It cannot be undone.", "Delete");
      } else {
        drawConfirm(s, "Delete Memo", "Delete this memo? It cannot be undone.", "Delete");
      }
      return;
    case Overlay::ConfirmRestart:
      drawConfirm(s, "Restart", "Restart the device? Memos and settings are kept.", "Restart");
      return;
    case Overlay::ConfirmForgetMac: {
      const std::string q = "Forget " + (syncMac_.empty() ? std::string("the Mac") : syncMac_) +
                            "? This device pairs again, with a new code, at its next sync.";
      drawConfirm(s, "Forget This Mac", q.c_str(), "Forget");
      return;
    }
    case Overlay::Busy:
      drawBusy(s);
      return;
    case Overlay::ConfirmMacRestore:
      drawQuestion(s, "Restore", syncRestoreQuestion(), "Restore", "Restore settings too", syncRestoreSettings_);
      return;
    case Overlay::ConfirmImport:
    case Overlay::ConfirmRestore: {
      const store::Backups* b = storage_ ? storage_->backups() : nullptr;
      if (!b) return;
      if (overlay_ == Overlay::ConfirmImport) {
        drawQuestion(s, "Import", importQuestion(*b), "Import", nullptr, false);
      } else {
        drawQuestion(s, "Restore", restoreQuestion(*b, restoreIndex_), "Restore", "Restore settings too",
                     restoreSettings_);
      }
      return;
    }
  }
}

// --- An app's Preferences dialog ---------------------------------------------

int App::screenAppPrefs() const {
  switch (screen_) {
    case Screen::Memos:
    case Screen::MemoView:
      return memosPrefs_;
    case Screen::Tasks:
    case Screen::TaskNote:
      return tasksPrefs_;
    case Screen::Datebook:
    case Screen::EventNote:
      return datebookPrefs_;
    case Screen::Reader:
      return readerPrefs_;
    case Screen::Browser:
      return browserPrefs_;
    case Screen::Script:
    case Screen::Records:
    case Screen::RecordPage:
    case Screen::RecordEdit:
      return card_->prefList.empty() ? -1 : kCardAppPrefs;
    default:
      return -1;
  }
}

const AppPrefsSpec& App::prefsSpec() const {
  return prefsApp_ == kCardAppPrefs ? card_->prefsSpec : appPrefs_.spec(prefsApp_);
}

Refresh App::openAppPrefs(int app) {
  if (app < 0 && app != kCardAppPrefs) return Refresh::None;  // not offered: an app with none has no item
  prefsApp_ = app;
  prefsDraft_.clear();
  for (int i = 0; i < prefsSpec().count; ++i)
    prefsDraft_.push_back(app == kCardAppPrefs ? card_->prefValues[static_cast<size_t>(i)] : appPrefs_.get(app, i));
  overlay_ = Overlay::AppPrefs;
  log("ui: dialog open name=app_prefs app=%s", prefsSpec().app);
  return Refresh::Fast;
}

int App::appPrefsRows(int rows[kMaxAppPrefs]) const {
  int n = 0;
  const AppPrefsSpec& spec = prefsSpec();
  for (int i = 0; i < spec.rowCount; ++i) rows[n++] = spec.rows[i];
  if (spec.rows) return n;
  for (int i = 0; i < spec.count; ++i)
    if (!isNumber(spec.prefs[i]) && !spec.prefs[i].retired) rows[n++] = i;
  return n;
}

// A dialog of many rows (Tasks' eight) is compact where the area is too
// short for 72 px rows (dialogMostH()): rows 46 px apart from 72 px down, or
// closer, down to 38 px, where 46 does not fit either (eight rows turned). Those are Classic's; the dialog is laid out for the
// screen's line (LineLayout::dialogH()), so its pitch is found in pixels.
namespace {
constexpr int kAppPrefsCompactMinPitch = 38;
constexpr int kAppPrefsBelow = 24, kAppPrefsCompactBelow = 12;
// Classic's height of the dialog with its rows `pitch` apart.
int appPrefsClassicH(int n, bool compact, int pitch) {
  return compact ? kAppPrefsCompactFirstRow + pitch * std::max(0, n - 1) + 44 + 4 + 68
                 : kAppPrefsFirstRow + kAppPrefsRowPitch * std::max(0, n - 1) + 44 + 36 + 80;
}
int appPrefsHeight(int n, bool compact, int pitch, const LineLayout& l) {
  return l.dialogH(appPrefsClassicH(n, compact, pitch), compact ? kAppPrefsCompactBelow : kAppPrefsBelow);
}
// The compact rows' pitch at the line, in pixels.
int appPrefsPitch(int n, int room, const LineLayout& l) {
  if (n <= 1) return l.px(kAppPrefsCompactPitch);
  const int fixed = appPrefsHeight(1, true, 0, l);
  const int fit = (room - fixed) / (n - 1);
  return std::max(l.px(kAppPrefsCompactMinPitch), std::min(l.px(kAppPrefsCompactPitch), fit));
}
}  // namespace

// A dialog laid out as Palm's at the area's foot were (AppPrefsSpec::
// atFoot): its first row, its rows' pitch and what is between the last
// row's and its buttons, at Classic's line. Until 2026-12-27 it was as wide
// as the area, at its foot; now it stands where every dialog does.
namespace {
constexpr int kFootFirstRow = 76, kFootPitch = 66, kFootEnd = 3;
}  // namespace

Rect App::footDialogRect(int h) const { return dialogPlace(h, layout()); }

Rect App::footDialogButton(const Rect& r, int i) const {
  static constexpr int kW[2] = {150, 150};
  static constexpr const char* kLabels[2] = {"OK", "Cancel"};
  return chrome::DialogBox{r, layout()}.button(kW, kLabels, i, 15);
}

void App::drawFootDialog(Surface& s, const Rect& r, const char* title) const {
  chrome::dialogFrame(s, r, title, layout());
  chrome::dialogButton(s, footDialogButton(r, 0), "OK", true, layout());
  chrome::dialogButton(s, footDialogButton(r, 1), "Cancel", false, layout());
}

int App::appPrefsFootPitch() const {
  const LineLayout l = layout();
  int rows[kMaxAppPrefs];
  const int n = std::max(1, appPrefsRows(rows));
  const int fixed = l.px(kFootFirstRow) + l.px(kFootEnd) + l.dialogButtonBand();
  return std::min(l.tapH(kFootPitch), (dialogMostH(l) - fixed) / n);
}

bool App::appPrefsCompact() const {
  int rows[kMaxAppPrefs];
  const int n = appPrefsRows(rows);
  return appPrefsHeight(n, false, 0, layout()) > dialogMostH(layout());
}

Rect App::appPrefsRect() const {
  int rows[kMaxAppPrefs];
  const int n = appPrefsRows(rows);
  const LineLayout l = layout();
  if (prefsSpec().atFoot)
    return footDialogRect(l.px(kFootFirstRow) + n * appPrefsFootPitch() + l.px(kFootEnd) + l.dialogButtonBand());
  const bool compact = appPrefsCompact();
  const int h = compact ? appPrefsHeight(1, true, 0, l) + appPrefsPitch(n, dialogMostH(l), l) * std::max(0, n - 1)
                        : appPrefsHeight(n, false, 0, l);
  // Above the keyboard when it fits there; else over the keys, as with the
  // keyboard closed (chrome::dialogPlace()).
  return dialogPlace(h, l);
}

// The labels' right edge: Classic's, scaled, or further right for a label
// that would not fit in from the dialog's left ("Full screen:", the
// Reader's), so the column of labels stays one column.
int App::appPrefsLabelRight() const {
  const LineLayout l = layout();
  const AppPrefsSpec& spec = prefsSpec();
  int widest = 0;
  int rows[kMaxAppPrefs];
  const int n = appPrefsRows(rows);
  for (int r = 0; r < n; ++r) widest = std::max(widest, Surface::textWidth(fonts::kBold, spec.prefs[rows[r]].label));
  // Across the area, the two columns meet short of its middle.
  const Rect r = appPrefsRect();
  return r.x + std::max(spec.atFoot ? r.w * 4 / 9 : l.px(kAppPrefsLabelRight), l.px(kAppPrefsLabelLeft) + widest);
}

int App::appPrefsRowTop(int row) const {
  const LineLayout l = layout();
  const Rect r = appPrefsRect();
  if (prefsSpec().atFoot) return r.y + l.px(kFootFirstRow) + appPrefsFootPitch() * row;
  if (!appPrefsCompact()) return r.y + l.px(kAppPrefsFirstRow) + l.px(kAppPrefsRowPitch) * row;
  int rows[kMaxAppPrefs];
  const int n = appPrefsRows(rows);
  const int pitch = appPrefsPitch(n, dialogMostH(l), l);
  return r.y + l.px(kAppPrefsCompactFirstRow) + pitch * row;
}

// OK and Cancel, as wide as Set Time's (kOk, kCancel), along the foot.
Rect App::appPrefsButton(int i) const {
  if (prefsSpec().atFoot) return footDialogButton(appPrefsRect(), i);
  static constexpr int kW[2] = {kOk.w, kCancel.w};
  static constexpr const char* kLabels[2] = {"OK", "Cancel"};
  const chrome::DialogBox d = {appPrefsRect(), layout()};
  return d.button(kW, kLabels, i);
}

Rect App::appPrefsOk() const { return appPrefsButton(0); }

Rect App::appPrefsCancel() const { return appPrefsButton(1); }

Refresh App::tapAppPrefs(int x, int y) {
  const AppPrefsSpec& spec = prefsSpec();
  if (appPrefsOk().contains(x, y)) {
    bool changed;
    if (prefsApp_ == kCardAppPrefs) {
      changed = setCardAppPrefs(prefsDraft_);
    } else {
      AppPrefs next = appPrefs_;
      for (int i = 0; i < spec.count; ++i) next.set(prefsApp_, i, prefsDraft_[static_cast<size_t>(i)]);
      changed = changeAppPrefs(next, "ok");
    }
    log("ui: dialog ok name=app_prefs app=%s changed=%d", spec.app, changed ? 1 : 0);
    return closeOverlay("ok");
  }
  if (appPrefsCancel().contains(x, y)) {
    log("ui: dialog cancel name=app_prefs app=%s", spec.app);
    return closeOverlay("cancel");
  }
  int rows[kMaxAppPrefs];
  const int n = appPrefsRows(rows);
  for (int r = 0; r < n; ++r) {
    const AppPref& p = spec.prefs[rows[r]];
    const char* value = appPrefChoices(p)[prefsDraft_[static_cast<size_t>(rows[r])]];
    if (chrome::pickerRowRect(appPrefsLabelRight(), appPrefsRowTop(r), value, layout()).contains(x, y))
      return openPopup(PopupKind::AppPref, rows[r], {appPrefsLabelRight() + 48, appPrefsRowTop(r), 0, 0});
  }
  return Refresh::None;  // modal
}

void App::drawAppPrefs(Surface& s) const {
  const AppPrefsSpec& spec = prefsSpec();
  if (spec.atFoot) {
    drawFootDialog(s, appPrefsRect(), spec.title);
  } else {
    chrome::dialogFrame(s, appPrefsRect(), spec.title, layout());
  }
  int rows[kMaxAppPrefs];
  const int n = appPrefsRows(rows);
  for (int r = 0; r < n; ++r) {
    const AppPref& p = spec.prefs[rows[r]];
    chrome::pickerRow(s, appPrefsLabelRight(), appPrefsRowTop(r), p.label,
                      appPrefChoices(p)[prefsDraft_[static_cast<size_t>(rows[r])]], layout());
  }
  if (spec.atFoot) return;  // drawn with its frame
  chrome::dialogButton(s, appPrefsOk(), "OK", true, layout());
  chrome::dialogButton(s, appPrefsCancel(), "Cancel", false, layout());
}

void App::drawSetTime(Surface& s) const {
  chrome::dialogFrame(s, kDialog, "Set Time");
  char h[4], m[4];
  const bool twelve = timeFormat() == TimeFormat::TwelveHour;
  std::snprintf(h, sizeof(h), "%d", twelve ? hour12(editHour_) : editHour_);
  std::snprintf(m, sizeof(m), "%02d", editMinute_);
  // The hour sits right-aligned against the colon, so "12" fits as "9" does.
  const int hw = std::max(120, Surface::textWidth(fonts::kDigitsLarge, h) + 12);
  const Rect hourBox = {kHourBox.right() - hw, 382, hw, 140};
  valueBox(s, hourBox, fonts::kDigitsLarge, 374, h, editField_ == 0);
  s.textCentered(fonts::kDigitsLarge, kHourBox.right(), kMinuteBox.x - kHourBox.right(), 368, ":", kBlack);
  valueBox(s, kMinuteBox, fonts::kDigitsLarge, 374, m, editField_ == 1);
  spinners(s);
  if (twelve) amPmSegments(s, kAm, kPm, editHour_ >= 12);
  chrome::dialogButton(s, kOk, "OK", true);
  chrome::dialogButton(s, kCancel, "Cancel", false);
}

void App::amPmSegments(Surface& s, const Rect& am, const Rect& pm, bool isPm) {
  const Rect seg[2] = {am, pm};
  const Corners corner[2] = {{8, 0, 0, 8}, {0, 8, 8, 0}};
  const char* label[2] = {"am", "pm"};
  for (int i = 0; i < 2; ++i) {
    const bool sel = (i == 1) == isPm;
    const Rect& r = seg[i];
    if (sel) {
      s.fillRoundRect(r.x, r.y, r.w, r.h, corner[i], kBlack);
    } else {
      s.strokeRoundRect(r.x, r.y, r.w, r.h, corner[i], 3, kBlack);
    }
    s.textCentered(fonts::kBold, r.x, r.w, r.y + 12, label[i], sel ? kWhite : kBlack);
  }
}

void App::drawSetDate(Surface& s) const {
  chrome::dialogFrame(s, kDialog,
                      dateFor_ == DateFor::GoTo    ? "Go to Date"
                      : dateFor_ == DateFor::Event ? "Event Date"
                      : dateFor_ == DateFor::RecordField
                          ? records()->fields.fields[static_cast<size_t>(popupControl_)].label.c_str()
                      : dueFor_ != DueFor::None    ? "Due Date"
                                                   : "Set Date");
  char v[3][8];
  std::snprintf(v[0], sizeof(v[0]), "%d", editDay_);
  std::snprintf(v[1], sizeof(v[1]), "%s", monthAbbrev(editMonth_));
  std::snprintf(v[2], sizeof(v[2]), "%d", editYear_);
  for (int f = 0; f < 3; ++f) {
    const Rect& r = kDateBoxes[f];
    valueBox(s, r, fonts::kDigitsMedium, r.y + (r.h - fonts::kDigitsMedium.lineHeight) / 2, v[f], editField_ == f);
  }
  spinners(s);
  if (dateFor_ == DateFor::GoTo) {
    // Go to Date: Today goes straight there (design page "Datebook", row 3c).
    chrome::dialogButton(s, kGoToOk, "OK", true);
    chrome::dialogButton(s, kGoToCancel, "Cancel", false);
    chrome::dialogButton(s, kGoToToday, "Today", false);
    return;
  }
  chrome::dialogButton(s, kOk, "OK", true);
  chrome::dialogButton(s, kCancel, "Cancel", false);
}

// A body of one or two lines sits in the box as it is drawn; each line
// more makes the alert a line taller, up to kAlertMaxLines, and a body
// longer still ends in an ellipsis.
namespace {
constexpr int kAlertPlainLines = 2, kAlertMaxLines = 5;
}
int App::alertLines(std::vector<TextLine>& lines) const {
  // The dashed box's width less 12 px (scaled) at each side.
  const LineLayout l = layout();
  wrapText(fonts::kStandard, alertBody_, chrome::dialogWidth(area(), l) - 2 * l.px(24) - l.px(24), lines);
  return std::min<int>(kAlertMaxLines, static_cast<int>(lines.size()));
}

// In Classic's sizes, as kAlert is.
Rect App::alertRect() const {
  std::vector<TextLine> lines;
  const int more = std::max(0, alertLines(lines) - kAlertPlainLines) * kClassicLine;
  return {kAlert.x, kAlert.y - more, kAlert.w, kAlert.h + more};
}

void App::drawAlert(Surface& s) const {
  // Classic's places in the alert (kAlert), from its left and top edges.
  const Rect c = alertRect();
  const chrome::DialogBox d = alertBox(c, kAlertBelow);
  const LineLayout& L = d.type;
  chrome::dialogFrame(s, d.r, alertTitle_, L);
  const int boxX = d.x(24), boxW = d.r.w - 2 * L.px(24);
  s.dashedRect({boxX, d.y(80), boxW, L.px(160 + c.h - kAlert.h)}, 3, 9, 6, kBlack);
  // A second line moves the body up, the headline with it, by half a line.
  std::vector<TextLine> lines;
  const int n = alertLines(lines);
  const int lh = fonts::kStandard.lineHeight;
  const int up = (std::min(n, kAlertPlainLines) - 1) * lh / 2;
  s.textCentered(fonts::kBold, boxX, boxW, d.y(116) - up, fitted(fonts::kBold, alertHeadline_, boxW - L.px(12)).c_str(),
                 kBlack);
  for (int i = 0; i < n; ++i) {
    const TextLine& l = lines[static_cast<size_t>(i)];
    const bool cut = i == n - 1 && static_cast<int>(lines.size()) > n;
    std::string t = alertBody_.substr(static_cast<size_t>(l.start),
                                      cut ? std::string::npos : static_cast<size_t>(l.end - l.start));
    if (cut) t = fitted(fonts::kStandard, t, boxW - L.px(24));
    while (!t.empty() && t.back() == ' ') t.pop_back();
    s.textCentered(fonts::kStandard, boxX, boxW, d.y(174) - up + i * lh, t.c_str(), kBlack);
  }
  chrome::dialogButton(s, alertDone(), "Done", true, L);
}

// --- Memos ----------------------------------------------------------------------

// A memo is numbered among the memos of the list showing; one moved out
// of it from inside (its own picker, Details) among its new category's.
int App::memoNumber() const {
  const int i = draftId_ ? book_.indexOf(draftId_) : -1;
  if (i >= 0) return i + 1;
  if (draftId_) {
    const int p = book_.placeIn(draftId_, draftCategory_);
    if (p >= 0) return p + 1;
  }
  // A new memo: where it will be once saved. Last edited puts it first;
  // Created last, and Title, until its title is known, last too.
  return memoSort() == MemoSort::LastEdited ? 1 : memoCount();
}

int App::memoCount() const {
  const uint32_t f = book_.filter();
  const bool inList = f == kAllCategories || f == draftCategory_;
  const int n = inList ? book_.count() : book_.countIn(draftCategory_);
  // A new memo counts itself.
  return n + (draftId_ ? 0 : 1);
}

void App::wrapDraft() const {
  // Drawing and hit-testing ask for the lines many times between edits.
  const Font* font = memoType().text;
  // The font's glyphs, not its address: the address stays when the system
  // font changes (fonts.h).
  if (wrapValid_ && wrapped_ == draft_ && wrappedWidth_ == textWidth() && wrappedGlyphs_ == font->glyphs) return;
  wrapText(*font, draft_, textWidth(), lines_);
  wrapped_ = draft_;
  wrappedWidth_ = textWidth();
  wrappedGlyphs_ = font->glyphs;
  wrapValid_ = true;
}

int App::memoPages() const {
  wrapDraft();
  const int n = static_cast<int>(lines_.size());
  const int rows = readRows(), step = readStep();
  return n <= rows ? 1 : 1 + (n - rows + step - 1) / step;
}

int App::cursorRow() const {
  wrapDraft();
  return lineOfOffset(lines_, cursor_) - editTop_;
}

void App::keepCursorInView() {
  wrapDraft();
  const int line = lineOfOffset(lines_, cursor_);
  if (line < editTop_) editTop_ = line;
  if (line >= editTop_ + editRows()) editTop_ = line - editRows() + 1;
}

// The cursor at a tap on row `row` of the text, whose first row is line
// `firstLine`. Below the last line, the cursor goes to the end.
void App::placeCursor(int row, int x, int firstLine) {
  wrapDraft();
  const int line = firstLine + row;
  if (line >= static_cast<int>(lines_.size())) {
    cursor_ = static_cast<int>(draft_.size());
  } else {
    cursor_ = offsetAtX(*memoType().text, draft_, lines_[static_cast<size_t>(line)], x - kTextLeft);
  }
}

Refresh App::openMemoId(uint32_t id) {
  Memo m;
  if (!book_.find(id, m)) return Refresh::None;
  const int i = book_.indexOf(id);
  screen_ = Screen::MemoView;
  overlay_ = Overlay::None;
  draft_ = m.text;
  draftId_ = m.id;
  draftCategory_ = m.category;
  draftChanged_ = false;
  cursor_ = static_cast<int>(draft_.size());
  viewPage_ = 0;
  editTop_ = 0;
  if (kbOpen_) startEditing(cursor_);
  log("ui: memo open id=%08lx index=%d bytes=%u", static_cast<unsigned long>(m.id), (i >= 0 ? i : 0) + 1,
      static_cast<unsigned>(draft_.size()));
  return Refresh::Fast;
}

Refresh App::openMemo(int index) {
  const Memo& m = book_.at(index);
  screen_ = Screen::MemoView;
  overlay_ = Overlay::None;
  draft_ = m.text;
  draftId_ = m.id;
  draftCategory_ = m.category;
  draftChanged_ = false;
  cursor_ = static_cast<int>(draft_.size());
  viewPage_ = 0;
  editTop_ = 0;
  // With the keyboard open, the memo opens to be typed in, at its end.
  if (kbOpen_) startEditing(cursor_);
  log("ui: memo open id=%08lx index=%d bytes=%u", static_cast<unsigned long>(m.id), index + 1,
      static_cast<unsigned>(draft_.size()));
  return Refresh::Fast;
}

// An empty memo with the keyboard up. It is stored on Done once it has text.
Refresh App::newMemo() {
  screen_ = Screen::MemoView;
  overlay_ = Overlay::None;
  draft_.clear();
  draftId_ = 0;
  // In the category showing; under All, Unfiled, as on Palm.
  draftCategory_ = book_.filter() == kAllCategories ? store::kUnfiled : book_.filter();
  draftChanged_ = false;
  viewPage_ = 0;
  log("ui: memo new");
  return openKeyboard(0);
}

App::Commit App::commitDraft() {
  if (screen_ == Screen::RecordNote) {
    // The note: saved into its record, with whatever else of it is new.
    CardAppRecords& r = *records();
    if (std::string_view(r.draft.body) == draft_) return draft_.empty() ? Commit::Discarded : Commit::Unchanged;
    r.draft.body = draft_;
    draftChanged_ = false;
    if (!commitRecord("note")) return Commit::NotSaved;
    return draft_.empty() ? Commit::Discarded : Commit::Saved;
  }
  if (screen_ == Screen::EventNote) {
    // The note: saved into its event. Emptied, the note is removed and the
    // event stays.
    Event e;
    if (!events_.find(evNote_, e)) return Commit::Discarded;
    if (e.note == draft_) return draft_.empty() ? Commit::Discarded : Commit::Unchanged;
    e.note = draft_;
    bool stored = true;
    events_.save(e, stored);
    draftChanged_ = false;
    log("ui: event note saved id=%08lx bytes=%u ok=%d", static_cast<unsigned long>(e.id),
        static_cast<unsigned>(draft_.size()), stored ? 1 : 0);
    if (!stored && eventsStoreOk_) return Commit::NotSaved;
    return draft_.empty() ? Commit::Discarded : Commit::Saved;
  }
  if (screen_ == Screen::TaskNote) {
    // The note: saved into its task. Emptied, the note is removed and the
    // task stays.
    Task t;
    if (!tasks_.find(noteTask_, t)) return Commit::Discarded;
    if (t.note == draft_) return draft_.empty() ? Commit::Discarded : Commit::Unchanged;
    t.note = draft_;
    bool stored = true;
    tasks_.save(t, stored);
    draftChanged_ = false;
    log("ui: note saved id=%08lx bytes=%u ok=%d", static_cast<unsigned long>(t.id), static_cast<unsigned>(draft_.size()),
        stored ? 1 : 0);
    if (!stored && tasksStoreOk_) return Commit::NotSaved;
    return draft_.empty() ? Commit::Discarded : Commit::Saved;
  }
  if (draft_.empty()) {
    // An empty memo is thrown away (design: "discarded on Done").
    if (draftId_) {
      const bool ok = book_.remove(draftId_);
      log("ui: memo discarded id=%08lx reason=empty stored=%d", static_cast<unsigned long>(draftId_), ok ? 1 : 0);
    } else {
      log("ui: memo discarded id=new reason=empty");
    }
    draftId_ = 0;
    draftChanged_ = false;
    return Commit::Discarded;
  }
  if (draftId_ && !draftChanged_) return Commit::Unchanged;
  bool stored = false;
  draftId_ = book_.put(draftId_, draft_, draftCategory_, stored);
  draftChanged_ = false;
  log("ui: memo saved id=%08lx index=%d bytes=%u ok=%d", static_cast<unsigned long>(draftId_), memoNumber(),
      static_cast<unsigned>(draft_.size()), stored ? 1 : 0);
  return stored ? Commit::Saved : Commit::NotSaved;
}

// Details… in a memo; Delete… in a note, which deletes the note only.
Refresh App::memoSecondButton() {
  if (screen_ == Screen::RecordNote) {
    deleting_ = Deleting::RecordNote;
    deleteReturn_ = Overlay::None;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Note\"");
    return Refresh::Fast;
  }
  if (screen_ == Screen::EventNote) {
    deleting_ = Deleting::EventNote;
    deleteId_ = evNote_;
    deleteReturn_ = Overlay::None;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Note\"");
    return Refresh::Fast;
  }
  if (screen_ != Screen::TaskNote) return openMemoDetails();
  deleting_ = Deleting::Note;
  deleteId_ = noteTask_;
  deleteReturn_ = Overlay::None;
  overlay_ = Overlay::ConfirmDelete;
  log("ui: alert open title=\"Delete Note\"");
  return Refresh::Fast;
}

// Done closes the keyboard too: the list takes the full height.
Refresh App::closeMemo() {
  if (screen_ == Screen::TaskNote) return closeTaskNote();
  if (screen_ == Screen::EventNote) return closeEventNote();
  if (screen_ == Screen::RecordNote) return closeRecordNote();
  if (kbOpen_) log("ui: keyboard close why=done");
  setKeyboardOpen(false);
  const Commit c = commitDraft();
  screen_ = Screen::Memos;
  // The list opens on the memo's page; a memo thrown away leaves the page
  // the list was on, or its last.
  const int i = draftId_ ? book_.indexOf(draftId_) : -1;
  memosPage_ = i >= 0 ? i / listRowsPerPage() : std::min(memosPage_, pageCount() - 1);
  log("ui: memo close");
  if (c == Commit::NotSaved) return openAlert("Memo", "Not saved", "The memo store is full or not available.");
  return Refresh::Fast;
}

// The keyboard, if open, stays open on the next screen. A note is saved as
// a memo is; a task's description typed in place is saved too.
void App::leaveMemo() {
  bool ok = true;
  if (screen_ == Screen::Tasks) ok = commitTaskEdit("leave");
  if (screen_ == Screen::Datebook) ok = commitEventEdit("leave");
  if (inEditor()) ok = commitDraft() != Commit::NotSaved;
  if (!ok) leftNotSaved();
}

std::pair<std::string, const char*> App::notSavedHere() const {
  constexpr const char* kTasksBody = "The task store is full or not available.";
  constexpr const char* kEventsBody = "The event store is full or not available.";
  if (onRecords()) return {card_->app.name, "The store is full or not available."};
  switch (screen_) {
    case Screen::Tasks:
      return {"Task", kTasksBody};
    case Screen::TaskNote:
      return {"Note", kTasksBody};
    case Screen::Datebook:
      return {"Event", kEventsBody};
    case Screen::EventNote:
      return {"Note", kEventsBody};
    default:
      return {"Memo", "The memo store is full or not available."};
  }
}

Refresh App::notSaved() {
  const auto [title, body] = notSavedHere();
  return openAlert(title.c_str(), "Not saved", body);
}

void App::leftNotSaved() { notSavedWaiting_ = notSavedHere(); }

keyboard::Layout App::lettersLayout() const {
  // The turned strip is alphabetical, whatever Layout says.
  if (turned(orientation())) return keyboard::Layout::LettersAbc;
  return settings_.keyboardLayout == KeyboardLayout::Alphabetical ? keyboard::Layout::LettersAbc
                                                                  : keyboard::Layout::Letters;
}

void App::setKeyboardOpen(bool open) {
  if (open == kbOpen_) return;
  // Each list keeps its first item on screen: its page is the one that
  // holds that item in the new layout.
  const int firstApp = launcherPage_ * launcherPerPage();
  const int firstMemo = memosPage_ * listRowsPerPage();
  const int firstSnapshot = snapshotsPage_ * snapshotRowsPerPage();
  const int firstIndexLine = prefsIndex_ ? prefsIndexFirstLine() : 0;
  const int firstTaskRow = tasksFirstRow();
  const int firstRecord = screen_ == Screen::Records ? records()->page * recordRowsPerPage() : 0;
  const int firstFile = screen_ == Screen::Files ? filesPage_ * filesRowsPerPage() : 0;
  kbOpen_ = open;
  if (screen_ == Screen::Files) filesPage_ = firstFile / filesRowsPerPage();
  if (screen_ == Screen::Records) records()->page = firstRecord / recordRowsPerPage();
  if (records() && !open) records()->field = -1;
  showTasksRow(firstTaskRow);
  launcherPage_ = firstApp / launcherPerPage();
  memosPage_ = firstMemo / listRowsPerPage();
  snapshotsPage_ = firstSnapshot / snapshotRowsPerPage();
  prefsPage_ = 0;
  if (prefsIndex_) showPrefsIndexLine(firstIndexLine);
}

int App::firstShownOffset() const {
  wrapDraft();
  const int first = kbOpen_ ? editTop_ : viewPage_ * readStep();
  if (first <= 0 || lines_.empty()) return 0;
  return lines_[static_cast<size_t>(std::min(first, static_cast<int>(lines_.size()) - 1))].start;
}

void App::showFromOffset(int offset) {
  wrapDraft();
  const int line = lineOfOffset(lines_, offset);
  if (kbOpen_) {
    editTop_ = line;
    keepCursorInView();
  } else {
    // The page that starts at or above the line, so the line is on it.
    viewPage_ = std::min(line / readStep(), memoPages() - 1);
  }
}

App::Places App::places() const {
  return {launcherPage_ * launcherPerPage(), memosPage_ * listRowsPerPage(), snapshotsPage_ * snapshotRowsPerPage(),
          inEditor() ? firstShownOffset() : 0, prefsIndex_ ? prefsIndexFirstLine() : 0, tasksFirstRow(),
          screen_ == Screen::Records ? records()->page * recordRowsPerPage() : 0,
          screen_ == Screen::Files ? filesPage_ * filesRowsPerPage() : 0};
}

void App::keepPlaces(const Places& p) {
  launcherPage_ = p.firstApp / launcherPerPage();
  memosPage_ = p.firstMemo / listRowsPerPage();
  snapshotsPage_ = p.firstSnapshot / snapshotRowsPerPage();
  if (screen_ == Screen::Files) filesPage_ = p.firstFile / filesRowsPerPage();
  prefsPage_ = 0;
  if (prefsIndex_) showPrefsIndexLine(p.firstIndexLine);
  if (inEditor()) showFromOffset(p.firstText);
  showTasksRow(p.firstTaskRow);
  if (screen_ == Screen::Records) records()->page = p.firstRecord / recordRowsPerPage();
  if (onRecord()) records()->rowsPage = 0;
  keepFieldInView();
  // The task being typed stays on screen.
  if (taskEditing_) {
    const int page = taskPageOf(taskEdit_.id);
    if (page >= 0) tasksPage_ = page;
  }
  pressedCell_ = -1;
}

Refresh App::setBorder(const Border& b, const char* why) {
  if (settings_.border == b) return Refresh::None;
  // The area changes size, so each list keeps its first item on screen,
  // as when the screen turns.
  const Places p = places();
  if (overlay_ == Overlay::Menu || overlay_ == Overlay::Popup) {
    log("ui: close overlay=%s why=%s", kOverlayNames[static_cast<int>(overlay_)], why);
    overlay_ = overlay_ == Overlay::Popup ? popupDialog() : Overlay::None;
  }
  settings_.border = b;
  settingsChanged_ = true;
  keepPlaces(p);
  log("ui: black_border top=%d bottom=%d left=%d right=%d why=%s", b.width(Edge::Top), b.width(Edge::Bottom),
      b.width(Edge::Left), b.width(Edge::Right), why);
  return fullRefresh();
}

Refresh App::turnTo(Orientation o, const char* why) {
  if (o == orientation()) return Refresh::None;
  // Each list keeps its first item on screen, and a memo its first line
  // (by its place in the text, since the lines wrap again to the new
  // width), as setKeyboardOpen() does.
  const Places p = places();
  if (overlay_ == Overlay::Menu || overlay_ == Overlay::Popup) {
    log("ui: close overlay=%s why=%s", kOverlayNames[static_cast<int>(overlay_)], why);
    // A dialog's list closes; the dialog stays, as every dialog does.
    overlay_ = overlay_ == Overlay::Popup ? popupDialog() : Overlay::None;
  }
  ui::setOrientation(settings_, o);
  settingsChanged_ = true;
  // Turned, the letters are the alphabetical strip; upright, as Layout says.
  if (keyboard::isLetters(kbLayout_)) kbLayout_ = lettersLayout();
  keepPlaces(p);
  log("ui: orientation=%s why=%s", orientationLogName(o), why);
  return fullRefresh();
}

void App::startEditing(int cursor) {
  cursor_ = std::max(0, std::min(cursor, static_cast<int>(draft_.size())));
  editTop_ = viewPage_ * readStep();
  keepCursorInView();
}

Refresh App::openKeyboard(int cursor) {
  setKeyboardOpen(true);
  kbLayout_ = lettersLayout();
  kbShift_ = keyboard::Shift::Off;
  startEditing(cursor);
  log("ui: keyboard open cursor=%d", cursor_);
  return Refresh::Fast;
}

Refresh App::showKeyboard() {
  if (onRecord()) return editRecord(nextTyped(-1), kMaxTypedBytes);
  setKeyboardOpen(true);
  // Calc opens it on the numbers, which it types.
  kbLayout_ = screen_ == Screen::Calc ? keyboard::Layout::Numbers : lettersLayout();
  kbShift_ = keyboard::Shift::Off;
  char where[128];
  describe(where, sizeof(where));
  log("ui: keyboard open %s", where);
  return Refresh::Fast;
}

// The Keyboard control, or sleep. In a memo: saves, and the memo takes the full height again
// with the cursor's line in view. An empty memo is thrown away, back to the
// list. (Done in the button row leaves the memo: closeMemo().)
Refresh App::hideKey() {
  log("ui: kb key=hide");
  return closeKeyboard("hide_key");
}

Refresh App::closeKeyboard(const char* why) {
  log("ui: keyboard close why=%s", why);
  setKeyboardOpen(false);
  // Tasks: the description typed in place is saved, and the list takes
  // its full height back.
  if (screen_ == Screen::Tasks) {
    const bool ok = commitTaskEdit(std::strcmp(why, "sleep") == 0 ? "sleep" : "keyboard");
    tasksPage_ = std::min(tasksPage_, taskPages() - 1);
    if (!ok) return openAlert("Task", "Not saved", "The task store is full or not available.");
    return Refresh::Fast;
  }
  // Datebook: the title typed in place is saved, and the day takes its
  // full height back.
  if (screen_ == Screen::Datebook) {
    const bool ok = commitEventEdit(std::strcmp(why, "sleep") == 0 ? "sleep" : "keyboard");
    dbPage_ = std::min(dbPage_, dayPageCount() - 1);
    if (!ok) return openAlert("Event", "Not saved", "The event store is full or not available.");
    return Refresh::Fast;
  }
  // Anywhere but a memo or a note, the screen just takes its full height
  // back.
  if (!inEditor()) return Refresh::Fast;
  const Commit c = commitDraft();
  if (c == Commit::Discarded) {
    // A memo emptied is gone; a note emptied leaves its task.
    if (screen_ == Screen::TaskNote) {
      screen_ = Screen::Tasks;
      tasksPage_ = std::min(tasksPage_, taskPages() - 1);
    } else if (screen_ == Screen::EventNote) {
      screen_ = Screen::Datebook;
      dbPage_ = std::min(dbPage_, dayPageCount() - 1);
    } else if (screen_ == Screen::RecordNote) {
      screen_ = records()->noteFrom;
    } else {
      screen_ = Screen::Memos;
      memosPage_ = std::min(memosPage_, pageCount() - 1);
    }
    return Refresh::Fast;
  }
  wrapDraft();
  const int line = lineOfOffset(lines_, cursor_);
  viewPage_ = line < readRows() ? 0 : (line - readRows() + readStep()) / readStep();
  viewPage_ = std::min(viewPage_, memoPages() - 1);
  return c == Commit::NotSaved ? notSaved() : Refresh::Fast;
}

App::EditorView App::editorView() const {
  wrapDraft();
  EditorView v;
  v.top = editTop_;
  v.total = static_cast<int>(lines_.size());
  v.cursorRow = lineOfOffset(lines_, cursor_) - editTop_;
  v.cursor = cursor_;
  const int rows = editRows();
  for (int r = 0; r < rows; ++r) {
    const int l = editTop_ + r;
    if (l < v.total) {
      const TextLine& t = lines_[static_cast<size_t>(l)];
      v.rows[r] = draft_.substr(static_cast<size_t>(t.start), static_cast<size_t>(t.end - t.start));
    }
  }
  return v;
}

Refresh App::editorRefresh(const EditorView& before) {
  const EditorView after = editorView();
  bool same = after.top == before.top && after.total == before.total && after.cursor == before.cursor;
  const int rows = editRows();
  for (int r = 0; r < rows; ++r) same = same && after.rows[r] == before.rows[r];
  if (same) return Refresh::None;
  // Only the cursor's row may differ, and the cursor must stay on it.
  bool oneRow = after.top == before.top && after.total == before.total && after.cursorRow == before.cursorRow &&
                after.cursorRow >= 0 && after.cursorRow < rows;
  for (int r = 0; r < rows; ++r)
    if (r != after.cursorRow) oneRow = oneRow && after.rows[r] == before.rows[r];
  if (oneRow && (changedRow_ == -2 || changedRow_ == after.cursorRow)) {
    changedRow_ = after.cursorRow;
    return Refresh::CursorLine;
  }
  changedRow_ = -1;
  return Refresh::Fast;
}

Refresh App::modeKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  using keyboard::Shift;
  switch (k.kind) {
    case KeyKind::Shift:
      // One capital, or off again: there is no caps lock.
      kbShift_ = kbShift_ == Shift::Off ? Shift::Once : Shift::Off;
      log("ui: kb shift=%s", keyboard::layoutName(kbLayout_, kbShift_));
      return Refresh::Fast;
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
      kbLayout_ = k.kind == KeyKind::ToLetters   ? lettersLayout()
                  : k.kind == KeyKind::ToNumbers ? keyboard::Layout::Numbers
                                                 : keyboard::Layout::Symbols;
      kbShift_ = Shift::Off;
      log("ui: kb layout=%s", keyboard::layoutName(kbLayout_, kbShift_));
      return Refresh::Fast;
    default:
      return Refresh::None;
  }
}

// What a key does on a screen with nothing to type in. The launcher jumps
// to the first app whose name starts with a letter, as Palm's did with
// Graffiti; the Memos list starts a new memo with what was typed, as
// Palm's did. Anywhere else keys do nothing.
Refresh App::keyOnScreen(const keyboard::Key& k) {
  using keyboard::KeyKind;
  const bool types = k.kind == KeyKind::Char || k.kind == KeyKind::Space || k.kind == KeyKind::Return ||
                     k.kind == KeyKind::Tab;
  if (screen_ == Screen::Tasks) return taskKey(k);
  if (screen_ == Screen::Datebook) return eventKey(k);
  if (onRecords()) return recordKey(k);
  if (screen_ == Screen::Calc) return calcKeyboard(k);
  if (screen_ == Screen::Fonts) return fontsKey(k);
  if (screen_ == Screen::Memos) {
    if (modeKey(k) != Refresh::None) return Refresh::Fast;
    if (!types) return Refresh::None;
    // newMemo() opens the keyboard afresh; the key is typed with the
    // layout and shift it was pressed in.
    const keyboard::Layout layout = kbLayout_;
    const keyboard::Shift shift = kbShift_;
    log("ui: memos typed new memo");
    newMemo();
    kbLayout_ = layout;
    kbShift_ = shift;
    pressKey(k);
    return Refresh::Fast;
  }
  if (screen_ == Screen::Launcher && k.kind == KeyKind::Char && k.ch >= 'a' && k.ch <= 'z') {
    // Among the apps the category shows.
    const std::vector<int> shown = launcherShown();
    for (int i = 0; i < static_cast<int>(shown.size()); ++i) {
      const char* name = (*launcherApps_)[static_cast<size_t>(shown[static_cast<size_t>(i)])].name;
      const char first = name[0];
      if (first != k.ch && first != k.ch - 'a' + 'A') continue;
      const int page = i / launcherPerPage();
      log("ui: launcher jump key=%c app=%s page=%d/%d", k.ch, name, page + 1, pageCount());
      if (page == launcherPage_) return Refresh::None;
      launcherPage_ = page;
      return Refresh::Fast;
    }
    log("ui: launcher jump key=%c app=none", k.ch);
    return Refresh::None;
  }
  log("ui: kb ignored screen=%s", screen_ == Screen::Launcher ? "launcher" : screen_ == Screen::Prefs ? "prefs" : "app");
  return Refresh::None;
}

Refresh App::pressKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  using keyboard::Shift;
  const EditorView before = editorView();
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
    case KeyKind::Hide:  // tapMemoView() takes it first (hideKey())
      changedRow_ = -1;
      return modeKey(k);
    case KeyKind::Tab:
      // Four spaces: Memos has no tab character.
      log("ui: kb key=tab");
      if (draft_.size() + 4 > draftLimit()) {
        log("ui: kb full bytes=%u", static_cast<unsigned>(draft_.size()));
        return Refresh::None;
      }
      draft_.insert(static_cast<size_t>(cursor_), keyboard::kTabSpaces);
      cursor_ += 4;
      break;
    case KeyKind::Delete:
      log("ui: kb key=del");
      if (cursor_ == 0) return Refresh::None;
      {
        const int start = charStartBefore(draft_, cursor_);  // a whole UTF-8 character
        draft_.erase(static_cast<size_t>(start), static_cast<size_t>(cursor_ - start));
        cursor_ = start;
      }
      break;
    case KeyKind::Char:
    case KeyKind::Space:
    case KeyKind::Return: {
      const char c = keyboard::keyChar(k, kbShift_);
      if (c == '\n') {
        log("ui: kb key=return");
      } else if (c == ' ') {
        log("ui: kb key=space");
      } else {
        log("ui: kb key=*");  // not which: it is what they are writing
      }
      if (draft_.size() >= draftLimit()) {
        log("ui: kb full bytes=%u", static_cast<unsigned>(draft_.size()));
        return Refresh::None;
      }
      draft_.insert(static_cast<size_t>(cursor_), 1, c);
      ++cursor_;
      if (kbShift_ == Shift::Once && k.kind == KeyKind::Char && c >= 'A' && c <= 'Z') {
        kbShift_ = Shift::Off;  // the key's own row redraws too
        keepCursorInView();
        draftChanged_ = true;
        editorRefresh(before);
        changedRow_ = -1;
        return Refresh::Fast;
      }
      break;
    }
  }
  draftChanged_ = true;
  keepCursorInView();
  return editorRefresh(before);
}

Refresh App::tapMemoView(int x, int y) {
  const int scrollX = area().w - 28;  // the scroll bar, right of the text
  if (kbOpen_) {
    if (kbBelow())
      if (const keyboard::Key* k = keyboard::keyHit(kbLayout_, x - kbShiftX(), y - kbShiftY()))
        return k->kind == keyboard::KeyKind::Hide ? hideKey() : pressKey(*k);
    if (memoButton(0).contains(x, y)) return closeMemo();
    if (memoButton(1).contains(x, y)) return memoSecondButton();
    wrapDraft();
    if (static_cast<int>(lines_.size()) > editRows()) {
      if (chrome::scrollUpArrow(area().w, titleRow().h).contains(x, y)) return page(-1);
      if (chrome::scrollDownArrow(actionBarTop(), area().w).contains(x, y)) return page(+1);
    }
    if (x < scrollX && y >= memoType().textTop && y < memoType().textTop + editRows() * memoType().pitch) {
      const EditorView before = editorView();
      placeCursor((y - memoType().textTop) / memoType().pitch, x, editTop_);
      log("ui: cursor at=%d", cursor_);
      return editorRefresh(before);
    }
    return Refresh::None;
  }
  if (memoButton(0).contains(x, y)) return closeMemo();
  if (memoButton(1).contains(x, y)) return memoSecondButton();
  if (memoPages() > 1) {
    if (chrome::scrollUpArrow(area().w, titleRow().h).contains(x, y)) return page(-1);
    if (chrome::scrollDownArrow(actionBarTop(), area().w).contains(x, y)) return page(+1);
  }
  if (x < scrollX && y >= memoType().textTop && y < memoType().textTop + readRows() * memoType().pitch) {
    // Tapping the text opens the keyboard with the cursor where the tap was.
    placeCursor((y - memoType().textTop) / memoType().pitch, x, viewPage_ * readStep());
    return openKeyboard(cursor_);
  }
  return Refresh::None;
}

Refresh App::tapConfirmDelete(int x, int y) {
  if (confirmButton(1).contains(x, y)) {
    if (deleteReturn_ != Overlay::None) {
      // Back to the dialog it was asked from (Details).
      log("ui: close overlay=confirm_delete why=cancel");
      overlay_ = deleteReturn_;
      deleteReturn_ = Overlay::None;
      return Refresh::Fast;
    }
    return closeOverlay("cancel");
  }
  if (!confirmButton(0).contains(x, y)) return Refresh::None;
  return confirmDelete();
}

Refresh App::tapConfirmRestart(int x, int y) {
  if (confirmButton(1).contains(x, y)) return closeOverlay("cancel");
  if (!confirmButton(0).contains(x, y)) return Refresh::None;
  log("ui: restart requested");
  saveAppState("restart");
  restartRequested_ = true;
  return closeOverlay("restart");
}

Refresh App::confirmDelete() {
  deleteReturn_ = Overlay::None;
  if (deleting_ == Deleting::Record) return deleteRecord();
  if (deleting_ == Deleting::RecordNote) {
    draft_.clear();
    const Commit c = commitDraft();
    setKeyboardOpen(false);
    screen_ = records()->noteFrom;
    const Refresh close = closeOverlay("delete");
    return c == Commit::NotSaved ? moreRefresh(close, recordNotSaved()) : close;
  }
  if (deleting_ == Deleting::Event) {
    const bool ok = events_.remove(deleteId_);
    log("ui: event deleted id=%08lx stored=%d count=%d", static_cast<unsigned long>(deleteId_), ok ? 1 : 0,
        events_.count());
    if (dbSel_ == deleteId_) dbSel_ = 0;
    if (screen_ == Screen::EventNote) {
      setKeyboardOpen(false);
      screen_ = Screen::Datebook;
    }
    dbPage_ = std::min(dbPage_, dayPageCount() - 1);
    return closeOverlay("delete");
  }
  if (deleting_ == Deleting::EventNote) {
    Event e;
    if (events_.find(deleteId_, e)) {
      e.note.clear();
      bool stored = true;
      events_.save(e, stored);
      log("ui: event note deleted id=%08lx stored=%d", static_cast<unsigned long>(e.id), stored ? 1 : 0);
    }
    draft_.clear();
    draftChanged_ = false;
    setKeyboardOpen(false);
    screen_ = Screen::Datebook;
    dbPage_ = std::min(dbPage_, dayPageCount() - 1);
    return closeOverlay("delete");
  }
  if (deleting_ == Deleting::Task) {
    const bool ok = tasks_.remove(deleteId_);
    log("ui: task deleted id=%08lx stored=%d count=%d", static_cast<unsigned long>(deleteId_), ok ? 1 : 0, tasks_.count());
    if (taskSel_ == deleteId_) taskSel_ = 0;
    if (screen_ == Screen::TaskNote) {
      setKeyboardOpen(false);
      screen_ = Screen::Tasks;
    }
    tasksPage_ = std::min(tasksPage_, taskPages() - 1);
    return closeOverlay("delete");
  }
  if (deleting_ == Deleting::Note) {
    Task t;
    if (tasks_.find(deleteId_, t)) {
      t.note.clear();
      bool stored = true;
      tasks_.save(t, stored);
      log("ui: note deleted id=%08lx stored=%d", static_cast<unsigned long>(t.id), stored ? 1 : 0);
    }
    draft_.clear();
    draftChanged_ = false;
    setKeyboardOpen(false);
    screen_ = Screen::Tasks;
    tasksPage_ = std::min(tasksPage_, taskPages() - 1);
    return closeOverlay("delete");
  }
  if (draftId_) {
    const bool ok = book_.remove(draftId_);
    log("ui: memo deleted id=%08lx stored=%d count=%d", static_cast<unsigned long>(draftId_), ok ? 1 : 0, book_.count());
  } else {
    log("ui: memo deleted id=new count=%d", book_.count());
  }
  draft_.clear();
  draftId_ = 0;
  draftChanged_ = false;
  // As Done does, the keyboard closes with the memo.
  setKeyboardOpen(false);
  screen_ = Screen::Memos;
  memosPage_ = std::min(memosPage_, pageCount() - 1);
  return closeOverlay("delete");
}

Rect App::cursorLineBand() const {
  const int row = std::max(0, std::min(editRows() - 1, cursorRow()));
  const MemoType& t = memoType();
  const int top = areaRect().y + (t.lineTop + row * t.pitch - 4) / 8 * 8;
  if (!stripOpen()) return {0, top, screenWidth(orientation()), t.bandH};
  // Turned, the text beside the strip and the strip's rule: 552 px, whole
  // bytes of the panel's x axis from its edge (0 right edge up; right edge
  // down, the screen's 248 to 800 is the panel's 0 to 552). The strip is
  // left alone.
  constexpr int kTextBand = 552;
  const int x = orientation() == Orientation::RightEdgeUp ? 0 : screenWidth(orientation()) - kTextBand;
  return {x, top, kTextBand, t.bandH};
}

void App::drawMemoView(Surface& s) const {
  wrapDraft();
  const int rows = kbOpen_ ? editRows() : readRows();
  const int first = kbOpen_ ? editTop_ : viewPage_ * readStep();
  const int total = static_cast<int>(lines_.size());
  const MemoType& type = memoType();
  for (int r = 0; r < rows; ++r) {
    const int top = type.lineTop + r * type.pitch;
    chrome::dottedRule(s, kTextLeft, top + type.ruleBelow, textWidth());
    const int l = first + r;
    if (l >= total) continue;
    const TextLine& t = lines_[static_cast<size_t>(l)];
    const std::string line = draft_.substr(static_cast<size_t>(t.start), static_cast<size_t>(t.end - t.start));
    s.text(*type.text, kTextLeft, top, line.c_str(), kBlack);
  }
  if (kbOpen_) {
    const int line = lineOfOffset(lines_, cursor_);
    const int row = line - editTop_;
    if (row >= 0 && row < editRows()) {
      const int x = kTextLeft + textSpanWidth(*type.text, draft_, lines_[static_cast<size_t>(line)].start, cursor_);
      s.fill({x, type.lineTop + row * type.pitch + 2, 2, type.cursorH}, kBlack);
    }
    if (total > editRows())
      chrome::scrollBarSpan(s, static_cast<float>(editTop_) / total, static_cast<float>(editRows()) / total,
                            actionBarTop(), area().w, titleRow().h);
    chrome::actionButton(s, memoButton(0), "Done");
    chrome::actionButton(s, memoButton(1), inNote() ? "Delete…" : "Details…");
    if (kbBelow()) drawKeyboard(s);
    return;
  }
  const int pages = memoPages();
  if (pages > 1)
    chrome::scrollBarSpan(s, static_cast<float>(viewPage_) / pages, 1.0f / pages, actionBarTop(), area().w,
                          titleRow().h);
  chrome::actionButton(s, memoButton(0), "Done");
  chrome::actionButton(s, memoButton(1), inNote() ? "Delete…" : "Details…");
}

// The mark is the same size in every font (chrome::alertMark()); the text
// starts 20 px (scaled) after it.
void App::drawConfirm(Surface& s, const char* title, const char* question, const char* action) const {
  const chrome::DialogBox d = alertBox(kConfirm, kConfirmBelow);
  const LineLayout& L = d.type;
  chrome::dialogFrame(s, d.r, title, L);
  chrome::alertMark(s, d.x(24), d.y(88), 64, true);
  const int textX = d.x(24) + 64 + L.px(20);
  const std::string msg = question;
  std::vector<TextLine> lines;
  wrapText(fonts::kStandard, msg, d.r.right() - L.px(26) - textX, lines);
  for (size_t i = 0; i < lines.size(); ++i) {
    const std::string l = msg.substr(static_cast<size_t>(lines[i].start),
                                     static_cast<size_t>(lines[i].end - lines[i].start));
    s.text(fonts::kStandard, textX, d.y(92) + static_cast<int>(i) * fonts::kStandard.lineHeight, l.c_str(), kBlack);
  }
  chrome::dialogButton(s, confirmButton(0), action, true, L);
  chrome::dialogButton(s, confirmButton(1), "Cancel", false, L);
}

// --- Sleep ----------------------------------------------------------------------

void App::beforeSync() {
  if (records() && !commitRecord("sync")) leftNotSaved();
  if (screen_ != Screen::MemoView || !draftChanged_) return;
  if (draft_.empty()) {
    log("ui: sync guard memo=%08lx saved=0 why=empty", static_cast<unsigned long>(draftId_));
    return;
  }
  const Commit c = commitDraft();
  if (c == Commit::NotSaved) leftNotSaved();
  log("ui: sync guard memo=%08lx saved=%d", static_cast<unsigned long>(draftId_), c == Commit::Saved ? 1 : 0);
}

Refresh App::afterSync() {
  if (onRecords()) {
    // A restore may have changed the records, or the one on show.
    CardAppRecords& r = *records();
    if (r.cat >= 0) setShowing(r.cat, r.showing);
    RecordItem now;
    if (screen_ != Screen::Records && r.draft.id && (!r.book.find(r.draft.id, now) || !(now == r.kept))) {
      if (overlay_ != Overlay::None) closeOverlay("sync");
      setKeyboardOpen(false);
      r.draft = r.kept = RecordItem();
      screen_ = Screen::Records;
    }
    if (screen_ == Screen::Records) showRecordList(0);
    return Refresh::Fast;
  }
  if (screen_ == Screen::Memos) return Refresh::Fast;
  if (screen_ != Screen::MemoView || draftId_ == 0 || draftChanged_) return Refresh::None;
  Memo m;
  if (!book_.find(draftId_, m)) {
    // Deleted on the desktop while open here, and not changed here.
    log("ui: sync guard memo=%08lx gone=1", static_cast<unsigned long>(draftId_));
    if (overlay_ != Overlay::None) closeOverlay("sync");
    setKeyboardOpen(false);
    draftId_ = 0;
    draft_.clear();
    screen_ = Screen::Memos;
    memosPage_ = std::min(memosPage_, pageCount() - 1);
    return Refresh::Fast;
  }
  if (m.text == draft_ && m.category == draftCategory_) return Refresh::None;
  log("ui: sync guard memo=%08lx reloaded=1 bytes=%u", static_cast<unsigned long>(draftId_),
      static_cast<unsigned>(m.text.size()));
  draft_ = m.text;
  draftCategory_ = m.category;
  cursor_ = std::min(cursor_, static_cast<int>(draft_.size()));
  wrapValid_ = false;
  if (kbOpen_) {
    startEditing(cursor_);
  } else {
    viewPage_ = 0;
  }
  return Refresh::Fast;
}

void App::sleep(uint32_t nowMs, int batteryPercent, bool lowBattery) {
  nowMs_ = nowMs;
  pressedCell_ = -1;
  // A cover being made stops: the card powers down for the sleep.
  cancelCover("sleep");
  dropImportQuestion();
  // The blinks stop; the alert, if it is up, comes back at the wake.
  if (blinking_) log("ui: timer blink stop why=sleep blinks=%d", blinks_);
  blinking_ = blinkInverted_ = false;
  if (overlay_ != Overlay::None) closeOverlay("sleep");
  // A picture's view closes: the wake is back on its page.
  closeReaderPicture("sleep");
  // Saved as Done saves it; the memo stays open, reading. A memo that
  // could not be saved keeps its alert, which shows after a light sleep.
  // Anywhere else, the keyboard closes and the screen takes its full
  // height again.
  if (kbOpen_) closeKeyboard("sleep");
  // Where the app on screen was, as a wake from deep sleep restores it.
  saveAppState("sleep");
  // A card app stays open through a light sleep; a deep one's wake is a
  // boot, so what it keeps, and where it is, are saved now.
  if (records() && !commitRecord("sleep") && overlay_ == Overlay::None) recordNotSaved();
  if (card_) saveCardAppState("sleep");
  saveCardPlace();
  dropContent("sleep");
  dropScroll("sleep");
  sleepClock_ = clockMs(nowMs) / 1000;
  sleepClockKnown_ = clockKnown_;
  sleepBattery_ = batteryPercent;
  sleepLowBattery_ = lowBattery;
  chooseSleepScreen();
  asleep_ = true;
  redrawAll_ = true;
}

Refresh App::wake(uint32_t nowMs, int64_t clockMs) {
  nowMs_ = nowMs;
  asleep_ = false;
  setClockAt(clockMs, nowMs);
  ChipTime got;
  int64_t chipSeconds;
  clockFromChip(nowMs, got, chipSeconds);
  redrawAll_ = true;
  if (!clockKnown_) askForClock("clock_not_set");
  // The timer's alert, put away by the sleep. A timer that ends now goes
  // off at the next tick().
  openWaiting();
  if (card_ && !records() && overlay_ == Overlay::None) updateScript();
  if (screen_ == Screen::Records && overlay_ == Overlay::None) updateFoot();
  filesStale_ = true;  // the card may have been changed, or be another
  return fullRefresh();
}

ResumeState App::resumeState(uint32_t nowMs) const {
  ResumeState r;
  r.screen = static_cast<uint8_t>(screen_);
  r.launcherPage = static_cast<uint8_t>(launcherPage_);
  r.memosPage = static_cast<uint8_t>(memosPage_);
  r.prefsPanel = static_cast<uint8_t>(prefsPanel_);
  r.prefsIndex = screen_ == Screen::Prefs && prefsIndex_;
  r.placeholder = 0;  // retired: was the placeholder app's number (resume.h)
  r.memoId = screen_ == Screen::MemoView    ? draftId_
             : screen_ == Screen::TaskNote  ? noteTask_
             : screen_ == Screen::EventNote ? evNote_
                                            : cardOnShow();
  r.memoPage = static_cast<uint16_t>(viewPage_);
  r.clockMs = clockMs(nowMs);
  return r;
}

void App::restore(const ResumeState& r, uint32_t nowMs, int64_t clockMs) {
  nowMs_ = nowMs;
  setClockAt(clockMs, nowMs);
  ChipTime got;
  int64_t chipSeconds;
  clockFromChip(nowMs, got, chipSeconds);
  asleep_ = false;
  overlay_ = Overlay::None;
  settingClock_ = false;
  kbOpen_ = false;
  prefsPage_ = 0;
  pressedCell_ = -1;
  // The launcher's category is its own (as-launcher), read at boot; its
  // page is the record's, within that category's pages.
  launcherPage_ = r.launcherPage;
  loadLauncherState();
  // The category Memos' list showed, saved as it went to sleep (as-memos).
  const uint32_t cat = appPrefs_.get(memosState_, kMemosStateCategory);
  setShowing(kCatMemos, cat == 0 ? kAllCategories : cat - 1);
  const int listPages = std::max(1, (book_.count() + listRowsPerPage() - 1) / listRowsPerPage());
  memosPage_ = std::min<int>(r.memosPage, listPages - 1);
  screen_ = Screen::Launcher;
  switch (static_cast<Screen>(r.screen)) {
    case Screen::Launcher:
      break;
    case Screen::Script:
    case Screen::Records:
    case Screen::RecordPage:
    case Screen::RecordEdit:
    case Screen::RecordNote:
      reopenCardApp(r);
      break;
    default:
      // 4, the placeholder apps' screen until 2026-12-01: the launcher.
      log("ui: restore retired_screen=%u", static_cast<unsigned>(r.screen));
      break;
    case Screen::Memos:
      screen_ = Screen::Memos;
      break;
    case Screen::MemoView: {
      Memo m;
      if (!r.memoId || !book_.find(r.memoId, m)) {
        screen_ = Screen::Memos;
        log("ui: restore memo_missing id=%08lx", static_cast<unsigned long>(r.memoId));
        break;
      }
      openMemoId(r.memoId);
      viewPage_ = std::min<int>(r.memoPage, memoPages() - 1);
      break;
    }
    case Screen::Prefs:
      screen_ = Screen::Prefs;
      prefsPanel_ = r.prefsPanel < kPrefsPanelCount ? static_cast<PrefsPanel>(r.prefsPanel) : PrefsPanel::General;
      prefsIndex_ = r.prefsIndex;
      break;
    case Screen::Snapshots:
      // Restore's list is read from the card again: back to the panel.
      screen_ = Screen::Prefs;
      prefsPanel_ = PrefsPanel::Storage;
      prefsIndex_ = false;
      break;
    case Screen::Tasks:
    case Screen::TaskNote:
      // Where Tasks was left, saved as it went to sleep (as-tasks).
      openTasksWhereLeft();
      break;
    case Screen::Calc:
      openCalc();
      break;
    case Screen::Clock:
      screen_ = Screen::Clock;
      break;
    case Screen::Timer:
      openTimer();
      break;
    case Screen::Fonts:
      // Where Fonts was left, saved as it went to sleep (as-fonts).
      openFonts();
      break;
    case Screen::Sync:
      openSync();
      break;
    case Screen::Drive:
      openDrive();
      break;
    case Screen::Reader:
      // The book and place kept as it went to sleep (as-reader), once the
      // card is ready.
      openReader("restore");
      break;
    case Screen::Files:
      openFiles("restore");
      break;
    case Screen::Browser:
      // The list, or the page, kept as it went to sleep (as-browser).
      openBrowser("restore");
      break;
    case Screen::Datebook:
    case Screen::EventNote:
      // The view and day kept as it went to sleep (as-datebook).
      openDatebook("restore");
      break;
  }
  closesSinceFull_ = 0;
  redrawAll_ = true;
  char where[128];
  describe(where, sizeof(where));
  log("ui: restore %s", where);
  if (!clockKnown_) askForClock("clock_not_set");
  openWaiting();
}

namespace {

// The sleep screen's fonts, fixed whatever the default font is (the owner,
// 2026-12-03): the date in Classic, the rest in Compact. The date is Classic
// Bold if the widest date there can be fits across the screen with 12 px
// each side, else Classic Standard; decided by the widest, not today's, so
// the style never changes from one day to the next.
const Font& sleepDateFont() {
  static const Font* chosen = [] {
    auto widest = [](const Font& f, const char* const* words, int n) {
      int w = 0;
      for (int i = 0; i < n; ++i) w = std::max(w, Surface::textWidth(f, words[i]));
      return w;
    };
    auto widestNumber = [](const Font& f, int from, int to) {
      int w = 0;
      char b[8];
      for (int i = from; i <= to; ++i) {
        std::snprintf(b, sizeof(b), "%d", i);
        w = std::max(w, Surface::textWidth(f, b));
      }
      return w;
    };
    const Font& bold = fonts::classic::kBold;
    const int space = Surface::textWidth(bold, " ");
    const int date = widest(bold, kWeekdays, 7) + space + widestNumber(bold, 1, 31) + space +
                     widest(bold, kMonths, 12) + space + widestNumber(bold, 2000, 2099);
    return date <= kScreenW - 24 ? &fonts::classic::kBold : &fonts::classic::kStandard;
  }();
  return *chosen;
}

}  // namespace

// Plain and calm, white on black (docs/power.md): the date first, on one
// line in Classic, and under it when it went to sleep, the battery and how
// to wake it, small, in Compact Standard, whatever the default font is. No
// title tab and no bar, since nothing on the screen answers a tap.
// The lines are a column 480 px wide, centered down the screen (and across
// it, turned: App::draw).
void App::drawSleep(Surface& s) const {
  // One line of the column: its text, its font, and the space above it.
  struct Line {
    const Font* font;
    std::string text;
    int above;
    bool rule = false;  // a rule across the column, not text
  };
  const Font& date = sleepDateFont();
  const Font& text = fonts::compact::kStandard;
  const bool upright = !turned(orientation());
  // Upright there is room to spare; turned (480 px tall) the column is
  // tighter.
  const int infoGap = upright ? 48 : 24, ruleGap = upright ? 24 : 16, lineGap = 8;
  std::vector<Line> lines;
  if (sleepClockKnown_) {
    const DateTime t = fromSeconds(sleepClock_);
    const int weekday = static_cast<int>((daysFromCivil(t.year, t.month, t.day) % 7 + 13) % 7);  // 2000-01-01 was a Saturday
    char day[64], time[16];
    std::snprintf(day, sizeof(day), "%s %d %s %d", kWeekdays[weekday], t.day, kMonths[t.month - 1], t.year);
    formatTime(t, timeFormat(), time, sizeof(time));
    lines.push_back({&date, day, 0});
    lines.push_back({&text, std::string("Asleep since ") + time, infoGap});
  } else {
    // No date to show: the clock was not set.
    lines.push_back({&date, "Asleep", 0});
  }
  const int firstInfo = sleepClockKnown_ ? lineGap : infoGap;
  if (sleepLowBattery_) {
    char low[48];
    std::snprintf(low, sizeof(low), "The battery is low (%d%%).", std::max(0, sleepBattery_));
    lines.push_back({&text, low, firstInfo});
    lines.push_back({&text, "Memos are saved.", lineGap});
    lines.push_back({nullptr, "", ruleGap, true});
    lines.push_back({&text, "Plug in the charger,", ruleGap});
    lines.push_back({&text, "then press the power button.", lineGap});
  } else {
    int above = firstInfo;
    if (sleepBattery_ >= 0) {
      char battery[24];
      std::snprintf(battery, sizeof(battery), "Battery %d%%", sleepBattery_);
      lines.push_back({&text, battery, above});
      above = lineGap;
    }
    // A timer running wakes the device at its end; one that went off is
    // waiting for its OK.
    if (timer_.state() == TimerState::Running || timer_.state() == TimerState::Done) {
      char at[16], line[48];
      formatTime(fromSeconds(timer_.endMs() / 1000), timeFormat(), at, sizeof(at));
      std::snprintf(line, sizeof(line),
                    timer_.state() == TimerState::Running ? "Timer ends at %s" : "Timer went off at %s", at);
      lines.push_back({&text, line, above});
    }
    lines.push_back({nullptr, "", ruleGap, true});
    lines.push_back({&text, "Press the power button to wake.", ruleGap});
  }
  auto height = [&](const Line& l) { return l.rule ? 2 : l.font->lineHeight; };
  int total = 0;
  for (const Line& l : lines) total += l.above + height(l);
  int y = (s.height() - total) / 2;
  for (const Line& l : lines) {
    y += l.above;
    if (l.rule) {
      s.fill({120, y, kScreenW - 240, 2}, kWhite);
    } else {
      s.textCentered(*l.font, 0, kScreenW, y, l.text.c_str(), kWhite);
    }
    y += height(l);
  }
}

// --- Preferences > Storage: Eject, Import, Restore ---------------------------

Refresh App::tapStorage(int x, int y) {
  if (storageButton(0).contains(x, y)) {
    if (!storage_) return Refresh::None;
    log("ui: storage test_card");
    storage_->testCard();
    return Refresh::Fast;
  }
  if (storageButton(1).contains(x, y)) {
    if (!storage_) return Refresh::None;
    if (storage_->card().mounted && !storage_->ejected()) {
      log("ui: storage eject");
      storage_->eject();
    } else {
      log("ui: storage use_card");
      storage_->useCard();
    }
    return Refresh::Fast;
  }
  if (storeButton(2).contains(x, y)) {
    overlay_ = Overlay::ConfirmRestart;
    log("ui: alert open title=\"Restart\"");
    return Refresh::Fast;
  }
  store::Backups* b = storage_ ? storage_->backups() : nullptr;
  if (!b) return Refresh::None;
  if (storeButton(0).contains(x, y)) {
    log("ui: storage import");
    b->dismiss();
    b->scanImport();
    return startOp(Waiting::Scan);
  }
  if (storeButton(1).contains(x, y)) {
    log("ui: storage restore");
    b->dismiss();
    b->listSnapshots();
    return startOp(Waiting::List);
  }
  return Refresh::None;
}

Refresh App::openBusy(const char* title, const char* text) {
  std::snprintf(busyTitle_, sizeof(busyTitle_), "%s", title);
  busyText_ = text;
  overlay_ = Overlay::Busy;
  log("ui: busy title=\"%s\" text=\"%s\"", busyTitle_, busyText_);
  return Refresh::Fast;
}

Refresh App::startOp(Waiting w) {
  waiting_ = w;
  lastOp_ = w;
  switch (w) {
    case Waiting::List:
      openBusy("Restore", "Reading the card…");
      break;
    case Waiting::Scan:
      openBusy("Import", "Reading the card…");
      break;
    case Waiting::Import:
      openBusy("Import", "Importing…");
      break;
    case Waiting::Restore:
      openBusy("Restore", "Restoring…");
      break;
    case Waiting::Purge:
      openBusy("Purge", "Taking a snapshot…");
      break;
    case Waiting::None:
      break;
  }
  const Refresh r = followOp();
  return r == Refresh::None ? Refresh::Fast : r;
}

// Where Import or Restore has got to, and what the screen shows for it:
// the list, the question, or the alert at the end.
Refresh App::followOp() {
  store::Backups* b = storage_ ? storage_->backups() : nullptr;
  if (!b || waiting_ == Waiting::None) return Refresh::None;
  using Op = store::Backups::Op;
  switch (b->op()) {
    case Op::Listing:
    case Op::Scanning:
    case Op::Importing:
    case Op::Restoring:
    case Op::Snapshotting:
      if (overlay_ != Overlay::None) return Refresh::None;
      // A sleep closed the busy alert: it shows again until the end.
      overlay_ = Overlay::Busy;
      return Refresh::Fast;
    case Op::Listed:
      if (waiting_ != Waiting::List) return Refresh::None;
      waiting_ = Waiting::None;
      if (b->snapshots().empty()) {
        b->dismiss();
        return openAlert("Restore", "No snapshots yet", "One is taken after changes, while a card is in.");
      }
      overlay_ = Overlay::None;
      screen_ = Screen::Snapshots;
      snapshotsPage_ = 0;
      log("ui: open restore snapshots=%u", static_cast<unsigned>(b->snapshots().size()));
      return Refresh::Fast;
    case Op::Scanned: {
      if (waiting_ != Waiting::Scan) return Refresh::None;
      waiting_ = Waiting::None;
      if (b->importChanged() + b->importAdded() == 0) {
        std::string body = "No " + recordsWord(*b, 1, importApp(*b)) + " on the card differs from this device.";
        std::vector<std::pair<std::string, store::Skip>> skipped;
        for (const store::ImportPlan& p : b->plans()) skipped.insert(skipped.end(), p.skipped.begin(), p.skipped.end());
        const std::string sk = skippedSummary(skipped);
        if (!sk.empty()) body += " " + sk;
        b->dismiss();
        return openAlert("Import", "Nothing to import", body.c_str());
      }
      overlay_ = Overlay::ConfirmImport;
      log("ui: alert open title=\"Import\" changed=%d new=%d skipped=%d", b->importChanged(), b->importAdded(),
          b->importSkipped());
      return Refresh::Fast;
    }
    case Op::Done:
      waiting_ = Waiting::None;
      return opAlert(*b);
    case Op::None:
      waiting_ = Waiting::None;
      if (overlay_ != Overlay::Busy) return Refresh::None;
      overlay_ = Overlay::None;
      return Refresh::Fast;
  }
  return Refresh::None;
}

// The alert at the end of Import or Restore. A Restore asked to bring the
// settings back applies them here.
Refresh App::opAlert(const store::Backups& b) {
  const store::Backups::Outcome o = b.outcome();
  const bool restore = lastOp_ == Waiting::List || lastOp_ == Waiting::Restore;
  const bool purge = lastOp_ == Waiting::Purge;
  const int app = restore ? storeApp(b) : importApp(b);
  if (screen_ == Screen::Snapshots) {
    screen_ = Screen::Prefs;
    prefsPanel_ = PrefsPanel::Storage;
    prefsIndex_ = false;
    prefsPage_ = 0;
    if (!kbOpen_) prefsPage_ = prefsPages() - 1;  // the page with Import… and Restore…
  }
  storage_->backups()->dismiss();
  const std::string many = recordsWord(b, 2, app);
  if (purge) {
    if (!o.ok) {
      const char* why = std::strcmp(o.failed, "not_ready") == 0 ? "No card is in use, so no snapshot could be taken first. Nothing was deleted."
                        : std::strcmp(o.failed, "other_device") == 0
                            ? "This card holds another device's records. Nothing was deleted."
                            : "No snapshot could be taken first. Nothing was deleted.";
      log("ui: purge failed=%s", o.failed);
      return openAlert("Purge", "Not purged", why);
    }
    const int n = tasks_.doneCount();
    purgeDone();
    char body[96];
    std::snprintf(body, sizeof(body), "%d done task%s deleted. Snapshot %04u has %s.", n, n == 1 ? "" : "s",
                  static_cast<unsigned>(o.snapshot), n == 1 ? "it" : "them");
    return openAlert("Purge", "Purged", body);
  }
  if (!o.ok) {
    static const struct {
      const char* failed;
      const char* words;
    } kWhy[] = {
        {"not_ready", "No card is in use. Put one in, or tap Use card."},
        {"no_card", "The card was taken out. Nothing was changed."},
        {"card_error", "The card did not read or write. Nothing was changed."},
        {"other_device", "This card holds another device's records. Nothing was read from it."},
        {"snapshot", "No snapshot could be taken first. Nothing was changed."},
        {"read", "The snapshot did not read whole. Nothing was changed."},
        {"not_found", "That snapshot is no longer on the card."},
        {"other_store", "That snapshot is another device's. Nothing was changed."},
        {"newer", "That snapshot is from newer firmware. Update this device first. Nothing was changed."},
    };
    const char* why = "Nothing was changed.";
    for (const auto& w : kWhy)
      if (std::strcmp(o.failed, w.failed) == 0) why = w.words;
    log("ui: %s failed=%s", restore ? "restore" : "import", o.failed);
    return openAlert(restore ? "Restore" : "Import", restore ? "Not restored" : "Not imported", why);
  }
  std::string body;
  char snap[64] = "";
  if (o.snapshot)
    std::snprintf(snap, sizeof(snap), " Snapshot %04u has the %s as they were.", static_cast<unsigned>(o.snapshot),
                  many.c_str());
  if (restore) {
    std::vector<std::string> parts;
    if (o.changed) parts.push_back(std::to_string(o.changed) + " changed");
    if (o.added) parts.push_back(std::to_string(o.added) + " back");
    if (o.removed) parts.push_back(std::to_string(o.removed) + " removed");
    for (size_t i = 0; i < parts.size(); ++i) body += (i ? ", " : "") + parts[i];
    body += parts.empty() ? "Nothing was different." : ".";
    const std::string cats = categoriesSummary(o);
    if (!cats.empty()) body += " " + cats;
    Refresh turn = Refresh::None;
    if (o.settingsAsked && !o.settingsText.empty()) {
      if (applyRestoredSettings(o.settingsText, "restore", turn)) body += " Settings too.";
    } else if (o.settingsAsked) {
      body += " It holds no settings.";
    }
    body += snap;
    if (!o.stored) body += " Not all of it was saved.";
    char head[32];
    std::snprintf(head, sizeof(head), "Restored %04u", static_cast<unsigned>(o.restored));
    return moreRefresh(openAlert("Restore", head, body.c_str()), turn);
  }
  std::vector<std::string> parts;
  if (o.changed) parts.push_back(std::to_string(o.changed) + " changed");
  if (o.added) parts.push_back(std::to_string(o.added) + " new");
  for (size_t i = 0; i < parts.size(); ++i) body += (i ? ", " : "") + parts[i];
  body += parts.empty() ? "Nothing was different." : ".";
  const std::string cats = categoriesSummary(o);
  if (!cats.empty()) body += " " + cats;
  const std::string sk = skippedSummary(o.skipped);
  if (!sk.empty()) body += " " + sk;
  body += snap;
  if (!o.stored) body += " Not all of it was saved.";
  return openAlert("Import", "Import done", body.c_str());
}

bool App::applyRestoredSettings(const std::string& text, const char* why, Refresh& turn) {
  Settings next = settings_;
  if (!applySettingsText(text.data(), text.size(), next)) return false;
  const bool changed = !(next == settings_);
  // The orientation turns the screen as choosing it does.
  const Orientation held = next.orientation;
  next.orientation = settings_.orientation;
  // So does the black border, as choosing it does.
  const Border border = next.border;
  next.border = settings_.border;
  const FontFamily family = settings_.fontFamily;
  const Appearance appearance = settings_.appearance;
  settings_ = next;
  settingsChanged_ = settingsChanged_ || changed;
  // A new appearance changes every pixel of the area: a full refresh, as
  // choosing it does.
  if (settings_.appearance != appearance) {
    log("ui: appearance %s why=%s", dark() ? "dark" : "light", why);
    turn = moreRefresh(turn, Refresh::Full);
  }
  if (settings_.fontFamily != family) useFontFamily(why);
  if (keyboard::isLetters(kbLayout_)) kbLayout_ = lettersLayout();
  // Each app's preferences come back with the settings (app_prefs.h).
  AppPrefs prefs = appPrefs_;
  applyAppPrefsText(text.data(), text.size(), prefs);
  // A snapshot from before Display Options has the labels' spacing
  // among the settings: the launcher's now.
  if (moveOldSpacing(settings_, prefs, why)) settingsChanged_ = true;
  const bool prefsChanged = changeAppPrefs(prefs, why);
  turn = moreRefresh(turn, moreRefresh(setBorder(border, why), turnTo(held, why)));
  log("ui: %s settings changed=%d app_prefs_changed=%d", why, changed ? 1 : 0, prefsChanged ? 1 : 0);
  return true;
}

// Import's question closed without an answer (Home, sleep): its plan goes.
void App::dropImportQuestion() {
  if (overlay_ != Overlay::ConfirmImport) return;
  if (store::Backups* b = storage_ ? storage_->backups() : nullptr) b->dismiss();
}

void App::leaveSnapshots() {
  if (screen_ != Screen::Snapshots) return;
  if (store::Backups* b = storage_ ? storage_->backups() : nullptr) b->dismiss();
}

Refresh App::tapConfirmImport(int x, int y) {
  store::Backups* b = storage_ ? storage_->backups() : nullptr;
  if (questionButton(1).contains(x, y)) {
    if (b) b->dismiss();
    return closeOverlay("cancel");
  }
  if (!questionButton(0).contains(x, y) || !b) return Refresh::None;
  log("ui: import confirmed");
  b->runImport();
  return startOp(Waiting::Import);
}

Refresh App::tapConfirmRestore(int x, int y) {
  store::Backups* b = storage_ ? storage_->backups() : nullptr;
  if (questionCheckRow().contains(x, y)) {
    restoreSettings_ = !restoreSettings_;
    log("ui: restore settings=%d", restoreSettings_ ? 1 : 0);
    return Refresh::Fast;
  }
  if (questionButton(1).contains(x, y)) return closeOverlay("cancel");
  if (!questionButton(0).contains(x, y) || !b) return Refresh::None;
  if (restoreIndex_ < 0 || restoreIndex_ >= static_cast<int>(b->snapshots().size())) return Refresh::None;
  const uint32_t number = b->snapshots()[static_cast<size_t>(restoreIndex_)].number;
  log("ui: restore confirmed number=%u settings=%d", static_cast<unsigned>(number), restoreSettings_ ? 1 : 0);
  b->restore(number, restoreSettings_);
  return startOp(Waiting::Restore);
}

Refresh App::tapSnapshots(int x, int y) {
  const store::Backups* b = storage_ ? storage_->backups() : nullptr;
  if (snapshotsCancel().contains(x, y)) {
    leaveSnapshots();
    screen_ = Screen::Prefs;
    prefsPanel_ = PrefsPanel::Storage;
    prefsIndex_ = false;
    prefsPage_ = 0;
    if (!kbOpen_) prefsPage_ = prefsPages() - 1;  // the page with Import… and Restore…
    log("ui: restore cancel");
    return Refresh::Fast;
  }
  const int rows = snapshotRowsPerPage();
  const int listTop = layout().listTop(), rowH = layout().rowH();
  if (!b || x >= area().w - 28 || y < listTop || y >= listTop + rows * rowH) return Refresh::None;
  const int i = snapshotsPage_ * rows + (y - listTop) / rowH;
  if (i >= static_cast<int>(b->snapshots().size())) return Refresh::None;
  restoreIndex_ = i;
  restoreSettings_ = false;
  overlay_ = Overlay::ConfirmRestore;
  log("ui: alert open title=\"Restore\" number=%u", static_cast<unsigned>(b->snapshots()[static_cast<size_t>(i)].number));
  return Refresh::Fast;
}

// Restore's list: newest first, each snapshot's number, date and records.
void App::drawSnapshots(Surface& s) const {
  const store::Backups* b = storage_ ? storage_->backups() : nullptr;
  const int rows = snapshotRowsPerPage();
  const int n = b ? static_cast<int>(b->snapshots().size()) : 0;
  for (int r = 0; r < rows; ++r) {
    const int i = snapshotsPage_ * rows + r;
    if (i >= n) break;
    const store::SnapshotInfo& info = b->snapshots()[static_cast<size_t>(i)];
    const LineLayout l = layout();
    const int top = l.listTop() + l.px(14) + l.tapPad(62) + r * l.rowH();
    s.textRight(fonts::kBold, kSnapshotNumberRight, top, snapshotName(info).c_str(), kBlack);
    char date[24] = "No date";
    if (info.taken != store::kNoTime) formatDate(fromSeconds(info.taken), date, sizeof(date));
    s.text(fonts::kStandard, kSnapshotDateLeft, top, date, kBlack);
    int records = 0;
    for (const auto& a : info.apps) records += a.records;
    const std::string count = std::to_string(records) + " " + recordsWord(*b, records, snapshotApp(*b, info));
    s.textRight(fonts::kStandard, area().w - kSnapshotCountInset, top, count.c_str(), kBlack);
  }
  chrome::actionButton(s, snapshotsCancel(), "Cancel");
}

void App::drawBusy(Surface& s) const {
  const LineLayout L = layout();
  // No buttons: all of it scaled.
  const chrome::DialogBox d = {dialogPlace(L.px(kBusy.h), L), L};
  chrome::dialogFrame(s, d.r, busyTitle_, L, false);
  const int w = d.r.w - 2 * L.px(24);
  s.textCentered(fonts::kBold, d.x(24), w, d.y(80), busyText_, kBlack);
  s.textCentered(fonts::kStandard, d.x(24), w, d.y(136), "Leave the card in until it is done.", kBlack);
}

void App::drawQuestion(Surface& s, const char* title, const std::string& question, const char* action,
                       const char* checkbox, bool checked) const {
  const chrome::DialogBox d = alertBox(kQuestion, kConfirmBelow);
  const LineLayout& L = d.type;
  chrome::dialogFrame(s, d.r, title, L);
  chrome::alertMark(s, d.x(24), d.y(88), 64, true);
  const int textX = d.x(24) + 64 + L.px(20);
  std::vector<TextLine> lines;
  wrapText(fonts::kStandard, question, d.r.right() - L.px(26) - textX, lines);
  for (size_t i = 0; i < lines.size() && i < 5; ++i) {
    const std::string l = question.substr(static_cast<size_t>(lines[i].start),
                                          static_cast<size_t>(lines[i].end - lines[i].start));
    s.text(fonts::kStandard, textX, d.y(kQuestionTextTop - kQuestion.y) + static_cast<int>(i) * fonts::kStandard.lineHeight,
           l.c_str(), kBlack);
  }
  if (checkbox) {
    const Rect c = {d.x(kQuestionCheck.x - kQuestion.x), d.y(kQuestionCheck.y - kQuestion.y), L.px(kQuestionCheck.w),
                    L.px(kQuestionCheck.h)};
    s.strokeRoundRect(c.x, c.y, c.w, c.h, Corners::all(4), 3, kBlack);
    if (checked) {
      const float pts[] = {static_cast<float>(c.x + 9),  static_cast<float>(c.y + 21), static_cast<float>(c.x + 17),
                           static_cast<float>(c.y + 30), static_cast<float>(c.x + 32), static_cast<float>(c.y + 11)};
      s.polyline(pts, 3, 4, kBlack);
    }
    s.text(fonts::kStandard, c.x + c.w + 16, c.y + 4, checkbox, kBlack);
  }
  chrome::dialogButton(s, questionButton(0), action, true, L);
  chrome::dialogButton(s, questionButton(1), "Cancel", false, L);
}

}  // namespace ui
