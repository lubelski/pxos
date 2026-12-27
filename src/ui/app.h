// The organizer shell: the launcher, the screens it opens, and what taps and
// the device's controls do. Pure C++: the firmware's main.cpp feeds it taps,
// keys and the time, draws it into a Surface, and refreshes the panel the way
// it asks. The host tests and the simulator drive the same class.
//
// Refresh policy (see docs/launcher.md):
//   - A tap or key that changes the screen asks for one fast refresh.
//   - Closing anything drawn over a screen (a menu, a popup, a dialog) asks
//     for a fast refresh, and every kFullRefreshEveryNthClose-th close for a
//     full one, which clears the ghosts overlays leave on the panel.
//   - Leaving an app (for the launcher or another app) asks for a full
//     refresh. Every full refresh starts the count of closes again.
//   - A launcher icon first draws inverted (one fast refresh); afterRefresh()
//     then opens the app (a second fast refresh).
//   - A keypress that changes only the line the cursor is on asks for
//     CursorLine: main.cpp shows it either as a windowed refresh of that
//     line's band (cursorLineBand()) or as a fast refresh of the whole
//     screen, by one constant there. Either way only the band is redrawn
//     (see draw()).
//
// The keyboard (docs/memos.md) opens on every screen from the Keyboard
// control and stays open across screen changes until it is closed. The
// screen above it is laid out again in the 400 px between the title row and
// the keyboard, and Up and Down page through it.
//
// Orientation (docs/orientation.md): the screen is held upright or turned
// a quarter either way. Screens lay out in the app area (chrome::areaSize)
// and draw in its coordinates; taps come in portrait coordinates, as the
// touch controller gives them, and go through the same transform as the
// drawing (orientation.h).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "../picture/picture.h"
#include "../picture/sleep_pictures.h"
#include "app_prefs.h"
#include "browser.h"
#include "calc.h"
#include "card_apps.h"
#include "card_state.h"
#include "chrome.h"
#include "clock.h"
#include "clock_chip.h"
#include "datebook.h"
#include "drive_app.h"
#include "files.h"
#include "flick.h"
#include "gfx.h"
#include "icons.h"
#include "keyboard.h"
#include "memos.h"
#include "prefs_index.h"
#include "reader.h"
#include "reader_links.h"
#include "resume.h"
#include "script_vm.h"
#include "settings.h"
#include "scroll_drag.h"
#include "storage.h"
#include "tasks.h"
#include "text.h"
#include "timer.h"
#include "sync_app.h"
#include "wifi.h"

namespace web {
class Pages;
class InstapaperAccount;
class TokenFile;
struct Account;
struct BookmarkPage;
}

namespace ui {

// The device's buttons: the capacitive pad below the screen (the home
// button, called the bottom button in the code and the log) and the two
// side buttons.
enum class Key : uint8_t { BottomButton, LeftButton, RightButton };
// The control whose action a key runs, held as `o`. The home button is
// always its own, and always Home; the side buttons trade when held right
// edge up (the one rule for that, docs/orientation.md).
Control controlForKey(Key k, Orientation o);
// In order of how much of the screen they redraw: a later one covers an
// earlier one (see moreRefresh).
enum class Refresh : uint8_t { None, CursorLine, Fast, Full };
// The refresh that shows both of two changes made before one refresh.
Refresh moreRefresh(Refresh a, Refresh b);
// Closing a menu, popup or dialog refreshes fast; every this-many-th close
// since the last full refresh is full instead. To be tuned on the device.
constexpr int kFullRefreshEveryNthClose = 5;
const char* refreshName(Refresh r);

// Receives one log line at a time, without a newline.
using LogFn = void (*)(const char* line);

// The letter spacing (whole pixels) the launcher's Spacing adds.
int labelTracking(LabelSpacing spacing);
// A launcher cell: the app's icon and its label (appName(), or `label`) in
// `font` with `tracking`, wrapped at a space when wider than the cell. The
// cell's top-left corner is (cellX, cellY). `icon` false draws the label
// alone, under an icon the caller drew.
void drawLauncherCell(Surface& s, AppId id, int cellX, int cellY, const Font& font, int tracking, int cellW = 114,
                      const char* label = nullptr, bool icon = true);

// An app on the launcher: the app it opens, its label, its key in the
// launcher's categories (store/categories.h, "app-calc"). The launcher's
// own list is the apps there are (icons.h, kApps), A to Z, and the card's
// (card_apps.h) among them.
struct LauncherApp {
  AppId id;
  const char* name;
  const char* key;
  const char* title;  // its whole name, in App > Category…: "Preferences"
  int card = -1;      // one of the card's apps, by its place among them; else `id` is the app
};
const std::vector<LauncherApp>& organizerLauncherApps();

// Every app with preferences of its own (app_prefs.h), at their defaults:
// Memos, Tasks and the launcher. An app adds its spec to the list behind
// this; its Options menu then has Preferences… (opening a dialog built from
// the spec; the launcher's is Display Options…), and the firmware keeps its
// record in NVS and puts its lines in snapshots.
AppPrefs organizerAppPrefs();

// The launcher's Display Options (Options > Display Options…): its labels'
// Spacing (LabelSpacing), "launcher-spacing" in settings.txt. The first
// value, the labels' Font until 2026-12-04, is retired (AppPref::retired):
// the labels are always Compact.
enum LauncherPref : int { kLauncherPrefFont = 0, kLauncherPrefSpacing = 1 };
constexpr int kLauncherPrefCount = 2;
extern const AppPrefsSpec kLauncherPrefs;

// Preferences' panels and their sections (prefs_index.h): Device (General,
// Light, Storage) and Personal (Buttons, Keyboard, Text). A panel or a
// section is a row in the table behind this.
const PrefsCatalog& organizerPrefsCatalog();

// The memo text's layout at one of Memos' Font sizes (app.cpp).
struct MemoType;

// Memos', Tasks' and the launcher's places in the App's categories
// (store/categories.h).
constexpr int kCatMemos = 0, kCatTasks = 1, kCatLauncher = 2;

class App {
 public:
  // `buildId` is drawn small beside the launcher's battery ("b58 0dde9f2").
  // The simulator and the host tests use "sim", so their renders do not
  // change from commit to commit. Memos are kept in the record store's
  // collection `memos`; without one they live in memory, starting from the
  // placeholders. Old memo files in `legacyMemos` are moved into it at
  // load (memos.h). Preferences > Storage shows `storage`; without one it
  // shows no card. Tasks are kept in the collection `tasks` (tasks.h);
  // without one they live in memory, starting with none. Memos' and
  // Tasks' categories are kept in the collection `categories`
  // (store/categories.h), whose card forms the App sets on `memos` and
  // `tasks`; without one they live in memory, seeded. Datebook's events
  // are kept in the collection `events` (datebook.h); without one they
  // live in memory, starting with none.
  App(const Settings& settings, uint32_t nowMs, LogFn log, const char* buildId = "sim",
      store::Collection* memos = nullptr, Storage* storage = nullptr, RecordStore* legacyMemos = nullptr,
      store::Collection* tasks = nullptr, store::Collection* categories = nullptr,
      store::Collection* events = nullptr, store::Collection* cardStates = nullptr);

  // Takes its card forms off the collections, which may outlive it.
  ~App();
  App(const App&) = delete;
  App& operator=(const App&) = delete;

  // Memos', Tasks' and the launcher's categories, for the snapshots'
  // categories.txt and the card's (store/backups.h, setCategories).
  store::Categories& categories() { return cats_; }

  // A finger down at portrait (x, y), as the touch controller reports it,
  // whatever way the screen is held: what it does is done now, on the press. In
  // the strip near the right edge, or on the content of a screen with more than one page (flick.h's
  // ContentFlick), it does nothing yet: the contact is followed until
  // release().
  Refresh tap(int x, int y, uint32_t nowMs);
  // The finger lifted, last at portrait (x, y), after `heldMs` down. Ends a
  // drag near the right edge, or a contact on a paged screen's content: a flick up shows the next page, a flick down the one before,
  // and one that kept still is a tap where it came down, each logged
  // ("ui: contact ..."). Any other contact's release does nothing and logs
  // nothing.
  Refresh release(int x, int y, uint32_t heldMs, uint32_t nowMs);
  // True when a touch at portrait (x, y), as tap() takes it, is on the
  // on-screen keyboard: it is open, and the point is in its place, upright
  // from its rule down across the whole width, turned the strip's keys out
  // to the screen's edge (a tap on the black border beside them reaches
  // them, tapAny()). Whatever field it types into and whatever is open
  // over the screen. There a touch's place is a key, so the log leaves it
  // out (`ui: tap seq=N kb=1`, docs/serial-log.md), as it leaves out the
  // character a key types (`ui: kb key=*`).
  bool touchOnKeyboard(int x, int y) const;
  // The finger down is at portrait (x, y) now. Only a drag near the right
  // edge (docs/scrolling.md) and a contact on content take any notice, and
  // what it changes is drawn by scrollStep(), or by restTap() once
  // takeRestTap() says so, so that a point costs nothing.
  void move(int x, int y, uint32_t nowMs) { move(x, y, nowMs, true); }
  // Called when the panel is free: the drag's wide bar, if it is not the
  // one last drawn. draw() then redraws no more than the bar.
  Refresh scrollStep(uint32_t nowMs);
  // True while a touch in the strip near the right edge, or on a paged
  // screen's content, is down: nothing has been done for it yet, and
  // release() will. The loop gives it the finger's place (move()).
  bool scrollTouch() const { return scroll_.on() || content_.on(); }
  // A step of the drag is still to be drawn, or a touch may yet become one,
  // or a contact on content is yet to be a tap or a flick.
  bool scrollStepDue(uint32_t nowMs) const {
    return (scroll_.on() && (scroll_.due(nowMs) || !scroll_.shown())) || content_.waiting();
  }
  // True once, when a contact on content has kept still for so long that it
  // is a tap now (kContentRestMs): the loop queues restTap() for it.
  bool takeRestTap() { return std::exchange(restTapDue_, false); }
  // That contact's tap, where it came down. Its lift then does nothing.
  Refresh restTap(uint32_t nowMs);
  // Where that strip is, in the app area: empty where nothing is to scroll.
  Rect scrollStrip() const;
  // The touch is over, and its lift will not come.
  Refresh dropTouch(const char* why) {
    dropContent(why);
    return dropScroll(why);
  }
  // True once after a drag's lift that has something to show.
  bool takeScrollLifted() { return std::exchange(scrollLifted_, false); }
  // A press of the home button runs Home; a side button runs its action.
  Refresh key(Key k, uint32_t nowMs);
  // The home button held (FreeInk's long press, 700 ms, while still down):
  // opens the floating bar, or closes it when it is open
  // (docs/without-the-device-bar.md). Its lift is no tap.
  Refresh holdHome(uint32_t nowMs);
  // Called after each refresh finishes. Returns a second step's refresh, or
  // None. Used to open an app after its icon has shown inverted.
  Refresh afterRefresh(uint32_t nowMs);

  // Draws the App into `s`, held as orientation() (the surface is set so),
  // and returns the rectangle drawn, in screen coordinates. With
  // `keepUnchanged`, `s` must still hold this App's last draw, in the same
  // render mode; then, when nothing but the cursor's line has changed since
  // (what a CursorLine refresh means), only that line's band
  // (cursorLineBand()) is redrawn, and the result equals a whole draw byte
  // for byte. Otherwise, and without `keepUnchanged`, the whole screen.
  Rect draw(Surface& s, uint32_t nowMs, bool keepUnchanged = false) const;
  // The band a CursorLine refresh covers, 56 px tall: upright, the
  // screen's full width, its top and bottom on multiples of 8 (the panel's
  // native x axis); turned, the text and the strip's rule, 472 px from the
  // panel's x 0 (whole bytes).
  Rect cursorLineBand() const;
  // Where the tests and the simulator's scripts tap a command button, as
  // laid out for the screen's font: the middle of `r` (in the app area) in
  // the upright coordinates tap() takes, and the screen's lower-left
  // button `i` (New, Details…; Done, Details…; Done, Default; Cancel).
  Point tapPoint(const Rect& r) const;
  Rect lowerLeftButtonAt(int i) const;
  // The open Preferences panel's control `i`, as drawn (in the app area,
  // the panel's page and turned offset counted), or an empty rect: a
  // form's rows that take a tap, top to bottom (Screen's Appearance,
  // Orientation, Sleep screen, Light, Brightness, Warmth, Black border,
  // Floating bar; Keyboard and Buttons' Layout, Show lowercase letters,
  // Side buttons; Date and Time's Set Time, Set Date, then the clock's
  // toggle; Power's Auto-sleep; Text's Default font; Developer's Dev Mode;
  // Black Border's Top, Bottom, Left, Right); Storage's Test card, Eject,
  // Import…, Restore…, Restart…; Wi-Fi's switch, Scan, Other…, Forget,
  // then its networks' rows.
  Rect prefsControlAt(int i) const;
  // Preferences' forms' rows (app_preferences.cpp, "Preferences' forms" below).
  enum class PrefsRow : uint8_t {
    Appearance, Orientation, SleepScreen, Light, Brightness, Warmth, BlackBorder, FloatingBar,  // Screen
    DefaultFont,                                                                            // Text
    KeyboardLayout, Lowercase, SideButtons,                                                 // Keyboard and Buttons
    SetTime, SetDate,                                                                       // Date and Time
    AutoSleep, Battery,                                                                     // Power
    DeveloperMode,                                                                          // Developer
    BorderTop, BorderBottom, BorderLeft, BorderRight,                                       // Black Border
    Count
  };
  enum class FormKind : uint8_t {
    Picker,     // stacked: the label, a picker under it
    Toggle,     // one line: the label, a toggle at the right
    Value,      // one line: the label and a value that is only read
    TimeField,  // stacked: Set Time's field, the clock's toggle beside it
    DateField,  // stacked: Set Date's field
    Opens,      // one line: the label, a value and a chevron; opens a page
  };
  // One line of a form: a section's heading (its text), or a row.
  struct FormLine {
    const char* heading;
    PrefsRow row;
  };
  // Its control `i` when that is a toggle: where word `w` (0 off, 1 on) is
  // tapped, and the control itself. Empty for any other.
  Rect prefsToggleWordAt(int i, int w) const;
  Rect prefsToggleAt(int i) const;
  // What is open over the screen, as laid out (in the app area; empty when
  // there is none): the open dialog's or alert's command button `i` (OK
  // or the action first); its tapped row `i` (an app's Preferences: its
  // pickers; Memo Details: Category; Task Details: Due date, Category,
  // Note, then the five priorities; Edit Categories: the list's lines;
  // App > Category…: the rows shown; Restore's question: its checkbox); the open popup's item `i`; the open
  // menu's item `i`.
  Rect overlayButtonAt(int i) const;
  Rect overlayRowAt(int i) const;
  // The open dialog's or alert's box, its border and not its shadow (under
  // an open popup, the dialog's), in the area; empty with none open. The
  // line it is laid out for: Classic's for those drawn at Classic's sizes
  // (Set Time, Set Date, Event Time, Calc's tape, Timer's alert), else the
  // screen's font's. And the keyboard's rule in the area while it is open
  // below the screen, else -1. For the tests of where dialogs stand.
  Rect overlayDialogRect() const;
  LineLayout overlayDialogLayout() const;
  int keyboardRuleY() const;
  // A place in the open dialog drawn at Classic's fixed places (Set Time,
  // Set Date, Event Time: app_layout.h's), where it is drawn in the app
  // area (overlayShift()).
  Point overlayPoint(int x, int y) const;
  Rect popupItemRect(int i) const;
  // How many items the open popup lists (0 with none open), for the tests.
  int popupItemCount() const {
    const char* const* items = nullptr;
    return overlay_ == Overlay::Popup ? popupItems(&items) : 0;
  }
  Rect menuItemRect(int i) const;
  Rect openListRect() const;  // the open popup's or menu's box, its border and not its shadow
  Rect overlayButtonIn(int i) const;  // before overlayShift()
  Rect overlayRowIn(int i) const;
  // The middle of `r`, a rect in the app area, on the screen as it is held
  // (as tapSeen() in the tests takes it).
  Point screenPoint(const Rect& r) const;
  // How the screen is held (Preferences > Screen > Orientation).
  Orientation orientation() const { return settings_.orientation; }
  // What the action icons show: how the screen is held, where Rotation
  // turns it, and whether the keyboard is open.
  chrome::BarState barState() const { return {orientation(), rotated(settings_), kbOpen_}; }
  // The floating bar is open, and its slot `i` as laid out (in the app
  // area; empty past its count).
  bool floatingBarOpen() const { return overlay_ == Overlay::FloatingBar; }
  Rect floatingBarSlotAt(int i) const;
  // Preferences > Keyboard and Buttons > Side Buttons' side button `c`'s row (or the home button's,
  // which opens nothing), or Preferences > Screen > Floating Bar's slot `c`'s tile,
  // as laid out, in the app area (where tapPoint() takes them); and the
  // Floating Bar page's slot count's push button `i` (0 for 4 slots).
  // Empty when not shown.
  Rect buttonsControlAt(Control c) const;
  Rect floatSlotsButtonAt(int i) const;
  // Book `i` of the library's page, as laid out (in the app area): where it
  // is, and its key (readerBookKey()). Empty, and 0, past the last.
  Rect readerBookRect(int i) const;
  uint32_t readerBookAt(int i) const;
  // Picture `n` of the Reader's page shown, as laid out (in the app area):
  // its box. Empty past the last, or off the page.
  Rect readerPictureRect(int n) const;
  // A picture in a book's text, shown on the whole screen after a tap on
  // it (docs/reader.md#pictures-in-the-text): open or not, and its 2-bit
  // picture, for the Mono build's glue to show with a gray pass after the
  // 1-bit one's full refresh, as the sleep screen's book cover is
  // (docs/power.md#the-gray-pass); null when no view is open, it has no
  // 2-bit picture (no memory), or its gray pass has run. The glue says it
  // ran, or why not, with readerGrayPictureShown(), once per view.
  bool readerPictureOpen() const { return readerPicture_ >= 0; }
  const picture::Bitmap* readerGrayPicture() const {
    return readerPicture_ >= 0 && !readerPictureGrayShown_ && !readerPictureGray_.empty() ? &readerPictureGray_ : nullptr;
  }
  void readerGrayPictureShown(const char* how);
  // The Reader's strip, as laid out (in the app area; empty when it is not
  // shown): Library (0), Contents (1), and the book's line (2), a pixel
  // tall.
  Rect readerStripAt(int i) const;
  // The app area on the screen as held: the screen less the black border
  // and the keyboard strip (areaRect()).
  Rect screenAreaRect() const { return areaRect(); }
  // True while a launcher icon shows inverted and its app opens after the
  // next refresh: input waits until afterRefresh() has run.
  bool hasPendingStep() const { return pressedCell_ >= 0; }

