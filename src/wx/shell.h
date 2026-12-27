// WxOS's shell (docs/wxos.md): Home's cards, four a page, the launcher, and the
// apps under the top bar, with their ellipsis menu. The first build has
// Memos' and Tasks' lists, read from the shared record store through
// ui::MemoBook and ui::TaskBook; any other app opens as a screen that says
// it is not built yet. A memo opens to read, and a tap on its text brings
// the keyboard up to type in it, saved as it is typed (docs/wxos.md, "A
// memo open", "Typing in a memo"); opening a task is not built.
//
// Input comes as a contact: press() when a finger comes down, release()
// when it lifts. What a contact does is decided at the lift, by ui/flick.h's
// classifyNav() with no short direction: a flick up, down, left or right
// of at least kFlickUpMinPx, or a tap where the finger came down. The pad
// below the screen is bottom(). Log lines start "wx: ".
//
// Every screen lays out in the screen inside the black border (Area,
// parts.h; docs/wxos.md, "Screen edges"), and a contact's place is taken
// in the area's coordinates, a contact on the border where the area meets
// it. The device's menu, opened by a tap on the status line, sets the
// frontlight, dark mode, the border and the sleep picture
// (src/picture/sleep_pictures.h). Pure C++.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "../store/categories.h"
#include "../store/collection.h"
#include "../ui/gfx.h"
#include "../ui/icons.h"
#include "../ui/memos.h"
#include "../ui/settings.h"
#include "../ui/tasks.h"
#include "../ui/text.h"
#include "dialog.h"
#include "keyboard.h"
#include "menu.h"
#include "parts.h"
#include "../picture/sleep_pictures.h"
#include "thumbnail.h"

namespace wx {

using picture::SleepPicture;

// What a card is in memory (docs/wxos.md, "Not known until tried"): the
// app and its place, as PxOS's saveAppState() keeps an app's place when it
// is left, and nothing more. Its picture is drawn again from these and the
// store whenever Home is drawn, so a card never shows what is no longer so.
struct Card {
  ui::AppId app;
  uint32_t filter = ui::kAllCategories;  // the category its list shows
  int page = 0;                          // the list's page
  // The memo open on it (docs/wxos.md, "A memo open"): the card's place
  // is the memo while it is open, so leaving to Home and coming back opens
  // it again. `memo` is its id, 0 for a new memo not saved yet; `memoTop`
  // the line of its text shown first.
  bool memoOpen = false;
  uint32_t memo = 0;
  int memoTop = 0;
};

class Shell {
 public:
  enum class Screen : uint8_t { Home, Launcher, App };
  using LogFn = void (*)(const char* line);

  // The collections null: in memory only. `clockSeconds` is the time at
  // `nowMs`, in seconds since 2000-01-01 (ui/clock.h).
  Shell(uint32_t nowMs, int64_t clockSeconds, LogFn log, store::Collection* memos = nullptr,
        store::Collection* tasks = nullptr, store::Collection* categories = nullptr);
  ~Shell();
  Shell(const Shell&) = delete;
  Shell& operator=(const Shell&) = delete;

  // A finger down at portrait (x, y), and its lift, last at (x, y) after
  // `heldMs`. True when the screen changed and wants drawing.
  bool press(int x, int y, uint32_t nowMs);
  bool release(int x, int y, uint32_t heldMs, uint32_t nowMs);
  // The pad below the screen: Home from an app; from Home the launcher
  // (proposed in the design, not decided); the launcher closed.
  bool bottom(uint32_t nowMs);
  // The time, read again (the clock chip): true when the minute shown changed.
  bool setClock(int64_t seconds, uint32_t nowMs);
  bool tick(uint32_t nowMs);
  bool setBattery(int percent);

