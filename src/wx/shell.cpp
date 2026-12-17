#include "shell.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>

#include "../ui/border.h"
#include "../ui/clock.h"
#include "../ui/flick.h"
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
};

// Home's card row: cards 288 x 480 (the screen at 0.6) 24 px apart, the
// one in front in the middle, its neighbours' edges in view at the sides.
constexpr int kCardW = 288, kCardH = 480, kCardTop = 70, kCardGap = 24;
constexpr int kCardBorder = 2;

// The device's menu: a popover 320 px wide, so "Screen edges" clears its
// value, centred under the time, its caret's tip on the status line's
// rule, clear of the time and the battery.
constexpr int kDeviceMenuW = 320;
constexpr int kDeviceCaretTipY = geo::kStatusH;
// The edges as the device's menu lists them, top to right (ui::Edge's order).
const char* const kEdgeNames[ui::kEdgeCount] = {"Top", "Bottom", "Left", "Right"};

const char* const kMemoSortNames[] = {"Created", "Title", "Last edited"};

}  // namespace

const char* screenName(Shell::Screen s) {
  return s == Shell::Screen::Home ? "home" : s == Shell::Screen::Launcher ? "launcher" : "app";
}

const std::vector<AppId>& Shell::launcherApps() {
  static const std::vector<AppId> apps(std::begin(ui::kApps), std::end(ui::kApps));
  return apps;
}

const std::vector<AppId>& Shell::favourites() {
  static const std::vector<AppId> f = {AppId::Memos, AppId::Tasks, AppId::Datebook, AppId::Reader};
  return f;
}

Rect Shell::cardRect(int offset) const {
  return {(area_.w - kCardW) / 2 + offset * (kCardW + kCardGap), kCardTop, kCardW, kCardH};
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
  // Each list keeps its first row on screen when a page holds more or
  // fewer rows, as PxOS's lists do.
  const int rows = area_.rowsPerPage();
  if (rows != rowsBefore)
    for (Card& c : cards_) c.page = c.page * rowsBefore / rows;
  log("wx: black_border top=%d bottom=%d left=%d right=%d area=%d,%d,%dx%d rows=%d why=%s", b.width(ui::Edge::Top),
      b.width(ui::Edge::Bottom), b.width(ui::Edge::Left), b.width(ui::Edge::Right), area_.x, area_.y, area_.w, area_.h,
      rows, why);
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
  int at = -1;
  for (size_t i = 0; i < cards_.size(); ++i)
    if (cards_[i].app == id) at = static_cast<int>(i);
  if (at < 0) {
    at = front_ + 1;
    cards_.insert(cards_.begin() + at, Card{id});
  }
  front_ = at;
  screen_ = Screen::App;
  log("wx: open app=%s from=%s", ui::appKey(id), from);
  logShown("open");
  return true;
}

bool Shell::goHome(const char* why) {
  menu_.close();
  screen_ = Screen::Home;
  logShown(why);
  return true;
}

bool Shell::openLauncher(const char* from) {
  menu_.close();
  screen_ = Screen::Launcher;
  log("wx: launcher open from=%s", from);
  logShown("launcher");
  return true;
}

// --- Sleep -----------------------------------------------------------------

void Shell::sleep() {
  menu_.close();
  asleep_ = true;
  down_ = false;
  log("wx: shown screen=sleep from=%s app=%s", screenName(screen_), front_ >= 0 ? ui::appKey(card().app) : "none");
}