  const Settings& settings() const { return settings_; }
  // Preferences > Date and Time's 12-hour or 24-hour clock, which every time of
  // day on screen follows (clock.h).
  TimeFormat timeFormat() const { return settings_.timeFormat; }
  // Preferences > Screen > Appearance is Dark (docs/display.md#appearance).
  bool dark() const { return settings_.appearance == Appearance::Dark; }
  // Dark, what App::draw() turns over after drawing: the whole screen.
  // The black border is drawn after, so it stays black.
  Rect darkRect() const;
  // The panels Preferences' first screen and its panel picker list,
  // organizerPrefsCatalog() unless set. The host tests set a longer one to
  // see the index fill; each entry opens one of the panels there are.
  // `c` must outlive the App.
  void setPrefsCatalog(const PrefsCatalog& c);
  // The apps the launcher shows, organizerLauncherApps() unless set. The
  // host tests set a longer list to see App > Category… page; each entry
  // opens one of the apps there are, and its key must be its own. `apps`
  // must outlive the App.
  void setLauncherApps(const std::vector<LauncherApp>& apps);
  // True once after a change that should be saved.
  bool takeSettingsChanged();
  // Each app's own preferences (app_prefs.h). The firmware sets them as
  // NVS held them at boot, before the first draw; until then they are
  // organizerAppPrefs()'s defaults.
  void setAppPrefs(const AppPrefs& p);
  const AppPrefs& appPrefs() const { return appPrefs_; }
  // The apps whose preferences changed since the last call, one bit each
  // by their place in appPrefs(): those to save.
  uint32_t takeAppPrefsChanged();
  // A snapshot's settings.txt: the device's settings, then each app's
  // preferences (settingsText(), appPrefsText()).
  std::string settingsFileText() const;
  DateTime now(uint32_t nowMs) const;
  // "launcher", "memos", "memo:3/9", "prefs", "calc"; the page; the
  // overlay, or "none"; and the keyboard: in a memo always ("kb=off",
  // "kb=letters"), elsewhere only while it is open.
  void describe(char* out, size_t len) const;
  // The editor's text up to the cursor, for the tests: the owner's, so no
  // log line has it.
  std::string typedText() const { return draft_.substr(0, static_cast<size_t>(cursor_)); }
  // True once Restart in Preferences > Storage has been confirmed. The
  // firmware then restarts the device, once the screen showing the dialog
  // closed has been refreshed. Everything is saved by then: settings when
  // they change, memos when they are left.
  bool restartRequested() const { return restartRequested_; }
  // What Preferences > Storage shows has changed (the card copy moved on,
  // a check found the card in or out, or a snapshot, Import or Restore
  // moved on). Import and Restore go on to their next screen or alert
  // here. Otherwise asks for a fast refresh when the panel is on screen
  // with nothing over it, else None.
  Refresh storageChanged();
  // Called on every pass of the firmware's loop: what the passing of time
  // changes on screen. Clock's face when the minute changes (Fast, or Full
  // on the hour, docs/clock.md); Timer's countdown, the timer going off
  // and its blinks (docs/timer.md). None when nothing is to be drawn.
  Refresh tick(uint32_t nowMs);

  // --- Card apps (card_apps.h, app_cards.cpp, docs/card-apps.md) ---
  // Where they come from, set at boot. `known` is the list as it last was
  // (cardAppsKnown()): the launcher's first draw has it, so that boot does
  // not wait for the card and nothing moves once the card has been read.
  // `icons` are its icons (cardIconsKnown()). tick() reads the card then,
  // and again as it comes and goes.
  void setCardApps(CardAppSource* source, const std::string& known, const std::vector<uint8_t>& icons = {});
  // Reads the list again: an app on the card was changed.
  void relistCardApps();
  const std::vector<CardApp>& cardApps() const { return cardApps_; }
  // The list to keep, and true once after it changed.
  std::string cardAppsKnown() const { return cardAppsText(cardApps_); }
  std::vector<uint8_t> cardIconsKnown() const { return cardIconsBytes(cardApps_); }
  bool takeCardAppsChanged() { return std::exchange(cardAppsChanged_, false); }
  // What they keep, and their records. Without a place for records, an app
  // that has them does not open.
  CardStateBook& cardStates() { return cardStates_; }
  void setCardRecords(store::CardRecords* r) { cardRecords_ = r; }
  // For the tests, in the app area, as on the page shown: the list's row
  // `i` and its column `c` there, field `i` of the record's page or form,
  // and a yes-no field's two words. Empty when it is not there.
  Rect recordListRowAt(int i) const;
  Rect recordColumnAt(int i, int c) const;
  Rect recordFieldAt(int i) const;
  Rect recordToggleWordAt(int i, int word) const;

  // --- Timer (app_timer.cpp, docs/timer.md) ---
  // Sets the timer to `seconds` and starts it, wherever the screen is
  // (the serial command `timer <seconds>`). Fast when Timer is on screen
  // with nothing over it, else None.
  Refresh startTimer(int seconds, uint32_t nowMs, const char* from);
  // The ms until the timer goes off, or -1 when it is not running: what
  // the firmware arms its sleep's timer wake with.
  int64_t timerMsLeft(uint32_t nowMs) const;
  const Timer& timer() const { return timer_; }
  // The timer went off and the screen is blinking (about a minute, or
  // until OK): the firmware holds auto-sleep off.
  bool timerAlerting() const { return blinking_; }
  // The frontlight's pulse, in step with the blinks: on (at full
  // brightness, whatever Preferences > Screen > Frontlight holds) while the screen shows
  // inverted. The firmware puts the light back when it ends.
  bool timerLightPulse() const { return blinking_ && blinkInverted_; }

  // --- The clock (docs/power.md) ---
  // Takes the organizer's clock from the clock chip from now on, and
  // reads it now (the boot):
  //   - a good time is the clock;
  //   - a chip that answers without one has lost its time: the clock is
  //     not set (clockKnown() false, the time shown as "--:--"), and the
  //     person is asked for it, Set Time and then Set Date, as Palm asked
  //     on its first start; the chip is written once both are confirmed;
  //   - a chip that does not answer leaves the clock at the time last set
  //     (Settings::clockSeconds), as before the chip was read.
  // Without a chip (the host tests) the clock runs from the time last set.
  // Logs "ui: clock boot".
  void useClockChip(ClockChip* chip, uint32_t nowMs);
  // Reads the chip again and moves the clock to it when they differ by a
  // second or more, logging "ui: clock sync" when by more than one. The
  // firmware calls it once a minute. Asks for no refresh: the time shown
  // moves on at the next one.
  void syncClock(uint32_t nowMs);
  // False while the clock has not been set since the chip lost its time.
  bool clockKnown() const { return clockKnown_; }
  // True when the clock is known and its time came from a good read of the
  // chip or from Set Time or Set Date, at the boot or since. False when it
  // runs from the time last saved in the settings, because the chip did not
  // answer at the boot: that time can be long past. The web fetch checks
  // certificates' dates only when true (docs/web.md).
  bool clockVouched() const { return clockKnown_ && clockVouched_; }

  // --- The battery (docs/power.md) ---
  // The battery's level, 0 to 100 or -1 when not known, and whether the
  // charger says it is charging. The launcher's icon and Preferences >
  // General's Battery row show it. Returns Fast when what is on screen
  // shows a change (the icon's fill, its charging mark, the row's text),
  // with nothing drawn over it; else None. A low-battery alert waiting
  // for the screen to be free opens here.
  Refresh setBattery(int percent, bool charging);
  int batteryPercent() const { return batteryPercent_; }
  bool batteryCharging() const { return batteryCharging_; }
  // The battery is low (power::BatteryWatch, once per discharge): the
  // alert "Battery low. Plug in soon." Opens now when nothing is drawn
  // over the screen (Fast), else waits for the next setBattery() or the
  // overlay's close (None).
  Refresh lowBattery();

  // --- The frontlight (docs/light.md) ---
  // Turns the light on or off at the brightness and warmth Preferences >
  // Light holds, as the Light action and a 2 s hold of the power button
  // do. The firmware sets the board's light from settings() after each
  // change. Fast when Preferences > Screen > Frontlight is on screen with nothing over
  // it, else None.
  Refresh toggleLight(const char* why, uint32_t nowMs);

  // --- Preferences > Wi-Fi (app_wifi.cpp, docs/wifi.md) ---
  // The radio the panel drives. None (the default): the panel shows the
  // switch off and lists nothing. `w` must outlive the App.
  void setWifi(Wifi* w) { wifi_ = w; }
  // The radio's state moved on (a scan or a join started or finished).
  // Fast when the panel is on screen with nothing over it, else None.
  Refresh wifiChanged();

  // --- Sync with a desktop (docs/sync.md) ---
  // A session writes to the memos while a memo may be open. Before it: the
  // memo being typed is saved as Done saves it, so what was typed reaches
  // the store first and goes to the desktop as the device's change (both
  // are kept if the desktop changed it too). An emptied memo is left
  // unsaved: Done would delete it. The keyboard stays as it was.
  void beforeSync();
  // After it: the memo on screen shows what the store holds now (the
  // desktop's write, when it applied); one the desktop deleted closes, back
  // to the list. A redraw when Memos is on screen, None elsewhere.
  Refresh afterSync();

  // --- The Sync app (app_sync.cpp, docs/sync-app.md) ---
  // The session runs in main.cpp, on the main loop. The App asks for one
  // when Sync is pressed, or a Mac is chosen from the list (`mac` is then
  // its name; else empty), and main.cpp takes the request once.
  bool takeSyncRequest(std::string& mac);
  // Options > Forget This Mac… was confirmed: main.cpp forgets the Mac kept
  // and the pairing with it.
  bool takeForgetMac();
  // Whether the device keeps a pairing with a Mac (main.cpp says, from
  // NVS): the Mac's row and the first sentence say so when it does not.
  void setSyncPaired(bool paired) { syncPaired_ = paired; }
  // The Mac's own calendars (store/outside.h), which Datebook shows read-only.
  void setOutsideCalendars(const store::OutsideStore* outside) { events_.setOutside(outside); }
  // While the device pairs, the code to show in the steps' place, with the
  // sentence saying to type it on the Mac; empty when pairing is over.
  Refresh syncPairing(const std::string& code);
  // The Mac kept (NVS), shown on the screen; empty when none is.
  void setSyncMac(const std::string& name) { syncMac_ = name; }
  // A session began: the button reads Stop, and the steps replace the log.
  Refresh syncBegan(uint32_t nowMs);
  // The next step: `doing` becomes the current line ("Looking for a
  // Mac…"), and the line before it reads `did` ("Joined Placeholder
  // Net"; empty leaves it). Fast while Sync is on screen.
  Refresh syncStep(const std::string& doing, const std::string& did);
  // A tap while a session runs: Stop, which answers true and reads
  // Stopping…, or anything else, which is ignored (and logged).
  bool syncTapDuringSession(int x, int y);
  bool syncStopping() const { return syncStopping_; }
  bool syncRunning() const { return syncRunning_; }
  // The session ended: the sentence, the last sync and the log (as-sync).
  // With Choose, `names` lists the Macs to choose from.
  Refresh syncEnded(const SyncEnd& e, uint32_t nowMs, const std::vector<std::string>& names = {});
  // A restore the person confirmed (the question after a sync that found
  // one offered): the backup's state, and whether the settings come back
  // too. main.cpp takes it with the sync request it comes with; 0 when
  // none is wanted.
  uint64_t takeSyncRestore(bool& settings);
  // A restore's settings text (settings.txt, each app's preferences after
  // it), applied as Restore snapshot's "Restore settings too" applies it:
  // saved as any change to Preferences is, the orientation turned and the
  // font changed as choosing them does, the clock untouched. Older words
  // read as they always have. False when the text is not a settings file.
  bool applyRestoredSettings(const std::string& text, const char* why, Refresh& refresh);

  // --- The Drive app (app_drive.cpp, docs/drive.md) ---
  // Share was pressed. main.cpp takes the request once, runs the checks
  // (driveRefusal()), and either answers with driveRefused() or calls
  // driveStarting() and goes on to save everything and restart into the
  // Drive image.
  bool takeDriveRequest();
  // Share will not start: an alert over the Drive app says why. The button
  // reads Share again. Fast when Drive is on screen, else None.
  Refresh driveRefused(DriveRefusal why);
  // The cheap checks passed: the button reads Starting…, and the sentence
  // says PxOS is checking the card, saving and restarting. Fast when Drive
  // is on screen, else None.
  Refresh driveStarting();
  bool driveStartingShown() const { return driveStarting_; }
  // The boot after a share: Drive opens on its result, `r` (from the
  // handoff and result records, drive_records.h). Asks for a full refresh.
  Refresh showDriveResult(const drive::Report& r);
  // The words the result screen says for `r` (tested on their own).
  static std::string driveResultText(const drive::Report& r);

  // --- The Reader (app_reader.cpp, docs/reader.md) ---
  // The books on the card that the Reader lists and reads. None (the
  // default): its library says there is no card. `b` must outlive the App.
  void setBooks(book::Books* b) { books_ = b; }
  // The covers made off the UI's loop (reader_covers.h, CoverWork): main.cpp
  // runs the job waiting on a worker of its own (ui/cover_worker.h); a host
  // test calls work() itself.
  CoverWork& coverWork() { return coverWork_; }
  // Where it keeps every book's place and title (reader_files.h). None:
  // seven places, in its state, and each book opened for its title.
  void setReaderFiles(store::Files* f) { readerFiles_ = f; }
  // The web pages fetched to the card (web/web_pages.h), for openWebPage().
  // None (the default): no page opens. `p` must outlive the App.
  void setWebPages(web::Pages* p) { webPages_ = p; }
  // The serial command `web open`: the Browser opened on web page `name`
  // (a file in /pxos/web/), in its page view, as devOpenApp() opens an app,
  // and the page put first in Recent. `found` says whether the card has a
  // page of that name. Logs "ui: reader web open ...". None when there is
  // no such page, while Import or Restore is at work, or asleep.
  Refresh openWebPage(const std::string& name, uint32_t nowMs, bool& found);
  // --- The Browser (app_browser.cpp, docs/browser.md) ---
  // A fetch the Browser asked for: main.cpp takes the address once, runs
  // the checks, and starts it (net/web_service.h) or answers at once with
  // webFetchEnded() and the refusal.
  bool takeWebFetch(std::string& url);
  // Cancel was tapped while the fetch runs: main.cpp takes it once and
  // stops the fetch, which then ends with "cancelled".
  bool takeWebCancel();
  // Where the fetch is now (joining `network`, or loading), for its status
  // line. Fast when the Browser shows it, else None.
  Refresh webFetchStep(WebStep step, const std::string& network);
  // The fetch ended: its page kept in Recent and opened, or why not, in an
  // alert. Fast when the Browser shows it, else None.
  Refresh webFetchEnded(const WebFetchEnd& e, uint32_t nowMs);
  // The Browser is on screen and awake: main.cpp keeps the radio it joined
  // on only while it is (docs/browser.md, "Wi-Fi").
  bool browserShown() const { return screen_ == Screen::Browser && !asleep_; }
  // An Instapaper fetch the Browser asked for (docs/instapaper.md): its
  // list, or an article's text. main.cpp takes it once, as takeWebFetch()
  // (which never gives these), and makes the request with the token. An
  // article ends with webFetchEnded() as any page does (its page written
  // on the fetch's worker); the list with instapaperListEnded(), `page` the
  // bookmarks read from its answer, null when there is none to read.
  bool takeInstapaperFetch(InstapaperAsk& out);
  // The fetch's status line ("Loading from Instapaper…"), for the tests.
  std::string browserStatusText() const;
  Refresh instapaperListEnded(const WebFetchEnd& e, const web::BookmarkPage* page, uint32_t nowMs);

  // --- Instapaper (app_instapaper.cpp, docs/instapaper.md) ---
  // The account's token (kept in NVS on the device) and the card's file it
  // may be left in. None (the default): Browser > Options > Instapaper…
  // says there is nowhere to keep one. Both must outlive the App.
  void setInstapaper(web::InstapaperAccount* account, web::TokenFile* file) {
    instapaperAccount_ = account;
    instapaperFile_ = file;
  }
  // Looks for the token's file on the card (at boot, `why` "boot", and when
  // the dialog opens) and keeps what it found for the dialog to say. Logs
  // "ui: instapaper token file result=... why=..." when there was a file.
  void instapaperLookAtCard(const char* why);
  // A check of the token: main.cpp takes it once, then runs GET
  // /api/2/me with the token and answers with instapaperChecked(), or
  // answers at once with a refusal (a Failed check, `failure` saying why).
  bool takeInstapaperCheck();
  // How it went: `account` when Accepted, `failure`'s reason (and status,
  // network) when Failed. Fast when the dialog shows it, else None.
  Refresh instapaperChecked(uint8_t check, const web::Account& account, const WebFetchEnd& failure);
  // The dialog's status lines, for the tests.
  std::string instapaperStatusText() const;

  // The open alert's headline, for the tests.
  const std::string& alertHeadline() const { return alertHeadline_; }
  // The links on the page shown, for the tests: each one's box on the
  // screen and its URL. Empty but for a web page.
  struct WebLinkShown {
    Rect box;
    std::string url;
    uint32_t link = 0;  // which of the page's links, in text order
  };
  std::vector<WebLinkShown> webLinksShown() const;
  // Save in the Browser page's title row: a ribbon, filled once Saved.
  Rect browserSaveRect() const;
  // The web page open's title, as its title row shows it; empty for none.
  std::string webPageTitle() const;
  // --- Files (app_files.cpp, docs/files.md) ---
  // The card, to look at. None (the default): Files says there is no card.
  // `f` must outlive the App.
  void setFiles(CardFiles* f) { files_ = f; }
  // The folder on show ("/pxos/books"), for the tests: the owner's, so
  // nothing logs it. Empty when Files shows none.
  std::string filesFolderShown() const { return filesFolder_ ? filesPath_ : std::string(); }

