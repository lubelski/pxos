#include "shell.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

#include "../ui/border.h"
#include "../ui/clock.h"
#include "../ui/dark.h"
#include "../ui/flick.h"
#include "../ui/text.h"
#include "../ui/text_fit.h"
#include "parts.h"
#include "type.h"

namespace wx {

using ui::AppId;
using ui::kBlack;
using ui::kWhite;
using ui::Rect;
using ui::Surface;

namespace {

enum LayerKind : int {
  kAppMenu = 0,
  kCategoryLayer = 1,
  kSortLayer = 2,
  kDeviceMenu = 3,
  kEdgesLayer = 4,
  kEdgeLayer = 5,
  kSleepPictureLayer = 6,
  kLightLayer = 7,
  kBrightnessLayer = 8,
  kWarmthLayer = 9,
  kMemoMenu = 10,
};

// The device's menu's rows, top to bottom, and the Light layer's.
enum DeviceRow : int { kDateRow = 0, kLightRow, kDarkRow, kEdgesRow, kSleepPictureRow };
enum LightRow : int { kLightOnRow = 0, kBrightnessRow, kWarmthRow };

// Home's cards, two rows of two: 24 px in from the area's sides, 16 px
// apart across, the top row 52 px down (clear of the status line by half a
// close box and 8 px), the rows 38 px apart (a lower card's close box
// clears the card above by 24 px) and the lower row 10 px above the
// favourites' rule. With no border, 208 x 300 at x 24 and 248, y 52 and 390.
constexpr int kCardSide = 24, kCardGapX = 16, kCardTop = 52, kCardGapY = 38, kCardFoot = 10;
constexpr int kCardBorder = 2;
constexpr int kCloseBoxTap = 48;
constexpr int kCardStripH = 32;  // a card's title strip, its 2 px rule under it

// The device's menu: a popover 376 px wide, so "Sleep picture" clears its
// longest value ("Sudden Shower"), centred under the time, its caret's tip
// on the status line's rule, clear of the time and the battery.
constexpr int kDeviceMenuW = 376;
constexpr int kDeviceCaretTipY = geo::kStatusH;
// The edges as the device's menu lists them, top to right (ui::Edge's order).
const char* const kEdgeNames[ui::kEdgeCount] = {"Top", "Bottom", "Left", "Right"};

const char* const kMemoSortNames[] = {"Created", "Title", "Last edited"};

}  // namespace

const char* screenName(Shell::Screen s) {
  return s == Shell::Screen::Home ? "home" : s == Shell::Screen::Launcher ? "launcher" : "app";
}

const std::vector<AppId>& Shell::launcherApps() {
  // PxOS's apps but the Browser, which needs PxOS's page view and its
  // fetches (docs/browser.md).
  static const std::vector<AppId> apps = [] {
    std::vector<AppId> a;
    for (const AppId id : ui::kApps)
      if (id != AppId::Browser) a.push_back(id);
    return a;
  }();
  return apps;
}

const std::vector<AppId>& Shell::favourites() {
  static const std::vector<AppId> f = {AppId::Memos, AppId::Tasks, AppId::Datebook, AppId::Reader};
  return f;
}

Rect Shell::cardRect(int place) const {
  const int w = (area_.w - 2 * kCardSide - kCardGapX) / 2;
  const int h = (homeRuleY() - kCardFoot - kCardTop - kCardGapY) / 2;
  return {kCardSide + place % 2 * (w + kCardGapX), kCardTop + place / 2 * (h + kCardGapY), w, h};
}

Rect Shell::closeBoxTap(int place) const {
  const Rect r = cardRect(place);
  return {r.right() - kCloseBoxTap / 2, r.y - kCloseBoxTap / 2, kCloseBoxTap, kCloseBoxTap};
}

int Shell::homePages() const {
  return std::max(1, (static_cast<int>(places_.size()) + kCardsPerPage - 1) / kCardsPerPage);
}

int Shell::homeCard(int place) const {
  const size_t at = static_cast<size_t>(homePage_ * kCardsPerPage + place);
  return at < places_.size() && places_[at] >= 0 ? cardOf(static_cast<AppId>(places_[at])) : -1;
}

int Shell::cardOf(AppId id) const {
  for (size_t i = 0; i < cards_.size(); ++i)
    if (cards_[i].app == id) return static_cast<int>(i);
  return -1;
}

// Home is laid out again from the cards, newest first, on the page that
// holds the card last in front.
void Shell::layOutHome() {
  places_.clear();
  for (const Card& c : cards_) places_.push_back(static_cast<int>(c.app));
  homePage_ = front_ >= 0 ? front_ / kCardsPerPage : 0;
}

// The favourites bar along the area's foot, under a rule 100 px up: the
// favourites from the left, the launcher's mark at the right.
int Shell::homeRuleY() const { return area_.h - 100; }
Rect Shell::favouriteRect(int i) const { return {36 + i * 88, area_.h - 84, 56, 56}; }
Rect Shell::launcherMark() const { return {area_.w - 76, area_.h - 84, 40, 56}; }

Rect Shell::launcherCell(int i) const {
  // Four across, a quarter of the area each (120 px); the icon 64 px
  // square, its label under it.
  const int w = area_.w / 4;
  return {i % 4 * w, kSheetTop + 96 + i / 4 * 118 - 6, w, 96};
}

Rect Shell::launcherClose() const { return {area_.w - 64, kSheetTop + 20, 48, 48}; }

// --- The launcher's search -------------------------------------------------

namespace {
// The matches' rows: 64 px from 8 px under the field, each the app's 60 px
// icon and its whole name in Main, a rule under it. A query holds at most
// 24 characters.
constexpr int kSearchTop = Shell::kSheetTop + 76;
constexpr int kSearchRowH = 64;
constexpr size_t kQueryMax = 24;

std::string lowered(const std::string& s) {
  std::string o = s;
  for (char& c : o)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  return o;
}
}  // namespace

Rect Shell::searchField() const {
  const Rect x = launcherClose();
  return {16, kSheetTop + 20, x.x - 12 - 16, 48};
}

int Shell::searchRowsPerPage() const {
  const int bottom = keyboardUp_ ? keyboard_.top() : homeRuleY();
  return std::max(1, (bottom - kSearchTop) / kSearchRowH);
}

Rect Shell::searchRow(int i) const { return {0, kSearchTop + i * kSearchRowH, area_.textRight(), kSearchRowH}; }

std::vector<AppId> Shell::appsMatching(const std::string& query) {
  // Spaces at either end do not count.
  const size_t a = query.find_first_not_of(' ');
  if (a == std::string::npos) return {};
  const std::string q = lowered(query.substr(a, query.find_last_not_of(' ') - a + 1));
  std::vector<AppId> out;
  for (AppId id : launcherApps())
    if (lowered(ui::appName(id)).find(q) != std::string::npos || lowered(ui::appTitle(id)).find(q) != std::string::npos)
      out.push_back(id);
  return out;
}

void Shell::setQuery(std::string q) {
  query_ = std::move(q);
  matches_ = appsMatching(query_);
  searchPage_ = 0;
  log("wx: search query=\"%s\" matches=%d", query_.c_str(), static_cast<int>(matches_.size()));
}

// The launcher opened or closed: no query, the keyboard down, as it comes up.
void Shell::endSearch() {
  if (keyboardUp_ || !query_.empty()) log("wx: search end query=\"%s\"", query_.c_str());
  keyboardUp_ = false;
  query_.clear();
  matches_.clear();
  searchPage_ = 0;
  keyboard_.reset();
}

bool Shell::onKeyboard(int x, int y) {
  const Keyboard::Result r = keyboard_.tap(x, y);
  switch (r.did) {
    case Keyboard::Did::Typed:
      if (query_.size() >= kQueryMax) return false;
      setQuery(query_ + r.ch);
      logShown("typed");
      return true;
    case Keyboard::Did::Delete: {
      if (query_.empty()) return false;
      std::string q = query_;
      q.pop_back();
      setQuery(q);
      logShown("typed");
      return true;
    }
    case Keyboard::Did::Return:
      // The first match opens; with none, nothing.
      log("wx: kb key=return matches=%d", static_cast<int>(matches_.size()));
      if (matches_.empty()) return false;
      return openApp(matches_.front(), "search");
    case Keyboard::Did::Hide:
      keyboardUp_ = false;
      log("wx: keyboard down why=hide");
      logShown("keyboard");
      return true;
    case Keyboard::Did::Changed:
      log("wx: kb layout=%s", ui::keyboard::layoutName(keyboard_.layout(), keyboard_.shift()));
      logShown("keyboard");
      return true;
    case Keyboard::Did::Nothing:
      break;
  }
  return false;
}

Shell::Shell(uint32_t nowMs, int64_t clockSeconds, LogFn log, store::Collection* memos, store::Collection* tasks,
             store::Collection* categories)
    : log_(log),
      clockBase_(clockSeconds),
      clockBaseMs_(nowMs),
      memosStore_(memos),
      tasksStore_(tasks),
      memos_(memos, nullptr, log),
      tasks_(tasks),
      cats_(categories, log) {
  // The same apps in the same order as PxOS registers them (ui/app.cpp),
  // so both shells read and write one categories record each.
  catMemos_ = cats_.add("memos");
  catTasks_ = cats_.add("tasks");
  cats_.load();
  if (memos) memos->setCardForm(cats_.form(catMemos_));
  if (tasks) tasks->setCardForm(cats_.form(catTasks_));
  const ui::MemoBook::LoadReport m = memos_.load();
  const ui::TaskBook::LoadReport t = tasks_.load();
  this->log("wx: boot memos=%d seeded=%d tasks=%d store=%s", m.loaded, m.seeded ? 1 : 0, t.loaded,
            memos ? (m.storeOk ? "ok" : "unavailable") : "memory");
  shownTime_ = timeText(nowMs);
}

Shell::~Shell() {
  if (memosStore_ && memosStore_->cardForm() == cats_.form(catMemos_)) memosStore_->setCardForm(nullptr);
  if (tasksStore_ && tasksStore_->cardForm() == cats_.form(catTasks_)) tasksStore_->setCardForm(nullptr);
}

void Shell::log(const char* fmt, ...) const {
  if (!log_) return;
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

void Shell::logShown(const char* why) const {
  log("wx: shown screen=%s app=%s cards=%d front=%d page=%d menu=%d why=%s", screenName(screen_),
      front_ >= 0 ? ui::appKey(card().app) : "none", static_cast<int>(cards_.size()), front_ + 1,
      front_ >= 0 ? card().page + 1 : 0, menu_.depth(), why);
}

// --- Time ------------------------------------------------------------------

int64_t Shell::clockAt(uint32_t nowMs) const { return clockBase_ + static_cast<int64_t>(nowMs - clockBaseMs_) / 1000; }

std::string Shell::timeText(uint32_t nowMs) const {
  char t[16];
  ui::formatShortTime(ui::fromSeconds(clockAt(nowMs)), ui::TimeFormat::TwelveHour, t, sizeof(t));
  return t;
}

int32_t Shell::today(uint32_t nowMs) const { return static_cast<int32_t>(clockAt(nowMs) / 86400); }

bool Shell::setClock(int64_t seconds, uint32_t nowMs) {
  clockBase_ = seconds;
  clockBaseMs_ = nowMs;
  return tick(nowMs);
}

bool Shell::tick(uint32_t nowMs) {
  const std::string t = timeText(nowMs);
  if (t == shownTime_) return false;
  shownTime_ = t;
  return true;
}

bool Shell::setBattery(int percent) {
  if (percent == battery_) return false;
  battery_ = percent;
  return true;
}

// --- The black border ------------------------------------------------------

void Shell::setBorder(const ui::Border& b, const char* why) {
  const int rowsBefore = area_.rowsPerPage();
  border_ = b;
  const Rect r = ui::borderedScreenRect(ui::Orientation::Upright, b);
  area_.x = r.x;
  area_.y = r.y;
  area_.w = r.w;
  area_.h = r.h;
  menu_.setBounds(area_.w, area_.h);
  keyboard_.layOut(area_.w, area_.h);
  if (dialog_.isOpen()) dialog_.open(dialog_.dialog(), area_.w, area_.h);
  // Each list keeps its first row on screen when a page holds more or
  // fewer rows, as PxOS's lists do.
  const int rows = area_.rowsPerPage();
  if (rows != rowsBefore)
    for (Card& c : cards_) c.page = c.page * rowsBefore / rows;
  log("wx: black_border top=%d bottom=%d left=%d right=%d area=%d,%d,%dx%d rows=%d why=%s", b.width(ui::Edge::Top),
      b.width(ui::Edge::Bottom), b.width(ui::Edge::Left), b.width(ui::Edge::Right), area_.x, area_.y, area_.w, area_.h,
      rows, why);
}

// --- The frontlight and dark mode -------------------------------------------

namespace {
const char* onOff(bool on) { return on ? "On" : "Off"; }
}  // namespace

void Shell::logLight(const char* why) const {
  log("wx: light set on=%d brightness=%s warmth=%s why=%s", light_.on ? 1 : 0, ui::lightBrightnessName(light_.brightness),
      ui::lightWarmthName(light_.warmth), why);
}

void Shell::setLight(const Light& l, const char* why) {
  light_ = l;
  light_.brightness = static_cast<uint8_t>(std::min<int>(l.brightness, ui::kLightSteps - 1));
  light_.warmth = static_cast<uint8_t>(std::min<int>(l.warmth, ui::kLightSteps - 1));
  logLight(why);
}

// The menu's rows that show the light, set again in place: the device's
// menu's Light row and the Light layer's toggle, where they are open.
void Shell::showLightValues() {
  for (int i = 0; i < menu_.depth(); ++i) {
    if (menuLayerKind_[i] == kDeviceMenu) menu_.setValue(i, kLightRow, onOff(light_.on));
    if (menuLayerKind_[i] == kLightLayer) menu_.setValue(i, kLightOnRow, onOff(light_.on));
  }
}

bool Shell::toggleLight(const char* why) {
  light_.on = !light_.on;
  lightChosen_ = true;
  logLight(why);
  if (asleep_ || !menu_.open() || menuLayerKind_[0] != kDeviceMenu) return false;
  showLightValues();
  return true;
}

void Shell::setAppearance(ui::Appearance a, const char* why) {
  appearance_ = a;
  log("wx: appearance %s why=%s", dark() ? "dark" : "light", why);
}

// --- Apps and their lists --------------------------------------------------

int Shell::categoryApp(AppId id) const {
  return id == AppId::Memos ? catMemos_ : id == AppId::Tasks ? catTasks_ : -1;
}

std::string Shell::filterName(const Card& c) const {
  if (c.filter == ui::kAllCategories) return "";
  if (c.filter == store::kUnfiled) return store::kUnfiledName;
  const int app = categoryApp(c.app);
  return app < 0 ? "" : cats_.list(app).nameOf(c.filter);
}

void Shell::applyFilter(const Card& c) const {
  if (c.app == AppId::Memos) memos_.setFilter(c.filter);
}

namespace {
ui::TaskListOptions taskOptions(const Card& c, int32_t today) {
  ui::TaskListOptions o;
  o.today = today;
  o.category = c.filter;
  return o;
}
}  // namespace

int Shell::rowCount(const Card& c, uint32_t nowMs) const {
  if (c.app == AppId::Memos) {
    applyFilter(c);
    return memos_.count();
  }
  if (c.app == AppId::Tasks)
    return static_cast<int>(ui::buildTaskList(tasks_.all(), nullptr, taskOptions(c, today(nowMs))).size());
  return 0;
}

int Shell::pagesOf(const Card& c, uint32_t nowMs) const {
  const int rows = area_.rowsPerPage();
  return std::max(1, (rowCount(c, nowMs) + rows - 1) / rows);
}

int Shell::pages() const { return front_ >= 0 ? pagesOf(card(), clockBaseMs_) : 0; }

bool Shell::openApp(AppId id, const char* from) {
  menu_.close();
  leaveMemo("app");
  endSearch();
  // A new card goes first; a card already open keeps its place.
  int at = cardOf(id);
  if (at < 0) {
    at = 0;
    cards_.insert(cards_.begin(), Card{id});
  }
  front_ = at;
  screen_ = Screen::App;
  log("wx: open app=%s from=%s", ui::appKey(id), from);
  logShown("open");
  return true;
}

bool Shell::goHome(const char* why) {
  menu_.close();
  leaveMemo("home");
  endSearch();
  if (screen_ == Screen::App) layOutHome();
  screen_ = Screen::Home;
  logShown(why);
  return true;
}

bool Shell::openLauncher(const char* from) {
  menu_.close();
  leaveMemo("launcher");
  endSearch();
  screen_ = Screen::Launcher;
  log("wx: launcher open from=%s", from);
  logShown("launcher");
  return true;
}

// --- Dialogs and the low battery's alert ------------------------------------

bool Shell::openDialog(Dialog d) {
  log("wx: dialog open key=%s title=\"%s\"", d.key.c_str(), d.title.c_str());
  dialog_.open(std::move(d), area_.w, area_.h);
  logShown("dialog");
  return true;
}

bool Shell::onDialog(Gesture g, int x, int y) {
  const int b = g == Gesture::Tap ? dialog_.buttonAt(x, y) : -1;
  if (b < 0) return false;
  const std::string key = dialog_.dialog().key, button = dialog_.dialog().buttons[static_cast<size_t>(b)];
  log("wx: dialog closed key=%s button=\"%s\"", key.c_str(), button.c_str());
  dialog_.close();
  if (key == "delete_memo" && button == "Delete") return deleteMemo();
  logShown("dialog_closed");
  return true;
}

namespace {
Dialog lowBatteryAlert(int percent) {
  char msg[64];
  std::snprintf(msg, sizeof(msg), "%d%% left. Plug in soon.", percent);
  return {"Battery low", msg, {"OK"}, "low_battery"};
}
}  // namespace

bool Shell::lowBattery(int percent) {
  // It waits for a menu or another dialog to close, and for a wake.
  if (asleep_ || menu_.open() || dialog_.isOpen()) {
    log("wx: alert waits key=low_battery percent=%d", percent);
    pendingLowBattery_ = percent;
    return false;
  }
  return openDialog(lowBatteryAlert(percent));
}

bool Shell::showPendingAlert() {
  if (pendingLowBattery_ < 0 || asleep_ || menu_.open() || dialog_.isOpen()) return false;
  const int p = pendingLowBattery_;
  pendingLowBattery_ = -1;
  return openDialog(lowBatteryAlert(p));
}

// --- Sleep -----------------------------------------------------------------

void Shell::sleep(int lowBattery) {
  // The memo open is saved first; the keyboard stays up with it, to be
  // there after the wake.
  saveMemo("sleep");
  // A menu closes; a dialog stays, waiting for its answer after the wake.
  menu_.close();
  asleep_ = true;
  sleepBattery_ = lowBattery;
  down_ = false;
  sleepShown_ = pickSleepPicture();
  sleepFailLogged_ = false;
  log("wx: sleep_picture shown=%s choice=%s", sleepShown_ ? sleepShown_->key() : "none", sleepChoice_.c_str());
  log("wx: shown screen=sleep from=%s app=%s", screenName(screen_), front_ >= 0 ? ui::appKey(card().app) : "none");
}

// The chosen picture; for Shuffle, one of the others at random, never the
// one the last sleep showed. Not kept across a deep sleep's boot.
const SleepPicture* Shell::pickSleepPicture() {
  if (const SleepPicture* p = picture::findSleepPicture(sleepChoice_.c_str())) return p;
  return picture::shuffledSleepPicture(shuffle_, sleepShown_);
}

void Shell::setSleepPicture(const std::string& choice, const char* why) {
  const bool known = choice == kShuffle || picture::findSleepPicture(choice.c_str());
  sleepChoice_ = known ? choice : kShuffle;
  log("wx: sleep_picture choice=%s why=%s%s", sleepChoice_.c_str(), why, known ? "" : " unknown=1");
}

std::string Shell::sleepChoiceName() const {
  const SleepPicture* p = picture::findSleepPicture(sleepChoice_.c_str());
  return p ? p->name() : "Shuffle";
}

void Shell::wake() {
  asleep_ = false;
  sleepBattery_ = -1;
  showPendingAlert();
  logShown("wake");
}

// --- Input -----------------------------------------------------------------

// A contact on the border is taken where the area meets it, so what is
// drawn along the area's edge keeps the border's pixels in its target.
static int intoArea(int v, int at, int len) { return std::clamp(v - at, 0, len - 1); }

bool Shell::press(int x, int y, uint32_t) {
  down_ = true;
  downX_ = intoArea(x, area_.x, area_.w);
  downY_ = intoArea(y, area_.y, area_.h);
  return false;
}

bool Shell::release(int x, int y, uint32_t heldMs, uint32_t nowMs) {
  if (!down_) return false;
  down_ = false;
  if (asleep_) return false;
  nowMs_ = nowMs;
  x = intoArea(x, area_.x, area_.w);
  y = intoArea(y, area_.y, area_.h);
  // Four ways and a tap, each way needing the same travel: content sits
  // in the middle of the glass, clear of the bottom edge that shortens a
  // flick down on PxOS's bar (flick.h).
  const ui::NavResult r = ui::classifyNav(downX_, downY_, x, y, heldMs, ui::NavMove::None);
  Gesture g = Gesture::None;
  switch (r.move) {
    case ui::NavMove::Go:
      g = Gesture::Tap;
      break;
    case ui::NavMove::Up:
      g = Gesture::Up;
      break;
    case ui::NavMove::Down:
      g = Gesture::Down;
      break;
    case ui::NavMove::Left:
      g = Gesture::Left;
      break;
    case ui::NavMove::Right:
      g = Gesture::Right;
      break;
    case ui::NavMove::None:
      break;
  }
  // On the keyboard, where it came down or lifted, a place is a key, so
  // it is left out, as the letter a key types is (`wx: kb key=*`).
  if (keyboardUp_ && (downY_ >= keyboard_.top() || y >= keyboard_.top())) {
    log("wx: contact kb=1 held_ms=%lu move=%s reason=%s", static_cast<unsigned long>(heldMs),
        ui::navMoveName(r.move), r.reason);
  } else {
    log("wx: contact from=%d,%d to=%d,%d held_ms=%lu move=%s reason=%s", downX_, downY_, x, y,
        static_cast<unsigned long>(heldMs), ui::navMoveName(r.move), r.reason);
  }
  if (g == Gesture::None) return false;
  const bool changed = onGesture(g, nowMs);
  // An alert that waited for a menu to close opens once it has.
  const bool alert = showPendingAlert();
  return changed || alert;
}

bool Shell::onGesture(Gesture g, uint32_t nowMs) {
  // A dialog takes every contact while it is open, and only a tap on one
  // of its buttons does anything: it waits for its answer.
  if (dialog_.isOpen()) return onDialog(g, downX_, downY_);
  // A menu takes every contact while it is open: a tap on it, or a tap
  // or a flick outside it, which closes it.
  if (menu_.open()) {
    if (g == Gesture::Tap) return onMenu(downX_, downY_);
    menu_.close();
    logShown("menu_closed");
    return true;
  }
  // A tap anywhere on the status line, its rule included, opens the
  // device's menu, on every screen.
  if (g == Gesture::Tap && downY_ < geo::kStatusH) {
    openDeviceMenu(nowMs);
    return true;
  }
  switch (screen_) {
    case Screen::Home:
      return onHome(g, downX_, downY_);
    case Screen::Launcher:
      return onLauncher(g, downX_, downY_);
    case Screen::App:
      return onApp(g, downX_, downY_);
  }
  return false;
}

bool Shell::bottom(uint32_t) {
  if (asleep_) return false;
  log("wx: input bottom screen=%s", screenName(screen_));
  // A dialog waits for its answer: the pad does nothing while it is open.
  if (dialog_.isOpen()) {
    log("wx: input ignored why=dialog key=%s", dialog_.dialog().key.c_str());
    return false;
  }
  const bool changed = onBottom();
  const bool alert = showPendingAlert();
  return changed || alert;
}

bool Shell::onBottom() {
  switch (screen_) {
    case Screen::App:
      return goHome("bottom");
    case Screen::Launcher:
      return goHome("launcher_closed");
    case Screen::Home:
      return openLauncher("bottom");
  }
  return false;
}

bool Shell::onHome(Gesture g, int x, int y) {
  // A flick up or down turns Home's page, as a list's; sideways nothing.
  if (g == Gesture::Up || g == Gesture::Down) {
    if (y >= homeRuleY()) return false;
    const int n = homePages();
    const int to = std::clamp(homePage_ + (g == Gesture::Up ? 1 : -1), 0, n - 1);
    log("wx: home page from=%d to=%d of=%d", homePage_ + 1, to + 1, n);
    if (to == homePage_) return false;
    homePage_ = to;
    logShown("home_page");
    return true;
  }
  if (g != Gesture::Tap) return false;
  // A close box takes a tap before the cards, its own card's or a
  // neighbour's under its reach.
  for (int p = 0; p < kCardsPerPage; ++p)
    if (homeCard(p) >= 0 && closeBoxTap(p).contains(x, y)) return closeCard(p);
  for (int p = 0; p < kCardsPerPage; ++p) {
    const int i = homeCard(p);
    if (i < 0 || !cardRect(p).contains(x, y)) continue;
    front_ = i;
    screen_ = Screen::App;
    log("wx: open app=%s from=card", ui::appKey(card().app));
    logShown("card");
    return true;
  }
  for (int i = 0; i < static_cast<int>(favourites().size()); ++i)
    if (favouriteRect(i).contains(x, y)) return openApp(favourites()[static_cast<size_t>(i)], "favourite");
  if (launcherMark().contains(x, y)) return openLauncher("mark");
  return false;
}

// Closes the card at `place`: the place stays, empty, until Home is left;
// empty places at the end go, and with them a page left empty.
bool Shell::closeCard(int place) {
  const int i = homeCard(place);
  if (i < 0) return false;
  Card& closing = cards_[static_cast<size_t>(i)];
  if (closing.memoOpen) {
    // Closing the card closes its memo: saved, or, left empty, thrown away.
    commitMemo("card_closed", true);
    log("wx: memo closed id=%lu why=card_closed", static_cast<unsigned long>(closing.memo));
    draft_ = Draft{};
  }
  log("wx: card closed app=%s place=%d", ui::appKey(cards_[static_cast<size_t>(i)].app), homePage_ * kCardsPerPage + place + 1);
  places_[static_cast<size_t>(homePage_ * kCardsPerPage + place)] = -1;
  cards_.erase(cards_.begin() + i);
  if (front_ > i || front_ >= static_cast<int>(cards_.size())) --front_;
  while (!places_.empty() && places_.back() < 0) places_.pop_back();
  homePage_ = std::min(homePage_, homePages() - 1);
  logShown("card_closed");
  return true;
}

bool Shell::onLauncher(Gesture g, int x, int y) {
  // The keyboard, while it is up, covers the favourites and takes every
  // tap on it.
  if (keyboardUp_ && y >= keyboard_.top()) return g == Gesture::Tap && onKeyboard(x, y);
  // The matches turn by a flick up or down when they fill more than a page.
  if ((g == Gesture::Up || g == Gesture::Down) && !query_.empty() && y >= kSearchTop) {
    const int per = searchRowsPerPage();
    const int n = std::max(1, (static_cast<int>(matches_.size()) + per - 1) / per);
    const int to = std::clamp(searchPage_ + (g == Gesture::Up ? 1 : -1), 0, n - 1);
    log("wx: search page from=%d to=%d of=%d", searchPage_ + 1, to + 1, n);
    if (to == searchPage_) return false;
    searchPage_ = to;
    logShown("search_page");
    return true;
  }
  if (g != Gesture::Tap) return false;
  if (y < kSheetTop) return goHome("launcher_closed");
  // The favourites bar stays in front of the sheet and works as on Home;
  // the launcher's mark, shown pressed, closes the launcher.
  if (!keyboardUp_ && y >= homeRuleY()) {
    for (int i = 0; i < static_cast<int>(favourites().size()); ++i)
      if (favouriteRect(i).contains(x, y)) return openApp(favourites()[static_cast<size_t>(i)], "favourite");
    if (launcherMark().contains(x, y)) return goHome("launcher_closed");
    return false;
  }
  if (launcherClose().contains(x, y)) return goHome("launcher_closed");
  if (searchField().contains(x, y)) {
    if (keyboardUp_) return false;
    keyboardUp_ = true;
    keyboard_.reset();
    log("wx: keyboard up why=search");
    logShown("keyboard");
    return true;
  }
  if (!query_.empty()) {
    // A match's row opens its app.
    for (int i = 0; i < searchRowsPerPage(); ++i) {
      const size_t k = static_cast<size_t>(searchPage_ * searchRowsPerPage() + i);
      if (k < matches_.size() && searchRow(i).contains(x, y)) return openApp(matches_[k], "search");
    }
    return false;
  }
  for (int i = 0; i < static_cast<int>(launcherApps().size()); ++i)
    if (launcherCell(i).contains(x, y)) return openApp(launcherApps()[static_cast<size_t>(i)], "launcher");
  return false;
}

bool Shell::onApp(Gesture g, int x, int y) {
  Card& c = card();
  if (c.memoOpen) return onMemo(g, x, y);
  if (g == Gesture::Up || g == Gesture::Down) {
    if (!listApp(c.app) || y < geo::kContentTop || y >= area_.footRuleY()) return false;
    const int n = pagesOf(c, clockBaseMs_);
    const int to = std::clamp(c.page + (g == Gesture::Up ? 1 : -1), 0, n - 1);
    log("wx: page app=%s from=%d to=%d of=%d", ui::appKey(c.app), c.page + 1, to + 1, n);
    if (to == c.page) return false;
    c.page = to;
    logShown("page");
    return true;
  }
  if (g != Gesture::Tap) return false;
  if (area_.ellipsisTap().contains(x, y) && listApp(c.app)) {
    openMenu();
    return true;
  }
  if (listApp(c.app) && area_.footButton().contains(x, y)) {
    if (c.app == AppId::Memos) return newMemo("foot");
    log("wx: not built what=new app=%s", ui::appKey(c.app));
    return false;
  }
  if (listApp(c.app) && y >= geo::kContentTop && y < area_.rowsBottom()) {
    const int row = (y - geo::kContentTop) / geo::kRowH;
    if (c.app == AppId::Memos) return openMemo(row);
    log("wx: not built what=open_record app=%s row=%d", ui::appKey(c.app), row);
    return false;
  }
  return false;
}

// --- A memo open -------------------------------------------------------------

namespace {
// A memo's text wrapped to the screen: in Main, from x 16 to the area's
// textRight(), clear of the scroll bar.
void wrapMemo(const Area& a, const std::string& text, std::vector<ui::TextLine>& lines) {
  ui::wrapText(type::main(), text, a.textRight() - geo::kTitleX, lines);
}
// What the bar shows of a memo: its first line, or, while it holds
// nothing at all, "New memo".
std::string barTitle(const std::string& text) { return text.empty() ? "New memo" : ui::memoTitle(text); }
// The caret: a 2 px bar 30 px tall in the middle of its 40 px line, as the
// search field's is in its 48 px field.
constexpr int kCaretW = 2, kCaretInset = 5;
}  // namespace

void Shell::memoLines(std::vector<ui::TextLine>& lines) const { wrapMemo(area_, draft_.text, lines); }

// With the keyboard up, the lines that fit 8 px above its rule: 10 with no
// border.
int Shell::editRows() const { return std::max(1, (keyboard_.top() - 8 - Area::kTextTop) / Area::kTextPitch); }

int Shell::memoRows() const { return keyboardUp_ ? editRows() : area_.textLinesPerPage(); }

// The view follows the cursor by as few lines as it takes, as PxOS's
// editor's does (keepCursorInView() in ui/app.cpp).
void Shell::keepCursorInView() {
  Card& c = card();
  std::vector<ui::TextLine> lines;
  memoLines(lines);
  const int line = ui::lineOfOffset(lines, draft_.cursor);
  const int rows = memoRows();
  if (line < c.memoTop) c.memoTop = line;
  if (line >= c.memoTop + rows) c.memoTop = line - rows + 1;
}

// A row of Memos' list: the memo on it opens, to read, at its top.
bool Shell::openMemo(int row) {
  Card& c = card();
  applyFilter(c);
  const int at = c.page * area_.rowsPerPage() + row;
  if (row < 0 || at >= memos_.count()) return false;
  const ui::Memo m = memos_.at(at);
  draft_ = Draft{};
  draft_.open = true;
  draft_.id = m.id;
  draft_.category = m.category;
  draft_.text = draft_.saved = m.text;
  draft_.cursor = static_cast<int>(m.text.size());
  c.memoOpen = true;
  c.memo = m.id;
  c.memoTop = 0;
  std::vector<ui::TextLine> lines;
  memoLines(lines);
  const int per = area_.textLinesPerPage();
  log("wx: memo open id=%lu place=%d pages=%d", static_cast<unsigned long>(m.id), at + 1,
      std::max(1, (static_cast<int>(lines.size()) + per - 1) / per));
  logShown("memo");
  return true;
}

// New, on the list's foot or in its menu: an empty memo with the keyboard
// up, in the category the list shows (Unfiled under All), as PxOS's New.
// It is stored once it holds something.
bool Shell::newMemo(const char* from) {
  Card& c = card();
  draft_ = Draft{};
  draft_.open = true;
  draft_.category = c.filter == ui::kAllCategories ? store::kUnfiled : c.filter;
  c.memoOpen = true;
  c.memo = 0;
  c.memoTop = 0;
  keyboardUp_ = true;
  keyboard_.reset();
  log("wx: memo new category=%lu from=%s", static_cast<unsigned long>(draft_.category), from);
  log("wx: keyboard up why=new");
  logShown("memo_new");
  return true;
}

bool Shell::commitMemo(const char* why, bool close) {
  if (!draft_.open) return false;
  if (draft_.text.empty()) {
    // An empty memo is not saved. Closed empty, it is thrown away, as
    // PxOS's Done throws one away: deleted if it was stored.
    if (close && draft_.id != 0) {
      const bool ok = memos_.remove(draft_.id);
      log("wx: memo discarded id=%lu reason=empty why=%s stored=%d", static_cast<unsigned long>(draft_.id), why, ok ? 1 : 0);
    } else if (close) {
      log("wx: memo discarded id=new reason=empty why=%s", why);
    } else if (draft_.text != draft_.saved) {
      log("wx: memo save skipped id=%lu why=%s reason=empty", static_cast<unsigned long>(draft_.id), why);
    }
    return false;
  }
  if (draft_.text == draft_.saved) return false;
  const bool isNew = draft_.id == 0;
  const uint32_t t0 = msClock_ ? msClock_() : 0;
  bool stored = false;
  const uint32_t id = memos_.put(draft_.id, draft_.text, draft_.category, stored);
  const uint32_t ms = msClock_ ? msClock_() - t0 : 0;
  log("wx: memo save id=%lu why=%s bytes=%u ms=%lu ok=%d%s", static_cast<unsigned long>(id), why,
      static_cast<unsigned>(draft_.text.size()), static_cast<unsigned long>(ms), stored ? 1 : 0, isNew ? " new=1" : "");
  if (id != 0) {
    draft_.id = id;
    for (Card& k : cards_)
      if (k.memoOpen) k.memo = id;
  }
  // Kept in memory either way (MemoBook::put), so nothing typed is lost
  // before a restart; a save that did not reach flash is tried again at
  // the next change's pause, or when the memo is left.
  draft_.failed = !stored;
  if (stored) {
    draft_.saved = draft_.text;
    draft_.counting = false;
  }
  return stored;
}

bool Shell::saveMemo(const char* why) { return commitMemo(why, false); }

bool Shell::saveIfDue(uint32_t nowMs) {
  if (!draft_.open || asleep_ || draft_.failed || draft_.text.empty() || draft_.text == draft_.saved) return false;
  const bool pause = nowMs - draft_.changedAt >= kSavePauseMs;
  const bool ceiling = nowMs - draft_.unsavedSince >= kSaveCeilingMs;
  if (!pause && !ceiling) return false;
  return commitMemo(pause ? "pause" : "ceiling", false);
}

namespace {
Dialog notSavedAlert() { return {"Not saved", "The memo store is full or not available.", {"OK"}, "not_saved"}; }
}  // namespace

// Back to the list, on the page it was on: the memo saved first, or, left
// empty, thrown away.
bool Shell::closeMemo(const char* why) {
  Card& c = card();
  commitMemo(why, true);
  const bool failed = draft_.failed;
  log("wx: memo closed id=%lu why=%s", static_cast<unsigned long>(c.memo), why);
  if (keyboardUp_) log("wx: keyboard down why=%s", why);
  keyboardUp_ = false;
  draft_ = Draft{};
  c.memoOpen = false;
  c.memo = 0;
  c.memoTop = 0;
  c.page = std::min(c.page, pagesOf(c, clockBaseMs_) - 1);
  logShown(why);
  if (failed) openDialog(notSavedAlert());
  return true;
}

void Shell::leaveMemo(const char* why) {
  if (screen_ != Screen::App || front_ < 0 || !card().memoOpen) return;
  commitMemo(why, false);
  // Back by the card, the memo opens to read, its text where it was.
  if (keyboardUp_) {
    keyboardUp_ = false;
    keyboard_.reset();
    log("wx: keyboard down why=%s", why);
  }
}

// Delete memo…'s Delete: the memo's record removed, and the list again.
bool Shell::deleteMemo() {
  if (front_ < 0 || !card().memoOpen) return false;
  Card& c = card();
  if (draft_.id != 0) {
    const bool ok = memos_.remove(draft_.id);
    log("wx: memo deleted id=%lu stored=%d", static_cast<unsigned long>(draft_.id), ok ? 1 : 0);
  } else {
    log("wx: memo deleted id=new");
  }
  if (keyboardUp_) log("wx: keyboard down why=deleted");
  keyboardUp_ = false;
  draft_ = Draft{};
  c.memoOpen = false;
  c.memo = 0;
  c.memoTop = 0;
  c.page = std::min(c.page, pagesOf(c, clockBaseMs_) - 1);
  logShown("deleted");
  return true;
}

// A key on the keyboard, in a memo: PxOS's editing (App::pressKey()), on
// the draft; a key's letter never goes in the log.
bool Shell::onMemoKeyboard(int x, int y) {
  const Keyboard::Result r = keyboard_.tap(x, y);
  std::string& t = draft_.text;
  const size_t at = static_cast<size_t>(draft_.cursor);
  switch (r.did) {
    case Keyboard::Did::Typed:
    case Keyboard::Did::Return: {
      const char ch = r.did == Keyboard::Did::Return ? '\n' : r.ch;
      log("wx: kb key=%s", ch == '\n' ? "return" : ch == ' ' ? "space" : "*");
      if (t.size() >= ui::kMemoMaxBytes) {
        log("wx: kb full bytes=%u", static_cast<unsigned>(t.size()));
        return false;
      }
      t.insert(at, 1, ch);
      ++draft_.cursor;
      break;
    }
    case Keyboard::Did::Delete: {
      log("wx: kb key=del");
      if (draft_.cursor == 0) return false;
      const int start = ui::charStartBefore(t, draft_.cursor);
      t.erase(static_cast<size_t>(start), at - static_cast<size_t>(start));
      draft_.cursor = start;
      break;
    }
    case Keyboard::Did::Hide: {
      keyboardUp_ = false;
      // The view keeps its first line, so the text stays where it is.
      log("wx: keyboard down why=hide");
      logShown("keyboard");
      return true;
    }
    case Keyboard::Did::Changed:
      log("wx: kb layout=%s", ui::keyboard::layoutName(keyboard_.layout(), keyboard_.shift()));
      logShown("keyboard");
      return true;
    case Keyboard::Did::Nothing:
      return false;
  }
  // A change: its pause starts again, and its ceiling at the first change
  // since the last save.
  if (!draft_.counting) {
    draft_.counting = true;
    draft_.unsavedSince = nowMs_;
  }
  draft_.changedAt = nowMs_;
  draft_.failed = false;
  keepCursorInView();
  logShown("typed");
  return true;
}

bool Shell::onMemo(Gesture g, int x, int y) {
  Card& c = card();
  if (!draft_.open) {
    closeMemo("gone");
    return true;
  }
  std::vector<ui::TextLine> lines;
  memoLines(lines);
  const int total = static_cast<int>(lines.size());
  // The keyboard, while it is up, takes every tap on it.
  if (keyboardUp_ && y >= keyboard_.top()) return g == Gesture::Tap && onMemoKeyboard(x, y);
  if (g == Gesture::Up || g == Gesture::Down) {
    if (y < geo::kRecordContentTop) return false;
    const int dir = g == Gesture::Up ? 1 : -1;
    if (keyboardUp_) {
      // Typing, a flick moves the view by the lines it shows; the cursor
      // stays where it is, and the next key brings it back into view.
      const int rows = editRows();
      const int to = std::clamp(c.memoTop + dir * rows, 0, std::max(c.memoTop, total - rows));
      log("wx: memo scroll id=%lu from=%d to=%d of=%d", static_cast<unsigned long>(c.memo), c.memoTop + 1, to + 1, total);
      if (to == c.memoTop) return false;
      c.memoTop = to;
      logShown("scroll");
      return true;
    }
    // Reading, a page: a page's lines, as a list's page.
    const int per = area_.textLinesPerPage();
    const int n = std::max(1, (total + per - 1) / per);
    const int to = std::clamp(c.memoTop + dir * per, 0, std::max(0, (n - 1) * per));
    log("wx: memo page id=%lu from=%d to=%d of=%d", static_cast<unsigned long>(c.memo), c.memoTop / per + 1,
        to / per + 1, n);
    if (to == c.memoTop) return false;
    c.memoTop = to;
    logShown("page");
    return true;
  }
  if (g != Gesture::Tap) return false;
  if (area_.recordEllipsisTap().contains(x, y)) {
    openMemoMenu();
    return true;
  }
  if (area_.recordBackTap().contains(x, y)) return closeMemo("back");
  if (y < geo::kRecordContentTop) return false;
  // A tap on the text: the cursor where it landed, on the line under it,
  // or at the end below the last line. Reading, it brings the keyboard up,
  // the text where it was as far as it still shows.
  const int row = std::max(0, (y - Area::kTextTop) / Area::kTextPitch);
  const int line = c.memoTop + row;
  const int before = draft_.cursor;
  draft_.cursor = line >= total ? static_cast<int>(draft_.text.size())
                                : ui::offsetAtX(type::main(), draft_.text, lines[static_cast<size_t>(line)], x - geo::kTitleX);
  if (!keyboardUp_) {
    keyboardUp_ = true;
    keyboard_.reset();
    keepCursorInView();
    log("wx: keyboard up why=memo cursor=%d", draft_.cursor);
    logShown("keyboard");
    return true;
  }
  log("wx: cursor at=%d", draft_.cursor);
  keepCursorInView();
  return draft_.cursor != before;
}

// An open memo's menu: Preferences… and About Memos, which are not built,
// and Delete memo…, under a section rule. Category and New memo are not
// here yet.
void Shell::openMemoMenu() {
  std::vector<MenuItem> items;
  items.push_back({"Preferences…"});
  items.push_back({"About Memos"});
  items.push_back({"Delete memo…", "", false, true});
  menu_.popover(std::move(items), area_.ellipsisCx(), Area::kRecordMidY + 7, 276, area_.w - 8);
  menuLayerKind_[0] = kMemoMenu;
  log("wx: menu open app=memos memo=%lu", static_cast<unsigned long>(card().memo));
  logShown("menu");
}

// --- The menu --------------------------------------------------------------

void Shell::openMenu() {
  const Card& c = card();
  const bool memos = c.app == AppId::Memos;
  std::vector<MenuItem> items;
  items.push_back({memos ? "New memo" : "New task"});
  std::string cat = filterName(c);
  items.push_back({"Category", cat.empty() ? store::kAllName : cat, true});
  items.push_back({"Sort by", memos ? kMemoSortNames[static_cast<int>(memos_.order())] : "Due date", true});
  items.push_back({"Preferences…", "", false, true});
  items.push_back({memos ? "About Memos" : "About Tasks"});
  // The caret's tip under the ellipsis's middle dot, the box's top through
  // the lower third of the app's line.
  menu_.popover(std::move(items), area_.ellipsisCx(), Area::kEllipsisCy + 7, 276, area_.w - 8);
  menuLayerKind_[0] = kAppMenu;
  log("wx: menu open app=%s", ui::appKey(c.app));
  logShown("menu");
}

void Shell::openLayer(int row) {
  const Card& c = card();
  std::vector<MenuItem> items;
  int marked = -1;
  int kind = kAppMenu;
  const char* title = "";
  if (row == 1) {
    kind = kCategoryLayer;
    title = "Category";
    items.push_back({store::kAllName});
    if (c.filter == ui::kAllCategories) marked = 0;
    const int app = categoryApp(c.app);
    const store::CategoryList& list = cats_.list(app);
    for (int i = 0; i < list.count(); ++i) {
      if (list.at(i).number == c.filter) marked = static_cast<int>(items.size());
      items.push_back({list.at(i).name});
    }
    if (c.filter == store::kUnfiled) marked = static_cast<int>(items.size());
    items.push_back({store::kUnfiledName});
    items.push_back({"Edit categories…", "", false, true});
  } else if (row == 2) {
    kind = kSortLayer;
    title = "Sort by";
    if (c.app == AppId::Memos) {
      for (const char* n : kMemoSortNames) items.push_back({n});
      marked = static_cast<int>(memos_.order());
    } else {
      items.push_back({"Due date"});
      items.push_back({"Priority"});
      marked = 0;
    }
  } else {
    return;
  }
  menu_.push(title, std::move(items), marked, row);
  menuLayerKind_[menu_.depth() - 1] = kind;
  log("wx: menu layer=%s depth=%d", title, menu_.depth());
  logShown("menu_layer");
}

bool Shell::choose(int layer, int row) {
  const int kind = menuLayerKind_[layer];
  if (kind == kMemoMenu) {
    menu_.close();
    if (row == 2) {
      // Delete memo…: asked first, with the dialog box.
      return openDialog({"Delete memo", "Delete this memo? It cannot be undone.", {"Cancel", "Delete"}, "delete_memo"});
    }
    log("wx: not built what=menu_item item=\"%s\"", row == 0 ? "Preferences…" : "About Memos");
    logShown("menu_closed");
    return true;
  }
  if (kind >= kDeviceMenu) return chooseDevice(layer, kind, row);
  Card& c = card();
  const MenuLayer& l = menu_.layer(layer);
  const std::string label = l.items[static_cast<size_t>(row)].label;
  if (kind == kAppMenu) {
    if (l.items[static_cast<size_t>(row)].leadsOn) {
      openLayer(row);
      return true;
    }
    if (row == 0 && c.app == AppId::Memos) {
      menu_.close();
      return newMemo("menu");
    }
    log("wx: not built what=menu_item item=\"%s\"", label.c_str());
    menu_.close();
    logShown("menu_closed");
    return true;
  }
  if (kind == kCategoryLayer) {
    const int app = categoryApp(c.app);
    const store::CategoryList& list = cats_.list(app);
    if (row == 0) {
      c.filter = ui::kAllCategories;
    } else if (row <= list.count()) {
      c.filter = list.at(row - 1).number;
    } else if (row == list.count() + 1) {
      c.filter = store::kUnfiled;
    } else {
      log("wx: not built what=menu_item item=\"%s\"", label.c_str());
      menu_.close();
      logShown("menu_closed");
      return true;
    }
    c.page = 0;
    log("wx: category app=%s chosen=\"%s\"", ui::appKey(c.app), label.c_str());
  } else if (kind == kSortLayer) {
    if (c.app == AppId::Memos) memos_.setOrder(static_cast<ui::MemoSort>(row));
    c.page = 0;
    log("wx: sort app=%s chosen=\"%s\"", ui::appKey(c.app), label.c_str());
  }
  menu_.close();
  logShown("chosen");
  return true;
}

// --- The device's menu ------------------------------------------------------

namespace {
// What the Screen edges row shows: the width all four edges share, or
// "Mixed".
std::string edgesSummary(const ui::Border& b) {
  for (int e = 1; e < ui::kEdgeCount; ++e)
    if (b.px[e] != b.px[0]) return "Mixed";
  const int k = ui::borderChoice(b.px[0]);
  return k < 0 ? "Mixed" : ui::kBorderWidthNames[k];
}
std::string widthName(int px) {
  const int k = ui::borderChoice(px);
  return k < 0 ? std::to_string(px) + " px" : ui::kBorderWidthNames[k];
}
}  // namespace

std::vector<MenuItem> Shell::deviceMenuItems(uint32_t nowMs) const {
  // The date and the battery's percent at the top, for reading; then a
  // section rule and the settings: the frontlight, dark mode, the screen's
  // edges and the sleep picture.
  const ui::DateTime t = ui::fromSeconds(clockAt(nowMs));
  char date[32];
  std::snprintf(date, sizeof(date), "%.3s %d %s", ui::weekdayName(ui::weekdayOf(t)), t.day, ui::monthAbbrev(t.month));
  char battery[8] = "";
  if (battery_ >= 0) std::snprintf(battery, sizeof(battery), "%d%%", battery_);
  std::vector<MenuItem> items;
  items.push_back({date, battery});
  // The light leads to its layer; dark mode is a toggle, changed in place.
  items.push_back({"Light", onOff(light_.on), true, true});
  items.push_back({"Dark mode", onOff(dark())});
  items.push_back({"Screen edges", edgesSummary(border_), true});
  items.push_back({"Sleep picture", sleepChoiceName(), true});
  return items;
}

void Shell::openDeviceMenu(uint32_t nowMs) {
  menu_.popover(deviceMenuItems(nowMs), area_.w / 2, kDeviceCaretTipY, kDeviceMenuW, (area_.w + kDeviceMenuW) / 2);
  menuLayerKind_[0] = kDeviceMenu;
  log("wx: menu open app=device screen=%s", screenName(screen_));
  logShown("menu");
}

void Shell::openEdgesLayer() {
  std::vector<MenuItem> items;
  for (int e = 0; e < ui::kEdgeCount; ++e) items.push_back({kEdgeNames[e], widthName(border_.px[e]), true});
  menu_.push("Screen edges", std::move(items), -1, kEdgesRow);
  menuLayerKind_[menu_.depth() - 1] = kEdgesLayer;
  log("wx: menu layer=%s depth=%d", "Screen edges", menu_.depth());
  logShown("menu_layer");
}

void Shell::openEdgeLayer(int edge) {
  std::vector<MenuItem> items;
  for (const char* n : ui::kBorderWidthNames) items.push_back({n});
  edgeLayer_ = edge;
  menu_.push(kEdgeNames[edge], std::move(items), ui::borderChoice(border_.px[edge]), edge);
  menuLayerKind_[menu_.depth() - 1] = kEdgeLayer;
  log("wx: menu layer=%s depth=%d", kEdgeNames[edge], menu_.depth());
  logShown("menu_layer");
}

// Shuffle, then every picture by name, the current choice marked.
void Shell::openSleepPictureLayer() {
  std::vector<MenuItem> items;
  items.push_back({"Shuffle"});
  int marked = 0;
  for (const SleepPicture* p : picture::builtInSleepPictures()) {
    if (sleepChoice_ == p->key()) marked = static_cast<int>(items.size());
    items.push_back({p->name()});
  }
  menu_.push("Sleep picture", std::move(items), marked, kSleepPictureRow);
  menuLayerKind_[menu_.depth() - 1] = kSleepPictureLayer;
  log("wx: menu layer=%s depth=%d", "Sleep picture", menu_.depth());
  logShown("menu_layer");
}

// The Light layer: the light on or off, a toggle changed in place, then
// its brightness and its warmth, each leading to a layer of its steps.
void Shell::openLightLayer() {
  std::vector<MenuItem> items;
  items.push_back({"Light", onOff(light_.on)});
  items.push_back({"Brightness", ui::lightBrightnessName(light_.brightness), true});
  items.push_back({"Warmth", ui::lightWarmthName(light_.warmth), true});
  menu_.push("Light", std::move(items), -1, kLightRow);
  menuLayerKind_[menu_.depth() - 1] = kLightLayer;
  log("wx: menu layer=%s depth=%d", "Light", menu_.depth());
  logShown("menu_layer");
}

// Brightness's five steps, dimmest first, or Warmth's, coolest first, the
// current one marked.
void Shell::openLightStepLayer(bool warmth) {
  std::vector<MenuItem> items;
  for (int k = 0; k < ui::kLightSteps; ++k) items.push_back({warmth ? ui::lightWarmthName(k) : ui::lightBrightnessName(k)});
  const char* title = warmth ? "Warmth" : "Brightness";
  menu_.push(title, std::move(items), warmth ? light_.warmth : light_.brightness, warmth ? kWarmthRow : kBrightnessRow);
  menuLayerKind_[menu_.depth() - 1] = warmth ? kWarmthLayer : kBrightnessLayer;
  log("wx: menu layer=%s depth=%d", title, menu_.depth());
  logShown("menu_layer");
}

bool Shell::chooseDevice(int layer, int kind, int row) {
  (void)layer;
  if (kind == kDeviceMenu) {
    // The date and the battery are for reading: a tap on them does nothing.
    switch (row) {
      case kLightRow:
        openLightLayer();
        return true;
      case kDarkRow:
        // In place: the menu stays open, its rows where they were, and the
        // glue draws the whole screen in the other appearance with a full
        // refresh.
        setAppearance(dark() ? ui::Appearance::Light : ui::Appearance::Dark, "menu");
        menu_.setValue(0, kDarkRow, onOff(dark()));
        appearanceChosen_ = true;
        logShown("toggled");
        return true;
      case kEdgesRow:
        openEdgesLayer();
        return true;
      case kSleepPictureRow:
        openSleepPictureLayer();
        return true;
      default:
        return false;
    }
  }
  if (kind == kLightLayer) {
    if (row == kLightOnRow) {
      // In place, as dark mode is: the light changes at once, the menu stays.
      light_.on = !light_.on;
      lightChosen_ = true;
      logLight("menu");
      showLightValues();
      logShown("toggled");
      return true;
    }
    openLightStepLayer(row == kWarmthRow);
    return true;
  }
  if (kind == kBrightnessLayer || kind == kWarmthLayer) {
    // A step: the menu closes, as any choice does, and the light takes it
    // at once, turned on if it was off, as PxOS's Frontlight rows (Preferences > Screen) does.
    Light l = light_;
    (kind == kWarmthLayer ? l.warmth : l.brightness) = static_cast<uint8_t>(row);
    l.on = true;
    menu_.close();
    log("wx: light %s chosen=\"%s\"", kind == kWarmthLayer ? "warmth" : "brightness",
        kind == kWarmthLayer ? ui::lightWarmthName(row) : ui::lightBrightnessName(row));
    if (!(l == light_)) {
      light_ = l;
      lightChosen_ = true;
      logLight("menu");
    }
    logShown("chosen");
    return true;
  }
  if (kind == kSleepPictureLayer) {
    // Closes the menu as any choice does; nothing on screen changes.
    const std::vector<const SleepPicture*>& all = picture::builtInSleepPictures();
    const std::string choice = row == 0 ? kShuffle : all[static_cast<size_t>(row - 1)]->key();
    menu_.close();
    log("wx: sleep_picture chosen=\"%s\"", row == 0 ? "Shuffle" : all[static_cast<size_t>(row - 1)]->name());
    if (choice != sleepChoice_) {
      sleepChoice_ = choice;
      sleepPictureChosen_ = true;
    }
    logShown("chosen");
    return true;
  }
  if (kind == kEdgesLayer) {
    openEdgeLayer(row);
    return true;
  }
  // A width: the menu closes as any choice closes it, and a new width lays
  // every screen out again, drawn with a full refresh (takeBorderChosen()).
  const int px = ui::kBorderWidths[row];
  menu_.close();
  log("wx: screen edge=%s chosen=\"%s\"", kEdgeNames[edgeLayer_], ui::kBorderWidthNames[row]);
  if (border_.px[edgeLayer_] != px) {
    ui::Border b = border_;
    b.px[edgeLayer_] = static_cast<uint8_t>(px);
    setBorder(b, "menu");
    borderChosen_ = true;
  }
  logShown("chosen");
  return true;
}

bool Shell::onMenu(int x, int y) {
  const Menu::Hit h = menu_.at(x, y);
  if (h.layer < 0) {
    menu_.close();
    logShown("menu_closed");
    return true;
  }
  if (h.layer < menu_.depth() - 1) {
    // A tap on a layer below closes the layers above it.
    while (menu_.depth() > h.layer + 1) menu_.pop();
    logShown("menu_layer_closed");
    return true;
  }
  if (h.row < 0) return false;
  return choose(h.layer, h.row);
}

// --- Drawing ---------------------------------------------------------------

void Shell::draw(Surface& s, uint32_t nowMs) const {
  s.setShiftX(0);
  s.setShiftY(0);
  s.clearClip();
  s.clear(kWhite);
  if (asleep_) {
    // The sleep picture fills the whole panel, bezel and all: no border
    // over it, nothing laid out in the area.
    const char* why = "?";
    if (sleepShown_ && !sleepShown_->draw(s, &why)) {
      // A stored picture inflates as it is drawn (sleep_pictures.h); if
      // that fails, nothing may stop the sleep: a pattern, which never
      // fails, in its place.
      if (!sleepFailLogged_) log("wx: sleep_picture failed picture=%s result=%s shown=arcs", sleepShown_->key(), why);
      sleepFailLogged_ = true;
      if (const SleepPicture* p = picture::findSleepPicture("arcs")) p->draw(s);
    }
    s.setShiftX(0);
    s.setShiftY(0);
    s.clearClip();
    if (sleepBattery_ >= 0) {
      // The battery's sleep: the dialog box over the picture, in the
      // middle of the panel, with no button, since nothing answers a tap.
      char msg[96];
      std::snprintf(msg, sizeof(msg), "%d%% left. Plug in the charger, then press the power button.", sleepBattery_);
      DialogBox box;
      box.open({"Battery low", msg, {}, "low_battery_sleep"}, ui::kScreenW, ui::kScreenH);
      box.draw(s);
    }
    s.setShiftX(0);
    s.setShiftY(0);
    s.clearClip();
    return;
  }
  // Everything in the area's coordinates, kept inside it; then the border.
  s.setClip(area_.onScreen());
  s.setShiftX(area_.x);
  s.setShiftY(area_.y);
  {
    // Dark (ui/dark.h): drawn as in Light, by dark mode's rules where a
    // part has them (a menu's shadow), then turned over below the status
    // line, in one place. The status line stays black, with a 1 px white
    // line along its foot, as PxOS's device bar does.
    const ui::DarkDrawing darkDrawing(dark());
    drawScreen(s, nowMs);
    if (dark()) {
      s.invert({0, geo::kStatusH, area_.w, area_.h - geo::kStatusH});
      s.fill({0, geo::kStatusH - 1, area_.w, 1}, kWhite);
    }
  }
  s.setShiftX(0);
  s.setShiftY(0);
  s.clearClip();
  ui::blackBorder(s, ui::heldBorder(border_, ui::Orientation::Upright));
}

void Shell::drawScreen(Surface& s, uint32_t nowMs) const {
  switch (screen_) {
    case Screen::Home:
      drawHome(s, nowMs);
      drawFavourites(s);
      break;
    case Screen::Launcher:
      drawHome(s, nowMs);
      drawLauncher(s);
      // The keyboard, while it is up, covers the favourites.
      if (keyboardUp_) {
        keyboard_.draw(s);
      } else {
        drawFavourites(s);
      }
      break;
    case Screen::App:
      drawApp(s, card(), nowMs);
      break;
  }
  menu_.draw(s);
  dialog_.draw(s);
}

void Shell::drawList(Surface& s, const Card& c, uint32_t nowMs) const {
  const int perPage = area_.rowsPerPage(), textRight = area_.textRight();
  const int first = c.page * perPage;
  if (c.app == AppId::Memos) {
    applyFilter(c);
    const int n = memos_.count();
    for (int i = 0; i < perPage && first + i < n; ++i) {
      const Rect r = rowRect(area_, i);
      const std::string t = ui::fitted(type::main(), ui::memoTitle(memos_.at(first + i).text), textRight - 16);
      s.text(type::main(), geo::kTitleX, type::capsTop(type::main(), r.y, r.h), t.c_str(), kBlack);
      rowRule(s, area_, i);
    }
    if (n == 0)
      s.textCentered(type::small(), 0, area_.w, 300, "No memos", kBlack);
  } else {
    const ui::TaskListOptions o = taskOptions(c, today(nowMs));
    const std::vector<ui::Task>& all = tasks_.all();
    const std::vector<ui::TaskRow> rows = ui::buildTaskList(all, nullptr, o);
    const int n = static_cast<int>(rows.size());
    for (int i = 0; i < perPage && first + i < n; ++i) {
      const Rect r = rowRect(area_, i);
      const ui::TaskRow& row = rows[static_cast<size_t>(first + i)];
      if (row.heading) {
        s.text(type::smallBold(), geo::kTitleX, type::capsTop(type::smallBold(), r.y + 12, r.h - 12),
               ui::taskHeadingName(row.group), kBlack);
      } else {
        const ui::Task& t = all[static_cast<size_t>(row.task)];
        checkBox(s, geo::kTitleX, r.y + (r.h - 22) / 2, 22, t.done);
        const std::string date = ui::taskDateText(t, row.group, o, false);
        const int dateW = date.empty() ? 0 : Surface::textWidth(type::small(), date.c_str()) + 12;
        const std::string d = ui::fitted(type::main(), t.description, textRight - 52 - dateW);
        s.text(type::main(), 52, type::capsTop(type::main(), r.y, r.h), d.c_str(), kBlack);
        if (!date.empty())
          s.textRight(type::small(), textRight, type::capsTop(type::small(), r.y, r.h), date.c_str(), kBlack);
      }
      rowRule(s, area_, i);
    }
    if (n == 0) s.textCentered(type::small(), 0, area_.w, 300, "No tasks", kBlack);
  }
  scrollBar(s, area_, c.page, pagesOf(c, nowMs));
}

void Shell::drawMemo(Surface& s, const Card& c) const {
  // The two-line bar, then the memo's whole text, the first line too, in
  // Main, from the line shown first, with the thin scroll bar when there
  // is more than shows. Typing, the keyboard docked under the lines that
  // fit above it, and the caret.
  const std::string& text = draft_.text;
  recordLine(s, area_, ui::appTitle(AppId::Memos), barTitle(text).c_str());
  std::vector<ui::TextLine> lines;
  memoLines(lines);
  const int total = static_cast<int>(lines.size());
  const int rows = memoRows();
  const int top = std::clamp(c.memoTop, 0, std::max(0, total - 1));
  for (int i = 0; i < rows; ++i) {
    const int k = top + i;
    if (k >= total) break;
    const ui::TextLine& l = lines[static_cast<size_t>(k)];
    const std::string t = text.substr(static_cast<size_t>(l.start), static_cast<size_t>(l.end - l.start));
    s.text(type::main(), geo::kTitleX, type::capsTop(type::main(), memoLineTop(i), Area::kTextPitch), t.c_str(), kBlack);
  }
  if (!keyboardUp_) {
    // Reading: by pages of the lines that fit, as a list's.
    const int pages = std::max(1, (total + rows - 1) / rows);
    if (pages > 1)
      ui::marks::scrollBar(s, static_cast<float>(top) / (pages * rows), 1.0f / pages, geo::kRecordContentTop, area_.h - 8,
                           area_.scrollRail(), kScrollBarShape);
    return;
  }
  const int line = ui::lineOfOffset(lines, draft_.cursor);
  if (line >= top && line < top + rows) {
    const ui::TextLine& l = lines[static_cast<size_t>(line)];
    const int x = geo::kTitleX + ui::textSpanWidth(type::main(), text, l.start, draft_.cursor);
    s.fill({x, memoLineTop(line - top) + kCaretInset, kCaretW, Area::kTextPitch - 2 * kCaretInset}, kBlack);
  }
  const int span = std::max(total, top + rows);
  if (span > rows)
    ui::marks::scrollBar(s, static_cast<float>(top) / span, static_cast<float>(rows) / span, geo::kRecordContentTop,
                         keyboard_.top() - 8, area_.scrollRail(), kScrollBarShape);
  keyboard_.draw(s);
}

void Shell::drawApp(Surface& s, const Card& c, uint32_t nowMs) const {
  statusLine(s, area_, shownTime_.c_str(), battery_);
  if (c.app == AppId::Memos && c.memoOpen && draft_.open) {
    drawMemo(s, c);
    return;
  }
  appLine(s, area_, ui::appTitle(c.app), filterName(c).c_str());
  if (listApp(c.app)) {
    drawList(s, c, nowMs);
    foot(s, area_, "New");
  } else {
    s.textCentered(type::small(), 0, area_.w, 380, "Not built in WxOS yet.", kBlack);
  }
}

int Shell::cardStripBottom(const Rect& r) const { return r.y + kCardStripH; }

void Shell::drawCardSmall(Surface& s, const Card& c, const Rect& r, uint32_t nowMs) const {
  // The app's list again at card size, under the title strip: a page of
  // the same rows as the app's, in Mini, each as tall as fits (23 px with
  // no border); no foot. Its scroll bar when the list has more pages.
  const ui::Font& mini = type::mini();
  const int perPage = area_.rowsPerPage();
  const int top = cardStripBottom(r) + 2, right = r.right() - 16;
  const int kRow = std::min(23, (r.bottom() - kCardBorder - top) / perPage);
  const int first = c.page * perPage;
  int n = 0;
  if (c.app == AppId::Memos) {
    applyFilter(c);
    n = memos_.count();
    for (int i = 0; i < perPage && first + i < n; ++i) {
      const int y = top + i * kRow;
      const std::string t = ui::fitted(mini, ui::memoTitle(memos_.at(first + i).text), right - r.x - 10);
      s.text(mini, r.x + 10, type::capsTop(mini, y, kRow), t.c_str(), kBlack);
      s.fill({r.x + 10, y + kRow - 1, right - r.x - 10, 1}, kBlack);
    }
  } else {
    const ui::TaskListOptions o = taskOptions(c, today(nowMs));
    const std::vector<ui::Task>& all = tasks_.all();
    const std::vector<ui::TaskRow> rows = ui::buildTaskList(all, nullptr, o);
    n = static_cast<int>(rows.size());
    for (int i = 0; i < perPage && first + i < n; ++i) {
      const int y = top + i * kRow;
      const ui::TaskRow& row = rows[static_cast<size_t>(first + i)];
      if (row.heading) {
        s.text(mini, r.x + 10, type::capsTop(mini, y + 4, kRow - 4), ui::taskHeadingName(row.group), kBlack);
      } else {
        const ui::Task& t = all[static_cast<size_t>(row.task)];
        checkBox(s, r.x + 10, y + (kRow - 12) / 2, 12, t.done);
        const std::string d = ui::fitted(mini, t.description, right - r.x - 30);
        s.text(mini, r.x + 28, type::capsTop(mini, y, kRow), d.c_str(), kBlack);
      }
      s.fill({r.x + 10, y + kRow - 1, right - r.x - 10, 1}, kBlack);
    }
  }
  const int pages = std::max(1, (n + perPage - 1) / perPage);
  if (pages > 1) {
    const ui::marks::ScrollBarShape small = {3, 5, 5, 5, 0.5f, 12, 3, 8};
    ui::marks::scrollBar(s, static_cast<float>(c.page) / pages, 1.0f / pages, top, top + perPage * kRow,
                         r.right() - 8, small);
  }
}

void Shell::drawCard(Surface& s, const Card& c, const Rect& r, uint32_t nowMs) const {
  // A clip is set in the screen's coordinates.
  s.setClip({r.x + area_.x, r.y + area_.y, r.w, r.h});
  s.fill(r, kWhite);
  // The title strip: the app's name in Small bold, a chosen category's
  // name beside it in Mini, a 2 px rule under it. Clear of the close box,
  // which covers the strip's upper right corner.
  const int strip = cardStripBottom(r);
  const int nameRight =
      s.text(type::smallBold(), r.x + 10, type::capsTop(type::smallBold(), r.y, kCardStripH), ui::appTitle(c.app), kBlack);
  const std::string f = filterName(c);
  if (!f.empty()) {
    const std::string fit = ui::fitted(type::mini(), f, r.right() - kCloseBoxD / 2 - 6 - (nameRight + 6));
    s.text(type::mini(), nameRight + 6, type::capsTop(type::mini(), r.y + 2, kCardStripH), fit.c_str(), kBlack);
  }
  s.fill({r.x, strip, r.w, 2}, kBlack);
  // Under it the app again: drawn again where the shell can (Memos and
  // Tasks); any other app's screen under its top bar made smaller, by the
  // card's width over the area's, and dithered, which needs nothing of the
  // app.
  const CardWay way = cardWay_ == CardWay::Drawn && !listApp(c.app) ? CardWay::Dithered : cardWay_;
  if (way == CardWay::Drawn) {
    drawCardSmall(s, c, r, nowMs);
  } else {
    std::vector<uint8_t> px(static_cast<size_t>(ui::kScreenW) * ui::kScreenH, kWhite);
    Surface full(px.data(), s.mode());
    drawApp(full, c, nowMs);
    const int dstW = r.w - 2 * kCardBorder;
    int dstH = r.bottom() - kCardBorder - (strip + 2);
    int srcH = std::min(area_.h - geo::kContentTop, (dstH * area_.w + dstW / 2) / dstW);
    dstH = std::min(dstH, (srcH * dstW + area_.w / 2) / area_.w);
    // The area's content, under the app's line, as one block.
    for (int y = 0; y < srcH; ++y)
      std::copy_n(px.begin() + static_cast<long>(geo::kContentTop + y) * ui::kScreenW, area_.w,
                  px.begin() + static_cast<long>(y) * area_.w);
    std::vector<uint8_t> small = scaleDown(px.data(), area_.w, srcH, dstW, dstH);
    if (way == CardWay::Scaled) {
      cutAtHalf(small);
    } else {
      ditherAtkinson(small, dstW, dstH);
    }
    blit(s, small, dstW, dstH, r.x + kCardBorder, strip + 2);
  }
  frame(s, r, kCardBorder);
  s.setClip(area_.onScreen());
}

void Shell::drawHome(Surface& s, uint32_t nowMs) const {
  statusLine(s, area_, shownTime_.c_str(), battery_);
  // The cards of the page shown, then their close boxes over them, each on
  // its card's upper right corner; empty places and an empty Home are
  // blank.
  for (int p = 0; p < kCardsPerPage; ++p) {
    const int i = homeCard(p);
    if (i >= 0) drawCard(s, cards_[static_cast<size_t>(i)], cardRect(p), nowMs);
  }
  for (int p = 0; p < kCardsPerPage; ++p) {
    if (homeCard(p) < 0) continue;
    const Rect r = cardRect(p);
    closeBox(s, r.right(), r.y);
  }
  // The thin scroll bar when there is more than one page, from under the
  // top row's close boxes to the lower row's foot.
  const int pages = homePages();
  if (pages > 1)
    ui::marks::scrollBar(s, static_cast<float>(homePage_) / pages, 1.0f / pages, kCardTop + kCloseBoxD / 2 + 4,
                         cardRect(2).bottom(), area_.scrollRail(), kScrollBarShape);
}

// The favourites bar: a rule, the favourites, and the launcher's mark,
// filled black with its squares white while the launcher is open. Drawn
// last on Home, and over the launcher's sheet, which rises behind it.
void Shell::drawFavourites(Surface& s) const {
  s.fill({0, homeRuleY(), area_.w, 1}, kBlack);
  for (int i = 0; i < static_cast<int>(favourites().size()); ++i) {
    const Rect f = favouriteRect(i);
    // PxOS's icons are 60 px square, drawn in a launcher cell from its corner.
    ui::drawAppIcon(s, favourites()[static_cast<size_t>(i)], f.x + f.w / 2 - 30 - ui::kIconX,
                    f.y + f.h / 2 - 30 - ui::kIconY);
  }
  const Rect m = launcherMark();
  if (screen_ == Screen::Launcher) {
    s.fill({m.x - 4, m.y + 6, m.w + 8, 44}, kBlack);
    allAppsMark(s, m.x, m.y + 10, kWhite);
  } else {
    allAppsMark(s, m.x, m.y + 10);
  }
}

// The apps that match the query, a page of them, as rows of icon and
// whole name; "No apps" when none does.
void Shell::drawSearch(Surface& s) const {
  const int per = searchRowsPerPage();
  const int n = static_cast<int>(matches_.size());
  if (n == 0) {
    s.textCentered(type::small(), 0, area_.w, kSearchTop + 24, "No apps", kBlack);
    return;
  }
  for (int i = 0; i < per; ++i) {
    const int k = searchPage_ * per + i;
    if (k >= n) break;
    const Rect r = searchRow(i);
    const AppId id = matches_[static_cast<size_t>(k)];
    // PxOS's 60 px icon, 2 px under the row's top, at x 16.
    ui::drawAppIcon(s, id, geo::kTitleX - ui::kIconX, r.y + 2 - ui::kIconY);
    const std::string name = ui::fitted(type::main(), ui::appTitle(id), area_.textRight() - 92);
    s.text(type::main(), 92, type::capsTop(type::main(), r.y, r.h), name.c_str(), kBlack);
    s.fill({geo::kTitleX, r.bottom() - 1, area_.textRight() - geo::kTitleX, 1}, kBlack);
  }
  const int pages = (n + per - 1) / per;
  if (pages > 1)
    ui::marks::scrollBar(s, static_cast<float>(searchPage_) / pages, 1.0f / pages, kSearchTop,
                         kSearchTop + per * kSearchRowH, area_.scrollRail(), kScrollBarShape);
}

void Shell::drawLauncher(Surface& s) const {
  // A sheet over Home from y 120 down behind the favourites bar: a 3 px
  // rule along its top, then the search field with its X, then every app
  // A to Z.
  s.fill({0, kSheetTop, area_.w, homeRuleY() - kSheetTop}, kWhite);
  s.fill({0, kSheetTop, area_.w, 3}, kBlack);
  const Rect x = launcherClose();
  const Rect field = searchField();
  frame(s, field, 2);
  searchMark(s, field.x + 12, field.y + 13);
  // The query, its end when it is longer than the field; with none,
  // "Search" while the keyboard is down. The caret after it while the
  // keyboard is up.
  const int textX = field.x + 44, textTop = type::capsTop(type::main(), field.y, field.h);
  int caretX = textX;
  if (query_.empty()) {
    if (!keyboardUp_) s.text(type::main(), textX, textTop, "Search", kBlack);
  } else {
    const std::string shown = ui::tail(type::main(), query_, field.right() - 16 - textX);
    caretX = s.text(type::main(), textX, textTop, shown.c_str(), kBlack) + 1;
  }
  if (keyboardUp_) s.fill({caretX, field.y + 9, 2, field.h - 18}, kBlack);
  frame(s, x, 2);
  closeMark(s, x.x + 14, x.y + 14);
  if (!query_.empty()) {
    drawSearch(s);
    return;
  }
  for (int i = 0; i < static_cast<int>(launcherApps().size()); ++i) {
    const Rect c = launcherCell(i);
    const AppId id = launcherApps()[static_cast<size_t>(i)];
    // PxOS's 60 px icon in the middle of the design's 64 px square.
    ui::drawAppIcon(s, id, c.x + c.w / 2 - 30 - ui::kIconX, c.y + 6 + 2 - ui::kIconY);
    s.textCentered(type::mini(), c.x, c.w, c.y + 6 + 70, ui::appName(id), kBlack);
  }
}

}  // namespace wx