void Shell::wake() {
  asleep_ = false;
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
  log("wx: contact from=%d,%d to=%d,%d held_ms=%lu move=%s reason=%s", downX_, downY_, x, y,
      static_cast<unsigned long>(heldMs), ui::navMoveName(r.move), r.reason);
  if (g == Gesture::None) return false;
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
  if (g == Gesture::Tap && downY_ <= geo::kStatusH) {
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
  const bool any = front_ >= 0;
  const bool onFront = any && cardRect(0).contains(x, y);
  if (g == Gesture::Left || g == Gesture::Right) {
    if (!any) return false;
    const int to = std::clamp(front_ + (g == Gesture::Left ? 1 : -1), 0, static_cast<int>(cards_.size()) - 1);
    if (to == front_) return false;
    front_ = to;
    logShown(g == Gesture::Left ? "flick_left" : "flick_right");
    return true;
  }
  if (g == Gesture::Up && onFront) {
    log("wx: card closed app=%s", ui::appKey(card().app));
    cards_.erase(cards_.begin() + front_);
    front_ = std::min(front_, static_cast<int>(cards_.size()) - 1);
    logShown("card_closed");
    return true;
  }
  if (g != Gesture::Tap) return false;
  if (onFront) {
    screen_ = Screen::App;
    log("wx: open app=%s from=card", ui::appKey(card().app));
    logShown("card");
    return true;
  }
  for (int side : {-1, 1}) {
    const int i = front_ + side;
    if (any && i >= 0 && i < static_cast<int>(cards_.size()) && cardRect(side).contains(x, y)) {
      front_ = i;
      logShown("side_card");
      return true;
    }
  }
  for (int i = 0; i < static_cast<int>(favourites().size()); ++i)
    if (favouriteRect(i).contains(x, y)) return openApp(favourites()[static_cast<size_t>(i)], "favourite");
  if (launcherMark().contains(x, y)) return openLauncher("mark");
  return false;
}

bool Shell::onLauncher(Gesture g, int x, int y) {
  if (g != Gesture::Tap) return false;
  if (y < kSheetTop) return goHome("launcher_closed");
  // The favourites bar stays in front of the sheet and works as on Home;
  // the launcher's mark, shown pressed, closes the launcher.
  if (y >= homeRuleY()) {
    for (int i = 0; i < static_cast<int>(favourites().size()); ++i)
      if (favouriteRect(i).contains(x, y)) return openApp(favourites()[static_cast<size_t>(i)], "favourite");
    if (launcherMark().contains(x, y)) return goHome("launcher_closed");
    return false;
  }
  if (launcherClose().contains(x, y)) return goHome("launcher_closed");
  for (int i = 0; i < static_cast<int>(launcherApps().size()); ++i)
    if (launcherCell(i).contains(x, y)) return openApp(launcherApps()[static_cast<size_t>(i)], "launcher");
  return false;
}

bool Shell::onApp(Gesture g, int x, int y) {
  Card& c = card();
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
    log("wx: not built what=new app=%s", ui::appKey(c.app));
    return false;
  }
  if (listApp(c.app) && y >= geo::kContentTop && y < area_.rowsBottom()) {
    log("wx: not built what=open_record app=%s row=%d", ui::appKey(c.app), (y - geo::kContentTop) / geo::kRowH);
    return false;
  }
  return false;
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
  menu_.popover(std::move(items), area_.ellipsisCx(), 60, 276, area_.w - 8);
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
  if (kind >= kDeviceMenu) return chooseDevice(layer, kind, row);
  Card& c = card();
  const MenuLayer& l = menu_.layer(layer);
  const std::string label = l.items[static_cast<size_t>(row)].label;
  if (kind == kAppMenu) {
    if (l.items[static_cast<size_t>(row)].leadsOn) {
      openLayer(row);
      return true;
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
  // section rule and the settings, for the first version only the screen's
  // edges.
  const ui::DateTime t = ui::fromSeconds(clockAt(nowMs));
  char date[32];
  std::snprintf(date, sizeof(date), "%.3s %d %s", ui::weekdayName(ui::weekdayOf(t)), t.day, ui::monthAbbrev(t.month));
  char battery[8] = "";
  if (battery_ >= 0) std::snprintf(battery, sizeof(battery), "%d%%", battery_);
  std::vector<MenuItem> items;
  items.push_back({date, battery});
  items.push_back({"Screen edges", edgesSummary(border_), true, true});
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
  menu_.push("Screen edges", std::move(items), -1, 1);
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

bool Shell::chooseDevice(int layer, int kind, int row) {
  (void)layer;
  if (kind == kDeviceMenu) {
    // The date and the battery are for reading: a tap on them does nothing.
    if (row != 1) return false;
    openEdgesLayer();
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
    // Black to its edges already: the border changes nothing.
    s.fill({0, 0, s.width(), s.height()}, kBlack);
  }
  // Everything in the area's coordinates, kept inside it; then the border.
  s.setClip(area_.onScreen());
  s.setShiftX(area_.x);
  s.setShiftY(area_.y);
  if (asleep_) {
    drawSleep(s);
  } else {
    drawScreen(s, nowMs);
  }
  s.setShiftX(0);
  s.setShiftY(0);
  s.clearClip();
  if (!asleep_) ui::blackBorder(s, ui::heldBorder(border_, ui::Orientation::Upright));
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
      drawFavourites(s);
      break;
    case Screen::App:
      drawApp(s, card(), nowMs);
      break;
  }
  menu_.draw(s);
}

// A stand-in until WxOS's sleep screen is designed: white on black, as
// PxOS's is, so the panel is plainly asleep; "Asleep" in Title and how to
// wake it in Small, centred down the screen.
void Shell::drawSleep(Surface& s) const {
  // Centred in the area as the screen's middle is with no border.
  const int dy = (area_.h - ui::kScreenH) / 2;
  s.textCentered(type::title(), 0, area_.w, type::capsTop(type::title(), 340 + dy, type::kTitleLine), "Asleep",
                 kWhite);
  s.textCentered(type::small(), 0, area_.w, type::capsTop(type::small(), 396 + dy, type::kSmallLine),
                 "Press the power button to wake.", kWhite);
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

void Shell::drawApp(Surface& s, const Card& c, uint32_t nowMs) const {
  statusLine(s, area_, shownTime_.c_str(), battery_);
  appLine(s, area_, ui::appTitle(c.app), filterName(c).c_str());
  if (listApp(c.app)) {
    drawList(s, c, nowMs);
    foot(s, area_, "New");
  } else {
    s.textCentered(type::small(), 0, area_.w, 380, "Not built in WxOS yet.", kBlack);
  }
}

void Shell::drawCardSmall(Surface& s, const Card& c, const Rect& r, uint32_t nowMs) const {
  // The app again at card size: its line 34 px, the rows 34 px in Mini, the
  // foot 30 px; no status line, which Home has over the cards.
  const ui::Font& mini = type::mini();
  s.text(type::smallBold(), r.x + 10, type::capsTop(type::smallBold(), r.y, 34), ui::appTitle(c.app), kBlack);
  const std::string f = filterName(c);
  if (!f.empty())
    s.text(mini, r.x + 14 + Surface::textWidth(type::smallBold(), ui::appTitle(c.app)), type::capsTop(mini, r.y + 2, 34),
           f.c_str(), kBlack);
  ellipsis(s, r.right() - 22, r.y + 18, 4, 6);
  s.fill({r.x, r.y + 34, r.w, 2}, kBlack);
  constexpr int kRow = 34;
  const int top = r.y + 36, right = r.right() - 16;
  const int perPage = area_.rowsPerPage();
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
        s.text(mini, r.x + 10, type::capsTop(mini, y + 6, kRow - 6), ui::taskHeadingName(row.group), kBlack);
      } else {
        const ui::Task& t = all[static_cast<size_t>(row.task)];
        checkBox(s, r.x + 10, y + (kRow - 12) / 2, 12, t.done);
        const std::string d = ui::fitted(mini, t.description, right - r.x - 32);
        s.text(mini, r.x + 30, type::capsTop(mini, y, kRow), d.c_str(), kBlack);
      }
      s.fill({r.x + 10, y + kRow - 1, right - r.x - 10, 1}, kBlack);
    }
  }
  const int pages = std::max(1, (n + perPage - 1) / perPage);
  if (pages > 1) {
    const ui::marks::ScrollBarShape small = {3, 5, 5, 5, 0.5f, 12, 3, 8};
    ui::marks::scrollBar(s, static_cast<float>(c.page) / pages, 1.0f / pages, top, r.y + 443, r.right() - 8, small);
  }
  s.fill({r.x, r.y + 443, r.w, 1}, kBlack);
  frame(s, {r.x + 10, r.y + 449, 50, 26}, 1);
  s.textCentered(mini, r.x + 10, 50, type::capsTop(mini, r.y + 449, 26), "New", kBlack);
}