  // Called with a word for the moment ("reader_open", "reader_chapter",
  // "reader_library", "reader_leave") when the Reader opens a book, reads
  // a chapter, goes back to its library and is left: the device logs its
  // memory and the UI task's stack then (`ui: heap when=...`). None (the
  // default): nothing.
  void setHeapProbe(void (*probe)(const char* when)) { heapProbe_ = probe; }

  // --- Developer mode (app_dev.cpp, docs/developer-mode.md) ---
  // The serial commands `dev open` and `dev home`. Opens the app whose
  // launcher label or whole name is `name` (any case: "prefs",
  // "Preferences"; a card app's folder will do), leaving what is on screen as Home does first; `found`
  // says whether an app has that name. Logs "ui: dev open app=...". None
  // when no app has it, while Import or Restore is at work, or asleep.
  Refresh devOpenApp(const std::string& name, uint32_t nowMs, bool& found);
  // Back to the launcher as Home does; None when it is there already with
  // nothing open (where Home would step through its categories).
  Refresh devHome(uint32_t nowMs);

  // --- Sleep (docs/power.md) ---
  // The organizer's clock, in ms since 2000-01-01.
  int64_t clockMs(uint32_t nowMs) const;
  // Before the device sleeps: a memo being typed is saved as Done saves
  // it, and stays open with the keyboard closed (an empty one is thrown
  // away, back to the list, as Done does); any menu, popup or dialog
  // closes. Until wake(), draw() shows the sleep screen
  // (Preferences > Screen > Sleep screen; app_sleep_screen.cpp): Text,
  // the time it went to sleep, `batteryPercent` (-1 when not read), and
  // how to wake it; Pictures, a sleep picture; or Book cover, the cover of
  // the book last open in the Reader, made before the sleep, or a picture
  // when it was not. `lowBattery`: the battery ran down, and the screen,
  // Text whatever the choice, says so and asks for the charger.
  void sleep(uint32_t nowMs, int batteryPercent, bool lowBattery = false);
  bool asleep() const { return asleep_; }
  // What the sleep screen shows, asleep: Text, a sleep picture
  // (sleepPicture()), or the book cover (sleepCover(), 480 x 800, 1 bit,
  // which draw() draws in Mono). sleepGrayCover() is the same cover in 2
  // bits, upright on the panel, or null when none is held: a Gray4 build's
  // draw() draws it, and the Mono build's glue shows it with a gray pass
  // after the 1-bit one (docs/power.md#the-gray-pass). A picture that
  // could not be drawn (its inflate failed) gives way to Text.
  enum class SleepShows : uint8_t { Text, Picture, Cover };
  SleepShows sleepShows() const { return sleepPictureFailed_ ? SleepShows::Text : sleepShows_; }
  const picture::SleepPicture* sleepPicture() const {
    return sleepShows() == SleepShows::Picture ? sleepPicture_ : nullptr;
  }
  const picture::Bitmap* sleepCover() const { return sleepShows_ == SleepShows::Cover ? &sleepCover_ : nullptr; }
  const picture::Bitmap* sleepGrayCover() const {
    return sleepShows_ == SleepShows::Cover && !sleepGray_.empty() ? &sleepGray_ : nullptr;
  }
  // The book cover held for the next sleep: the key of its book, 0 for
  // none (Book cover not chosen, no book opened yet, or not made yet).
  uint32_t sleepCoverBook() const { return sleepCoverKey_; }

  // Back from light sleep: the screen it went to sleep on. The clock is
  // read from the clock chip; `clockMs` (the time at sleep plus the time
  // asleep) is used when the chip does not read well. Asks for a full
  // refresh. The clock is not saved.
  Refresh wake(uint32_t nowMs, int64_t clockMs);
  // Where it is, for the sleep record (resume.h).
  ResumeState resumeState(uint32_t nowMs) const;
  // After a deep sleep, on the App made at boot: back to the screen in `r`,
  // as far as it still exists (a memo deleted since opens the list). The
  // clock as for wake(). The keyboard is closed. Draw it with a full
  // refresh.
  void restore(const ResumeState& r, uint32_t nowMs, int64_t clockMs);

 private:
  // Snapshots: Restore's list, from Preferences > Storage. Tasks: the
  // list, its descriptions edited in place; TaskNote: a task's note, in
  // the memo editor. Calc, Clock, Timer and Fonts: docs/calc.md,
  // docs/clock.md, docs/timer.md, docs/fonts-app.md. Datebook: its Day,
  // Week and Month views; EventNote: an event's note, in the memo editor
  // (docs/datebook.md). Drive: docs/drive.md. Script: a card app's, as its
  // script says (docs/card-apps.md); Records, RecordPage, RecordEdit and
  // RecordNote: one's list of records, and a record's page, its form, and
  // its note in the memo editor. Files: docs/files.md.
  // The sleep record stores the number: new ones go at the end. 4 was the placeholder apps'
  // screen until 2026-12-01; it is never given again, and a sleep record
  // holding it restores to the launcher.
  enum class Screen : uint8_t {
    Launcher = 0, Memos = 1, MemoView = 2, Prefs = 3, Snapshots = 5, Tasks = 6, TaskNote = 7, Calc = 8, Clock = 9,
    Timer = 10, Fonts = 11, Sync = 12, Reader = 13, Datebook = 14, EventNote = 15, Drive = 16,
    Script = 17, Records = 18, RecordPage = 19, RecordEdit = 20, RecordNote = 21, Files = 22, Browser = 23,
    Count,  // not a screen: a new one goes before it
  };
  // Busy: Import or Restore at work, with no button.
  enum class Overlay : uint8_t {
    None, Menu, Popup, SetTime, SetDate, Alert, ConfirmDelete, ConfirmRestart, Busy, ConfirmImport, ConfirmRestore,
    AppPrefs,  // an app's Preferences dialog
    TaskDetails, ConfirmPurge,
    // Categories (docs/memos.md, "Categories"): Edit Categories, the name
    // dialog for New and Rename, its questions and alerts (Delete, Merge,
    // the limit, a name taken), and Memo Details.
    EditCategories, NameCategory, CategoryQuestion, MemoDetails,
    CalcTape,   // Calc's Recent Calculations
    TimerDone,  // "Timer done", over whatever screen is on show
    AppCategory,  // the launcher's App > Category…: each app's category
    // Preferences > Wi-Fi's text dialog: a network's password, or the name
    // of one that does not announce it, with the keyboard below.
    WifiText,
    ConfirmForgetMac,  // Sync's Options > Forget This Mac…
    // Datebook: an event's Details (Date, Time, Note), and Event Time, its
    // start and end or its days.
    EventDetails, EventTime,
    ConfirmMacRestore,  // Sync: restore the backup the Mac offers?
    FileDetails,  // Files: a file's name, folder, size and date
    ReaderFont,   // the Reader's Options > Font…
    // The floating bar, over the screen's foot: a hold of the home button
    // opens it (docs/without-the-device-bar.md).
    FloatingBar,
    WebAddress,  // the Browser's Go to…: an address, with the keyboard below
    // Browser > Options > Instapaper…: whether a token is kept, a check of
    // it, Set Token…, Clear; and the token typed, with the keyboard below.
    Instapaper, InstapaperToken,
    // The Browser: Instapaper has no text for an article; open its own
    // page instead?
    InstapaperUnavailable,
  };
  enum class PopupKind : uint8_t {
    AutoSleep, Button, TextOption, Lowercase, KeyboardLayout, Orientation,
    LightBrightness, LightWarmth,
    AppPref,  // a picker in an app's Preferences dialog: the dialog stays under it
    TaskPriority,  // a task's 1 to 5, from the list
    TaskDue,       // a task's due date: Palm's pick list, from the list or Details
    // Categories: the list's title picker (All, the categories, Unfiled,
    // Edit Categories…); a memo's own (no All), which moves the memo; and
    // Details' Category row (no All), whose dialog stays under it.
    ListCategory, RecordCategory, DetailsCategory,
    // A row's picker in App > Category… (no All), whose dialog stays
    // under it.
    AppCategory,
    // Fonts' two pickers: the family (each in itself, as the default font
    // picker's), and the style or display digits.
    FontFamily, FontStyle,
    BlackBorder,  // Preferences > Screen's, an edge's width (control: Edge)
    PrefsPanel,     // Preferences' title picker: every panel, in the index's order
    RecordField,    // a card app's record: a field's choice, or its date (control: the field)
    ReaderOrder,    // the Reader's library: the order its books are in
    SleepScreen,    // Preferences > Screen's: Text, Pictures or Book cover
    BrowserList,    // the Browser's title picker: Recent, Saved or Bookmarks
  };
  // Preferences' settings with a toggle: Developer's Dev Mode, Screen's
  // Light (the frontlight) and Wi-Fi's switch, Date and Time's 12-hour or
  // 24-hour clock, and Screen's Appearance, Light or Dark.
  enum class Toggle : uint8_t { DeveloperMode, Light, Wifi, Clock, Appearance };
  // Such a row: the label from the margin, the control at the right, its
  // right edge the pickers' boxes'. The clock's has no label of its own:
  // its control sits beside Set Time's field, under Set Time's label, in
  // the field's height (setTimeBox()).
  struct ToggleRow {
    int top;            // the label's text top
    const char* label;  // nullptr for the clock's
    const char* const* words = chrome::kToggleWords;  // the states' words, off then on
    Rect band;          // the whole row, the area's width, all of it tapped
                        // (the clock's: from just short of its control)
    Rect control;       // the control's frame
    // What a tap at `x` on the band is on: a word (0 off, 1 on), or the
    // label (-1). The words split the band at the control's middle, No's
    // from just short of the control, Yes's to the area's right edge.
    int wordAt(int x) const;
    Rect word(int i) const;
  };
  ToggleRow toggleRow(Toggle t) const;
  bool prefsToggle(int i, ToggleRow& row) const;
  bool toggleOn(Toggle t) const;
  void drawToggle(Surface& s, Toggle t) const;
  // A tap on the row: a word selects it, the label flips.
  Refresh tapToggle(Toggle t, int x);
  // Preferences' panels (docs/launcher.md, "Preferences' first screen"):
  // the eight the first screen lists, then the three pages a panel's row
  // opens, each from its parent panel (prefsParent()). The sleep record
  // and the app's state store a panel's number plus kResumeOldPrefsPanels
  // (storedPrefsPanel()): 0 to 8 are the nine panels' numbers from before
  // the eight (General to Floating Bar, until 2026-12-27), and read as the
  // panel that holds what each held (prefsPanelFromStored()). A new panel
  // goes at the end.
  enum class PrefsPanel : uint8_t {
    Wifi, Screen, Text, Keyboard, DateTime, Power, Storage, Developer,  // the first screen's
    Buttons, FloatingBar, BlackBorder,                                  // pages a panel opens
    Count
  };
  static constexpr int kPrefsPanelCount = static_cast<int>(PrefsPanel::Count);
  static constexpr int kPrefsTopPanels = 8;  // the first screen's
  // The panel a page opens from (Keyboard and Buttons for Buttons, Screen
  // for Floating Bar and Black Border); a panel's is itself.
  static PrefsPanel prefsParent(PrefsPanel p);
  static uint8_t storedPrefsPanel(PrefsPanel p) {
    return static_cast<uint8_t>(kResumeOldPrefsPanels + static_cast<int>(p));
  }
  static PrefsPanel prefsPanelFromStored(uint32_t n);
  // Preferences shows panel `p`, not its index.
  bool onPanel(PrefsPanel p) const { return screen_ == Screen::Prefs && !prefsIndex_ && prefsPanel_ == p; }
  // The sleep record takes the screens and panels there are, and no others
  // (power::decodeSleepRecord). One that is added must be counted in
  // resume.h, or a deep sleep on it wakes to the launcher.
  static_assert(static_cast<int>(Screen::Count) == kResumeScreens, "count the new screen in resume.h");
  static_assert(kResumeOldPrefsPanels + kPrefsPanelCount == kResumePrefsPanels,
                "count the new Preferences panel in resume.h");
  static_assert(static_cast<int>(Screen::Script) == kResumeCardFirst &&
                static_cast<int>(Screen::RecordNote) == kResumeCardLast);
  // Opens a panel from the first screen, the panel picker, a panel's row
  // or a search result; Done goes back to the panel a page opened from, or
  // from a panel to the first screen. Fast.
  Refresh openPrefsPanel(int panel, const char* from);
  Refresh prefsDone();
  // Default on the Buttons, Floating Bar or Text panel: their shipped choices.
  Refresh prefsDefault();
  // The first screen's list (or the search's results) laid out for the area
  // as it is now (prefs_index.h), under the search field.
  PrefsIndexLayout prefsIndexLayout() const;
  // The list's first line on screen, and the page that shows it in the
  // layout as it is now: the keyboard and turning keep it in view.
  int prefsIndexFirstLine() const;
  void showPrefsIndexLine(int line);
  // The name a panel goes by: the catalog's, or a page's own.
  const char* prefsPanelName(PrefsPanel p) const;
  // The open panel's name as its title row's picker shows it: whole where
  // it fits beside the "Preferences" tab, else cut with an ellipsis
  // ("Keyboard and Buttons" upright).
  std::string prefsTitleName() const;
  // A panel's most telling value, at the right of its row on the first
  // screen: Wi-Fi's state (never the network's name), the appearance, the
  // default font, the keyboard's layout, the clock's, the auto-sleep time,
  // the card's state, Dev Mode's.
  std::string prefsPanelValue(PrefsPanel p) const;

  // --- Preferences' forms (app_preferences.cpp) ---
  // Every panel but Wi-Fi, Storage and the Buttons and Floating Bar pages is
  // a form: a list of rows under section headings (docs/layout.md,
  // "Preferences' form"). A row is one setting, by what it sets; its kind
  // follows (formKind()). A row of kind Opens opens a page.
  static FormKind formKind(PrefsRow r);
  // The open panel's form, or nullptr (n 0) for a panel drawn its own way.
  const FormLine* prefsForm(int& n) const;
  // Each of the open form's lines: its text top (a heading's; a stacked
  // row's label's; a one-line row's line), and the form's foot.
  std::vector<int> formTops() const;
  int formTopOf(PrefsRow r) const;  // the open form's row `r`, or -1
  // Row `r`'s box (a picker's, a field's), its whole band for a one-line
  // row, at text top `top`.
  Rect formRowBox(PrefsRow r, int top) const;
  // What the found mark outlines (prefsMark_): the whole row, its label and
  // control, inside the space between it and the rows beside it.
  Rect formRowMark(PrefsRow r, int top) const;
  void drawForm(Surface& s, const DateTime& now) const;
  Refresh tapForm(int x, int y);
  // A row's value as a row that opens a page shows it, and as a search
  // result shows it ("" for none).
  std::string prefsRowValue(PrefsRow r) const;
  // The open form's targets in order, for prefsControlAt(): each row's box
  // or band, then the clock's toggle beside Set Time's field.
  int formControls(Rect* out, int max) const;

  // --- Preferences' search (app_preferences.cpp) ---
  // The field under the first screen's title row: a tap opens the keyboard,
  // and anything typed on the first screen goes into it. While it holds
  // text the list is the settings that match, by their names and a few
  // other words each (kPrefsSearch), under a heading per panel and
  // section; a result opens its panel (or page) with the setting in view
  // and marked until the next touch. Never logged: only how many match.
  Rect prefsSearchField() const;
  Rect prefsSearchClear() const;  // the × that empties it, while it holds text
  int prefsSearchBottom() const;  // the list's window starts here
  void drawPrefsSearchField(Surface& s) const;
  Refresh tapPrefsSearchField(int x, int y);
  Refresh prefsSearchKey(const keyboard::Key& k);
  // The results for prefsSearch_, as a catalog the list lays out: indexes
  // into kPrefsSearch.
  void findPrefsResults() const;
  const PrefsCatalog& prefsListCatalog() const;
  Refresh openPrefsResult(int result);
  // Where search entry `e` is on its panel (before the panel's page and
  // turned offset), for the found mark and to bring it into view.
  Rect prefsSpotRect(int e) const;
  // Search entry `e`'s value, as its result shows it ("" for none).
  std::string prefsSpotValue(int e) const;
  // A panel's buttons, in the area's coordinates, in its form's lower
  // left as a memo's are: Done, then Default on the Buttons, Floating Bar
  // and Text panels. The panel shows through a window above them.
  Rect prefsDoneButton() const;
  Rect prefsDefaultButton() const;
  bool prefsHasDefault() const {
    return prefsPanel_ == PrefsPanel::Buttons || prefsPanel_ == PrefsPanel::FloatingBar || prefsPanel_ == PrefsPanel::Text;
  }

  // Screen-level actions shared by the floating bar, the menus, and the
  // controls.
  Refresh goHome();
  // Home on the launcher with nothing open: the next category, A to Z,
  // then Unfiled, then All, wrapping, past those with no apps.
  Refresh homeStep();
  Refresh page(int delta);
  // Page `page` of the screen's, of those there are.
  Refresh showPage(int page);
  Refresh toggleMenu();
  // `fromBar`: a tap on a floating bar slot, which closed the bar first.
  Refresh runAction(ButtonAction a, bool fromBar);
  // The floating bar (app_buttons.cpp): opens it over what is on screen,
  // or closes it; a tap on it runs a slot's action, anywhere else closes it.
  Refresh openFloatingBar();
  Refresh tapFloatingBar(int x, int y);
  // More's actions while its row is open, and how many; 0 while closed.
  int floatMoreShown(ButtonAction out[kFloatSlotActionCount]) const;
  // Appearance, Light or Dark, with the full refresh it needs.
  Refresh setAppearance(bool dark, const char* why);
  void drawFloatingBar(Surface& s) const;
  Refresh openApp(AppId id);
  // App `i` of launcherApps_.
  Refresh openLauncherApp(int i);
  // Where each app was left (app_prefs.h, kind Unsaved): the app on screen
  // records its place as the person leaves it (Home, another app, sleep,
  // Restart), marking its record to save only when it changed; and opens
  // there again. Logs "ui: app state save" and "ui: app state load".
  void saveAppState(const char* why);
  Refresh openMemosWhereLeft();
  // Sets an app's state values; true, marking it to save, when one changed.
  bool setAppState(int app, const uint32_t* values);
  Refresh openAlert(const char* title, const char* headline, const char* body);
  Refresh closeOverlay(const char* why);
  // Logs the light's settings after a change ("ui: light set").
  void logLight(const char* why) const;
  // Draws the screens in settings_.fontFamily from now on, and logs it.
  void useFontFamily(const char* why);
  // The launcher labels' spacing: Display Options' Spacing.
  LabelSpacing launcherSpacing() const;
  // Moves a Wide spacing in `s` (an older record's or settings.txt's) into
  // the launcher's Display Options in `p`, leaving `s` Normal. True when
  // it moved one; logs it.
  bool moveOldSpacing(Settings& s, AppPrefs& p, const char* why) const;
  // The refresh for an overlay closing: fast, or full on every
  // kFullRefreshEveryNthClose-th close.
  Refresh closeRefresh();
  // A full refresh, which starts the count of closes again.
  Refresh fullRefresh();
  Refresh menuItem(int menu, int item);
  Refresh openPopup(PopupKind kind, int control, const Rect& anchor);
  Refresh popupChosen(int index);