  // The black border, each edge's width (ui/border.h): every screen lays
  // out again inside it. `why` for the log: "settings" at boot, "menu".
  void setBorder(const ui::Border& b, const char* why);
  const ui::Border& border() const { return border_; }
  const Area& area() const { return area_; }
  // True once after the device's menu chose a new border: the glue
  // stores it and draws the whole screen with a full refresh.
  bool takeBorderChosen() {
    const bool c = borderChosen_;
    borderChosen_ = false;
    return c;
  }

  // The frontlight (docs/wxos.md, "Light"): PxOS's, the same three
  // settings in PxOS's settings record (ui/settings.h's lightOn,
  // lightBrightness and lightWarmth, steps 0 to 4). setLight() takes what
  // the glue read; toggleLight() is the power button's 2 s hold, true when
  // the screen shows the change (the device's menu is open). The glue
  // stores and sets the light after takeLightChosen().
  struct Light {
    bool on = false;
    uint8_t brightness = ui::kDefaultLightStep;
    uint8_t warmth = ui::kDefaultLightStep;
    bool operator==(const Light& o) const { return on == o.on && brightness == o.brightness && warmth == o.warmth; }
  };
  void setLight(const Light& l, const char* why);
  const Light& light() const { return light_; }
  bool toggleLight(const char* why);
  bool takeLightChosen() {
    const bool c = lightChosen_;
    lightChosen_ = false;
    return c;
  }

  // Dark mode (docs/wxos.md, "Dark mode"): PxOS's Appearance, in PxOS's
  // settings record. Every screen but the sleep picture draws light on
  // black, the status line still black. The glue stores it and draws the
  // whole screen with a full refresh after takeAppearanceChosen().
  void setAppearance(ui::Appearance a, const char* why);
  ui::Appearance appearance() const { return appearance_; }
  bool dark() const { return appearance_ == ui::Appearance::Dark; }
  bool takeAppearanceChosen() {
    const bool c = appearanceChosen_;
    appearanceChosen_ = false;
    return c;
  }

  // The power button's sleep (docs/wxos.md, "Sleep"). sleep() closes the
  // menu and picks the sleep picture, and draw() then draws that picture
  // in place of the screen; wake() puts that screen back as it was. The
  // glue sleeps the device.
  // `lowBattery` the battery's percent when the battery's sleep sleeps
  // it: the sleep screen then says so in the dialog box (docs/wxos.md,
  // "The low battery"); -1 for any other sleep.
  void sleep(int lowBattery = -1);
  void wake();
  bool asleep() const { return asleep_; }

  // The sleep picture: kShuffle, a different one each sleep, or a picture's
  // key (src/picture/sleep_pictures.h). setSleepPicture() takes what the glue stored;
  // a key this build does not have is Shuffle. `why` for the log.
  static constexpr const char* kShuffle = "shuffle";
  void setSleepPicture(const std::string& choice, const char* why);
  const std::string& sleepPictureChoice() const { return sleepChoice_; }
  // Where Shuffle starts: the glue seeds it at boot, a test with a fixed
  // number.
  void setShuffleSeed(uint32_t seed) { shuffle_ = seed ? seed : 1; }
  // The picture the last sleep() picked, null before the first.
  const SleepPicture* sleepPicture() const { return sleepShown_; }
  // True once after the device's menu chose a sleep picture: the glue
  // stores the choice.
  bool takeSleepPictureChosen() {
    const bool c = sleepPictureChosen_;
    sleepPictureChosen_ = false;
    return c;
  }

  void draw(ui::Surface& s, uint32_t nowMs) const;

  // The dialog box (docs/wxos.md, "Dialogs"): one at a time, over every
  // screen; it takes every contact until one of its buttons is tapped.
  bool openDialog(Dialog d);
  const DialogBox& dialog() const { return dialog_; }
  // The battery at power::kLowBatteryPercent or less (the glue's
  // power::BatteryWatch said so): the alert, now, or once a menu or
  // dialog has closed or the device has woken. True when it opened now.
  bool lowBattery(int percent);