void Shell::drawCard(Surface& s, const Card& c, const Rect& r, uint32_t nowMs) const {
  const Rect clip = {std::max(r.x, 0), r.y, std::min(r.right(), area_.w) - std::max(r.x, 0), r.h};
  if (clip.w <= 0) return;
  // A clip is set in the screen's coordinates.
  s.setClip({clip.x + area_.x, clip.y + area_.y, clip.w, clip.h});
  s.fill(r, kWhite);
  // Drawn again where the shell can (Memos and Tasks); any other app's
  // screen made smaller and dithered, which needs nothing of the app.
  const CardWay way = cardWay_ == CardWay::Drawn && !listApp(c.app) ? CardWay::Dithered : cardWay_;
  if (way == CardWay::Drawn) {
    drawCardSmall(s, c, r, nowMs);
  } else {
    // The whole screen at full size, then made smaller: the area's part
    // of it, which drawApp() draws from the top-left.
    std::vector<uint8_t> px(static_cast<size_t>(ui::kScreenW) * ui::kScreenH, kWhite);
    Surface full(px.data(), s.mode());
    drawApp(full, c, nowMs);
    if (area_.w != ui::kScreenW)
      for (int y = 1; y < area_.h; ++y)
        std::copy_n(px.begin() + static_cast<long>(y) * ui::kScreenW, area_.w, px.begin() + static_cast<long>(y) * area_.w);
    std::vector<uint8_t> small = scaleDown(px.data(), area_.w, area_.h, r.w, r.h);
    if (way == CardWay::Scaled) {
      cutAtHalf(small);
    } else {
      ditherAtkinson(small, r.w, r.h);
    }
    blit(s, small, r.w, r.h, r.x, r.y);
  }
  frame(s, r, kCardBorder);
  s.setClip(area_.onScreen());
}