  Refresh tapAny(int x, int y);
  // A tap on the screen, with nothing open over it, in the area's coordinates.
  Refresh tapArea(int x, int y);
  Refresh keyAny(Key k);

  // --- Dragging near the right edge (app_scroll.cpp) ---
  bool scrollBarShown() const;  // the screen draws the thin scroll bar
  bool scrollDragHere() const;  // and its strip takes a drag
  static bool dragsToScroll(Screen s);
  Rect scrollStripNow() const;  // with the screen's font in use already
  bool scrollGoesOn() const;
  bool wideBarShown() const { return !scrollOnLine_ && scroll_.shown() && scrollGoesOn(); }
  bool beginScroll(int x, int y);
  Refresh liftScroll(int x, int y, uint32_t heldMs);
  Refresh dropScroll(const char* why);
  void move(int x, int y, uint32_t nowMs, bool rests);  // `rests`: down so long, it is no tap
  void logScrollStart(const char* why) const;
  void logScrollEnd(const char* why, int to);
  // --- Flicks on a paged screen's content (app_scroll.cpp) ---
  bool beginContentFlick(int x, int y);
  bool contentFlicksHere() const;  // a paged screen's content, or the Browser's page
  bool contentGoesOn() const;
  Refresh liftContent(int x, int y, uint32_t heldMs);
  void dropContent(const char* why);
  // Notes what an input asked to redraw, for draw(): anything but a line
  // means the whole screen.
  Refresh noteRefresh(Refresh r);
  Refresh tapScreen(int x, int y);
  Refresh tapLauncher(int x, int y);
  // The launcher's apps in the category it shows, as indexes into
  // launcherApps_, A to Z.
  std::vector<int> launcherShown() const;
  int launcherAppsIn(uint32_t category) const;
  // The category app `i` of launcherApps_ is in.
  uint32_t launcherAppCategory(int i) const;
  // Shows `category` on the launcher from its first page, and keeps it
  // (as-launcher) so a restart or a deep sleep comes back to it.
  void showLauncherCategory(uint32_t category, const char* why);
  void loadLauncherState();
  Refresh tapMemos(int x, int y);
  Refresh tapMemoView(int x, int y);
  Refresh tapConfirmDelete(int x, int y);
  Refresh tapConfirmRestart(int x, int y);
  Refresh tapConfirmImport(int x, int y);
  Refresh tapConfirmRestore(int x, int y);
  Refresh tapSnapshots(int x, int y);
  Refresh tapStorage(int x, int y);
  // Import and Restore (store/backups.h): what the App waits for, and the
  // screen or alert each step of theirs leads to.
  enum class Waiting : uint8_t { None, List, Scan, Import, Restore, Purge };
  Refresh startOp(Waiting w);
  Refresh followOp();
  Refresh opAlert(const store::Backups& b);
  void leaveSnapshots();
  void dropImportQuestion();
  Refresh openBusy(const char* title, const char* text);
  Refresh tapPrefs(int x, int y);
  Refresh tapOverlay(int x, int y);
  Refresh tapSetTime(int x, int y);
  Refresh tapSetDate(int x, int y);

  // An app's Preferences dialog (app_prefs.h), from its Options menu: a
  // picker row for each choice, OK and Cancel. It edits a copy; OK applies
  // it (changeAppPrefs), Cancel drops it. Bottom-anchored upright as
  // Palm's dialogs were, above the keyboard when it is open, centered in
  // the area turned. In the area's coordinates.
  // The app of the screen on show (Memos for the list and a memo), or -1.
  // kCardAppPrefs for a card app's, which are not in appPrefs_.
  static constexpr int kCardAppPrefs = -2;
  int screenAppPrefs() const;
  Refresh openAppPrefs(int app);
  // The spec of the dialog's app.
  const AppPrefsSpec& prefsSpec() const;
  Refresh tapAppPrefs(int x, int y);
  void drawAppPrefs(Surface& s) const;
  Rect appPrefsRect() const;
  bool appPrefsCompact() const;
  int appPrefsLabelRight() const;
  Rect appPrefsButton(int i) const;  // OK, Cancel
  // A dialog laid out as Palm's at the foot were (AppPrefsSpec::atFoot),
  // `h` px tall: its place, its OK (0) and Cancel (1), and all of it but
  // what it holds.
  Rect footDialogRect(int h) const;
  Rect footDialogButton(const Rect& r, int i) const;
  void drawFootDialog(Surface& s, const Rect& r, const char* title) const;
  int appPrefsFootPitch() const;
  int appPrefsRowTop(int row) const;
  Rect appPrefsOk() const;
  Rect appPrefsCancel() const;
  // The preference shown on row `row`: the spec's choices, in order.
  int appPrefsRows(int rows[kMaxAppPrefs]) const;
  // The words preference `p`'s choices are shown in: its stored words,
  // but for Datebook's Day starts and Day ends, hours on the clock in use
  // ("8:00 am" on the 12-hour clock). settings.txt and the log keep the
  // stored ones ("8:00").
  const char* const* appPrefChoices(const AppPref& p) const;
  // Takes `next` as every app's preferences: what changed is saved, and
  // the screen is laid out again for it (a memo keeps its first line and
  // the cursor's line in view; the list keeps its first memo, or goes to
  // its top for a new order). False when nothing changed.
  bool changeAppPrefs(const AppPrefs& next, const char* why);
  // Memos' preferences.
  // The font Memos draws its text in: its Font choice, or the default font.
  FontFamily memosFont() const;
  MemoSort memoSort() const;
  MemoType memoType() const;
  int memoRowH() const;
  // The layout the screen shown follows (line_layout.h, docs/layout.md):
  // the line of the font it draws in. Memos, Tasks and the launcher take
  // their own Font's, Preferences and its Restore list the default font's;
  // the other screens keep Classic's sizes for now.
  LineLayout layout() const;
  // The screen's title row: its height from layout(), its text in the bold
  // of the font the screen follows.
  chrome::TitleRow titleRow() const;
  // The font the screen shown draws in, everything in it: Memos' and Tasks'
  // own Font, and the default font on every other screen. Its menus,
  // popups, dialogs and buttons draw in it too; the floating bar and the
  // keyboard stay in the default font.
  FontFamily screenFont() const;
  // While one lives, fonts::kStandard and kBold are `f`'s; when it ends
  // they are the screen's font again (`backToScreen`, inside a screen's
  // drawing), or the default font's, as chosen by then.
  class UseFont {
   public:
    UseFont(const App& app, FontFamily f, bool backToScreen = false);
    ~UseFont();
    UseFont(const UseFont&) = delete;
    UseFont& operator=(const UseFont&) = delete;

   private:
    const App& app_;
    bool backToScreen_;
  };

  // Holds the screen as `o` (Preferences or the Rotation action), keeping
  // the screen as it was: the same app and page contents, the first item,
  // line or the cursor's line in view, the keyboard open. A menu or popup
  // closes; a dialog stays, centered again. One full refresh.
  Refresh turnTo(ui::Orientation o, const char* why);
  // Preferences > Screen > Black Border: the black border's widths, the area laid out
  // inside them, each list keeping its first item. One full refresh.
  Refresh setBorder(const Border& b, const char* why);
  // What turnTo() and setBorder() keep on screen while the area
  // changes size: each list's first item, a memo's first line.
  struct Places {
    int firstApp, firstMemo, firstSnapshot, firstText, firstIndexLine, firstTaskRow, firstRecord, firstFile;
  };
  Places places() const;
  void keepPlaces(const Places& p);

  // Layout in the app area (chrome::areaRect()), held as orientation(),
  // less the keyboard strip when it is open turned: the strip takes 252 px
  // beside the bar (right edge up, the text then the strip; right edge
  // down, the strip then the text), and screens lay out in the 468 px left.
  Size area() const;
  Rect areaRect() const;
  // The app area on the screen before the strip takes its part: the whole
  // area, or inside the black border (chrome::borderedAreaRect()).
  Rect wholeAreaRect() const;
  // The black border: Preferences > Screen > Black Border's, but that a book's page has
  // none at the left and right, as the device is held (docs/reader.md).
  Border border() const;
  // Full screen: the screen drawn over the whole screen inside the black
  // border, with no title row and no strip (the Reader's page while
  // reading, docs/reader.md). While fullScreenBars_, the title row and the
  // strip are drawn over the screen where they always are, and work as
  // always; the keyboard open is drawn over it too, with the title row. The
  // screen under them does not move.
  bool fullScreen() const { return readerFullScreen(); }
  bool barsHidden() const { return fullScreen() && !fullScreenBars_ && !kbOpen_; }
  // The whole screen inside the border, in the area's coordinates (it
  // reached past the area, over the device bar's place, until the bar went).
  Rect fullScreenRect() const;
  // The keyboard is open below the screen (upright), or as the strip
  // beside it (turned).
  bool kbBelow() const { return kbOpen_ && !turned(orientation()); }
  bool stripOpen() const { return kbOpen_ && turned(orientation()); }
  // The strip's keys on the screen, 248 x 480.
  Rect stripKeysRect() const;
  // Upright the keyboard is drawn at its own place: its rule at kbRuleY().
  int kbShiftY() const { return area().h - keyboard::kBottom; }
  // and across: it keeps its place on the screen, and inside the black
  // border its edge keys' blank sides go under the border (a tap there
  // still reaches them, tapAny()).
  int kbShiftX() const { return kbBelow() ? -wholeAreaRect().x : 0; }
  int kbRuleY() const { return keyboard::kRuleY + kbShiftY(); }
  // Where a screen's content ends: the keyboard's rule, or the area's bottom.
  int contentBottom() const { return kbBelow() ? kbRuleY() : area().h; }
  int launcherCols() const;
  int launcherCellW() const;
  int launcherRows() const;
  int launcherGapY() const;
  // The launcher's i-th cell on the page: its top left, and the cell a tap
  // is in (-1 for none).
  Point launcherCellOrigin(int i) const;
  int launcherCellAt(int x, int y) const;
  // The action bar (docs/without-the-device-bar.md, "The action bar"):
  // a screen's command buttons (New, Done, Details…) in a band along the
  // area's foot, or sitting on the keyboard's rule while it is open, under
  // a 2 px rule across the area. actionBarTop() is the rule's top, where
  // the screen's content and its scroll bar end; the buttons sit 8 px
  // under the rule and 8 px above the band's foot, in every font.
  bool actionBarShown() const;
  int actionBarTop() const;
  // The top of the buttons at a screen's lower left (New, Done, Details).
  int buttonsTop() const;
  Rect lowerLeftButton(int x, int w) const;
  // Button `i` of the row of buttons in the lower left, as laid out for
  // the screen's line (LineLayout::buttonW()): `labels`, of Classic widths
  // `widths`, from Classic's x 16, scaled, and `dx` across.
  Rect lowerLeftRow(int i, const int* widths, const char* const* labels, int dx = 0) const;
  // The memo's Done and Details… (a task's note: Done and Delete…).
  Rect memoButton(int i) const;
  // Tasks' Details…, beside New.
  Rect tasksDetailsButton() const;
  // Restore's Cancel.
  Rect snapshotsCancel() const;
  // A memo's rows: shown while reading, and the step Down pages by.
  int readRows() const;
  int readStep() const { return readRows() - 1; }
  int editRows() const;
  int editStep() const { return editRows() - 1; }
  int textWidth() const;
  // Where a dialog `h` px tall stands in the area, laid out for `l`
  // (chrome::dialogPlace()): above the keyboard while it is open below the
  // screen; `w` 0 for the dialogs' width.
  Rect dialogPlace(int h, const LineLayout& l, int w = 0) const;
  // The tallest dialog laid out for `l` that stands at the dialogs' top
  // (chrome::dialogRoom()).
  int dialogRoom(const LineLayout& l) const;
  // The tallest that fits at all, moved up to chrome::kDialogMinTop: for a
  // dialog that chooses its height or its pitch from the room it has.
  int dialogMostH(const LineLayout& l) const;
  // A dialog drawn at Classic's sizes at a fixed `r` (Set Time, Set Date,
  // Event Time) is drawn this far across and down, so it stands where
  // dialogPlace() puts it.
  Point dialogShift(const Rect& r) const;
  // An alert drawn at Classic's `c` (kConfirm, kAlert, kQuestion), laid
  // out for the screen's line, its buttons `below` above its foot in
  // Classic's design (LineLayout::dialogH()), placed as every dialog is.
  chrome::DialogBox alertBox(const Rect& c, int below) const;
  // The plain alert's body, wrapped, and its place, taller for a long one.
  int alertLines(std::vector<TextLine>& lines) const;
  Rect alertRect() const;
  // The Delete, Restart and Purge alerts' action (0) and Cancel (1), and
  // the action's label; About's and the other alerts' Done; Import's and
  // Restore's action and Cancel, and Restore's settings checkbox row.
  Rect confirmButton(int i) const;
  const char* confirmAction() const;
  Rect alertDone() const;
  Rect questionButton(int i) const;
  Rect questionCheckRow() const;
  Point overlayShift() const;
  // Preferences' panels are forms as wide as the area, from its left, as
  // the index is, in every orientation (formW()). The Buttons panel keeps
  // its upright layout, 480 px wide, drawn this far across: centered in
  // the area. Taller than the area, a panel shows through a window from the
  // title row down, a page at a time, as above the keyboard.
  int prefsDx() const {
    return !prefsIndex_ && (prefsPanel_ == PrefsPanel::Buttons || prefsPanel_ == PrefsPanel::FloatingBar)
               ? (area().w - kScreenW) / 2
               : 0;
  }
  int formW() const { return area().w; }
  // A panel's window ends 8 px above its Done; the index's at the
  // keyboard, or the area's bottom.
  int prefsWindowBottom() const { return prefsIndex_ ? contentBottom() : actionBarTop(); }
  int prefsPanelBottom() const;
  // A place on a Preferences panel: Classic's `y`, laid out for the
  // default font's line (LineLayout::below()).
  int prefsY(int y) const { return layout().below(y); }
  // The panels' form (docs/layout.md, "Preferences' form"), each size
  // Classic's scaled. A row with a picker or a framed field is stacked: its
  // label on its own line, the control under it, full width. A row that
  // only shows a value is one line: its label, then the value at
  // formValueColumn(). So is a two-state setting's: its label, then its
  // toggle at the right (toggleRow()).
  int formControlX() const;       // every label's and control's left edge
  int formPitch() const;          // a stacked row, from its label to the next row
  int formValueH() const;         // a one-line row (a value's, a toggle's), from its line to the next row
  // The first row's top; then the top of the row after `stacked` stacked
  // rows and `values` one-line rows. A one-line row's text is at its top.
  int formBlockTop(int stacked = 0, int values = 0) const;
  // A stacked row whose label is at `blockTop`: its box's text top, which
  // formBox() and formRowLabel() take.
  int formBoxTop(int blockTop) const;
  int formTop(int row) const { return formBoxTop(formBlockTop(row)); }  // the form's stacked row `row`
  int formLabelH() const;         // a label's line and the gap above its box
  void formRowLabel(Surface& s, int top, const char* label) const;
  int formHeadingH() const;       // what a group's heading and its rule add
  Rect formBox(int top) const;    // a field's or picker's box, for a row at `top`
  // Date and Time's Set Time field: the row's box, short of the clock's
  // toggle beside it (Toggle::Clock).
  Rect setTimeBox() const;
  // A field's or picker's text: 16 px into its box.
  int formValueX() const { return formControlX() + 16; }
  // A value row's value: one column on every panel, after the widest of
  // the panels' value labels.
  int formValueColumn() const;
  void formValueRow(Surface& s, int top, const char* label, const char* value) const;
  // Storage's buttons: 0 Import, 1 Restore, 2 Restart.
  Rect storeButton(int i) const;
  int wifiRuleY() const;
  // The Storage panel's parts, for the default font's line.
  Rect storageButton(int i) const;  // 0 Test card, 1 Eject
  int storageRuleY() const;
  int storeTop() const;             // the store's first row
  int storeStep() const;            // its rows' pitch
  int storeButtonsTop() const;      // Import and Restore; Restart under them
  int storeRestartTop() const;

  int pageCount() const;
  int currentPage() const;
  // Layout with the keyboard open or not: launcher cells and list rows per
  // page, where the scroll bar ends, and how far Preferences is scrolled.
  int launcherPerPage() const;
  int listRowsPerPage() const;
  Rect newButton() const;
  int scrollTop() const;
  int scrollBottom() const;
  int prefsPages() const;
  int prefsShift() const;
  // True when the Storage panel pages by its two parts, the card and the
  // store: its window holds each one whole (upright, the keyboard closed).
  // Otherwise it scrolls as the other panels do, a window less a row a
  // page.
  bool storagePaged() const;
  int storeAppRows(Storage::AppRecords* apps) const;
  int snapshotRowsPerPage() const;
  // --- Preferences > Keyboard and Buttons > Side Buttons and Floating Bar (app_buttons.cpp) ---
  // Each panel in its form's coordinates (before prefsDx() and
  // prefsShift()). Buttons: the side buttons under a heading, a row each
  // (its action's tile and name), then the home button's, which takes no
  // tap: what a tap and a hold do. Floating Bar: its slot count as push
  // buttons, then the bar itself as it opens, each slot taking a tap, and
  // a line on how it opens.
  struct ButtonsLayout {
    int sideHeading = 0;              // a heading's text top; its rule under it
    Rect sideRow[2];                  // the whole row taps; its tile at its left
    int homeHeading = 0;
    Rect homeRow;                     // no tap
    int bottom = 0;
  };
  ButtonsLayout buttonsLayout() const;
  void drawButtonsPanel(Surface& s) const;
  Refresh tapButtonsPanel(int x, int y);
  struct FloatingBarLayout {
    int labelRight = 0;               // "Slots:" ends here
    Rect slotsButton[kMaxFloatSlots - kMinFloatSlots + 1];
    Rect bar;                         // the bar, as it opens, the form's width
    int caption = 0;                  // the line under it, its text top
    int bottom = 0;
  };
  FloatingBarLayout floatingBarLayout() const;
  void drawFloatingBarPanel(Surface& s) const;
  Refresh tapFloatingBarPanel(int x, int y);
  Refresh chooseFloatSlots(int count);
  const char* screenTitle() const;
  const chrome::Menu* menus(int& count) const;
  int popupItems(const char* const** items) const;
  // The default font picker's items each in its own font's Standard, and an
  // app's Font picker's (Default in the default font); any other popup's in
  // Standard (nullptr).
  const Font* const* popupItemFonts() const;
  int popupSelected() const;
  // The dialog a popup list opened from, which stays under it: AppPrefs,
  // TaskDetails, MemoDetails, or None.
  Overlay popupDialog() const;