  // Opens app `id` as the card in front: its card, or a new one after the
  // card in front.
  // Opens app `id`: its card, or a new one, first on Home (newest first).
  bool openApp(ui::AppId id, const char* from);
  bool goHome(const char* why);
  bool openLauncher(const char* from);
  // The device's menu (docs/wxos.md, "The top bar"), as a tap on the
  // status line opens it. `nowMs` for its date.
  void openDeviceMenu(uint32_t nowMs);

  // What the tests and the simulator's scenarios look at.
  Screen screen() const { return screen_; }
  const std::vector<Card>& cards() const { return cards_; }
  int front() const { return front_; }
  const Menu& menu() const { return menu_; }
  int pages() const;
  void setCardWay(CardWay w) { cardWay_ = w; }
  CardWay cardWay() const { return cardWay_; }
  ui::MemoBook& memos() { return memos_; }
  const ui::MemoBook& memos() const { return memos_; }
  ui::TaskBook& tasks() { return tasks_; }
  store::Categories& categories() { return cats_; }
  // Home (docs/wxos.md, "The three places"): the cards in places, four a
  // page in two rows of two, newest opened first. A place is kept when its
  // card closes, empty, until Home is left for an app; then the places are
  // laid out again from the cards. homeCard(): the card at place `p` of
  // the page shown (0 to 3, left to right, top to bottom), -1 for none.
  static constexpr int kCardsPerPage = 4;
  int homePage() const { return homePage_; }
  int homePages() const;
  int homeCard(int place) const;
  // Where things are in the area (area()), for a test or a scenario to
  // tap; on the screen with no border.
  ui::Rect cardRect(int place) const;      // {24, 52, 208, 300}, {248, 52, ...}, {24, 390, ...}
  ui::Rect closeBoxTap(int place) const;   // 48 px square on the card's upper right corner
  ui::Rect favouriteRect(int i) const;   // y 716
  ui::Rect launcherMark() const;         // {404, 716, 40, 56}
  ui::Rect launcherCell(int i) const;
  ui::Rect launcherClose() const;        // {416, 140, 48, 48}
  // The launcher's search (docs/wxos.md, "Search"): its field, a tap on
  // which brings the keyboard up; the query typed; the apps that match,
  // as rows of icon and name under the field, paged when they do not fit.
  ui::Rect searchField() const;          // {16, 140, 388, 48}
  ui::Rect searchRow(int i) const;       // the page's row i, 64 px from y 196
  int searchRowsPerPage() const;         // 5 with the keyboard up, 7 without
  const std::string& query() const { return query_; }
  const std::vector<ui::AppId>& matches() const { return matches_; }
  int searchPage() const { return searchPage_; }
  bool keyboardUp() const { return keyboardUp_; }
  const Keyboard& keyboard() const { return keyboard_; }

  // Typing in a memo (docs/wxos.md, "Typing in a memo"). The text typed is
  // kept in memory and saved to the store once typing has paused for
  // kSavePauseMs, or once kSaveCeilingMs have passed since the first change
  // not saved, and always when the memo is left (back, Home, its card
  // closed), before a sleep, and when the glue asks (saveMemo()). Only a
  // change is written; an empty memo is not saved, and one left empty is
  // deleted when it is closed.
  static constexpr uint32_t kSavePauseMs = 2000;
  static constexpr uint32_t kSaveCeilingMs = 30000;
  // The glue's millisecond clock, to time each save for the log.
  void setMsClock(uint32_t (*ms)()) { msClock_ = ms; }
  // Every loop, with nothing drawing and no finger down: saves the open
  // memo when its pause or its ceiling has passed. True when it saved.
  bool saveIfDue(uint32_t nowMs);
  // Saves the open memo now if it changed; `why` for the log. True when it
  // saved.
  bool saveMemo(const char* why);
  // The open memo's text as typed, its cursor (a byte offset), and whether
  // it holds a change not saved yet.
  bool memoIsOpen() const { return draft_.open; }
  const std::string& memoText() const { return draft_.text; }
  int cursor() const { return draft_.cursor; }
  bool memoUnsaved() const { return draft_.open && draft_.text != draft_.saved; }
  // The open memo's text lines shown: 17 with no border, 10 with the
  // keyboard up; line `row`'s top, from y 112, 40 px apart.
  int memoRows() const;
  static constexpr int memoLineTop(int row) { return Area::kTextTop + row * Area::kTextPitch; }
  // The apps whose name or whole name holds `query`, any case, A to Z;
  // none for an empty query.
  static std::vector<ui::AppId> appsMatching(const std::string& query);
  int homeRuleY() const;                 // 700: the rule over the favourites
  static constexpr int kSheetTop = 120;