void Shell::drawHome(Surface& s, uint32_t nowMs) const {
  statusLine(s, area_, shownTime_.c_str(), battery_);
  if (front_ < 0) {
    s.textCentered(type::small(), 0, area_.w, 300, "No apps open", kBlack);
  } else {
    for (int side : {-1, 1}) {
      const int i = front_ + side;
      if (i >= 0 && i < static_cast<int>(cards_.size())) drawCard(s, cards_[static_cast<size_t>(i)], cardRect(side), nowMs);
    }
    drawCard(s, card(), cardRect(0), nowMs);
    s.textCentered(type::main(), 0, area_.w, type::capsTop(type::main(), 566, 32), ui::appTitle(card().app), kBlack);
    char of[24];
    std::snprintf(of, sizeof(of), "%d of %d", front_ + 1, static_cast<int>(cards_.size()));
    s.textCentered(type::mini(), 0, area_.w, type::capsTop(type::mini(), 598, 18), of, kBlack);
  }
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

void Shell::drawLauncher(Surface& s) const {
  // A sheet over Home from y 120 down behind the favourites bar: a 3 px
  // rule along its top, then the search field with its X, then every app
  // A to Z.
  s.fill({0, kSheetTop, area_.w, homeRuleY() - kSheetTop}, kWhite);
  s.fill({0, kSheetTop, area_.w, 3}, kBlack);
  const Rect x = launcherClose();
  const Rect field = {16, kSheetTop + 20, x.x - 12 - 16, 48};
  frame(s, field, 2);
  searchMark(s, field.x + 12, field.y + 13);
  s.text(type::main(), field.x + 44, type::capsTop(type::main(), field.y, field.h), "Search", kBlack);
  frame(s, x, 2);
  closeMark(s, x.x + 14, x.y + 14);
  for (int i = 0; i < static_cast<int>(launcherApps().size()); ++i) {
    const Rect c = launcherCell(i);
    const AppId id = launcherApps()[static_cast<size_t>(i)];
    // PxOS's 60 px icon in the middle of the design's 64 px square.
    ui::drawAppIcon(s, id, c.x + c.w / 2 - 30 - ui::kIconX, c.y + 6 + 2 - ui::kIconY);
    s.textCentered(type::mini(), c.x, c.w, c.y + 6 + 70, ui::appName(id), kBlack);
  }
}

}  // namespace wx