  // --- Categories (app_categories.cpp, docs/memos.md and tasks.md) ---
  // The app whose categories the screen shows: kCatMemos or kCatTasks.
  int catApp() const;
  const store::CategoryList& catList() const { return cats_.list(catApp()); }
  // The category the list shows (kAllCategories for All), per app.
  uint32_t showing(int app) const;
  // A category in a log line: its number, or "all". Its name is the owner's.
  static std::string categoryLogName(uint32_t category);
  void setShowing(int app, uint32_t category);
  // The title row's picker: its value, and whether it takes a tap.
  std::string titlePickerValue() const;
  bool titlePickerTaps() const;
  Refresh tapTitlePicker();
  // A category picker's choices, made into catItems_ and catValues_:
  // All (with `all`), the categories A to Z, Unfiled, Edit Categories….
  int categoryChoices(bool all) const;
  Refresh categoryChosen(int index);
  // Edit Categories, from a picker; it returns to `back` when closed.
  Refresh openEditCategories(Overlay back);
  Refresh closeEditCategories();
  Rect editCatsRect() const;
  int editCatsRows() const;
  Rect editCatsListRect() const;
  Rect editCatsButton(int i) const;  // OK, New, Rename, Delete…
  Refresh tapEditCategories(int x, int y);
  void drawEditCategories(Surface& s) const;
  // The name dialog for New (renaming 0) and Rename, with the keyboard
  // open below it.
  Refresh openNameCategory(uint32_t renaming, const std::string& text);
  Rect nameCatRect() const;
  Rect nameCatField() const;
  Rect nameCatButton(int i) const;  // OK, Cancel
  Refresh tapNameCategory(int x, int y);
  Refresh nameCategoryKey(const keyboard::Key& k);
  Refresh nameCategoryOk();
  void drawNameCategory(Surface& s) const;
  // Back to Edit Categories from the name dialog or a question; the
  // keyboard closes again if the dialog opened it.
  Refresh backToEditCategories();
  // A question or an alert over Edit Categories.
  enum class CatAsk : uint8_t { Delete, Merge, Limit, Taken, NotSaved };
  Refresh askCategory(CatAsk what);
  Rect catAskRect() const;
  Rect catAskButton(int i) const;  // the action (or OK), Cancel
  Refresh tapCategoryQuestion(int x, int y);
  void drawCategoryQuestion(Surface& s) const;
  std::string catAskText() const;
  // --- App > Category… (app_categories.cpp) ---
  // Every app with its own category picker, OK and Cancel. It edits a
  // copy (appCatDraft_); OK applies it, Cancel drops it. Pages when the
  // apps do not fit.
  Refresh openAppCategory();
  Rect appCatRect() const;
  int appCatRoom() const;
  int appCatRows() const;
  int appCatPages() const;
  Rect appCatRow(int k) const;      // the k-th row shown
  Rect appCatPicker(int k) const;   // its picker
  Rect appCatButton(int i) const;   // OK, Cancel
  Rect appCatArrow(bool up) const;  // the page arrows, when it pages
  Refresh appCatPage(int delta);
  Refresh tapAppCategory(int x, int y);
  void drawAppCategory(Surface& s) const;

  // Records of the app in category `n`, and the words for them.
  int recordsIn(int app, uint32_t n) const;
  std::string recordsText(int app, int n) const;
  // Moves every record of `from` to `to` and drops `from`: Delete (to
  // Unfiled) and Merge. Whatever showed or held `from` follows.
  // False when a write did not reach flash.
  bool moveAndDrop(int app, uint32_t from, uint32_t to);
  // A category renamed: the card files of its records are written again.
  void recopyCategory(int app, uint32_t n);
  // Memo Details: Category, OK, Cancel, Delete….
  Refresh openMemoDetails();
  Rect memoDetailsRect() const;
  Rect memoDetailsCategory() const;
  Rect memoDetailsButton(int i) const;  // OK, Cancel, Delete…
  Refresh tapMemoDetails(int x, int y);
  void drawMemoDetails(Surface& s) const;
  Rect taskDetailsCategory() const;
  // Opens a memo by id, whatever the list shows.
  Refresh openMemoId(uint32_t id);

  void drawScreen(Surface& s, const DateTime& now) const;
  void drawKeyboard(Surface& s) const;
  void drawLauncher(Surface& s, const DateTime& now) const;
  // The launcher's bar (chrome::launcherBar), the time already formatted.
  void drawLauncherBar(Surface& s, const DateTime& now, const char* time) const;
  // The bar's Wi-Fi fan for the radio's state now, and the bands filled;
  // the two as one number, and the one last drawn, so a change of the
  // radio's state refreshes the launcher only when the fan changes.
  chrome::WifiLook barWifi(int& bands) const;
  int barWifiKey() const;
  mutable int barWifiShown_ = -1;
  void drawMemos(Surface& s) const;
  void drawMemoView(Surface& s) const;
  // The Delete and Restart alerts: a question mark, a question, the
  // action as the main button and Cancel beside it.
  void drawConfirm(Surface& s, const char* title, const char* question, const char* action) const;
  // Import's and Restore's questions: taller, and Restore's with a
  // checkbox for the settings.
  void drawQuestion(Surface& s, const char* title, const std::string& question, const char* action,
                    const char* checkbox, bool checked) const;
  void drawSnapshots(Surface& s) const;
  void drawBusy(Surface& s) const;
  void drawPrefs(Surface& s, const DateTime& now) const;
  // The first screen: the search field, then the panels (or the results).
  void drawPrefsFirstScreen(Surface& s) const;
  // The card's state, as Storage's first row and its row on the first
  // screen show it: Ready, No card, Ejected...
  const char* cardStateName() const;
  // A touch takes the found mark away: Fast when it was showing.
  Refresh dropPrefsMark();
  void drawStorage(Surface& s) const;
  void drawOverlay(Surface& s) const;
  void drawSetTime(Surface& s) const;
  // Set Time's and Event Time's am and pm, side by side, the one `pm` says
  // black. The 12-hour clock's only.
  static void amPmSegments(Surface& s, const Rect& am, const Rect& pm, bool isPm);
  void drawSetDate(Surface& s) const;
  void drawAlert(Surface& s) const;
  void drawSleep(Surface& s) const;
  // Sets the clock, in ms since 2000, without saving it (a wake; Set Time
  // and Set Date save).
  void setClockAt(int64_t clockMs, uint32_t nowMs);

  // Memos. The memo on screen is a draft (draft_) until it is committed:
  // on closing the keyboard and on leaving the memo.
  enum class Commit : uint8_t { Unchanged, Saved, NotSaved, Discarded };
  Refresh openMemo(int index);
  Refresh newMemo();
  Commit commitDraft();
  // Done in the memo's button row, the keyboard up or not: saves and goes
  // back to the list.
  Refresh closeMemo();
  // The memo editor's second button: Details… in a memo, Delete… in a
  // task's note.
  Refresh memoSecondButton();
  // Commits the memo on screen when leaving it for another screen.
  void leaveMemo();
  // "Not saved", of what the screen on show holds; and the same once
  // whatever is being opened has opened, for when it is being left.
  Refresh notSaved();
  void leftNotSaved();
  // The alert's title and body.
  std::pair<std::string, const char*> notSavedHere() const;
  // In a memo: the keyboard up with the cursor at `cursor`.
  Refresh openKeyboard(int cursor);
  // Anywhere else: the keyboard up, the screen above it laid out again.
  Refresh showKeyboard();
  // The keyboard's Hide key: closes it as the Keyboard control does.
  Refresh hideKey();
  // Whether the keyboard shows Hide: not in a dialog typed into (a
  // category's name, Wi-Fi's), whose keyboard opens and closes with it; the
  // space bar takes its place there.
  bool kbHasHide() const {
    return overlay_ != Overlay::NameCategory && overlay_ != Overlay::WifiText && overlay_ != Overlay::WebAddress &&
           overlay_ != Overlay::InstapaperToken;
  }
  Refresh closeKeyboard(const char* why);
  // Sets kbOpen_ and keeps each screen's first item on its page.
  void setKeyboardOpen(bool open);
  // The memo's editor, with the keyboard already open (opening a memo, or
  // a new one, while it is up).
  void startEditing(int cursor);
  keyboard::Layout lettersLayout() const;
  // The memo editor is on screen: a memo, or a task's note.
  bool inEditor() const {
    return screen_ == Screen::MemoView || inNote();
  }
  // The same of a note.
  bool inNote() const {
    return screen_ == Screen::TaskNote || screen_ == Screen::EventNote || screen_ == Screen::RecordNote;
  }
  bool editing() const { return kbOpen_ && inEditor(); }
  // The most bytes the editor's text may hold: a memo's, or what a task's
  // note may have beside its description.
  size_t draftLimit() const;
  Refresh pressKey(const keyboard::Key& k);
  // Shift and the layout keys, wherever the keyboard is: Fast, or None
  // for any other key.
  Refresh modeKey(const keyboard::Key& k);
  // A key on a screen other than a memo.
  Refresh keyOnScreen(const keyboard::Key& k);
  Refresh confirmDelete();
  int memoNumber() const;  // 1-based, the draft's place in the list
  int memoCount() const;   // and how many it is among
  void wrapDraft() const;  // fills lines_ for draft_
  int memoPages() const;
  int cursorRow() const;   // the cursor's row in the editor, from editTop_
  void keepCursorInView();
  void placeCursor(int row, int x, int firstLine);
  // What a change in the editor redrew: CursorLine when only the cursor's
  // row changed since the last draw, else Fast; None when nothing changed.
  struct EditorView {
    int top, total, cursorRow, cursor;
    std::string rows[12];
  };
  EditorView editorView() const;
  // The line shown at the top of a memo, as a byte offset, so it survives a
  // new wrap; and back.
  int firstShownOffset() const;
  void showFromOffset(int offset);
  Refresh editorRefresh(const EditorView& before);

  // --- Tasks (app_tasks.cpp, docs/tasks.md) ---
  // A row's parts at one of the Font sizes.
  struct TaskType;
  TaskType taskType() const;
  // The font Tasks draws its text in: its Font choice, or the default font.
  FontFamily tasksFont() const;
  uint32_t taskPref(int pref) const;
  TaskListOptions taskOptions() const;
  // Today, by the organizer's clock, worked out at each use.
  int32_t today() const;
  // The new task being typed, not stored yet, or null.
  const Task* pendingTask() const { return taskEditing_ && taskEdit_.id == 0 ? &taskEdit_ : nullptr; }
  // The list as it is now: its rows, and where each page starts (a row's
  // index; a page that starts inside a heading's tasks shows the heading
  // again). Made again when anything it depends on has changed.
  struct TaskLayout {
    std::vector<TaskRow> rows;
    std::vector<int> pageStarts;
  };
  const TaskLayout& taskLayout() const;
  // The task a row shows: stored, or the one being typed.
  const Task& rowTask(const TaskRow& r) const;
  // One row on screen: its parts, in the area's coordinates.
  struct TaskRowGeom {
    int top = 0, h = 0;
    Rect box{0, 0, 0, 0}, priority{0, 0, 0, 0}, note{0, 0, 0, 0}, date{0, 0, 0, 0}, category{0, 0, 0, 0};
    int descX = 0, descW = 0, lineTop = 0;
    std::string dateText;
    bool hasNote = false;
  };
  TaskRowGeom taskRowGeom(const TaskRow& r, int top) const;
  void wrapTaskText(const std::string& text, int width, std::vector<TextLine>& out) const;
  int taskRowHeight(const TaskRow& r) const;
  int taskListBottom() const;
  // The rows on page `page`: each row's index (-1 - group for a heading
  // repeated at the page's top) and its top.
  void placeTaskPage(int page, std::vector<std::pair<int, int>>& out) const;
  int taskPages() const;
  // The page that holds the row of task `id` (0: the new task), or -1.
  int taskPageOf(uint32_t id) const;
  // The list's first row on screen, and the page that shows it after the
  // layout changed (the keyboard, turning): the list keeps its place.
  int tasksFirstRow() const;
  void showTasksRow(int row);
  Refresh openTasksWhereLeft();
  Refresh tapTasks(int x, int y);
  void drawTasks(Surface& s) const;
  // A new task, in place, with the keyboard open: priority 1, no date.
  Refresh newTask();
  // The description of task `id` typed in place, the cursor at `cursor`.
  Refresh editTask(uint32_t id, int cursor);
  // Ends typing in place: the task saved, or a new or emptied one with no
  // note thrown away. False when a save did not reach flash.
  bool commitTaskEdit(const char* why);
  // A key on the Tasks list: typed into the task being edited, or a new
  // task started with it.
  Refresh taskKey(const keyboard::Key& k);
  Refresh saveTask(const Task& t, const char* what);
  Refresh openTaskDetails(uint32_t id);
  Rect taskDetailsRect() const;
  Rect taskDetailsPriority(int p) const;
  Rect taskDetailsDue() const;
  Rect taskDetailsNote() const;
  // The category column (Tasks Preferences > Categories: Shown).
  bool taskCategoriesShown() const;
  Rect taskDetailsButton(int i) const;  // OK, Cancel, Delete…
  Refresh tapTaskDetails(int x, int y);
  void drawTaskDetails(Surface& s) const;
  Refresh openTaskNote(uint32_t id, bool fromDetails);
  // Done in the note: saved, back to the list (or Details).
  Refresh closeTaskNote();
  Refresh askPurge();
  Refresh purgeDone();
  // The due pick list's choice for task `t`: Today, Tomorrow, One week
  // later, No date, Choose date….
  Refresh chooseDue(int choice);
  // The Set Date dialog, retitled Due Date, for the due date.
  Refresh openDueDate(int32_t day);
  void setDueDate(int32_t day);
  // Where a description being typed was when the list was left (Home,
  // sleep), for saveAppState() just after.
  void setAppStateTasks(uint32_t task, uint32_t offset, bool typing);

  // --- Datebook (app_datebook.cpp, docs/datebook.md) ---
  // The views, as the state (as-datebook) stores them: new ones go at the end.
  enum class DateView : uint8_t { Day, Week, Month };
  // The font Datebook draws in: its Font choice, or the default font.
  FontFamily datebookFont() const;
  uint32_t datebookPref(int pref) const;
  // Opens Datebook on today, in the view it was left in.
  Refresh openDatebook(const char* why);
  void saveDatebookState(const char* why);
  // Shows `day` in view `v`, from its first page.
  Refresh datebookShow(DateView v, int32_t day, const char* why);
  // Up and Down: the next or previous page of a day, then the next or
  // previous day; a week; a month.
  Refresh datebookPage(int delta, const char* from);
  // The Day view laid out: its rows, where each page starts, and the
  // rows' places.
  struct DayGeom {
    int top = 0, rowH = 44, bottom = 0;   // the rows' room
    int timeRight = 0, barX = 0, titleX = 0, titleRight = 0;
    int lines = 1;                        // a row's lines of text (Compact: two)
    int amPmGap = 0;                      // the 12-hour clock's: between the digits and "a" or "p"
  };
  DayGeom dayGeom() const;
  const std::vector<DaySlot>& daySlotsShown() const;
  // Each page's first row; a page after the first repeats the last row of
  // the one before.
  void dayPages(std::vector<int>& starts) const;
  // The rows on page `page`, each its index and its top.
  void placeDayPage(int page, std::vector<std::pair<int, int>>& out) const;
  int dayPageCount() const;
  // The event a row shows: stored, the one being typed, or null.
  const Event* slotEvent(const DaySlot& s) const;
  uint32_t slotEventId(const DaySlot& s) const;
  int32_t weekStartOf(int32_t day) const;
  // Previous (0) and next (1), at the title row's right end: a day, a week
  // or a month.
  Rect datebookArrow(int i) const;
  Refresh datebookStep(int delta, const char* from);
  // How many views' picture buttons fit after New.
  int datebookViewButtonsRoom() const;
  static void drawViewPicture(Surface& s, DateView v, int x, int y, uint8_t tone);
  Refresh tapWeekView(int x, int y);
  // The foot: New, and Day, Week and Month as push buttons, their top.
  int datebookButtonsTop() const;
  int datebookRuleY() const;  // the rule above them, under every view
  Rect datebookNewButton() const;
  Rect datebookViewButton(int v) const;
  // The Week view (design page "Datebook", row 2b): a column a day, each
  // timed event a bar from its start to its end on an hour scale, all-day
  // events as outlined marks under the days' headings.
  struct WeekGeom {
    // The hours' labels, the first column, a column's width, and the grid's
    // right end, the area's: the last column takes what is left over.
    int timeRight = 0, x0 = 0, colW = 0, right = 0;
    int headTop = 0, headH = 0;  // the days' headings
    // The all-day strip under the headings: a row for each of the week's
    // busiest day's all-day events, up to three (none: no strip), and
    // that day's count, which the strip opened shows.
    int markTop = 0, markRows = 0, markPitch = 12, markH = 9, allDayMost = 0;
    int ruleY = 0, gridTop = 0, gridBottom = 0;  // the strip's rule; the grid, its foot a solid rule
    int firstHour = 8, lastHour = 20;            // the scale: firstHour at gridTop, lastHour at gridBottom
    Rect column(int i) const {
      return {x0 + i * colW, gridTop, i == 6 ? right - x0 - 6 * colW : colW, gridBottom - gridTop};
    }
    int yOf(int minute) const {
      return gridTop + (minute - firstHour * 60) * (gridBottom - gridTop) / ((lastHour - firstHour) * 60);
    }
  };
  WeekGeom weekGeom() const;
  // What the week shows: each timed event's bar and each all-day event's
  // mark, by day (0 Monday), with its event.
  // Timed bars come in the order they are drawn; a bar `over` others
  // (overlapping events) has a row of paper round it where it sits on them.
  struct WeekMark {
    int day = 0, event = 0;
    Rect r{0, 0, 0, 0};
    bool allDay = false;
    bool startsHere = true, endsHere = true;  // an all-day mark's ends, across days
    bool over = false;
  };
  // `more`: whether day i has more all-day events than its marks show.
  void weekMarks(const WeekGeom& g, std::vector<WeekMark>& out, std::vector<bool>& more) const;
  // The all-day strip opened over the top of the grid: each of the week's
  // all-day events a mark across its days, in rows (`row`), and the
  // strip's foot (its rule's top).
  struct WeekStripMark {
    int event = 0, row = 0;
    Rect r{0, 0, 0, 0};
  };
  int weekStripMarks(const WeekGeom& g, std::vector<WeekStripMark>& out) const;
  // The Month view's cell.
  int monthTop() const;  // the grid's first row, under the letters
  Rect monthCell(int col, int row) const;
  void drawDatebook(Surface& s) const;
  void drawDayView(Surface& s) const;
  void drawWeekView(Surface& s) const;
  void drawMonthView(Surface& s) const;
  void drawDatebookFoot(Surface& s) const;
  Refresh tapDatebook(int x, int y);
  Refresh tapDayView(int x, int y);
  std::string datebookTitle() const;
  // Typing an event's title in place.
  Refresh newEventAt(int32_t day, int minute, const char* why);
  Refresh newEvent(const char* why);  // New: the next free hour
  Refresh editEventTitle(uint32_t id, int cursor);
  bool commitEventEdit(const char* why);
  Refresh eventKey(const keyboard::Key& k);
  // The page that holds the row of event `id` (0: the one being typed).
  int dayPageOfEvent(uint32_t id) const;
  Refresh saveEvent(const Event& e, const char* why);
  // Details and Event Time.
  Refresh openEventDetails(uint32_t id);
  // An event of the Mac's own calendars: what it is, and that it is changed
  // on the Mac (an alert: nothing here edits it).
  Refresh openOutsideEvent(const Event& e);
  // Any event shown, Datebook's own or the Mac's, by id.
  bool shownEvent(uint32_t id, Event& out) const;
  Rect eventDetailsRect() const;
  Rect eventDetailsDate() const;
  Rect eventDetailsTime() const;
  Rect eventDetailsNote() const;
  Rect eventDetailsButton(int i) const;  // OK, Cancel, Delete…
  Refresh tapEventDetails(int x, int y);
  void drawEventDetails(Surface& s) const;
  // "9:00 – 10:00 am", "All day", "Sat 5 Dec – Mon 7 Dec": an event's
  // time in Event Details and the Mac's events' alert, on clock `f`.
  std::string eventTimeText(const Event& e, TimeFormat f) const;
  Refresh openEventTime();
  Refresh tapEventTime(int x, int y);
  void drawEventTime(Surface& s) const;
  Refresh openEventNote(uint32_t id, bool fromDetails);
  Refresh closeEventNote();
  // Set Date for Datebook: Go to Date, or the event's date in Details.
  Refresh openDatebookDate(bool goTo);
  Refresh tapDatebookDate(int x, int y);