  // The launcher's apps, A to Z, and the favourites under the card row.
  static const std::vector<ui::AppId>& launcherApps();
  static const std::vector<ui::AppId>& favourites();

 private:
  enum class Gesture : uint8_t { Tap, Up, Down, Left, Right, None };
  void log(const char* fmt, ...) const;
  void logShown(const char* why) const;
  std::string timeText(uint32_t nowMs) const;
  int64_t clockAt(uint32_t nowMs) const;
  int32_t today(uint32_t nowMs) const;

  Card& card() { return cards_[static_cast<size_t>(front_)]; }
  const Card& card() const { return cards_[static_cast<size_t>(front_)]; }
  bool listApp(ui::AppId id) const { return id == ui::AppId::Memos || id == ui::AppId::Tasks; }
  int categoryApp(ui::AppId id) const;  // its index in cats_, -1 for none
  std::string filterName(const Card& c) const;
  int rowCount(const Card& c, uint32_t nowMs) const;
  int pagesOf(const Card& c, uint32_t nowMs) const;
  void applyFilter(const Card& c) const;

  bool onHome(Gesture g, int x, int y);
  void layOutHome();
  int cardOf(ui::AppId id) const;  // its index in cards_, -1 for none
  bool closeCard(int place);
  bool onLauncher(Gesture g, int x, int y);
  bool onGesture(Gesture g, uint32_t nowMs);
  bool onBottom();
  bool onDialog(Gesture g, int x, int y);
  bool showPendingAlert();
  bool onKeyboard(int x, int y);
  void setQuery(std::string q);
  void endSearch();
  void drawSearch(ui::Surface& s) const;
  bool onApp(Gesture g, int x, int y);
  bool onMemo(Gesture g, int x, int y);
  bool openMemo(int row);
  bool newMemo(const char* from);
  bool closeMemo(const char* why);
  // Leaving the memo's screen (Home, the launcher, another app): the memo
  // saved, the keyboard down. The memo stays the card's place.
  void leaveMemo(const char* why);
  // Saves the open memo if it changed. `close`: it is being closed, so a
  // memo left empty is deleted (or, new, never stored).
  bool commitMemo(const char* why, bool close);
  bool deleteMemo();
  bool onMemoKeyboard(int x, int y);
  void memoLines(std::vector<ui::TextLine>& lines) const;
  int editRows() const;
  void keepCursorInView();
  void openMemoMenu();
  bool onMenu(int x, int y);
  void openMenu();
  void openLayer(int row);
  void openEdgesLayer();
  void openEdgeLayer(int edge);
  void openSleepPictureLayer();
  void openLightLayer();
  void openLightStepLayer(bool warmth);
  void showLightValues();
  void logLight(const char* why) const;
  std::string sleepChoiceName() const;
  const SleepPicture* pickSleepPicture();
  bool choose(int layer, int row);
  bool chooseDevice(int layer, int kind, int row);
  std::vector<MenuItem> deviceMenuItems(uint32_t nowMs) const;