  // --- Calc (app_calc.cpp, docs/calc.md) ---
  // The display and the keys, in the area's coordinates: four keys across
  // and six down, or six across and four down where that gives bigger
  // keys (turned, above the keyboard).
  struct CalcLayout {
    Rect display{0, 0, 0, 0};
    Rect keys{0, 0, 0, 0};
    int cols = 4, rows = 6;
    Rect key(int col, int row) const;
  };
  CalcLayout calcLayout() const;
  CalcKey calcKeyAt(const CalcLayout& l, int col, int row) const;
  // Opens Calc where it was left (as-calc).
  Refresh openCalc();
  Refresh tapCalc(int x, int y);
  Refresh calcKey(CalcKey k, const char* from);
  // A key of the docked keyboard on Calc: digits and signs type into it.
  Refresh calcKeyboard(const keyboard::Key& k);
  void drawCalc(Surface& s) const;
  void saveCalcState(const char* why);
  // Options > Recent Calculations…: the tape, newest last.
  Refresh openCalcTape();
  Rect calcTapeRect() const;
  Rect calcTapeOk() const;
  Refresh tapCalcTape(int x, int y);
  void drawCalcTape(Surface& s) const;

  // --- Timer (app_timer.cpp) ---
  struct TimerLayout {
    int dx = 0, top = 0;
    Rect minutes{0, 0, 0, 0}, seconds{0, 0, 0, 0}, up{0, 0, 0, 0}, down{0, 0, 0, 0};
    Rect presets[5];
    int presetsCaption = 0, status = 0;
    Rect first{0, 0, 0, 0}, second{0, 0, 0, 0};  // Start / Pause / Resume, and Reset
  };
  TimerLayout timerLayout() const;
  Refresh openTimer();
  Refresh tapTimer(int x, int y);
  void drawTimer(Surface& s) const;
  void drawTimerDone(Surface& s) const;
  // "Timer done": the house alert's box, in the area's coordinates, and
  // its OK.
  Rect timerDoneRect() const;
  Rect timerDoneOk() const;
  // Writes the timer's state (as-timer) at every change, not only when
  // Timer is left: it runs wherever the person is.
  void saveTimerState(const char* why);
  void loadTimerState();
  Refresh tickTimer();
  // The end: the alert, the blinks and the light's pulse begin.
  Refresh timerGoesOff();
  // OK (or Home) on the alert: the timer back to its duration, the blinks
  // over, and a full refresh to clear them.
  Refresh dismissTimer(const char* why);

  // --- Fonts (app_fonts.cpp, docs/fonts-app.md) ---
  // The views: every glyph in a grid, one glyph enlarged, sample text,
  // the sizes side by side, and the test card (Options > Test Card). The
  // state (as-fonts) stores the number: new ones go at the end.
  enum class FontsView : uint8_t { Characters, Glyph, Samples, Sizes, Card };
  // The font shown: its family (fonts::shownFamily(): the default font's
  // three, then the drafts) and one of six styles, the four text styles
  // then Digits Medium and Digits Large (the same in every family). A
  // draft has Standard only.
  const Font& fontsFont() const;
  std::string fontsFontName() const;  // "Classic Standard", "Digits Large"
  Refresh openFonts();
  void saveFontsState(const char* why);
  Refresh tapFonts(int x, int y);
  void drawFonts(Surface& s) const;
  // Pages of the view on show, and turning one (page() calls it). In the
  // glyph view, Up and Down step to the previous and next glyph.
  int fontsPages() const;
  Refresh fontsStep(int delta, const char* from);
  // A character typed on the keyboard opens it in the glyph view.
  Refresh fontsKey(const keyboard::Key& k);
  Refresh fontsChoose(int family, int style, const char* why);
  int fontsStyleCount() const;  // the style picker's: 1 for a draft
  Refresh fontsShowView(FontsView v, const char* why);
  // Where things are, in the area's coordinates.
  int fontsSpecimenBottom() const;
  Rect fontsFamilyPicker() const;
  Rect fontsStylePicker() const;
  Rect fontsViewButton(int i) const;   // Characters, Samples, Sizes
  Rect fontsGlyphButton(int i) const;  // Done, Previous, Next
  struct FontsGrid {
    int x = 0, y = 0, cols = 1, rows = 1, cellW = 1, cellH = 1;
    int perPage() const { return cols * rows; }
  };
  FontsGrid fontsGrid() const;
  // Samples, Sizes and the test card: rows of the view, each kept whole on
  // one page.
  struct FontsRow {
    int h = 0;
    const Font* font = nullptr;  // the specimen's line, or nullptr for a caption
    std::string text;
    int style = -1;      // Sizes: the style the row shows
    bool keep = false;   // a caption, kept on the page with the row after it
    int card = -1;       // the test card: its item
  };
  void fontsRows(std::vector<FontsRow>& out) const;
  // Each page's first row.
  void fontsRowPages(const std::vector<FontsRow>& rows, std::vector<int>& starts) const;
  // The glyph view's parts: the enlarged glyph's scale and place, the
  // real-size glyph, and the facts, beside or under it.
  struct FontsGlyphLayout {
    int scale = 2, x = 0, y = 0;  // the enlarged view's top-left: the font's top ink row
    int inkTop = 0, inkRows = 1;  // rows from the baseline (negative is up), and how many
    int realX = 0;                // the real-size glyph, its baseline level with the enlarged one's
    int infoX = 0, infoY = 0;
    bool infoBeside = false;      // one column of facts at the right, else two under it
  };
  FontsGlyphLayout fontsGlyphLayout() const;
  int fontsGlyphIndex() const;  // the glyph shown, in fontsFont()'s table

  // --- With nothing to show (docs/design-notes.md) ---
  // What keeps the card from being read, for Files and the Reader
  // (app_files.cpp).
  const CardWords& cardWords() const;
  // A list with nothing in it says so where its rows would be, from the
  // title row to `bottom` (chrome::emptyState()).
  void drawEmptyList(Surface& s, int bottom, const std::string& what, const char* then = nullptr) const;
  // "No memos"; with a category shown, "No memos in Work" or "No unfiled
  // memos".
  std::string noneShown(const char* things) const;

  // --- The Reader (app_reader.cpp, docs/reader.md) ---
  // Its three views: the library of books on the card, a page of the book
  // open, and that book's contents. The state (as-reader) stores the
  // number: new ones go at the end.
  enum class ReaderView : uint8_t { Library, Page, Contents };
  // The font the Reader draws in: its Font choice, or the default font.
  FontFamily readerFont() const;
  // One of its preferences (app_reader.cpp's ReaderPref).
  uint32_t readerPref(int pref) const;
  // The side keys (app_reader_bars.cpp): whether they are on, the page's
  // part of the screen, and what a touch at (x, y) does: -1 back, +1 on, 0
  // nothing.
  bool readerDarkPage() const;
  bool readerSideKeys() const;
  Rect readerPageRect() const;
  int readerKeyAt(int x, int y) const;
  // The strip at the foot of the screen, with the bars: Library, Contents and
  // the book's line, whose `x` to `x + w` is all of the book. A touch on
  // `touch` drags along it (scroll_).
  struct ReaderStrip {
    Rect all, library, contents, touch;
    int x = 0, y = 0, w = 1;
  };
  bool readerStripShown() const;
  ReaderStrip readerStrip() const;
  void drawReaderStrip(Surface& s) const;
  // Where the book's `at` (reader_map.h) is along the line, and back.
  int readerLinePx(uint64_t at, int w) const;
  uint64_t readerLineAt(int px, int w) const;
  // The chapters that start along it, each at its pixel: a top-level entry
  // of Contents, but none closer to the one before it than a tick needs.
  struct ReaderTick {
    int px = 0, spine = 0;
  };
  std::vector<ReaderTick> readerTicks(int w) const;
  // The chapter at `px`: its name in Contents.
  std::string readerLineChapter(int px) const;
  bool beginReaderLine(int x, int y);
  bool readerLineGoesOn() const;
  bool readerLineShown() const { return scrollOnLine_ && scroll_.shown() && scrollGoesOn(); }
  // A drag's step: all that it changes, and the area's rect that holds it.
  Rect drawReaderLineStep(Surface& s) const;
  void drawReaderTitleValue(Surface& s, int tabRight) const;
  Refresh tapReaderLine(int px);
  Refresh readerGoToLine(int px);
  // The page's margin at each side, and its lines' pitch.
  int readerMargin() const;
  int readerPitch() const;
  // How many columns the page is set in (two only turned, with Turned
  // 2 columns and room for them), and the gutter between them.
  int readerColumns() const;
  int readerGutter() const;
  // Options > Font…: a box for each choice, "Abc" in it.
  Refresh openReaderFont();
  Rect readerFontRect() const;
  Rect readerFontBox(int choice) const;
  Rect readerFontButton(int i) const { return footDialogButton(readerFontRect(), i); }
  Refresh tapReaderFont(int x, int y);
  void drawReaderFont(Surface& s) const;
  ReaderData& reader() const;
  // Opens the Reader where it was left (as-reader): the book last read, at
  // its place, or the library.
  Refresh openReader(const char* why);
  // Writes where it is (as-reader): the view, and the book open's place
  // first among the places kept.
  void saveReaderState(const char* why);
  // Leaving the Reader: its place saved (saveAppState), its chapter let go.
  void leaveReader();
  // Lists the books on the card (rd_->shelf), reading each new one's title.
  void readerList();
  // What was listed is still what is on the card, as far as is known.
  bool readerListKept() const;
  // Reads what is in flash, the first time; and writes one of its files.
  void readReaderFiles();
  void writeReaderFile(const char* name, const std::vector<uint8_t>& bytes, int count);
  // How far into the book reading is, of kReaderWhole.
  uint16_t readerFar() const;
  // Opens a book of the shelf at `place`: false, with an alert, when it
  // does not open.
  bool readerOpenBook(const ReaderShelfBook& b, uint32_t place, const char* why);
  // The chapter at the place in hand, loaded if it is not, and its pages
  // laid out for the area and font as they are now.
  void readerLoadChapter() const;
  const ReaderPages& readerPages() const;
  // The page's text, in the area's coordinates.
  Rect readerTextRect() const;
  // The page's place in its chapter, "3 of 12", at the title row's right.
  std::string readerPageText() const;
  // What is there, beside a tab that ends at `tabRight`.
  std::string readerTitleValue(int tabRight) const;
  // Its Full screen preference: on, a book's page has no title row and no
  // device bar until a tap near the top or bottom shows them over it.
  bool readerFullScreen() const;
  // Shows or hides the bars over a full-screen page; Fast when it changed.
  Refresh readerShowBars(bool shown, const char* why);
  // The previous or next page, across chapters. None at either end.
  Refresh readerTurn(int delta, const char* from);
  // Spine item `spine` from its start.
  Refresh readerGoTo(int spine, const char* why);
  Refresh readerShowView(ReaderView v, const char* why);
  // The card became ready while the Reader waited for it: the library
  // listed, and the book reopened. None when nothing waited.
  Refresh readerTick();
  // The library's covers not made yet, on the page shown: handed to the
  // cover's worker one at a time (coverWork_), and drawn once none of the
  // page's is left to make, when any is a picture (app_reader_library.cpp,
  // reader_covers.h). A job the library no longer wants is cancelled.
  Refresh readerCoverTick();
  // What the cover's worker finished, taken in: the library's, the sleep
  // screen's, or a picture in the text (takeBookPicture()). Draws nothing
  // itself.
  void takeCover();
  // The cover's job in hand stops, of `kind` or (null) either, and the log
  // says why.
  void cancelCover(const char* why, const CoverJob::Kind* kind = nullptr);
  // The sleep screen's cover the worker made, taken in.
  void tookSleepCover(CoverResult& r);
  // The pictures in the page's text (app_reader_pictures.cpp,
  // reader_pictures.h): those of the page shown not made yet, handed to the
  // cover's worker one at a time (coverWork_), and drawn once none of the
  // page's is left to make, or kReaderPictureBudgetMs after the first was
  // handed out when some are in; with none wanted, one of the next page's
  // made ahead into the cache, so it is drawn whole when it is turned to. A
  // job the page no longer wants is cancelled.
  Refresh readerPictureTick();
  // A picture in the text the worker finished, taken in. Draws nothing itself.
  void takeBookPicture(CoverResult& r);
  // A picture's box on the page, drawn: the picture, or its frame until it
  // is made, with its alt text when it cannot be.
  void drawReaderPicture(Surface& s, const ReaderLine& line, const ReaderPicture& box, int x, int y, uint8_t ink) const;
  // The chapter's picture whose box on the page shown is at (x, y) in the
  // app area, or -1.
  int readerPictureAt(int x, int y) const;
  // The view of picture `n`: made at the whole screen's size, 1 bit and 2
  // bits, from the book; drawn by drawReaderPictureView() over everything.
  // Any tap or key closes it, back to the page.
  Refresh openReaderPicture(int n, const char* why);
  Refresh closeReaderPicture(const char* why);
  void drawReaderPictureView(Surface& s) const;
  // The book last open in the Reader: the one open, else the one its state
  // names first (kept in flash, so through a restart); 0 for none.
  uint32_t readerLastBook() const;
  // Book `key`'s file on the card, into `b` (its file, size and key): from
  // the titles kept, else by the names on the card. False when it is not
  // there.
  bool readerFindBook(uint32_t key, ReaderShelfBook& b);
  // The sleep screen's book cover (app_sleep_screen.cpp): with Book cover
  // chosen, the cover of the book last open made at the whole screen's size
  // (or read from the cache) on the cover's worker and held for the next
  // sleep, since the card is not there to read at a sleep. Once a book;
  // nothing on screen changes.
  void sleepCoverTick();
  // Lets go of the held book cover.
  void dropSleepCover(const char* why);
  static const char* sleepScreenKey(SleepScreen s);  // "text", "pictures", "book_cover"
  // At a sleep: what the screen shows, and the log's line for it.
  void chooseSleepScreen();
  // False when the picture could not be drawn: draw() shows Text instead.
  bool drawSleepPicture(Surface& s) const;
  // Opens the book the Reader was left in (readerReopenKey_), with no
  // other opened and no list. False when it is gone or does not open.
  bool readerReopenBook();
  // The open book's spine items: a web page's 1.
  int readerSpines() const;
  // The Reader's page view shows: a book's, or the Browser's page.
  bool readerOnPage() const;
  // The preferences the page is drawn with: the Reader's, or the Browser's
  // (the same list, kept apart).
  int readerPrefsGroup() const;
  // A book's page, or a web page: the lines of the page at the place in
  // hand, and a web page's links underlined.
  void drawReaderPage(Surface& s) const;
  // The page's chapter and pages let go of (leaving the app).
  static void letGoOfPage(ReaderData& r);
  // A web page's chapter read from the card and parsed (readerLoadChapter()).
  void readerLoadWebPage() const;
  // The page shown's link boxes (reader_links.h), laid out as drawReader() draws.
  void readerLinkBoxesShown(std::vector<ReaderLinkBox>& out) const;
  Refresh tapReader(int x, int y);
  void drawReader(Surface& s) const;
  // The library (app_reader_library.cpp): a page's covers, in rows.
  struct ReaderGrid {
    int cols = 1, rows = 1, x = 0, y = 0, dx = 0, dy = 0, w = 0, h = 0;
    int perPage() const { return cols * rows; }
    Rect at(int k) const { return {x + k % cols * dx, y + k / cols * dy, w, h}; }
  };
  ReaderGrid readerGrid() const;
  // The size a cover's picture is made at: the inside of its frame.
  void readerCoverSize(const ReaderGrid& g, int& w, int& h) const;
  Refresh tapReaderLibrary(int x, int y);
  void drawReaderLibrary(Surface& s) const;
  // The order its books are in: the picker's choices, which one, and the
  // shelf put in it.
  const char* const* readerOrders(int& count) const;
  int readerOrder() const;
  void setReaderOrder(int order);
  void readerChooseOrder(int order);
  void readerSort();
  // Contents' rows' top; and how many rows, or books, a page holds.
  int readerListTop() const;
  int readerRowsPerPage() const;
  int readerRows() const;  // in the view shown
  Rect readerDoneButton() const;  // Contents' Done
  // Contents' rows: the table of contents, or one row a spine item when
  // the book has none.
  const std::vector<ReaderContentsRow>& readerContents() const;
  std::string readerContentsTitle(size_t row) const;
  // The book's map (reader_map.h), and where reading is in it: at its
  // chapter's start if that is not in hand, unless it is to be loaded.
  const ReaderMap& readerMap() const;
  uint64_t readerPosition(bool load = true) const;
  int readerPageCount() const;
  int readerCurrentPage() const;
  const char* readerTitle() const;

  // --- Card apps (app_cards.cpp, docs/card-apps.md) ---
  // The card's apps being read, one a pass of the loop.
  struct RecordColumn {
    int column = 0, x = 0, w = 0;
    bool right = false, box = false;
  };
  struct CardListing {
    std::vector<std::string> keys;
    size_t next = 0;
    std::vector<CardApp> found;
  };
  // The records of the one open, and the one of them on show.
  struct CardAppRecords {
    CardAppRecords(CardFields f, store::CardRecords& records, const std::string& name)
        : fields(std::move(f)), book(fields, records, name) {}
    const CardFields fields;
    RecordBook book;
    int cat = -1;  // its place among the categories, or -1
    uint32_t showing = kAllCategories;
    int page = 0;  // the list's
    RecordItem draft, kept;  // the record on show: as changed, and as stored
    int rowsPage = 0;        // its page's, or its form's
    int field = -1, cursor = 0;  // the field typed in, or -1
    Screen noteFrom = Screen::RecordPage;
    // The script's line at the list's foot, and what it was made for.
    bool script = false, footMade = false;
    std::string foot;
    uint32_t footChanges = 0, footShowing = 0;
    // What is drawn, and what menus and popups point to.
    mutable std::string columnsKey, title, menuNames[2];
    mutable std::vector<RecordColumn> columns;
    mutable std::vector<const char*> items, options;
    mutable const char* menuItems[2] = {};
    mutable chrome::Menu menus[2] = {};
  };
  // The card app open: all that is held of it, let go when it is left.
  struct CardAppOpen {
    explicit CardAppOpen(const CardApp& a) : app(a), vm(a.key) {}
    CardApp app;
    ScriptVm vm;
    std::unique_ptr<CardAppRecords> records;  // null for one that is a script
    CardAppState kept;    // as the store has it
    std::string state;    // its `state` as of its last view
    ScriptView view;
    bool shown = false;   // it has been on the screen
    bool fresh = false;   // its view asked for in this event already
    int64_t minute = -1;  // the minute it was last asked for
    // Its menus as drawn, and its preferences as the dialog takes them.
    std::vector<std::vector<const char*>> items;
    std::vector<chrome::Menu> menus;
    std::vector<CardAppPref> prefs;
    std::vector<std::vector<const char*>> choices;
    std::vector<AppPref> prefList;
    std::vector<uint32_t> prefValues;  // each one's choice, by its place
    std::string prefsTitle;
    AppPrefsSpec prefsSpec = {};
  };
  void startCardListing();
  Refresh cardAppsTick();
  Refresh showCardApps(std::vector<CardApp> apps);
  // launcherApps_ from ownApps_ and the card's.
  void mergeLauncherApps();
  Refresh openCardApp(int i);
  // Back to the launcher, with an alert saying where and what went wrong.
  Refresh cardAppFailed(std::string where, std::string what);
  // Keeps its state and lets go of all it holds.
  void closeCardApp(const char* why);
  void saveCardAppState(const char* why);
  // An alert saying what is wrong with its icon. False when nothing is.
  bool cardIconAlert();
  // What the sleep record calls the card app on show (resume.h), or 0.
  uint32_t cardOnShow() const;
  // Through a deep sleep: where it is, kept (as-card) as the device goes to
  // sleep, and back there after the wake, which is not a word about it when
  // it cannot be.
  void saveCardPlace();
  void reopenCardApp(const ResumeState& was);
  void reopenRecords(Screen on);
  void takeCardAppPrefs(const std::vector<CardAppPref>& prefs);
  bool setCardAppPrefs(const std::vector<uint32_t>& values);
  void giveCardAppPrefs();

  // --- A card app's screen, as its script says (app_script.cpp) ---
  Refresh scriptFailed();
  // Asks the script what to show now. True when that has changed, or the
  // script failed.
  bool updateScript();
  // After a handler: the view again.
  Refresh afterScript(bool ok);
  Refresh scriptTick();
  Refresh tapScript(int x, int y);
  bool isScriptItem(int menu, int item) const;
  Refresh scriptItem(int menu, int item);
  int scriptButtonsTop() const;
  Rect scriptButton(int i) const;
  void drawScript(Surface& s) const;

  // --- A card app's records (app_records.cpp) ---
  CardAppRecords* records() const { return card_ ? card_->records.get() : nullptr; }
  bool onRecords() const { return screen_ >= Screen::Records && screen_ <= Screen::RecordNote; }
  bool onRecord() const { return screen_ == Screen::RecordPage || screen_ == Screen::RecordEdit; }
  Refresh openRecords(CardFields fields, const std::string& script);
  // The script's line at the list's foot, asked for again when what the
  // list shows has changed. False after the script failed: an alert says so.
  bool updateFoot();
  Refresh recordScriptFailed();
  const store::List<int>& recordList() const;
  int recordRowsPerPage() const;
  const std::vector<RecordColumn>& recordColumns() const;
  // The list, at record `id`'s page.
  void showRecordList(uint32_t id);
  Refresh openRecord(const RecordItem& it);
  Refresh newRecord();
  // The form, `field` typed in (-1: none), the keyboard opened for it.
  Refresh editRecord(int field, int cursor);
  // Stores the record on show as it is now, if that has changed. False
  // when it did not reach flash.
  bool commitRecord(const char* why);
  Refresh closeRecord(const char* why);
  Refresh recordNotSaved();
  Refresh askDeleteRecord();
  Refresh deleteRecord();
  Refresh openRecordNote();
  Refresh closeRecordNote();
  // The rows of the record's page or form, page by page.
  struct RecordRow {
    enum class Kind : uint8_t { Title, Value, Line, Typed, Box, Toggle } kind;
    int field = -1;
    int page = 0, top = 0, h = 0;
    std::vector<std::string> text;
  };
  std::vector<RecordRow> recordRows() const;
  int recordPages() const { return recordRows().back().page + 1; }
  int recordValueX() const;  // where values start, beside their labels
  ToggleRow recordToggle(const RecordRow& r) const;
  int nextTyped(int after) const;
  void keepFieldInView();
  // Where a typed field's text starts, for the cursor to be in view.
  int fieldStart(int field) const;
  Refresh openFieldPopup(int field);
  Refresh recordKey(const keyboard::Key& k);
  Refresh fieldChosen(int index);
  Refresh tapFieldDate(int x, int y);
  Refresh tapRecords(int x, int y);
  Refresh tapRecord(int x, int y);
  void drawRecords(Surface& s) const;
  void drawRecord(Surface& s) const;
  Rect recordButton(int i) const;
  std::string recordWord() const;  // "Expense"
  const chrome::Menu* recordMenus(int& count) const;
  Refresh recordMenuItem(int item);

  store::CardRecords* cardRecords_ = nullptr;
  CardAppSource* cards_ = nullptr;
  CardAt cardAt_ = CardAt::Checking;
  std::vector<CardApp> cardApps_;  // the launcher's, A to Z by their folders
  std::vector<std::string> cardMembers_;  // each one's key in the launcher's categories
  bool cardAppsChanged_ = false;
  std::unique_ptr<CardListing> listing_;
  std::unique_ptr<CardAppOpen> card_;
  int cardState_ = -1;      // as-card, in appPrefs_
  bool restoring_ = false;  // at a wake: no alerts

  // --- Clock (app_clock.cpp, docs/clock.md) ---
  void drawClock(Surface& s, const DateTime& now) const;
  // Set Time and Set Date, as Preferences > Date and Time opens them; while the
  // clock is not known, both in turn (askForClock).
  Refresh openSetTime(const char* from);
  Refresh openSetDate(const char* from);
  // The minute Clock's face shows (minutes since 2000), or -1: the next
  // tick() redraws when the clock's minute is another.
  mutable int64_t clockFaceMinute_ = -1;

  void log(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));
  // Set Time, Set Date, or both after the first start: the clock, saved
  // in the settings as the fallback, and written to the chip.
  void setClock(int64_t seconds);
  // Reads the chip into the clock. True when it read a good time; a chip
  // that answers without one makes the clock not known. `got` and
  // `chipSeconds` get what it read.
  bool clockFromChip(uint32_t nowMs, ChipTime& got, int64_t& chipSeconds);
  // The clock is not set: Set Time, then Set Date, then the chip is
  // written. Opens at once when nothing is drawn over the screen, else
  // after that closes.
  Refresh askForClock(const char* why);
  // Opens what waited for the screen to be free: the clock's question,
  // then the low-battery alert. None when nothing waited.
  Refresh openWaiting();
  // The time on the launcher's bar: "9:41" ("21:41" on the
  // 24-hour clock), or "--:--" while the clock is not known.
  void shownTime(const DateTime& t, char* out, size_t len) const;

  Settings settings_;
  bool settingsChanged_ = false;
  LogFn log_;
  const char* buildId_;
  uint32_t nowMs_ = 0;
  int64_t clockBase_;     // clock seconds at clockBaseMs_
  uint32_t clockBaseMs_;
  ClockChip* chip_ = nullptr;
  bool clockKnown_ = true;
  bool clockVouched_ = false;  // clockVouched()
  // Set Time then Set Date, while the clock is not known: the chip is
  // written after both.
  bool settingClock_ = false;
  bool clockAskWaiting_ = false;  // asked for while something was drawn over the screen
  ChipTime lastChipRead_ = ChipTime::Good;  // syncClock() logs a change of it

  int batteryPercent_ = -1;
  bool batteryCharging_ = false;
  bool lowBatteryWaiting_ = false;
  // The alert leftNotSaved() asked for, its body null when there is none.
  std::pair<std::string, const char*> notSavedWaiting_ = {"", nullptr};

  Screen screen_ = Screen::Launcher;
  int launcherPage_ = 0;
  // The launcher's apps (setLauncherApps), the category it shows
  // (kAllCategories for All), and where that is kept in appPrefs_.
  const std::vector<LauncherApp>* launcherApps_ = nullptr;
  const std::vector<LauncherApp>* ownApps_ = nullptr;  // without the card's
  std::vector<LauncherApp> allApps_;                   // with them
  uint32_t launcherShowing_ = kAllCategories;
  int launcherState_ = -1;
  int launcherPrefs_ = -1;  // its Display Options, in appPrefs_
  // A Wide spacing an older settings record held, moved into the
  // launcher's Display Options when its preferences are set (setAppPrefs).
  bool movedSpacing_ = false;
  // App > Category…: each app's category until OK, the page shown, and the
  // row whose picker is open.
  std::vector<uint32_t> appCatDraft_;
  int appCatPage_ = 0;
  int appCatRow_ = 0;
  int memosPage_ = 0;
  // Preferences: the panel open, or last open while the index shows.
  PrefsPanel prefsPanel_ = PrefsPanel::DateTime;
  bool prefsIndex_ = true;
  int prefsPage_ = 0;  // the list's page, or how far a panel taller than its window is scrolled
  const PrefsCatalog* prefsCatalog_ = nullptr;
  // The search: what is typed (never logged), and the results it finds,
  // kept as the catalog the list lays out (findPrefsResults()).
  std::string prefsSearch_;
  mutable std::string prefsResultsFor_ = "\x01";  // what the results were found for
  mutable std::vector<std::string> prefsResultHeadings_;
  mutable std::vector<const char*> prefsResultHeadingPtrs_;
  mutable std::vector<PrefsEntry> prefsResults_;
  mutable PrefsCatalog prefsResultsCatalog_{};
  // The search entry a result opened, marked on its panel until the next
  // touch, or -1.
  int prefsMark_ = -1;
  mutable std::string prefsWifiShown_;  // Wi-Fi's value as the first screen last drew it
  // The panel picker: the catalog's names in the index's order, and the
  // panel each opens.
  std::vector<const char*> prefsPickerItems_;
  std::vector<uint8_t> prefsPickerPanels_;

  Overlay overlay_ = Overlay::None;
  int openMenu_ = 0;
  PopupKind popupKind_ = PopupKind::AutoSleep;
  int popupControl_ = 0;  // the Side Buttons page's control, or the Text panel's option
  Rect popupBox_ = {0, 0, 0, 0};
  int popupItemH_ = 60;  // its rows' height (chrome::popupItemHeight)

  // Set Time and Set Date, while open.
  int editHour_ = 0, editMinute_ = 0;  // 0..23, 0..59
  int editDay_ = 1, editMonth_ = 1, editYear_ = 2026;
  int editField_ = 0;

  char alertTitle_[32] = "";
  std::string alertHeadline_;
  std::string alertBody_;
  // Busy: Import or Restore at work.
  char busyTitle_[16] = "";
  const char* busyText_ = "";
  Waiting waiting_ = Waiting::None;
  Waiting lastOp_ = Waiting::None;  // the last one started, for its alert
  int snapshotsPage_ = 0;
  int restoreIndex_ = 0;          // the snapshot asked about, in the list
  bool restoreSettings_ = false;  // its checkbox

  bool restartRequested_ = false;

  bool asleep_ = false;
  int64_t sleepClock_ = 0;  // the clock when it went to sleep, in seconds
  bool sleepClockKnown_ = true;
  int sleepBattery_ = -1;
  bool sleepLowBattery_ = false;
  SleepShows sleepShows_ = SleepShows::Text;
  const picture::SleepPicture* sleepPicture_ = nullptr;  // the last sleep's picture
  // This sleep's picture failed to draw (drawSleepPicture()): Text from then
  // on, until the next sleep chooses again.
  mutable bool sleepPictureFailed_ = false;
  // The pictures' shuffle (picture::shuffledSleepPicture()), seeded from the
  // clock at the first sleep after a boot; 0 until then.
  uint32_t sleepShuffle_ = 0;
  picture::Bitmap sleepCover_;  // 480 x 800, 1 bit, in bulk memory: 48,000 bytes
  picture::Bitmap sleepGray_;   // the same in 2 bits: 96,000 bytes; empty if it could not be had
  uint32_t sleepCoverKey_ = 0;    // its book's key, 0 when none is held
  uint32_t sleepCoverTried_ = 0;  // the book last tried, held or not: not again

  AppPrefs appPrefs_;
  uint32_t appPrefsChanged_ = 0;
  int memosPrefs_ = -1;  // Memos' place in appPrefs_
  int tasksPrefs_ = -1;  // Tasks'
  int tasksState_ = -1;  // where Tasks was left
  int memosState_ = -1;  // where Memos was left, in appPrefs_
  int prefsState_ = -1;  // where Preferences was left
  int prefsApp_ = -1;    // the dialog's app, while open
  std::vector<uint32_t> prefsDraft_;  // its values, until OK

  int pressedCell_ = -1;  // launcher cell shown inverted, opening next
  int closesSinceFull_ = 0;  // overlays closed since the last full refresh (boot is one)

  Storage* storage_;

  MemoBook book_;
  bool storeOk_ = false;
  uint32_t draftCategory_ = 0;  // the memo on screen's category
  std::string draft_;      // the text of the memo on screen
  uint32_t draftId_ = 0;   // its id, or 0 for a new memo not stored yet
  bool draftChanged_ = false;
  bool kbOpen_ = false;    // the keyboard is up, on whatever screen
  int cursor_ = 0;         // byte offset in draft_
  int viewPage_ = 0;       // reading: the page shown
  int editTop_ = 0;        // editing: the first line shown
  keyboard::Layout kbLayout_ = keyboard::Layout::Letters;
  // A contact in the strip near the right edge, what it came down on, and a
  // drag's lift not yet taken by takeScrollLifted().
  ScrollDrag scroll_;
  bool scrollOnLine_ = false;  // it is on the book's line in the Reader's strip, not near the edge
  Screen scrollScreen_ = Screen::Launcher;
  Orientation scrollHeld_ = Orientation::Upright;
  bool scrollLifted_ = false;
  // A contact on a paged screen's content, from its press until release(),
  // what it came down on, and its tap by keeping still, not yet queued.
  ContentFlick content_;
  Screen contentScreen_ = Screen::Launcher;
  Orientation contentHeld_ = Orientation::Upright;
  bool restTapDue_ = false;
  keyboard::Shift kbShift_ = keyboard::Shift::Off;
  mutable std::vector<TextLine> lines_;  // draft_ wrapped, by wrapDraft()
  mutable std::string wrapped_;          // the text lines_ was wrapped from
  mutable int wrappedWidth_ = 0;         // and the width it was wrapped to
  mutable const Glyph* wrappedGlyphs_ = nullptr;  // and the font's glyphs (its family's)
  mutable bool wrapValid_ = false;
  mutable char memoTitle_[24] = "";
  // Which editor row has changed since the last draw: -2 none, -1 more than
  // one row (or anything else), else the row.
  mutable int changedRow_ = -2;
  // Something outside the cursor's line has changed since the last draw (or
  // there has been none): the next draw is of the whole screen.
  mutable bool redrawAll_ = true;