  // Drawing. drawApp() draws an app's whole screen at full size: what a
  // card shows, made smaller, in the Scaled and Dithered ways.
  void drawHome(ui::Surface& s, uint32_t nowMs) const;
  void drawLauncher(ui::Surface& s) const;
  void drawScreen(ui::Surface& s, uint32_t nowMs) const;
  void drawFavourites(ui::Surface& s) const;
  void drawApp(ui::Surface& s, const Card& c, uint32_t nowMs) const;
  void drawList(ui::Surface& s, const Card& c, uint32_t nowMs) const;
  void drawMemo(ui::Surface& s, const Card& c) const;
  void drawCard(ui::Surface& s, const Card& c, const ui::Rect& r, uint32_t nowMs) const;
  void drawCardSmall(ui::Surface& s, const Card& c, const ui::Rect& r, uint32_t nowMs) const;
  int cardStripBottom(const ui::Rect& r) const;

  LogFn log_;
  int64_t clockBase_;
  uint32_t clockBaseMs_;
  int battery_ = -1;
  std::string shownTime_;

  store::Collection* memosStore_;
  store::Collection* tasksStore_;
  mutable ui::MemoBook memos_;
  mutable ui::TaskBook tasks_;
  store::Categories cats_;
  int catMemos_ = -1, catTasks_ = -1;

  Screen screen_ = Screen::Home;
  bool asleep_ = false;
  std::vector<Card> cards_;
  int front_ = -1;
  // Home's places: the AppId of the card at each, -1 for an empty place.
  std::vector<int> places_;
  int homePage_ = 0;
  Menu menu_;
  // What each layer is: 0 the app's menu, 1 Category, 2 Sort by, 3 the
  // device's menu, 4 Screen edges, 5 one edge's widths, 6 Sleep picture,
  // 7 Light, 8 Brightness, 9 Warmth, 10 an open memo's menu.
  int menuLayerKind_[Menu::kMaxLayers] = {};
  int edgeLayer_ = 0;  // the edge the widths layer is for (ui::Edge)
  CardWay cardWay_ = CardWay::Drawn;

  ui::Border border_ = ui::Border::all(0);
  Area area_;
  bool borderChosen_ = false;

  Light light_;
  bool lightChosen_ = false;
  ui::Appearance appearance_ = ui::Appearance::Light;
  bool appearanceChosen_ = false;

  std::string sleepChoice_ = kShuffle;
  const SleepPicture* sleepShown_ = nullptr;
  mutable bool sleepFailLogged_ = false;  // its draw failed, and the log said so
  uint32_t shuffle_ = 1;
  bool sleepPictureChosen_ = false;

  // The launcher's search: the keyboard up or not, the query and its
  // matches, and the page of them shown. Cleared whenever the launcher
  // opens or closes.
  Keyboard keyboard_;
  bool keyboardUp_ = false;
  std::string query_;
  std::vector<ui::AppId> matches_;
  int searchPage_ = 0;

  // The memo open on the Memos card, as typed (one at most: one Memos
  // card). `saved` is its text as the store holds it.
  struct Draft {
    bool open = false;
    uint32_t id = 0;  // 0: new, not stored yet
    uint32_t category = store::kUnfiled;
    std::string text, saved;
    int cursor = 0;
    uint32_t changedAt = 0;     // the last keystroke that changed it
    uint32_t unsavedSince = 0;  // the first change since it was last saved
    bool counting = false;      // unsavedSince is set: a change since the last save
    bool failed = false;        // the last save did not reach flash, and nothing changed since
  };
  Draft draft_;
  uint32_t (*msClock_)() = nullptr;
  uint32_t nowMs_ = 0;  // the last contact's lift

  DialogBox dialog_;
  int pendingLowBattery_ = -1;  // the alert waiting, its percent
  int sleepBattery_ = -1;       // asleep for the battery: its percent

  bool down_ = false;
  int downX_ = 0, downY_ = 0;
};

const char* screenName(Shell::Screen s);  // "home", "launcher", "app"

}  // namespace wx