  // Tasks.
  TaskBook tasks_;
  bool tasksStoreOk_ = false;
  int tasksPage_ = 0;
  uint32_t taskSel_ = 0;      // the task last tapped: Details… and Delete Task… act on it
  bool taskEditing_ = false;  // a description typed in place
  Task taskEdit_;             // its task as typed (id 0: new, not stored yet)
  bool taskEditChanged_ = false;
  int taskCursor_ = 0;
  uint32_t taskPopupId_ = 0;  // the task a priority or due pick list is for
  bool popupInDetails_ = false;  // the due pick list is Details', which stays under it
  Task detailsDraft_;         // Details' copy, until OK
  // Set Date is open for a due date, not the clock: for the list's task
  // (taskPopupId_) or Details' copy.
  enum class DueFor : uint8_t { None, List, Details };
  DueFor dueFor_ = DueFor::None;
  // The note: its task, and whether Done goes back to Details.
  uint32_t noteTask_ = 0;
  bool noteFromDetails_ = false;
  // The Delete alert: which thing, and where Cancel goes back to.
  enum class Deleting : uint8_t { Memo, Task, Note, Event, EventNote, Record, RecordNote };
  Deleting deleting_ = Deleting::Memo;
  Overlay deleteReturn_ = Overlay::None;
  uint32_t deleteId_ = 0;
  int purgeCount_ = 0;
  struct TaskResume {
    uint32_t task = 0, offset = 0;
    bool typing = false, valid = false;
  };
  TaskResume taskResume_;
  mutable TaskLayout taskLayout_;
  mutable std::string taskLayoutKey_;
  uint32_t tasksShowing_ = kAllTasks;

  // Categories.
  store::Categories cats_;
  // The collections given card forms (the App's categories'), or null.
  store::Collection* formMemos_ = nullptr;
  store::Collection* formTasks_ = nullptr;
  bool catsStoreOk_ = true;
  // A category picker's choices, as popupItems() last made them.
  mutable std::vector<std::string> catNames_;
  mutable std::vector<const char*> catItems_;
  mutable std::vector<uint32_t> catValues_;
  // Edit Categories: where it returns to, the line chosen, the first line
  // shown.
  Overlay catBack_ = Overlay::None;
  uint32_t catSel_ = 0;
  int catTop_ = 0;
  // The name dialog: the category renamed (0: New), the text typed, and
  // whether it opened the keyboard.
  uint32_t catRenaming_ = 0;
  std::string catName_;
  bool catKbOpened_ = false;
  // A question or an alert: what, about which, and where it goes back to.
  CatAsk catAsk_ = CatAsk::Delete;
  uint32_t catFrom_ = 0, catTo_ = 0;
  Overlay catAskBack_ = Overlay::EditCategories;
  // Memo Details' copy of the category, until OK.
  uint32_t memoDetailsCat_ = 0;

  // Datebook.
  EventBook events_;
  CardStateBook cardStates_;
  bool eventsStoreOk_ = false;
  int datebookPrefs_ = -1, datebookState_ = -1;
  DateView dbView_ = DateView::Day;
  int32_t dbDay_ = 0;   // the day shown (Day), or last shown (Week, Month)
  int dbPage_ = 0;      // the Day view's page
  uint32_t dbSel_ = 0;  // the event last tapped: Delete Event… acts on it
  // The Week view's event shown over the headings, after a tap on its bar
  // (0: none), and the day of the bar tapped.
  uint32_t weekShown_ = 0;
  int32_t weekShownDay_ = 0;
  // The Week view's all-day strip opened over the grid, after a tap on it.
  bool weekStripOpen_ = false;
  bool evEditing_ = false;  // a title typed in place
  Event evEdit_;            // its event as typed (id 0: new, not stored yet)
  bool evEditChanged_ = false;
  int evCursor_ = 0;
  Event evDraft_;           // Details' copy, until OK
  Event evTimeDraft_;       // Event Time's copy, until OK
  int evTimeField_ = 0;     // Start (0) or End (1)
  int evTimeDigit_ = 0;     // the hour (0) or minutes (1); the day, month or year (0 to 2)
  uint32_t evNote_ = 0;     // the note's event
  bool evNoteFromDetails_ = false;
  // Set Date open for Datebook: Go to Date, or Details' Date.
  enum class DateFor : uint8_t { None, GoTo, Event, RecordField };
  DateFor dateFor_ = DateFor::None;
  mutable std::vector<DaySlot> daySlots_;
  mutable std::string daySlotsKey_;

  // Calc.
  Calc calc_;
  int calcState_ = -1;  // where Calc was left, in appPrefs_

  // Fonts: what is shown, and where it was left (as-fonts).
  int fontsFamily_ = 0;  // fonts::shownFamily()'s number
  int fontsStyle_ = 0;
  FontsView fontsView_ = FontsView::Characters;
  int fontsPage_ = 0;
  uint32_t fontsGlyph_ = 'A';  // the glyph view's character, by its code point
  int fontsState_ = -1;

  // --- Files (app_files.cpp) ---
  Refresh openFiles(const char* why);
  Refresh tapFiles(int x, int y);
  void drawFiles(Surface& s) const;
  // Follows the card, and reads the folder wanted once it can be read.
  Refresh filesTick();
  // A folder to show: `select`, what its page shows; `keep`, the page shown
  // now; `orRoot`, the card's root when it is not there.
  struct FilesWant {
    bool on = false;
    std::string path, select;
    bool keep = false, orRoot = false;
    bool again = false;  // it failed, and the card has been looked at since
    const char* why = "";
  };
  Refresh filesGo(FilesWant want);
  Refresh filesList();  // reads filesWant_
  Refresh filesOpenRow(int row);
  Refresh filesShowHidden(bool on);
  // The rows: ".." first but at the root, then the folder's.
  int filesRowCount() const;
  bool filesHasUp() const { return filesPath_ != "/"; }
  const char* filesRowName(int row) const;
  int filesRowsPerPage() const;
  int filesPageCount() const;
  // The path's line under the title row and the space's at the foot, a rule
  // under the one and over the other, and the list between them.
  struct FilesLayout {
    int pathTop, listRule, listTop, footRule, footTop;  // the rules are 2 px
    int bottom() const { return footRule; }
    int scrollTop() const { return listRule + 2; }
  };
  FilesLayout filesLayout() const;
  Refresh openFileDetails(int file);
  struct FileDetailsBox {
    Rect r, done;
    FileDetails says;
  };
  FileDetailsBox fileDetailsBox() const;
  Refresh tapFileDetails(int x, int y);
  void drawFileDetails(Surface& s) const;
  CardFiles* files_ = nullptr;
  bool filesFolder_ = false;  // a folder is on show, else filesWords_ about the card
  const CardWords* filesWords_ = nullptr;
  std::string filesPath_ = "/";  // kept until a restart, as Show Hidden Files is
  bool filesHidden_ = false;
  FileList fileList_;
  storage::FolderRead filesRead_ = storage::FolderRead::Read;
  int filesPage_ = 0;
  FilesWant filesWant_;
  bool filesStale_ = false;  // the card has been looked at since the folder was read
  uint32_t filesLookedMs_ = 0;
  int fileDetail_ = 0;  // the file Details is about

  // --- The Sync app (app_sync.cpp) ---
  // Where things are, upright and turned (the steps and the log beside
  // the button then).
  struct SyncLayout {
    int dx = 0;            // the left column's left edge
    Rect button;           // the big Sync button
    int labelRight = 0;    // Mac:, Last sync:, Memos:
    int rowTop[3] = {};
    int statusX = 0, statusW = 0, statusTop = 0, statusLineH = 32;
    int statusLines = 3;   // turned, 4 where the Wi-Fi… button is not shown
    int listX = 0, listW = 0, headingTop = 0, ruleY = 0, listTop = 0;
    int logTextX = 112;    // a log line's words, after its time
    int stepH = 30, choiceH = 48;
    Rect wifi;             // Wi-Fi…, lower left, only with an end that needs it
  };
  SyncLayout syncLayout() const;
  Refresh openSync();
  Refresh tapSync(int x, int y);
  void drawSync(Surface& s) const;
  void saveSyncState();
  void loadSyncState();
  std::string syncStatusText() const;
  static constexpr int kSyncLogLines = 3;
  struct SyncLogEntry {
    uint32_t when = 0;  // the organizer's clock, in seconds since 2000
    SyncOutcome outcome = SyncOutcome::None;
    int sent = 0, received = 0;
  };
  std::string syncMac_;
  bool syncPaired_ = false;
  std::string syncCode_;
  bool syncRequest_ = false, syncForgetMac_ = false;
  std::string syncRequestMac_;
  SyncOffer syncOffer_;           // the backup the Mac offers, while its question waits
  uint64_t syncRestoreWant_ = 0;  // confirmed: asked for at the sync it starts
  bool syncRestoreSettings_ = false;
  std::string syncRestoreQuestion() const;
  Refresh tapConfirmMacRestore(int x, int y);
  Refresh restoreEndAlert(const SyncEnd& e);
  bool syncRunning_ = false, syncStopping_ = false;
  std::vector<std::string> syncSteps_;  // this session's: the last is current
  std::vector<std::string> syncChoices_;  // the Macs to choose from
  SyncEnd syncEnd_;                       // how the last session here ended
  SyncLogEntry syncLast_;                 // the last that synced
  SyncLogEntry syncLog_[kSyncLogLines];   // the latest first
  int syncState_ = -1;

  // --- The Drive app (app_drive.cpp) ---
  // Where things are, upright and turned (the steps or the last share
  // beside the button then), as the Sync app lays out.
  struct DriveLayout {
    int dx = 0;           // the left column's left edge
    Rect button;          // the big Share button
    int labelRight = 0;   // Card:, Battery:
    int rowTop[2] = {};
    int statusX = 0, statusW = 0, statusTop = 0, statusLineH = 32;
    int statusLines = 4;
    int listX = 0, listW = 0, headingTop = 0, ruleY = 0, listTop = 0;
    int stepH = 34;
  };
  DriveLayout driveLayout() const;
  Refresh openDrive();
  Refresh tapDrive(int x, int y);
  void drawDrive(Surface& s) const;
  std::string driveStatusText() const;
  bool driveRequest_ = false;
  bool driveStarting_ = false;
  bool driveHasResult_ = false;
  drive::Report driveReport_;

  // --- Preferences > Wi-Fi (app_wifi.cpp) ---
  enum class WifiDialog : uint8_t { Password, Name };
  Wifi* wifi_ = nullptr;
  WifiDialog wifiDialog_ = WifiDialog::Password;
  std::string wifiText_;      // what the dialog's field holds: never logged
  std::string wifiFor_;       // the network a password is for
  bool wifiKbOpened_ = false;
  int wifiStatusTop() const;     // the status lines' first
  Rect wifiButton(int i) const;  // Scan, Other…, Forget
  Rect wifiRow(int i) const;     // a network's line in the list
  int wifiPanelBottom() const;
  bool wifiOn() const { return wifi_ && wifi_->enabled(); }
  std::string wifiStatus(int line) const;
  void drawWifi(Surface& s) const;
  Refresh tapWifi(int x, int y);
  Refresh openWifiDialog(WifiDialog d, const std::string& network);
  Rect wifiDialogRect() const;
  Rect wifiDialogField() const;
  Rect wifiDialogButton(int i) const;  // Join (or Next), Cancel
  Refresh tapWifiDialog(int x, int y);
  Refresh wifiDialogKey(const keyboard::Key& k);
  Refresh wifiDialogOk();
  Refresh closeWifiDialog();
  void drawWifiDialog(Surface& s) const;

  // --- The Browser (app_browser.cpp) ---
  BrowserData& browser() const;
  ReaderData& webPage() const;  // the page open: a ReaderData of its own
  Refresh openBrowser(const char* why);
  void saveBrowserState(const char* why);
  void leaveBrowser();
  // Its lists read from the card, once since it opened, when it is ready.
  void browserReadLists();
  bool browserWriteList(BrowserList l);
  Refresh browserTick();
  // Opens page `e` (its file in /pxos/web/) at its place, first in Recent.
  // `fresh`: the history starts again (from the lists); else the page open
  // goes on it, for Back.
  Refresh browserOpenPage(const web::ListEntry& e, bool fresh, const char* why);
  // The page open's place written into its entries.
  void browserKeepPlace();
  // Back: the page before, or the lists.
  Refresh browserBack();
  Refresh browserShowLists(const char* why);
  // Recent with `e` first; what falls out goes from the card, unless Saved
  // holds it or it is open.
  void browserPutRecent(const web::ListEntry& e);
  // A file gone from the card, unless a list still holds it.
  void browserDropFile(const std::string& name);
  Refresh browserFetch(const std::string& url, const char* why);
  Refresh browserCancel();
  // Link `n` of the page open, followed: a kept copy of its page opens at
  // once, else it is fetched.
  Refresh browserFollowLink(uint32_t n);
  // The page open is in Saved, or Bookmarks.
  bool browserSaved() const;
  bool browserBookmarked() const;
  // The page open put in Saved, or taken out.
  void browserSetSaved(bool saved);

  // A Browser item of its menus (Go to…, Save Page…): false for another.
  bool browserMenuItem(const char* name, Refresh& r);
  const char* const* browserListNames(int& count) const;
  void browserChooseList(int i);
  int browserRowsPerPage() const;
  int browserListTop() const;
  int browserPageCount() const;
  int browserCurrentPage() const;
  const char* browserTitle() const;
  Rect browserBackRect() const;
  Rect browserGoButton() const;
  // The fetch's status line, over the screen's foot, and its Cancel.
  Rect browserStatusRect() const;
  Rect browserCancelButton() const;
  Refresh tapBrowser(int x, int y);
  void drawBrowser(Surface& s) const;
  void drawBrowserTitle(Surface& s) const;
  // The alert for a fetch that failed: its headline and body.
  void browserFailed(const WebFetchEnd& e);
  // Go to…: the dialog, and its keyboard's keys.
  Refresh openWebAddress();
  Rect webAddressRect() const;
  Rect webAddressField() const;
  Rect webAddressButton(int i) const;  // Go, Cancel
  Refresh tapWebAddress(int x, int y);
  Refresh webAddressKey(const keyboard::Key& k);
  Refresh webAddressGo();
  Refresh closeWebAddress();
  void drawWebAddress(Surface& s) const;
  mutable std::unique_ptr<BrowserData> browser_;
  mutable std::unique_ptr<ReaderData> webRd_;
  int browserPrefs_ = -1, browserState_ = -1;
  bool webKbOpened_ = false;  // the Go to… dialog opened the keyboard (or Instapaper's token)
  // Instapaper's list (docs/instapaper.md): in the picker only with a
  // token kept; Refresh beside Go to… while it shows; an article's fetch;
  // an Instapaper fetch's failure in its own words.
  bool browserInstapaperOn() const;
  Rect browserRefreshButton() const;
  Refresh browserFetchInstapaper(bool article, const web::ListEntry& e, const char* why);
  // A fetch asked for, of any kind: the status line, Cancel, the end.
  Refresh browserAsk(BrowserFetch kind, const std::string& url, const char* why);
  void instapaperFailed(const WebFetchEnd& e);
  Refresh tapInstapaperUnavailable(int x, int y);

  // --- Instapaper (app_instapaper.cpp) ---
  Refresh openInstapaper();
  Rect instapaperRect() const;
  Rect instapaperButton(int i) const;  // Set Token…, Check, Clear, Done
  Refresh tapInstapaper(int x, int y);
  Refresh instapaperCheck(const char* why);
  void drawInstapaper(Surface& s) const;
  Refresh openInstapaperToken();
  Rect instapaperTokenRect() const;
  Rect instapaperTokenField() const;
  Rect instapaperTokenButton(int i) const;  // Save, Cancel
  Refresh tapInstapaperToken(int x, int y);
  Refresh instapaperTokenKey(const keyboard::Key& k);
  Refresh instapaperTokenSave();
  // Back to the Instapaper dialog, the field wiped and its keyboard closed.
  Refresh closeInstapaperToken();
  void drawInstapaperToken(Surface& s) const;
  // The token's field overwritten and emptied: on every way its dialog
  // closes (Home, a sleep, an overlay closed).
  void wipeInstapaperField();
  InstapaperData instapaper_;
  web::InstapaperAccount* instapaperAccount_ = nullptr;
  web::TokenFile* instapaperFile_ = nullptr;

  // The Reader.
  book::Books* books_ = nullptr;
  CoverWork coverWork_;
  uint32_t coversQueuedMs_ = 0;  // when the page's first cover was handed out, for the log
  uint32_t picturesQueuedMs_ = 0;  // when the page's first picture in the text was handed out
  uint32_t picturesPage_ = 0;      // which page that was: its chapter and number
  web::Pages* webPages_ = nullptr;
  store::Files* readerFiles_ = nullptr;
  void (*heapProbe_)(const char* when) = nullptr;
  mutable std::unique_ptr<ReaderData> rd_;  // made at its first use
  // The picture view: the chapter's picture shown (-1: none), at the whole
  // screen's size in 1 bit and 2 (empty when there was no memory for it),
  // and whether the glue has had its gray pass.
  int readerPicture_ = -1;
  picture::Bitmap readerPictureMono_, readerPictureGray_;
  bool readerPictureGrayShown_ = false;
  ReaderView readerView_ = ReaderView::Library;
  int readerListPage_ = 0, readerContentsPage_ = 0;
  int readerPrefs_ = -1, readerState_ = -1;
  // Waiting for the card: to list the books, and to reopen the book last
  // read when readerReopen_ (at its place readerReopenPlace_).
  bool readerWaiting_ = false, readerReopen_ = false;
  const CardWords* readerCard_ = nullptr;  // what the library says while it waits
  // Full screen's bars shown over the page (fullScreen()), and the strip,
  // full screen or not.
  bool fullScreenBars_ = false;
  bool floatMore_ = false;  // the floating bar's More row is open
  // A drag on the book's line: the place it began at, and where each pixel
  // of the line is taken to. The ring: where reading was when the bars
  // showed, once a drag has left it.
  int lineSpine_ = 0;
  uint32_t lineOffset_ = 0;
  std::vector<int16_t> lineStops_;
  struct ReaderRing {
    bool on = false;
    int spine = 0;
    uint32_t offset = 0;
    uint64_t at = 0;
  };
  ReaderRing readerRing_;
  uint32_t readerReopenKey_ = 0, readerReopenPlace_ = 0;
  mutable char readerTitle_[64] = "";

  // Timer.
  Timer timer_;
  int timerState_ = -1;  // as-timer, in appPrefs_
  int timerField_ = 0;   // the field the spinners set: 0 minutes, 1 seconds
  bool timerDoneWaiting_ = false;  // the alert waits for the screen to be free
  bool blinking_ = false, blinkInverted_ = false;
  uint32_t blinkStartMs_ = 0;
  int blinks_ = 0;                 // the blinks so far, for the log
  mutable int timerShown_ = -1;    // the seconds Timer's screen last drew
};

}  // namespace ui
