// Host tests for WxOS's shell (src/wx/, docs/wxos.md): what a contact does
// on Home, in the launcher, on a list and in the menu, and the screens as
// PNGs (wx-*.png) when given an output folder. Mono only, as the shell
// draws. Placeholder records only. Never talks to a device.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/probe/render.h"
#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/ui/border.h"
#include "../../src/ui/clock.h"
#include "../../src/ui/splash.h"
#include "../../src/wx/keyboard.h"
#include "../../src/wx/menu.h"
#include "../../src/wx/parts.h"
#include "../../src/wx/shell.h"
#include "../../src/picture/sleep_pictures.h"
#include "../../src/wx/type.h"
#include "portrait_png.h"

using namespace ui;
using wx::Keyboard;
using wx::Shell;

namespace {

int checks = 0, failures = 0;
std::string outDir;
std::vector<std::string> logLines;

#define CHECK(c)                                                            \
  do {                                                                      \
    ++checks;                                                               \
    if (!(c)) {                                                             \
      ++failures;                                                           \
      std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c);           \
    }                                                                       \
  } while (0)

void collect(const char* line) { logLines.push_back(line); }
bool logged(const char* part) {
  for (const std::string& l : logLines)
    if (l.find(part) != std::string::npos) return true;
  return false;
}

uint32_t nextId = 0;
uint32_t countingId() { return ++nextId; }
store::Env testEnv() {
  store::Env e;
  e.random = countingId;
  return e;
}

constexpr int kWidthBytes = probe::kPanelW / 8;
constexpr size_t kFrameBytes = static_cast<size_t>(kWidthBytes) * probe::kPanelH;
// The design's time, as the simulator's clock chip starts: 2026-11-29 09:41.
const int64_t kClock = toSeconds(DateTime{2026, 11, 29, 9, 41, 0});

// A store with the placeholders the renders show: Memos' nine first-run
// memos and six more, so the list has a second page, and a few tasks.
struct Rig {
  store::MemoryFiles files;
  store::Collection memos{"memos", &files, testEnv()};
  store::Collection tasks{"tasks", &files, testEnv()};
  store::Collection categories{"categories", &files, store::Env()};
  uint32_t t = 1000;
  Shell shell{t, kClock, collect, &memos, &tasks, &categories};

  // `extras` false: the first-run memos alone, as the simulator's blank
  // flash has them.
  explicit Rig(bool extras = true) {
    shell.setBattery(87);
    logLines.clear();
    if (!extras) return;
    bool stored = false;
    const char* more[] = {"Bike service notes", "Ferry times", "Phrases to learn", "House paint colours",
                          "Questions for the vet", "Books to read"};
    const uint32_t personal = shell.categories().list(0).at(0).number;
    int k = 0;
    for (const char* m : more) shell.memos().put(0, m, k++ % 2 ? personal : store::kUnfiled, stored);
    const int32_t today = static_cast<int32_t>(kClock / 86400);
    struct T {
      const char* d;
      int32_t due;
      bool done;
    };
    const T ts[] = {{"Renew library card", today - 2, false}, {"Call the plumber", today, false},
                    {"Water the plants", today, true},       {"Pick up the parcel", today + 2, false},
                    {"Book a table for Friday", today + 4, false}, {"Sort the photos", kNoDate, false}};
    for (const T& x : ts) {
      Task task;
      task.description = x.d;
      task.due = x.due;
      task.done = x.done;
      shell.tasks().save(task, stored);
    }
    logLines.clear();
  }
  // A tap: down and up in the same place.
  bool tap(int x, int y) {
    shell.press(x, y, t);
    t += 80;
    return shell.release(x, y, 80, t);
  }
  bool tap(const Rect& r) { return tap(r.x + r.w / 2, r.y + r.h / 2); }
  bool flick(int x0, int y0, int x1, int y1) {
    shell.press(x0, y0, t);
    t += 150;
    return shell.release(x1, y1, 150, t);
  }
};

struct Screen {
  std::vector<uint8_t> px = std::vector<uint8_t>(static_cast<size_t>(kScreenW) * kScreenH);
};

void render(const Rig& r, const char* name) {
  Screen sc;
  Surface s(sc.px.data(), RenderMode::Mono);
  r.shell.draw(s, r.t);
  if (outDir.empty()) return;
  std::vector<uint8_t> frame(kFrameBytes);
  presentMono(s, frame.data(), kWidthBytes);
  const std::string path = outDir + "/wx-" + name + ".png";
  const bool ok = probe_png::writeHeldPng(path, frame.data(), kWidthBytes, Orientation::Upright);
  CHECK(ok);
  if (ok) std::printf("  wrote %s\n", path.c_str());
}

// --- The tests ---------------------------------------------------------------

void test_home_and_launcher() {
  Rig r;
  CHECK(r.shell.screen() == Shell::Screen::Home);
  CHECK(r.shell.cards().empty());
  render(r, "home-empty");
  // The launcher's mark opens it; its X closes it.
  CHECK(r.tap(r.shell.launcherMark()));
  CHECK(r.shell.screen() == Shell::Screen::Launcher);
  render(r, "launcher-empty");
  CHECK(r.tap(r.shell.launcherClose()));
  CHECK(r.shell.screen() == Shell::Screen::Home);
  // The pad opens it from Home, and a tap above the sheet closes it.
  CHECK(r.shell.bottom(r.t));
  CHECK(r.shell.screen() == Shell::Screen::Launcher);
  CHECK(r.tap(240, 60));
  CHECK(r.shell.screen() == Shell::Screen::Home);
  // An app from the launcher opens as a card, in front.
  r.shell.bottom(r.t);
  int clock = -1, memos = -1, tasks = -1;
  for (int i = 0; i < static_cast<int>(Shell::launcherApps().size()); ++i) {
    if (Shell::launcherApps()[static_cast<size_t>(i)] == AppId::Clock) clock = i;
    if (Shell::launcherApps()[static_cast<size_t>(i)] == AppId::Memos) memos = i;
    if (Shell::launcherApps()[static_cast<size_t>(i)] == AppId::Tasks) tasks = i;
  }
  CHECK(r.tap(r.shell.launcherCell(tasks)));
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards().size() == 1);
  // The pad goes Home; a favourite opens another card, first: newest first.
  CHECK(r.shell.bottom(r.t));
  render(r, "home-one");
  CHECK(r.tap(r.shell.favouriteRect(0)));  // Memos
  CHECK(r.shell.cards().size() == 2 && r.shell.front() == 0 && r.shell.cards()[0].app == AppId::Memos);
  r.shell.bottom(r.t);
  r.shell.bottom(r.t);
  CHECK(r.tap(r.shell.launcherCell(clock)));
  CHECK(r.shell.cards().size() == 3 && r.shell.cards()[0].app == AppId::Clock);
  render(r, "not-built");
  r.shell.bottom(r.t);
  CHECK(r.shell.homeCard(0) == 0 && r.shell.homeCard(1) == 1 && r.shell.homeCard(2) == 2 && r.shell.homeCard(3) < 0);
  for (wx::CardWay w : {wx::CardWay::Scaled, wx::CardWay::Dithered, wx::CardWay::Drawn}) {
    r.shell.setCardWay(w);
    render(r, (std::string("home-") + wx::cardWayName(w)).c_str());
  }
  r.shell.setCardWay(wx::CardWay::Drawn);
  render(r, "home");
  CHECK(r.shell.bottom(r.t));
  render(r, "launcher");
  r.shell.bottom(r.t);
  // No flick sideways, and a flick up on a card closes nothing.
  CHECK(!r.flick(240, 300, 400, 305));
  CHECK(!r.flick(120, 300, 125, 100));
  CHECK(r.shell.cards().size() == 3 && r.shell.homePages() == 1);
  // A tap on a card opens it; Home again keeps the order.
  CHECK(r.tap(r.shell.cardRect(2)));
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[static_cast<size_t>(r.shell.front())].app == AppId::Tasks);
  r.shell.bottom(r.t);
  CHECK(r.shell.homeCard(2) == 2 && r.shell.cards()[2].app == AppId::Tasks);
  // The close box closes its card; its place stays empty until Home is left.
  const Rect box = r.shell.closeBoxTap(0);
  CHECK(r.tap(box.x + box.w / 2, box.y + box.h / 2));
  CHECK(logged("wx: card closed app=clock place=1"));
  CHECK(r.shell.cards().size() == 2 && r.shell.homeCard(0) < 0 && r.shell.homeCard(1) == 0);
  render(r, "home-closed-one");
  r.tap(r.shell.cardRect(1));
  r.shell.bottom(r.t);
  CHECK(r.shell.homeCard(0) == 0 && r.shell.homeCard(1) == 1 && r.shell.homeCard(2) < 0);
  (void)memos;
}

// Home with four and six apps open: two rows of two a page, the newest
// first; the close box takes a tap where it reaches over a neighbour; more
// than four turn by a flick up or down, with the scroll bar.
void test_home_pages() {
  Rig r;
  const AppId apps[] = {AppId::Calc, AppId::Clock, AppId::Datebook, AppId::Memos, AppId::Tasks, AppId::Reader};
  for (int k = 0; k < 4; ++k) r.shell.openApp(apps[k], "test");
  r.shell.bottom(r.t);
  CHECK(r.shell.homePages() == 1);
  CHECK(r.shell.cards()[0].app == AppId::Memos && r.shell.homeCard(0) == 0);
  render(r, "home-four");
  // Each card where the design puts it, with no border.
  CHECK(r.shell.cardRect(0).x == 24 && r.shell.cardRect(0).y == 52 && r.shell.cardRect(0).w == 208 &&
        r.shell.cardRect(0).h == 300);
  CHECK(r.shell.cardRect(3).x == 248 && r.shell.cardRect(3).y == 390);
  // The top right card's close box: inside the card, past its corner, and
  // a tap there reaching over the card to its left (x 248 + 16) goes to it.
  Screen sc;
  {
    Surface s(sc.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  const Rect c1 = r.shell.cardRect(1);
  CHECK(sc.px[static_cast<size_t>(c1.y - 10) * kScreenW + c1.right()] == kBlack);   // above the card
  CHECK(sc.px[static_cast<size_t>(c1.y) * kScreenW + c1.right()] == kWhite);        // the X's middle
  // The top row's boxes clear the status line.
  CHECK(c1.y - wx::kCloseBoxD / 2 > wx::geo::kStatusH);
  const Rect b0 = r.shell.closeBoxTap(0);
  CHECK(b0.right() > r.shell.cardRect(1).x);
  CHECK(r.tap(r.shell.cardRect(1).x + 4, b0.y + 30));
  CHECK(r.shell.screen() == Shell::Screen::Home && r.shell.cards().size() == 3);
  CHECK(logged("wx: card closed app=memos place=1"));
  r.tap(r.shell.cardRect(1));
  r.shell.bottom(r.t);
  r.shell.openApp(AppId::Memos, "test");
  for (int k = 4; k < 6; ++k) r.shell.openApp(apps[k], "test");
  r.shell.bottom(r.t);
  // Six: the page with the one last in front (Reader, first), and a second.
  CHECK(r.shell.cards().size() == 6 && r.shell.homePages() == 2 && r.shell.homePage() == 0);
  render(r, "home-six");
  CHECK(r.flick(240, 500, 245, 300));
  CHECK(r.shell.homePage() == 1 && r.shell.homeCard(0) == 4 && r.shell.homeCard(2) < 0);
  CHECK(logged("wx: home page from=1 to=2 of=2"));
  render(r, "home-six-page-2");
  CHECK(!r.flick(240, 500, 245, 300));
  // A card closed on the last page: its place empty; the last card closed,
  // the page goes and Home shows the first.
  const Rect b1 = r.shell.closeBoxTap(1);
  CHECK(r.tap(b1.x + b1.w / 2, b1.y + b1.h / 2));
  CHECK(r.shell.homePages() == 2 && r.shell.homeCard(1) < 0 && r.shell.homeCard(0) == 4);
  const Rect b0p2 = r.shell.closeBoxTap(0);
  CHECK(r.tap(b0p2.x + b0p2.w / 2, b0p2.y + b0p2.h / 2));
  CHECK(r.shell.homePages() == 1 && r.shell.homePage() == 0 && r.shell.cards().size() == 4);
  CHECK(r.flick(240, 300, 245, 500) == false);
  // At a 12 px border on every edge the cards fit the area: the right
  // column's close boxes clear the area's edge, the top row's the status
  // line, and the lower row's the favourites' rule.
  r.shell.setBorder(Border::all(12), "test");
  const Rect c3 = r.shell.cardRect(3);
  CHECK(c3.right() + wx::kCloseBoxD / 2 < r.shell.area().w);
  CHECK(r.shell.cardRect(1).y - wx::kCloseBoxD / 2 > wx::geo::kStatusH);
  CHECK(c3.bottom() < r.shell.homeRuleY());
  CHECK(r.shell.cardRect(0).w == 196 && c3.h == 288);
  render(r, "home-four-edges-12");
}

// Home with every card closed is empty above the favourites.
void test_home_empty() {
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  r.shell.bottom(r.t);
  const Rect b = r.shell.closeBoxTap(0);
  CHECK(r.tap(b.x + b.w / 2, b.y + b.h / 2));
  CHECK(r.shell.cards().empty() && r.shell.front() == -1);
  Screen sc;
  {
    Surface s(sc.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  bool blank = true;
  for (int y = wx::geo::kStatusH; y < r.shell.homeRuleY(); ++y)
    for (int x = 0; x < kScreenW; ++x) blank = blank && sc.px[static_cast<size_t>(y) * kScreenW + x] == kWhite;
  CHECK(blank);
}

void test_list_paging() {
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  CHECK(r.shell.pages() == 2);
  render(r, "memos");
  // A flick up turns to the next page, decided at the lift.
  CHECK(r.flick(200, 500, 205, 300));
  CHECK(r.shell.cards()[0].page == 1);
  render(r, "memos-page-2");
  // Not past the last.
  CHECK(!r.flick(200, 500, 205, 300));
  CHECK(r.shell.cards()[0].page == 1);
  // A short move is neither a tap nor a flick: nothing.
  CHECK(!r.flick(200, 400, 200, 380));
  CHECK(r.shell.cards()[0].page == 1);
  // A flick down turns back.
  CHECK(r.flick(200, 300, 205, 500));
  CHECK(r.shell.cards()[0].page == 0);
  // Sideways on a list does nothing.
  CHECK(!r.flick(100, 400, 400, 410));
  // A tap on a row opens its memo (test_memo_open); back is the list.
  CHECK(r.tap(200, 120) && r.shell.cards()[0].memo != 0);
  CHECK(r.tap(20, wx::Area::kRecordMidY) && r.shell.cards()[0].memo == 0);
  // The page is the card's: Home and back keeps it.
  r.flick(200, 500, 205, 300);
  r.shell.bottom(r.t);
  r.tap(240, 300);
  CHECK(r.shell.cards()[0].page == 1);

  Rig t;
  t.shell.openApp(AppId::Tasks, "test");
  CHECK(t.shell.pages() == 1);
  render(t, "tasks");
}

void test_menu() {
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  CHECK(r.tap(r.shell.area().ellipsisTap()));
  CHECK(r.shell.menu().depth() == 1);
  render(r, "memos-menu");
  // Category leads on: a layer over the first, stepped toward the middle,
  // starting halfway down the row that opened it.
  const Rect cat = r.shell.menu().rowRect(0, 1);
  CHECK(r.tap(cat.x + 40, cat.y + cat.h / 2));
  CHECK(r.shell.menu().depth() == 2);
  const wx::MenuLayer& first = r.shell.menu().layer(0);
  const wx::MenuLayer& second = r.shell.menu().layer(1);
  CHECK(second.box.x == first.box.x - wx::Menu::kStep);
  CHECK(second.box.y == cat.y + wx::Menu::kRowH / 2);
  CHECK(first.opened == 1 && second.marked == 0);  // All
  render(r, "memos-category");
  // A tap on the first layer, outside the second, closes the second.
  CHECK(r.tap(first.box.right() - 10, first.box.y + 20));
  CHECK(r.shell.menu().depth() == 1);
  // Choosing Personal filters the list and closes the menu; the title shows it.
  r.tap(cat.x + 40, cat.y + cat.h / 2);
  const Rect personal = r.shell.menu().rowRect(1, 1);
  CHECK(r.shell.menu().layer(1).items[1].label == "Personal");
  CHECK(r.tap(personal.x + 40, personal.y + personal.h / 2));
  CHECK(!r.shell.menu().open());
  CHECK(logged("wx: category app=memos chosen=\"Personal\""));
  CHECK(r.shell.cards()[0].filter != kAllCategories);
  CHECK(r.shell.pages() == 1);
  render(r, "memos-personal");
  // The menu again shows the choice, and a tap outside it closes it.
  r.tap(r.shell.area().ellipsisTap());
  CHECK(r.shell.menu().layer(0).items[1].value == "Personal");
  CHECK(r.tap(60, 600));
  CHECK(!r.shell.menu().open());
  // Tasks has the same menu.
  r.shell.openApp(AppId::Tasks, "test");
  r.tap(r.shell.area().ellipsisTap());
  const Rect tcat = r.shell.menu().rowRect(0, 1);
  r.tap(tcat.x + 40, tcat.y + tcat.h / 2);
  CHECK(r.shell.menu().depth() == 2);
  render(r, "tasks-category");
}

// The card thumbnails, the three ways side by side at full size: a sheet
// to compare them by, each a card (208 x 300 with no border), 24 px apart.
// Memos, then Clock (not built, so its own screen made smaller).
void test_thumbnail_sheet() {
  Rig r;
  r.shell.openApp(AppId::Clock, "test");
  r.shell.openApp(AppId::Memos, "test");
  r.shell.bottom(r.t);
  const Rect c0 = r.shell.cardRect(0);
  const int w = c0.w * 3 + 24 * 4, h = c0.h * 2 + 24 * 3;
  std::vector<uint8_t> sheet(static_cast<size_t>(w) * h, kWhite);
  int k = 0;
  for (wx::CardWay way : {wx::CardWay::Scaled, wx::CardWay::Dithered, wx::CardWay::Drawn}) {
    r.shell.setCardWay(way);
    Screen sc;
    Surface s(sc.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
    const int dx = 24 + k * (c0.w + 24);
    for (int place = 0; place < 2; ++place) {
      const Rect c = r.shell.cardRect(place);
      const int dy = 24 + place * (c0.h + 24);
      for (int y = 0; y < c.h; ++y)
        for (int x = 0; x < c.w; ++x) sheet[static_cast<size_t>(y + dy) * w + dx + x] = s.at(c.x + x, c.y + y);
    }
    ++k;
  }
  if (outDir.empty()) return;
  std::vector<uint8_t> raw;
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    for (int x = 0; x < w; ++x) raw.push_back(sheet[static_cast<size_t>(y) * w + x] >= 0x80 ? kWhite : kBlack);
  }
  const std::string path = outDir + "/wx-thumbnails.png";
  const bool ok = probe_png::writeGrayPng(path, raw, w, h, 8);
  CHECK(ok);
  if (ok) std::printf("  wrote %s\n", path.c_str());
}

// What sim/scenarios/wx-shell.txt shows, for sim_test.sh to check its
// screens against byte for byte.
void test_simulator_screens() {
  Rig r(false);
  r.shell.bottom(r.t);
  r.tap(420, 376);  // Memos, the eighth
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[0].app == AppId::Memos);
  render(r, "seeded-memos");
  CHECK(!r.flick(200, 500, 205, 308));
  r.tap(444, 53);
  r.tap(260, 151);
  CHECK(r.shell.menu().depth() == 2);
  render(r, "seeded-memos-category");
  r.tap(250, 320);
  CHECK(logged("wx: category app=memos chosen=\"Work\""));
  r.shell.bottom(r.t);
  render(r, "seeded-home");
}

// A picture drawn alone, as the shell draws it asleep.
Screen pictureAlone(const picture::SleepPicture& p) {
  Screen sc;
  Surface s(sc.px.data(), RenderMode::Mono);
  p.draw(s);
  return sc;
}

// The power button's sleep: the menu closes, the sleep picture is drawn in
// place of the screen, and the wake puts that screen back as it was.
void test_sleep() {
  Rig r(false);
  r.shell.openApp(AppId::Memos, "test");
  Screen before;
  {
    Surface s(before.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  r.tap(444, 53);
  CHECK(r.shell.menu().open());
  logLines.clear();
  r.shell.sleep();
  CHECK(r.shell.asleep() && !r.shell.menu().open());
  CHECK(logged("wx: shown screen=sleep from=app app=memos"));
  // Shuffle, the default, picked one; the screen is that picture alone.
  CHECK(r.shell.sleepPictureChoice() == "shuffle" && r.shell.sleepPicture());
  CHECK(logged((std::string("wx: sleep_picture shown=") + r.shell.sleepPicture()->key() + " choice=shuffle").c_str()));
  Screen asleep;
  {
    Surface s(asleep.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  CHECK(asleep.px == pictureAlone(*r.shell.sleepPicture()).px);
  // Input while asleep does nothing.
  CHECK(!r.shell.bottom(r.t));
  CHECK(!r.tap(240, 400));
  CHECK(r.shell.asleep());
  r.shell.wake();
  CHECK(!r.shell.asleep() && r.shell.screen() == Shell::Screen::App);
  CHECK(logged("wx: shown screen=app app=memos cards=1 front=1 page=1 menu=0 why=wake"));
  Screen after;
  {
    Surface s(after.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  CHECK(after.px == before.px);
}

// The launcher rises behind the favourites bar: the bar is drawn as on
// Home, but for the launcher's mark, shown pressed, and works as on Home.
// Every built-in picture fills the panel in black and white, with some of
// each; Shuffle never shows the same one twice running and shows them all;
// a choice this build does not know is Shuffle.
void test_sleep_pictures() {
  const std::vector<const picture::SleepPicture*>& all = picture::builtInSleepPictures();
  CHECK(all.size() == 6);
  for (const picture::SleepPicture* p : all) {
    CHECK(picture::findSleepPicture(p->key()) == p);
    Rig r(false);
    r.shell.setSleepPicture(p->key(), "test");
    CHECK(r.shell.sleepPictureChoice() == p->key());
    r.shell.sleep();
    CHECK(r.shell.sleepPicture() == p);
    render(r, (std::string("sleep-") + p->key()).c_str());
    const Screen sc = pictureAlone(*p);
    size_t black = 0, other = 0;
    for (uint8_t v : sc.px) {
      black += v == kBlack;
      other += v != kBlack && v != kWhite;
    }
    CHECK(other == 0);
    // Neither nearly blank nor nearly black: 5% to 80% black.
    CHECK(black > sc.px.size() / 20 && black < sc.px.size() * 4 / 5);
    // Drawn the same twice: nothing left over from what was there.
    Screen again;
    std::fill(again.px.begin(), again.px.end(), kBlack);
    {
      Surface s(again.px.data(), RenderMode::Mono);
      s.setClip({10, 10, 20, 20});
      s.setShiftX(7);
      p->draw(s);
    }
    CHECK(again.px == sc.px);
  }
  CHECK(!picture::findSleepPicture("no-such-picture") && !picture::findSleepPicture(nullptr));

  Rig r(false);
  r.shell.setShuffleSeed(12345);
  std::vector<int> seen(all.size());
  const picture::SleepPicture* last = nullptr;
  bool repeated = false;
  for (int i = 0; i < 60; ++i) {
    r.shell.sleep();
    const picture::SleepPicture* p = r.shell.sleepPicture();
    repeated = repeated || p == last;
    for (size_t k = 0; k < all.size(); ++k) seen[k] += all[k] == p;
    last = p;
    r.shell.wake();
  }
  CHECK(!repeated);
  for (int n : seen) CHECK(n > 0);

  logLines.clear();
  r.shell.setSleepPicture("a-newer-builds-picture", "settings");
  CHECK(r.shell.sleepPictureChoice() == "shuffle");
  CHECK(logged("wx: sleep_picture choice=shuffle why=settings unknown=1"));
  r.shell.setSleepPicture("great-wave", "settings");
  CHECK(logged("wx: sleep_picture choice=great-wave why=settings"));
  r.shell.sleep();
  CHECK(r.shell.sleepPicture() == picture::findSleepPicture("great-wave"));

  // A stored picture that cannot be inflated (no memory for its 48,000
  // bytes): Arcs, a pattern that never fails, in its place, said once.
  store::setBulkMemory(
      [](size_t n) -> void* { return n == static_cast<size_t>(picture::kPictureBytes) ? nullptr : std::malloc(n); },
      nullptr);
  logLines.clear();
  Screen failed, again;
  {
    Surface s(failed.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
    Surface s2(again.px.data(), RenderMode::Mono);
    r.shell.draw(s2, r.t);
  }
  store::setBulkMemory(nullptr, nullptr);
  int said = 0;
  for (const std::string& l : logLines)
    said += l.find("wx: sleep_picture failed picture=great-wave result=no_memory shown=arcs") != std::string::npos;
  CHECK(said == 1);
  CHECK(failed.px == pictureAlone(*picture::findSleepPicture("arcs")).px && again.px == failed.px);
}

void test_launcher_behind_favourites() {
  Rig r;
  Screen home, launcher;
  {
    Surface s(home.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  CHECK(r.shell.bottom(r.t));
  {
    Surface s(launcher.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  // From the rule over the favourites down, the two match left of the
  // mark's pressed box, and the box is black around the mark.
  const Rect m = r.shell.launcherMark();
  bool same = true;
  for (int y = r.shell.homeRuleY(); y < kScreenH; ++y)
    for (int x = 0; x < m.x - 4; ++x) same = same && home.px[static_cast<size_t>(y) * kScreenW + x] ==
                                                          launcher.px[static_cast<size_t>(y) * kScreenW + x];
  CHECK(same);
  CHECK(launcher.px[static_cast<size_t>(m.y + 8) * kScreenW + m.x - 2] == kBlack);
  CHECK(home.px[static_cast<size_t>(m.y + 8) * kScreenW + m.x - 2] == kWhite);
  // The sheet stops at the rule: the launcher's last row of apps above it.
  const int last = static_cast<int>(Shell::launcherApps().size()) - 1;
  CHECK(r.shell.launcherCell(last).bottom() <= r.shell.homeRuleY());
  render(r, "launcher-over-favourites");
  // The mark closes the launcher.
  CHECK(r.tap(m));
  CHECK(r.shell.screen() == Shell::Screen::Home);
  CHECK(logged("why=launcher_closed"));
  // A favourite opens its app from the launcher.
  r.shell.bottom(r.t);
  CHECK(r.tap(r.shell.favouriteRect(1)));  // Tasks
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[0].app == AppId::Tasks);
  CHECK(logged("wx: open app=tasks from=favourite"));
}

// The device's menu: a tap on the status line opens it, with the date and
// the battery, then Screen edges, its layer of four edges, and each edge's
// widths.
void test_device_menu() {
  Rig r;
  CHECK(r.tap(300, 10));
  CHECK(r.shell.menu().depth() == 1);
  const wx::MenuLayer& first = r.shell.menu().layer(0);
  CHECK(first.items.size() == 5);
  CHECK(first.items[0].label == "Sun 29 Nov" && first.items[0].value == "87%");
  CHECK(first.items[1].label == "Light" && first.items[1].value == "Off" && first.items[1].leadsOn);
  CHECK(first.items[1].ruleBefore);
  CHECK(first.items[2].label == "Dark mode" && first.items[2].value == "Off" && !first.items[2].leadsOn);
  CHECK(first.items[3].label == "Screen edges" && first.items[3].value == "Off" && first.items[3].leadsOn);
  CHECK(first.items[4].label == "Sleep picture" && first.items[4].value == "Shuffle" && first.items[4].leadsOn);
  for (int i = 2; i < 5; ++i) CHECK(!first.items[static_cast<size_t>(i)].ruleBefore);
  // Its caret on the status line, under the time; the box centred.
  CHECK(first.caretX == kScreenW / 2 && first.caretTipY == wx::geo::kStatusH);
  CHECK(first.box.x + first.box.w / 2 == kScreenW / 2);
  render(r, "device-menu");
  // The date row is for reading: a tap on it leaves the menu as it is.
  const Rect date = r.shell.menu().rowRect(0, 0);
  CHECK(!r.tap(date.x + 40, date.y + date.h / 2));
  CHECK(r.shell.menu().depth() == 1);
  const Rect edges = r.shell.menu().rowRect(0, 3);
  CHECK(r.tap(edges.x + 40, edges.y + edges.h / 2));
  CHECK(r.shell.menu().depth() == 2);
  const wx::MenuLayer& second = r.shell.menu().layer(1);
  CHECK(second.title == "Screen edges" && second.items.size() == 4);
  CHECK(second.items[0].label == "Top" && second.items[3].label == "Right" && second.items[3].value == "Off");
  render(r, "device-edges");
  const Rect right = r.shell.menu().rowRect(1, 3);
  CHECK(r.tap(right.x + 40, right.y + right.h / 2));
  CHECK(r.shell.menu().depth() == 3);
  const wx::MenuLayer& third = r.shell.menu().layer(2);
  CHECK(third.title == "Right" && third.items.size() == 4 && third.marked == 0);
  CHECK(third.items[2].label == "8 px");
  render(r, "device-edge-right");
  // Where sim/scenarios/wx-edges-1.txt taps, with no border.
  {
    const Rect top = r.shell.menu().rowRect(1, 0);
    std::printf("  screen edges row at %d,%d; Top at %d,%d\n", edges.x + 40, edges.y + edges.h / 2, top.x + 40,
                top.y + top.h / 2);
  }
  // The width already set closes the menu as any choice does, and changes
  // nothing.
  const Rect off = r.shell.menu().rowRect(2, 0);
  CHECK(r.tap(off.x + 40, off.y + off.h / 2));
  CHECK(!r.shell.menu().open() && !r.shell.takeBorderChosen());
  // A new width: the menu closes, the border is set, once.
  r.tap(300, 10);
  r.tap(edges.x + 40, edges.y + edges.h / 2);
  r.tap(right.x + 40, right.y + right.h / 2);
  const Rect eight = r.shell.menu().rowRect(2, 2);
  logLines.clear();
  CHECK(r.tap(eight.x + 40, eight.y + eight.h / 2));
  CHECK(!r.shell.menu().open());
  CHECK(r.shell.border().width(Edge::Right) == 8 && r.shell.border().width(Edge::Top) == 0);
  CHECK(r.shell.takeBorderChosen());
  CHECK(!r.shell.takeBorderChosen());
  CHECK(logged("wx: screen edge=Right chosen=\"8 px\""));
  CHECK(logged("wx: black_border top=0 bottom=0 left=0 right=8 area=0,0,472x800 rows=11 why=menu"));
  // The menu shows it next time, in its own area.
  r.tap(300, 10);
  CHECK(r.shell.menu().layer(0).items[3].value == "Mixed");
  CHECK(r.shell.menu().layer(0).caretX == 472 / 2);
  // Opens over an app too, and over the launcher.
  r.tap(60, 600);
  r.shell.openApp(AppId::Memos, "test");
  CHECK(r.tap(100, 5));
  CHECK(r.shell.menu().depth() == 1 && r.shell.menu().layer(0).items[3].label == "Screen edges");
  r.tap(60, 600);
  r.shell.bottom(r.t);
  r.shell.bottom(r.t);
  CHECK(r.shell.screen() == Shell::Screen::Launcher);
  CHECK(r.tap(100, 5));
  CHECK(r.shell.menu().open() && r.shell.screen() == Shell::Screen::Launcher);
}

// The device's menu's Sleep picture: a layer of Shuffle and every picture
// by name, the current one marked; a choice closes the menu and is stored
// once by the glue.
void test_sleep_picture_menu() {
  Rig r;
  CHECK(r.tap(300, 10));
  const Rect row = r.shell.menu().rowRect(0, 4);
  CHECK(r.tap(row.x + 40, row.y + row.h / 2));
  CHECK(r.shell.menu().depth() == 2);
  const wx::MenuLayer& l = r.shell.menu().layer(1);
  CHECK(l.title == "Sleep picture" && l.items.size() == 7 && l.marked == 0);
  CHECK(l.items[0].label == "Shuffle" && l.items[1].label == "Great Wave" && l.items[6].label == "Dots");
  CHECK(r.shell.menu().layer(0).opened == 4);
  // Every picture's name clears the row's label as the row's value, by
  // 12 px: the label from 14 px in, the value's right 40 px in.
  const int labelRight = 14 + Surface::textWidth(wx::type::main(), "Sleep picture");
  for (const wx::MenuItem& it : l.items)
    CHECK(labelRight + 12 <= l.box.w - 40 - Surface::textWidth(wx::type::small(), it.label.c_str()));
  // The whole layer on the screen, above the favourites' rule.
  CHECK(l.box.y + l.box.h + wx::Menu::kShadow <= r.shell.homeRuleY());
  CHECK(logged("wx: menu layer=Sleep picture depth=2"));
  render(r, "device-sleep-picture");
  // Peacock Skirt: the menu closes, the choice is set, stored once.
  const Rect peacock = r.shell.menu().rowRect(1, 3);
  logLines.clear();
  CHECK(r.tap(peacock.x + 40, peacock.y + peacock.h / 2));
  CHECK(!r.shell.menu().open());
  CHECK(r.shell.sleepPictureChoice() == "peacock-skirt");
  CHECK(logged("wx: sleep_picture chosen=\"Peacock Skirt\""));
  CHECK(r.shell.takeSleepPictureChosen());
  CHECK(!r.shell.takeSleepPictureChosen());
  CHECK(!r.shell.takeBorderChosen());
  // The menu shows it next time, marked in the layer.
  r.tap(300, 10);
  CHECK(r.shell.menu().layer(0).items[4].value == "Peacock Skirt");
  r.tap(row.x + 40, row.y + row.h / 2);
  CHECK(r.shell.menu().layer(1).marked == 3);
  render(r, "device-sleep-picture-chosen");
  // The same choice again closes the menu and stores nothing.
  CHECK(r.tap(peacock.x + 40, peacock.y + peacock.h / 2));
  CHECK(!r.shell.menu().open() && !r.shell.takeSleepPictureChosen());
  r.shell.sleep();
  CHECK(r.shell.sleepPicture() == picture::findSleepPicture("peacock-skirt"));
  r.shell.wake();
  // Shuffle again.
  r.tap(300, 10);
  r.tap(row.x + 40, row.y + row.h / 2);
  const Rect shuffle = r.shell.menu().rowRect(1, 0);
  CHECK(r.tap(shuffle.x + 40, shuffle.y + shuffle.h / 2));
  CHECK(r.shell.sleepPictureChoice() == "shuffle" && r.shell.takeSleepPictureChosen());
  // Where sim/scenarios/wx-sleep-picture-1.txt taps.
  std::printf("  sleep picture row at %d,%d; Peacock Skirt at %d,%d\n", row.x + 40, row.y + row.h / 2, peacock.x + 40,
              peacock.y + peacock.h / 2);
}

bool sameRect(const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; }

// Pixels inside `in` of the screen's edges are all black, and the row and
// column just inside them are not all black.
bool borderDrawn(const Screen& sc, const Insets& in) {
  auto px = [&](int x, int y) { return sc.px[static_cast<size_t>(y) * kScreenW + x]; };
  for (int y = 0; y < kScreenH; ++y)
    for (int x = 0; x < kScreenW; ++x) {
      const bool under = y < in.top || y >= kScreenH - in.bottom || x < in.left || x >= kScreenW - in.right;
      if (under && px(x, y) != kBlack) return false;
    }
  return true;
}

// The device's menu's Light (docs/wxos.md, "Light"): a layer of the light
// on or off, a toggle changed in place, and Brightness and Warmth, each a
// layer of five steps. A step closes the menu and turns the light on, as
// PxOS's Frontlight rows (Preferences > Screen) does; the power button's hold toggles it.
void test_light_menu() {
  Rig r;
  r.shell.setLight({false, 2, 2}, "settings");
  CHECK(logged("wx: light set on=0 brightness=3 warmth=Neutral why=settings"));
  CHECK(r.tap(300, 10));
  const Rect lightRow = r.shell.menu().rowRect(0, 1);
  CHECK(r.tap(lightRow.x + 40, lightRow.y + lightRow.h / 2));
  CHECK(r.shell.menu().depth() == 2);
  const wx::MenuLayer& l = r.shell.menu().layer(1);
  CHECK(l.title == "Light" && l.items.size() == 3 && l.marked == -1);
  CHECK(l.items[0].label == "Light" && l.items[0].value == "Off" && !l.items[0].leadsOn);
  CHECK(l.items[1].label == "Brightness" && l.items[1].value == "3" && l.items[1].leadsOn);
  CHECK(l.items[2].label == "Warmth" && l.items[2].value == "Neutral" && l.items[2].leadsOn);
  CHECK(r.shell.menu().layer(0).opened == 1);
  CHECK(logged("wx: menu layer=Light depth=2"));
  render(r, "device-light");
  // The toggle: in place, the menu open as it was, every row where it was.
  const Rect toggle = r.shell.menu().rowRect(1, 0);
  const Rect boxBefore = r.shell.menu().layer(1).box;
  logLines.clear();
  CHECK(r.tap(toggle.x + 40, toggle.y + toggle.h / 2));
  CHECK(r.shell.menu().depth() == 2 && sameRect(r.shell.menu().layer(1).box, boxBefore));
  CHECK(r.shell.light().on && r.shell.takeLightChosen() && !r.shell.takeLightChosen());
  CHECK(r.shell.menu().layer(1).items[0].value == "On" && r.shell.menu().layer(0).items[1].value == "On");
  CHECK(logged("wx: light set on=1 brightness=3 warmth=Neutral why=menu"));
  render(r, "device-light-on");
  // Brightness: its five steps, the current one marked.
  const Rect bright = r.shell.menu().rowRect(1, 1);
  CHECK(r.tap(bright.x + 40, bright.y + bright.h / 2));
  CHECK(r.shell.menu().depth() == 3);
  const wx::MenuLayer& b = r.shell.menu().layer(2);
  CHECK(b.title == "Brightness" && b.items.size() == 5 && b.marked == 2);
  CHECK(b.items[0].label == "1" && b.items[4].label == "5");
  CHECK(r.shell.menu().layer(1).box.bottom() + wx::Menu::kShadow <= r.shell.homeRuleY());
  CHECK(b.box.y + b.box.h + wx::Menu::kShadow <= r.shell.homeRuleY());
  render(r, "device-light-brightness");
  // 5: the menu closes, the light takes it.
  const Rect five = r.shell.menu().rowRect(2, 4);
  logLines.clear();
  CHECK(r.tap(five.x + 40, five.y + five.h / 2));
  CHECK(!r.shell.menu().open());
  CHECK(r.shell.light().on && r.shell.light().brightness == 4 && r.shell.takeLightChosen());
  CHECK(logged("wx: light brightness chosen=\"5\""));
  CHECK(logged("wx: light set on=1 brightness=5 warmth=Neutral why=menu"));
  // Warmth, from a light turned off: Warmest turns it on at that warmth.
  r.shell.setLight({false, 4, 2}, "test");
  r.tap(300, 10);
  r.tap(lightRow.x + 40, lightRow.y + lightRow.h / 2);
  const Rect warm = r.shell.menu().rowRect(1, 2);
  CHECK(r.tap(warm.x + 40, warm.y + warm.h / 2));
  const wx::MenuLayer& w = r.shell.menu().layer(2);
  CHECK(w.title == "Warmth" && w.items.size() == 5 && w.marked == 2);
  CHECK(w.items[0].label == "Coolest" && w.items[4].label == "Warmest");
  // Every warmth's name clears the row's label as its value, by 12 px.
  const int labelRight = 14 + Surface::textWidth(wx::type::main(), "Brightness");
  for (const wx::MenuItem& it : w.items)
    CHECK(labelRight + 12 <= w.box.w - 40 - Surface::textWidth(wx::type::small(), it.label.c_str()));
  render(r, "device-light-warmth");
  const Rect warmest = r.shell.menu().rowRect(2, 4);
  CHECK(r.tap(warmest.x + 40, warmest.y + warmest.h / 2));
  CHECK(r.shell.light() == (Shell::Light{true, 4, 4}) && r.shell.takeLightChosen());
  // The step already set, the light on: the menu closes and nothing changes.
  r.tap(300, 10);
  r.tap(lightRow.x + 40, lightRow.y + lightRow.h / 2);
  r.tap(warm.x + 40, warm.y + warm.h / 2);
  CHECK(r.tap(warmest.x + 40, warmest.y + warmest.h / 2));
  CHECK(!r.shell.menu().open() && !r.shell.takeLightChosen());
  // The power button's hold: off, with nothing on screen to change.
  logLines.clear();
  CHECK(!r.shell.toggleLight("power_button"));
  CHECK(!r.shell.light().on && r.shell.takeLightChosen());
  CHECK(logged("wx: light set on=0 brightness=5 warmth=Warmest why=power_button"));
  // With the device's menu open, its Light row shows the change.
  r.tap(300, 10);
  CHECK(r.shell.menu().layer(0).items[1].value == "Off");
  CHECK(r.shell.toggleLight("power_button"));
  CHECK(r.shell.menu().layer(0).items[1].value == "On" && r.shell.menu().open());
  // Over an app's menu, the screen does not change.
  r.tap(60, 600);
  r.shell.openApp(AppId::Memos, "test");
  r.tap(444, 53);
  CHECK(r.shell.menu().open() && !r.shell.toggleLight("power_button"));
  // Where sim/scenarios/wx-light-1.txt taps.
  std::printf("  light row at %d,%d; its toggle at %d,%d; brightness at %d,%d; 5 at %d,%d\n", lightRow.x + 40,
              lightRow.y + lightRow.h / 2, toggle.x + 40, toggle.y + toggle.h / 2, bright.x + 40,
              bright.y + bright.h / 2, five.x + 40, five.y + five.h / 2);
}

// Pixels of a draw, and the same screen drawn in the other appearance.
Screen drawn(const Rig& r) {
  Screen sc;
  Surface s(sc.px.data(), RenderMode::Mono);
  r.shell.draw(s, r.t);
  return sc;
}

// Where the menus' shadows show, in the area's coordinates: each layer's
// shadow, 4 px right and below its box, less what a later layer's box
// covers. Dark, those pixels are plain black.
std::vector<bool> shadowMask(const wx::Menu& m, const wx::Area& a) {
  std::vector<bool> mask(static_cast<size_t>(a.w) * a.h, false);
  auto paint = [&](const Rect& r, bool on) {
    for (int y = std::max(0, r.y); y < std::min(a.h, r.bottom()); ++y)
      for (int x = std::max(0, r.x); x < std::min(a.w, r.right()); ++x) mask[static_cast<size_t>(y) * a.w + x] = on;
  };
  for (int i = 0; i < m.depth(); ++i) {
    const Rect b = m.layer(i).box;
    paint({b.x + wx::Menu::kShadow, b.y + wx::Menu::kShadow, b.w, b.h}, true);
    paint(b, false);
  }
  return mask;
}

// Below the status line, the dark screen is the light one turned over,
// but where a menu's shadow shows (shadowMask()), which is plain black;
// the status line is black as in Light, with a 1 px white line along its
// foot; the border is as in Light.
bool darkOf(const Screen& light, const Screen& dark, const wx::Area& a, const std::vector<bool>& shadow) {
  for (int y = 0; y < kScreenH; ++y)
    for (int x = 0; x < kScreenW; ++x) {
      const size_t i = static_cast<size_t>(y) * kScreenW + x;
      const int ax = x - a.x, ay = y - a.y;
      const bool inArea = ax >= 0 && ay >= 0 && ax < a.w && ay < a.h;
      if (!inArea || ay < wx::geo::kStatusH - 1) {
        if (dark.px[i] != light.px[i]) return false;
      } else if (ay == wx::geo::kStatusH - 1) {
        if (dark.px[i] != kWhite) return false;
      } else {
        const bool sh = shadow[static_cast<size_t>(ay) * a.w + ax];
        if (dark.px[i] != (sh ? kBlack : 255 - light.px[i])) return false;
      }
    }
  return true;
}

// Dark mode (docs/wxos.md, "Dark mode"): the device's menu's toggle, in
// place, and every screen light on black but the status line and the
// sleep picture.
void test_dark_mode() {
  Rig r;
  r.shell.openApp(AppId::Tasks, "test");
  r.shell.openApp(AppId::Memos, "test");
  r.shell.goHome("test");
  // The toggle: the menu stays open with its rows in place, the
  // appearance changes, and the glue is told once.
  CHECK(r.tap(300, 10));
  const Rect darkRow = r.shell.menu().rowRect(0, 2);
  const Rect boxBefore = r.shell.menu().layer(0).box;
  logLines.clear();
  CHECK(r.tap(darkRow.x + 40, darkRow.y + darkRow.h / 2));
  CHECK(r.shell.dark() && r.shell.appearance() == Appearance::Dark);
  CHECK(r.shell.menu().depth() == 1 && sameRect(r.shell.menu().layer(0).box, boxBefore));
  CHECK(r.shell.menu().layer(0).items[2].value == "On");
  CHECK(r.shell.takeAppearanceChosen() && !r.shell.takeAppearanceChosen());
  CHECK(logged("wx: appearance dark why=menu"));
  CHECK(!r.shell.takeLightChosen() && !r.shell.takeBorderChosen());
  render(r, "dark-device-menu");
  // Each screen, light and dark: the dark one is the light one turned over
  // below the status line, the menus' shadows plain black.
  auto compare = [&](const char* name) {
    const std::vector<bool> sh = shadowMask(r.shell.menu(), r.shell.area());
    const Screen d = drawn(r);
    r.shell.setAppearance(Appearance::Light, "test");
    const Screen l = drawn(r);
    r.shell.setAppearance(Appearance::Dark, "test");
    CHECK(darkOf(l, d, r.shell.area(), sh));
    render(r, name);
  };
  compare("dark-device-menu");
  r.tap(darkRow.x + 40, darkRow.y + darkRow.h / 2);
  CHECK(!r.shell.dark() && r.shell.menu().layer(0).items[2].value == "Off" && r.shell.takeAppearanceChosen());
  r.tap(darkRow.x + 40, darkRow.y + darkRow.h / 2);
  r.tap(60, 600);
  CHECK(!r.shell.menu().open() && r.shell.dark());
  compare("dark-home");
  r.shell.bottom(r.t);
  CHECK(r.shell.screen() == Shell::Screen::Launcher);
  compare("dark-launcher");
  r.shell.openApp(AppId::Memos, "test");
  compare("dark-memos");
  r.tap(444, 53);
  r.tap(260, 151);
  CHECK(r.shell.menu().depth() == 2);
  compare("dark-memos-category");
  r.tap(60, 760);
  r.shell.openApp(AppId::Tasks, "test");
  compare("dark-tasks");
  // The Light layer, dark.
  r.tap(300, 10);
  const Rect lightRow = r.shell.menu().rowRect(0, 1);
  r.tap(lightRow.x + 40, lightRow.y + lightRow.h / 2);
  compare("dark-device-light");
  r.tap(60, 760);
  // The status line's alternative, for the review: the same screen with
  // the status line turned over too, a white band. Not built.
  r.shell.goHome("test");
  {
    Screen sc = drawn(r);
    const wx::Area& a = r.shell.area();
    Surface s(sc.px.data(), RenderMode::Mono);
    s.invert({a.x, a.y, a.w, wx::geo::kStatusH});
    if (!outDir.empty()) {
      std::vector<uint8_t> frame(kFrameBytes);
      presentMono(s, frame.data(), kWidthBytes);
      const std::string path = outDir + "/wx-dark-home-status-white.png";
      const bool ok = probe_png::writeHeldPng(path, frame.data(), kWidthBytes, Orientation::Upright);
      CHECK(ok);
      if (ok) std::printf("  wrote %s\n", path.c_str());
    }
  }
  // Inside a border, which stays black.
  r.shell.setBorder(Border::all(12), "test");
  const Insets in = heldBorder(Border::all(12), Orientation::Upright);
  CHECK(borderDrawn(drawn(r), in));
  compare("dark-home-edges");
  r.shell.setBorder(Border::all(0), "test");
  // The sleep picture is drawn as in Light, dark mode or not.
  r.shell.setSleepPicture("great-wave", "test");
  r.shell.sleep();
  CHECK(drawn(r).px == pictureAlone(*picture::findSleepPicture("great-wave")).px);
  r.shell.wake();
  // Where sim/scenarios/wx-light-1.txt taps.
  std::printf("  dark mode row at %d,%d\n", darkRow.x + 40, darkRow.y + darkRow.h / 2);
}

// What sim/scenarios/wx-light-2.txt shows: Home on a blank flash, dark.
void test_simulator_dark() {
  Rig r(false);
  r.shell.setAppearance(Appearance::Dark, "settings");
  render(r, "home-empty-dark");
}

// The black border: every screen lays out inside it, and a contact is
// taken in the area, one on the border where the area meets it.
void test_screen_edges() {
  Rig r;
  const Border b = {{8, 8, 4, 4}};
  r.shell.setBorder(b, "test");
  const wx::Area& a = r.shell.area();
  CHECK(a.x == 4 && a.y == 8 && a.w == 472 && a.h == 784);
  CHECK(logged("wx: black_border top=8 bottom=8 left=4 right=4 area=4,8,472x784 rows=10 why=test"));
  CHECK(a.rowsPerPage() == 10);
  const Insets in = heldBorder(b, Orientation::Upright);
  Screen sc;
  {
    Surface s(sc.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  CHECK(borderDrawn(sc, in));
  // The status line's rule, a full row of black, sits 24 px into the area.
  bool rule = true;
  for (int x = a.x; x < a.x + a.w; ++x) rule = rule && sc.px[static_cast<size_t>(a.y + 24) * kScreenW + x] == kBlack;
  CHECK(rule);
  render(r, "edges-home");
  // The launcher's mark, where it is drawn, opens the launcher; a
  // favourite opens its app.
  const Rect m = r.shell.launcherMark();
  CHECK(r.tap(a.x + m.x + m.w / 2, a.y + m.y + m.h / 2));
  CHECK(r.shell.screen() == Shell::Screen::Launcher);
  render(r, "edges-launcher");
  const Rect f = r.shell.favouriteRect(0);
  CHECK(r.tap(a.x + f.x + f.w / 2, a.y + f.y + f.h / 2));
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[0].app == AppId::Memos);
  CHECK(r.shell.pages() == 2);
  render(r, "edges-memos");
  {
    Surface s(sc.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  CHECK(borderDrawn(sc, in));
  // The foot's rule 62 px up from the area's foot.
  CHECK(sc.px[static_cast<size_t>(a.y + a.h - 62) * kScreenW + a.x + 200] == kBlack);
  // The ellipsis where it is drawn; then a tap on the top border, over the
  // status line, closes that menu and opens the device's.
  const Rect e = a.ellipsisTap();
  CHECK(r.tap(a.x + e.x + e.w / 2, a.y + e.y + e.h / 2));
  CHECK(r.shell.menu().depth() == 1);
  render(r, "edges-memos-menu");
  r.tap(a.x + 60, a.y + 600);
  CHECK(r.tap(240, 2));
  CHECK(r.shell.menu().depth() == 1 && r.shell.menu().layer(0).items[3].label == "Screen edges");
  render(r, "edges-device-menu");
  r.tap(60, 600);
  // The list keeps its first row on screen when the page holds fewer rows.
  r.shell.setBorder(Border::all(0), "test");
  r.flick(200, 500, 205, 300);
  CHECK(r.shell.cards()[0].page == 1);  // rows 11 to 15
  r.shell.setBorder(Border::all(12), "test");
  CHECK(r.shell.area().rowsPerPage() == 10 && r.shell.cards()[0].page == 1);  // rows 11 to 20
  // The sleep picture fills the panel to its edges, no border over it.
  r.shell.setSleepPicture("arcs", "test");
  r.shell.sleep();
  {
    Surface s(sc.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  CHECK(sc.px == pictureAlone(*picture::findSleepPicture("arcs")).px);
  CHECK(!borderDrawn(sc, heldBorder(Border::all(12), Orientation::Upright)));
  render(r, "edges-sleep");
}

// What sim/scenarios/wx-edges-2.txt shows after wx-edges-1 has set the
// top edge to 8 px and the left to 4 px.
void test_simulator_edges() {
  Rig r(false);
  r.shell.setBorder({{8, 0, 4, 0}}, "settings");
  r.shell.bottom(r.t);
  r.tap(420, 376);  // Memos, the eighth
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[0].app == AppId::Memos);
  render(r, "seeded-memos-edges");
}

// The splash (ui/splash.h), as WxOS's glue draws it: "WxOS", upright,
// inside the border PxOS's settings record holds.
std::vector<uint8_t> splash(const char* number, const Insets& in = {}) {
  std::vector<uint8_t> frame(kFrameBytes);
  drawSplash(frame.data(), kWidthBytes, Orientation::Upright, number, U"WxOS", in);
  return frame;
}

bool splashBlack(const std::vector<uint8_t>& frame, int x, int y) {
  const Point n = screenToPanel(Orientation::Upright, x, y);
  return !(frame[static_cast<size_t>(n.y) * kWidthBytes + n.x / 8] & (0x80u >> (n.x & 7)));
}

void writeSplash(const std::vector<uint8_t>& frame, const char* name) {
  if (outDir.empty()) return;
  const std::string path = outDir + "/wx-" + name + ".png";
  const bool ok = probe_png::writeHeldPng(path, frame.data(), kWidthBytes, Orientation::Upright);
  CHECK(ok);
  if (ok) std::printf("  wrote %s\n", path.c_str());
}

void test_splash() {
  // PxOS's but for its name: below the wordmark, "Starting…" and the
  // number are where PxOS draws them, and nothing else differs.
  std::vector<uint8_t> pxos(kFrameBytes);
  drawSplash(pxos.data(), kWidthBytes, Orientation::Upright, "b169 0dde9f2+");
  const std::vector<uint8_t> plain = splash("b169 0dde9f2+");
  bool below = true, differs = false;
  for (int y = 0; y < kScreenH; ++y)
    for (int x = 0; x < kScreenW; ++x) {
      const bool same = splashBlack(plain, x, y) == splashBlack(pxos, x, y);
      if (y >= 440) below = below && same;
      differs = differs || !same;
    }
  CHECK(below && differs);
  // The wordmark and its shadow, "WxOS" five times Classic Bold (the Title
  // stand-in, type.h), fit well inside even a 12 px border, centered.
  int x0 = kScreenW, x1 = 0, y0 = kScreenH, y1 = 0;
  for (int y = 0; y < 440; ++y)
    for (int x = 0; x < kScreenW; ++x)
      if (splashBlack(plain, x, y)) x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
  std::printf("  wx splash wordmark x=%d..%d y=%d..%d\n", x0, x1, y0, y1);
  CHECK(x0 >= 24 && x1 < kScreenW - 24 && std::abs(x0 - (kScreenW - 1 - x1)) <= 1);
  CHECK(y0 == 280 && y1 == 394);
  writeSplash(plain, "splash");

  // A 12 px border on every edge: drawn, and inside it the wordmark and
  // "Starting…" as they were, about the middle; the number 12 px higher,
  // its distance from the foot of what is left.
  const Insets twelve = {12, 12, 12, 12};
  const std::vector<uint8_t> edged = splash("b169 0dde9f2+", twelve);
  bool border = true, inside = true, number = true;
  for (int y = 0; y < kScreenH; ++y)
    for (int x = 0; x < kScreenW; ++x) {
      const bool edge = x < 12 || y < 12 || x >= kScreenW - 12 || y >= kScreenH - 12;
      if (edge) {
        border = border && splashBlack(edged, x, y);
      } else if (y < 700) {
        inside = inside && splashBlack(edged, x, y) == splashBlack(plain, x, y);
      } else if (y < kScreenH - 24) {
        number = number && splashBlack(edged, x, y) == splashBlack(plain, x, y + 12);
      }
    }
  CHECK(border && inside && number);
  writeSplash(edged, "splash-edges");
  // The simulator's, whose build id is "sim": with no border, and with the
  // one sim_test.sh's wx-edges-1 stores (top 8, left 4).
  writeSplash(splash("sim"), "splash-sim");
  writeSplash(splash("sim", heldBorder({{8, 0, 4, 0}}, Orientation::Upright)), "splash-edges-sim");

  // Dark (WxOS's appearance Dark): inside the border, every pixel the light
  // splash's turned over; the border black.
  std::vector<uint8_t> dark(kFrameBytes);
  drawSplash(dark.data(), kWidthBytes, Orientation::Upright, "b169 0dde9f2+", U"WxOS", twelve, true);
  bool turned = true;
  for (int y = 0; y < kScreenH; ++y)
    for (int x = 0; x < kScreenW; ++x) {
      const bool edge = x < 12 || y < 12 || x >= kScreenW - 12 || y >= kScreenH - 12;
      turned = turned && splashBlack(dark, x, y) == (edge || !splashBlack(edged, x, y));
    }
  CHECK(turned);
  std::vector<uint8_t> darkPlain(kFrameBytes);
  drawSplash(darkPlain.data(), kWidthBytes, Orientation::Upright, "b169 0dde9f2+", U"WxOS", {}, true);
  writeSplash(darkPlain, "splash-dark");
  // The simulator's, for wx-light-2.
  std::vector<uint8_t> darkSim(kFrameBytes);
  drawSplash(darkSim.data(), kWidthBytes, Orientation::Upright, "sim", U"WxOS", {}, true);
  writeSplash(darkSim, "splash-dark-sim");
}

void test_status_line() {
  Rig r;
  // The minute shown changes once a minute.
  CHECK(!r.shell.tick(r.t + 1000));
  CHECK(r.shell.tick(r.t + 60000));
  CHECK(r.shell.setBattery(40));
  CHECK(!r.shell.setBattery(40));
}

// Dark, the screen as it is, checked against its light self (darkOf()) and
// written as wx-NAME.png; the shell left as it was.
void compareDark(Rig& r, const char* name) {
  const bool wasDark = r.shell.dark();
  r.shell.setAppearance(Appearance::Light, "test");
  const Screen l = drawn(r);
  r.shell.setAppearance(Appearance::Dark, "test");
  const Screen d = drawn(r);
  std::vector<bool> sh = shadowMask(r.shell.menu(), r.shell.area());
  if (r.shell.dialog().isOpen()) {
    // The dialog's shadow, as a menu's: plain black.
    const wx::Area& a = r.shell.area();
    const Rect b = r.shell.dialog().box();
    for (int y = b.y + wx::Menu::kShadow; y < b.bottom() + wx::Menu::kShadow && y < a.h; ++y)
      for (int x = b.x + wx::Menu::kShadow; x < b.right() + wx::Menu::kShadow && x < a.w; ++x)
        if (!b.contains(x, y)) sh[static_cast<size_t>(y) * a.w + x] = true;
  }
  CHECK(darkOf(l, d, r.shell.area(), sh));
  render(r, name);
  r.shell.setAppearance(wasDark ? Appearance::Dark : Appearance::Light, "test");
}

// The place of the first-run memo whose first line is `title` in the
// list's order, or -1.
int memoPlace(Rig& r, const char* title) {
  for (int i = 0; i < r.shell.memos().count(); ++i)
    if (memoTitle(r.shell.memos().at(i).text) == title) return i;
  return -1;
}

// A memo open to read (docs/wxos.md, "A memo open"): a tap on a row of
// Memos' list opens it under the two-line bar; the back mark goes back to
// the list on its page; the memo is the card's place.
void test_memo_open() {
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  const int grocery = memoPlace(r, "Grocery list");
  CHECK(grocery == 0);
  const Rect row0 = wx::rowRect(r.shell.area(), 0);
  CHECK(r.tap(200, row0.y + row0.h / 2));
  const uint32_t id = r.shell.cards()[0].memo;
  CHECK(id != 0 && r.shell.memos().at(0).id == id);
  CHECK(logged("wx: memo open id="));
  render(r, "memo-open");
  {
    // The bar is 72 px: its rule at y 102, under the status line's 30; the
    // list's stays at y 82.
    const Screen sc = drawn(r);
    CHECK(sc.px[static_cast<size_t>(wx::geo::kRecordRuleY) * kScreenW + 240] == kBlack);
    CHECK(sc.px[static_cast<size_t>(wx::geo::kRecordRuleY + 1) * kScreenW + 240] == kBlack);
    CHECK(sc.px[static_cast<size_t>(wx::geo::kAppRuleY) * kScreenW + 240] == kWhite);
    // The back mark on the bar's middle, at its left.
    bool mark = false;
    for (int x = 16; x < 28; ++x) mark = mark || sc.px[static_cast<size_t>(wx::Area::kRecordMidY) * kScreenW + x] == kBlack;
    CHECK(mark);
  }
  // A flick on a memo of one page turns nothing.
  logLines.clear();
  CHECK(!r.flick(200, 500, 205, 300));
  // The menu: Preferences… and About Memos, not built, and Delete memo…
  // under a section rule (test_memo_new_and_delete).
  CHECK(r.tap(r.shell.area().recordEllipsisTap()));
  CHECK(r.shell.menu().depth() == 1 && r.shell.menu().layer(0).items.size() == 3);
  CHECK(r.shell.menu().layer(0).items[0].label == "Preferences…");
  CHECK(r.shell.menu().layer(0).items[2].label == "Delete memo…" && r.shell.menu().layer(0).items[2].ruleBefore);
  render(r, "memo-menu");
  compareDark(r, "dark-memo-menu");
  const Rect about = r.shell.menu().rowRect(0, 1);
  CHECK(r.tap(about.x + 40, about.y + about.h / 2));
  CHECK(!r.shell.menu().open() && r.shell.cards()[0].memo == id);
  CHECK(logged("wx: not built what=menu_item item=\"About Memos\""));
  compareDark(r, "dark-memo-open");
  // The pad goes Home; the card opens the memo again.
  r.shell.bottom(r.t);
  CHECK(r.shell.screen() == Shell::Screen::Home);
  render(r, "memo-home");
  CHECK(r.tap(r.shell.cardRect(0)));
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[0].memo == id);
  // The back mark: the list, on the page it was on.
  logLines.clear();
  CHECK(r.tap(20, wx::Area::kRecordMidY));
  CHECK(r.shell.cards()[0].memo == 0 && r.shell.cards()[0].page == 0);
  CHECK(logged("wx: memo closed id="));
  // From the list's second page, and back with a tap on the bar's left half.
  CHECK(r.flick(200, 500, 205, 300) && r.shell.cards()[0].page == 1);
  CHECK(r.tap(200, row0.y + row0.h / 2));
  CHECK(r.shell.cards()[0].memo != 0);
  CHECK(r.tap(r.shell.area().w / 2 - 10, 40));
  CHECK(r.shell.cards()[0].memo == 0 && r.shell.cards()[0].page == 1);
  // The bar's right half, but the ellipsis, goes nowhere.
  r.flick(200, 300, 205, 500);
  CHECK(r.tap(200, row0.y + row0.h / 2));
  CHECK(!r.tap(r.shell.area().w / 2 + 20, 60) && r.shell.cards()[0].memo != 0);
  r.tap(20, wx::Area::kRecordMidY);

  // A memo longer than a page: paged by a flick, with the scroll bar.
  const int packing = memoPlace(r, "Packing for the trip");
  CHECK(packing >= 0 && packing < r.shell.area().rowsPerPage());
  const Rect pr = wx::rowRect(r.shell.area(), packing);
  CHECK(r.tap(200, pr.y + pr.h / 2));
  const int per = r.shell.area().textLinesPerPage();
  CHECK(r.shell.cards()[0].memo != 0 && r.shell.cards()[0].memoTop == 0);
  render(r, "memo-long");
  CHECK(r.flick(200, 500, 205, 300) && r.shell.cards()[0].memoTop == per);
  CHECK(logged("wx: memo page id="));
  render(r, "memo-long-page-2");
  CHECK(!r.flick(200, 500, 205, 300));
  CHECK(r.flick(200, 300, 205, 500) && r.shell.cards()[0].memoTop == 0);
  // Leaving the memo starts it at its top next time.
  r.flick(200, 500, 205, 300);
  r.tap(20, wx::Area::kRecordMidY);
  r.tap(200, pr.y + pr.h / 2);
  CHECK(r.shell.cards()[0].memoTop == 0);
  r.tap(20, wx::Area::kRecordMidY);

  // A first line too long for the bar is cut with an ellipsis before the
  // menu's dots.
  bool stored = false;
  r.shell.memos().put(0, "Packing for the trip to the coast in the spring\nTent, pegs, mallet\nStove and gas", store::kUnfiled,
                      stored);
  const int longPlace = r.shell.memos().count() - 1;
  // The new memo is last: the list's second page.
  r.flick(200, 500, 205, 300);
  const int onPage = longPlace - r.shell.area().rowsPerPage();
  const Rect lr = wx::rowRect(r.shell.area(), onPage);
  CHECK(r.tap(200, lr.y + lr.h / 2));
  CHECK(r.shell.cards()[0].memo != 0);
  {
    // Nothing of the title runs into the dots: the 16 px before the first
    // is blank in the title's line.
    const Screen sc = drawn(r);
    const int firstDot = r.shell.area().ellipsisCx() - 13;
    bool clear = true;
    for (int y = 62; y < 94; ++y)
      for (int x = firstDot - 16; x < firstDot; ++x) clear = clear && sc.px[static_cast<size_t>(y) * kScreenW + x] == kWhite;
    CHECK(clear);
  }
  render(r, "memo-long-title");
  compareDark(r, "dark-memo-long-title");

  // Tasks' rows still open nothing.
  Rig t;
  t.shell.openApp(AppId::Tasks, "test");
  CHECK(!t.tap(200, row0.y + row0.h / 2));
  CHECK(logged("wx: not built what=open_record app=tasks row=0"));
}

// What sim/scenarios/wx-memo.txt shows: on a blank flash, Memos from the
// launcher, then its first memo, Grocery list.
void test_simulator_memo() {
  Rig r(false);
  r.shell.bottom(r.t);
  r.tap(420, 376);  // Memos, the eighth
  r.tap(200, 112);
  CHECK(r.shell.cards()[0].memo != 0);
  render(r, "seeded-memo");
  // Packing for the trip, the third row, and its second page.
  r.tap(20, 66);
  r.tap(200, 224);
  r.flick(200, 500, 205, 300);
  CHECK(r.shell.cards()[0].memoTop == r.shell.area().textLinesPerPage());
  render(r, "seeded-memo-page-2");
}

// The middle of a key on the keyboard shown.
void tapKey(Rig& r, Keyboard::KeyKind kind, char ch = 0) {
  const Rect k = r.shell.keyboard().keyRect(kind, ch);
  CHECK(k.w > 0);
  r.tap(k);
}
void type(Rig& r, const char* text) {
  for (const char* p = text; *p; ++p) tapKey(r, Keyboard::KeyKind::Char, *p);
}

// The memo store read back from the files, as the next boot reads it: a
// fresh collection over the same flash.
std::string storedBody(Rig& r, uint32_t id, bool* found = nullptr) {
  store::Collection again{"memos", &r.files, testEnv()};
  again.load();
  const int i = again.indexOf(id);
  if (found) *found = i >= 0;
  return i >= 0 ? std::string(again.at(i).body.data(), again.at(i).body.size()) : std::string();
}
uint32_t openMemoId(const Rig& r) { return r.shell.cards()[static_cast<size_t>(r.shell.front())].memo; }
// The pixels two screens differ in, above row `bottom`.
std::vector<std::pair<int, int>> differing(const Screen& a, const Screen& b, int bottom) {
  std::vector<std::pair<int, int>> d;
  for (int y = 0; y < bottom; ++y)
    for (int x = 0; x < kScreenW; ++x)
      if (a.px[static_cast<size_t>(y) * kScreenW + x] != b.px[static_cast<size_t>(y) * kScreenW + x]) d.push_back({x, y});
  return d;
}
// A tap on the memo's text: line `row` shown, `x` across.
bool tapText(Rig& r, int x, int row) { return r.tap(x, Shell::memoLineTop(row) + wx::Area::kTextPitch / 2); }

// Typing in an open memo (docs/wxos.md, "Typing in a memo"): a tap on the
// text brings the keyboard up with the cursor where the tap landed, and
// nothing above the keyboard moves but the caret; keys edit as PxOS's do;
// the keyboard's lower-left key puts it away, the text where it was.
void test_memo_typing() {
  using KK = Keyboard::KeyKind;
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  CHECK(r.tap(16, 112 + memoPlace(r, "Book ideas") * 56 + 20));
  CHECK(r.shell.memoIsOpen() && !r.shell.keyboardUp());
  const std::string original = r.shell.memoText();
  const Screen reading = drawn(r);
  logLines.clear();
  // A tap at the end of "Book": the cursor between "Book" and " ideas".
  const int afterBook = wx::geo::kTitleX + ui::textSpanWidth(wx::type::main(), original, 0, 4);
  CHECK(tapText(r, afterBook, 0));
  CHECK(r.shell.keyboardUp() && r.shell.cursor() == 4);
  CHECK(logged("wx: keyboard up why=memo cursor=4"));
  const Screen typing = drawn(r);
  // Above the keyboard only the caret is new: a 2 px bar, 30 tall, at the
  // cursor, in the first line.
  const std::vector<std::pair<int, int>> d = differing(reading, typing, r.shell.keyboard().top());
  CHECK(!d.empty() && d.size() <= 60);
  for (const auto& p : d) CHECK(p.first >= afterBook - 1 && p.first <= afterBook + 2 && p.second >= 112 && p.second < 152);
  render(r, "memo-typing");
  compareDark(r, "dark-memo-typing");
  // Letters, a capital, delete and return, at the cursor.
  tapKey(r, KK::Char, 's');
  tapKey(r, KK::Shift);
  tapKey(r, KK::Char, 'x');
  tapKey(r, KK::Delete);
  tapKey(r, KK::Return);
  CHECK(r.shell.memoText() == "Books\n" + original.substr(4));
  CHECK(r.shell.cursor() == 6 && r.shell.memoUnsaved());
  // The letters never go in the log.
  CHECK(logged("wx: kb key=*") && logged("wx: kb key=del") && logged("wx: kb key=return"));
  for (const std::string& l : logLines) CHECK(l.find("ideas") == std::string::npos);
  // Nor where the keys were tapped, which would spell them: the tap on the
  // text has its places, each tap on a key none.
  CHECK(logged("wx: contact from=") && logged("wx: contact kb=1 held_ms="));
  int keyContacts = 0;
  for (const std::string& l : logLines) {
    if (l.rfind("wx: contact ", 0) != 0) continue;
    if (l.find("kb=1") != std::string::npos) {
      ++keyContacts;
      CHECK(l.find("from=") == std::string::npos && l.find("to=") == std::string::npos);
    }
  }
  CHECK(keyContacts == 5);
  // The bar's title follows the first line: "Books" now.
  r.shell.saveMemo("test");
  CHECK(memoTitle(storedBody(r, openMemoId(r))) == "Books");
  // A tap while typing moves the cursor; a tap below the last line puts it
  // at the end.
  CHECK(tapText(r, 16, 0) && r.shell.cursor() == 0);
  CHECK(tapText(r, 16, 8) && r.shell.cursor() == static_cast<int>(r.shell.memoText().size()));
  // The keyboard's lower-left key: down, and the text stays where it is.
  const int top = r.shell.cards()[0].memoTop;
  tapKey(r, KK::Hide);
  CHECK(!r.shell.keyboardUp() && r.shell.cards()[0].memoTop == top);
  CHECK(logged("wx: keyboard down why=hide"));

  // A long memo: a tap low on its first page brings the keyboard up with
  // the view moved only as far as the cursor's line needs, to the tenth
  // line shown; typing on, the view follows.
  r.tap(20, 66);
  CHECK(r.tap(16, 112 + memoPlace(r, "Packing for the trip") * 56 + 20));
  CHECK(tapText(r, 16, 15));
  CHECK(r.shell.keyboardUp() && r.shell.memoRows() == 10);
  CHECK(r.shell.cards()[0].memoTop == 6);
  tapKey(r, KK::Return);
  CHECK(r.shell.cards()[0].memoTop == 7);
  // A flick while typing moves the view by its ten lines, as far as the
  // last line; the next key brings the cursor back into view.
  std::vector<ui::TextLine> lines;
  ui::wrapText(wx::type::main(), r.shell.memoText(), r.shell.area().textRight() - wx::geo::kTitleX, lines);
  const int last = static_cast<int>(lines.size()) - 10;
  CHECK(r.flick(200, 480, 205, 200) && r.shell.cards()[0].memoTop == std::min(17, last));
  CHECK(r.flick(200, 200, 205, 480) && r.shell.cards()[0].memoTop == std::min(17, last) - 10);
  tapKey(r, KK::Char, 'a');
  CHECK(r.shell.cards()[0].memoTop == 7);
  render(r, "memo-typing-long");
  compareDark(r, "dark-memo-typing-long");
  r.tap(20, 66);
}

// Live save (docs/wxos.md, "Typing in a memo"): the open memo is saved
// once typing pauses for 2 s, or 30 s after the first change not saved,
// and always when it is left or the device sleeps; only a change writes.
void test_memo_live_save() {
  using KK = Keyboard::KeyKind;
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  CHECK(r.tap(16, 112 + memoPlace(r, "Gift ideas") * 56 + 20));
  const uint32_t id = openMemoId(r);
  CHECK(tapText(r, 16, 8));
  const int appends = r.files.appends;
  type(r, "ab");
  const uint32_t last = r.t;
  // Not before the pause has passed.
  CHECK(!r.shell.saveIfDue(last + Shell::kSavePauseMs - 1));
  CHECK(r.files.appends == appends);
  logLines.clear();
  CHECK(r.shell.saveIfDue(last + Shell::kSavePauseMs));
  CHECK(r.files.appends == appends + 1);
  CHECK(logged("wx: memo save id=") && logged(" why=pause bytes=") && logged(" ok=1"));
  CHECK(storedBody(r, id) == "Gift ideas\nScarf\nBoard game\nA good penab");
  CHECK(!r.shell.memoUnsaved());
  // Nothing changed: nothing written, by the loop or by leaving.
  CHECK(!r.shell.saveIfDue(last + 60000));
  CHECK(!r.shell.saveMemo("test"));
  CHECK(r.files.appends == appends + 1);

  // Typing on with no pause of 2 s: saved by the ceiling, 30 s after the
  // first change.
  logLines.clear();
  const uint32_t first = r.t + 1000;
  bool saved = false;
  for (int i = 0; i < 25 && !saved; ++i) {
    r.t += 1500;
    tapKey(r, KK::Char, 'c');
    saved = r.shell.saveIfDue(r.t + 100);
  }
  CHECK(saved && logged(" why=ceiling "));
  CHECK(r.t + 100 - first >= Shell::kSaveCeilingMs - 1500 && r.t + 100 - first < Shell::kSaveCeilingMs + 3000);

  // Leaving saves: back, Home, the launcher, a sleep.
  tapKey(r, KK::Char, 'd');
  logLines.clear();
  r.shell.goHome("test");
  CHECK(logged(" why=home ") && logged("wx: keyboard down why=home"));
  CHECK(storedBody(r, id).back() == 'd');
  // Its card opens the memo again, to read.
  r.shell.openApp(AppId::Memos, "test");
  CHECK(r.shell.memoIsOpen() && !r.shell.keyboardUp() && openMemoId(r) == id);
  CHECK(tapText(r, 16, 8));
  tapKey(r, KK::Char, 'e');
  logLines.clear();
  r.shell.sleep(0);
  CHECK(logged(" why=sleep "));
  CHECK(storedBody(r, id).back() == 'e');
  r.shell.wake();
  CHECK(r.shell.keyboardUp());
  tapKey(r, KK::Char, 'f');
  logLines.clear();
  CHECK(r.tap(20, 66));
  CHECK(logged(" why=back ") && logged("wx: memo closed id="));
  CHECK(storedBody(r, id).back() == 'f');
}

// A power cut between keystrokes: the memo comes back as of its last save,
// whole; a save cut off halfway leaves the one before it.
void test_memo_power_cut() {
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  CHECK(r.tap(16, 112 + memoPlace(r, "Garden plan") * 56 + 20));
  const uint32_t id = openMemoId(r);
  const std::string before = r.shell.memoText();
  CHECK(tapText(r, 16, 8));
  type(r, "xy");
  CHECK(r.shell.saveIfDue(r.t + Shell::kSavePauseMs));
  type(r, "zz");  // typed, not saved: the power goes now
  bool found = false;
  CHECK(storedBody(r, id, &found) == before + "xy" && found);
  // The next save is cut off halfway through its append.
  r.files.steps = 0;
  r.files.failAt = 1;
  logLines.clear();
  CHECK(!r.shell.saveIfDue(r.t + Shell::kSavePauseMs));
  CHECK(logged(" why=pause ") && logged(" ok=0"));
  r.files.failAt = 0;
  store::Collection again{"memos", &r.files, testEnv()};
  const store::LoadReport rep = again.load();
  CHECK(rep.torn);
  CHECK(again.indexOf(id) >= 0 && std::string(again.at(again.indexOf(id)).body.data(), again.at(again.indexOf(id)).body.size()) == before + "xy");
  // A save that did not reach flash is tried again when the memo is left.
  logLines.clear();
  CHECK(r.tap(20, 66));
  CHECK(logged(" why=back ") && logged(" ok=1"));
  CHECK(storedBody(r, id) == before + "xyzz");
  // A store that takes nothing: back still goes to the list, the text
  // kept in memory, and PxOS's alert says it was not saved.
  CHECK(r.tap(16, 112 + memoPlace(r, "Garden plan") * 56 + 20));
  CHECK(tapText(r, 16, 8));
  type(r, "q");
  r.files.failAll = true;
  CHECK(r.tap(20, 66));
  CHECK(!r.shell.memoIsOpen() && r.shell.dialog().isOpen() && r.shell.dialog().dialog().title == "Not saved");
  r.files.failAll = false;
  CHECK(r.shell.memos().at(memoPlace(r, "Garden plan")).text == before + "xyzzq");
}

// New and Delete (docs/wxos.md, "Typing in a memo"): the list's New opens
// an empty memo with the keyboard up, stored once it holds something; the
// open memo's menu deletes it, asked first.
void test_memo_new_and_delete() {
  using KK = Keyboard::KeyKind;
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  const int count = r.shell.memos().count();
  const int appends = r.files.appends;
  logLines.clear();
  CHECK(r.tap(r.shell.area().footButton()));
  CHECK(r.shell.memoIsOpen() && r.shell.keyboardUp() && r.shell.memoText().empty() && openMemoId(r) == 0);
  CHECK(logged("wx: memo new category=0 from=foot"));
  render(r, "memo-new");
  compareDark(r, "dark-memo-new");
  // Left empty, it is not saved.
  CHECK(!r.shell.saveIfDue(r.t + 60000));
  CHECK(r.tap(20, 66));
  CHECK(logged("wx: memo discarded id=new reason=empty why=back"));
  CHECK(r.shell.memos().count() == count && r.files.appends == appends);
  // Typed in, it is a new record, in PxOS's format.
  CHECK(r.tap(r.shell.area().footButton()));
  tapKey(r, KK::Shift);
  type(r, "call");
  tapKey(r, KK::Space);
  type(r, "mum");
  logLines.clear();
  CHECK(r.shell.saveIfDue(r.t + Shell::kSavePauseMs));
  CHECK(logged(" new=1"));
  const uint32_t id = openMemoId(r);
  CHECK(id != 0 && r.shell.memos().count() == count + 1);
  CHECK(storedBody(r, id) == "Call mum");
  // The ellipsis menu's Delete memo…, asked with the dialog box: Cancel
  // keeps it, Delete removes it and goes back to the list.
  CHECK(r.tap(r.shell.area().recordEllipsisTap()));
  CHECK(r.tap(r.shell.menu().rowRect(0, 2)));
  CHECK(r.shell.dialog().isOpen() && r.shell.dialog().dialog().title == "Delete memo");
  render(r, "memo-delete");
  compareDark(r, "dark-memo-delete");
  CHECK(r.tap(r.shell.dialog().buttonRect(0)));
  CHECK(!r.shell.dialog().isOpen() && r.shell.memoIsOpen() && r.shell.memos().count() == count + 1);
  CHECK(r.tap(r.shell.area().recordEllipsisTap()));
  CHECK(r.tap(r.shell.menu().rowRect(0, 2)));
  logLines.clear();
  CHECK(r.tap(r.shell.dialog().buttonRect(1)));
  CHECK(logged("wx: memo deleted id=") && !r.shell.memoIsOpen());
  CHECK(r.shell.memos().count() == count);
  bool found = true;
  storedBody(r, id, &found);
  CHECK(!found);
  // A stored memo emptied and closed is thrown away, as PxOS's Done does.
  CHECK(r.tap(16, 112 + memoPlace(r, "Recipes to try") * 56 + 20));
  const uint32_t recipes = openMemoId(r);
  CHECK(tapText(r, 16, 8));
  while (!r.shell.memoText().empty()) tapKey(r, KK::Delete);
  CHECK(!r.shell.saveIfDue(r.t + 60000));
  logLines.clear();
  CHECK(r.tap(20, 66));
  CHECK(logged("wx: memo discarded id=") && logged(" stored=1"));
  storedBody(r, recipes, &found);
  CHECK(!found && r.shell.memos().count() == count - 1);
}

// WxOS's keyboard (docs/wxos.md, "The keyboard"): PxOS's layouts on ten
// keys across, 48 x 64 with no border, docked at the foot.
void test_keyboard() {
  using KK = Keyboard::KeyKind;
  Keyboard kb;
  CHECK(kb.top() == 542);
  CHECK(sameRect(kb.keyRect(KK::Char, 'q'), {0, 544, 48, 64}));
  CHECK(sameRect(kb.keyRect(KK::Char, 'p'), {432, 544, 48, 64}));
  CHECK(sameRect(kb.keyRect(KK::Char, 'a'), {24, 608, 48, 64}));
  CHECK(sameRect(kb.keyRect(KK::Shift), {0, 672, 72, 64}));
  CHECK(sameRect(kb.keyRect(KK::Char, 'z'), {72, 672, 48, 64}));
  CHECK(sameRect(kb.keyRect(KK::Delete), {408, 672, 72, 64}));
  CHECK(sameRect(kb.keyRect(KK::Hide), {0, 736, 72, 64}));
  CHECK(sameRect(kb.keyRect(KK::ToNumbers), {72, 736, 72, 64}));
  CHECK(sameRect(kb.keyRect(KK::Space), {144, 736, 216, 64}));
  CHECK(sameRect(kb.keyRect(KK::Char, '.'), {360, 736, 48, 64}));
  CHECK(sameRect(kb.keyRect(KK::Return), {408, 736, 72, 64}));
  // The blank half key at either end of the second row types A or L; a
  // tap on the rule is the first row's.
  Keyboard::Result t = kb.tap(4, 640);
  CHECK(t.did == Keyboard::Did::Typed && t.ch == 'a');
  CHECK(kb.tap(476, 640).ch == 'l');
  CHECK(kb.tap(20, 543).ch == 'q');
  // Shift gives one capital, then is off; tapped twice it is off.
  CHECK(kb.tap(30, 700).did == Keyboard::Did::Changed && kb.shift() == Keyboard::Shift::Once);
  CHECK(kb.tap(20, 570).ch == 'Q' && kb.shift() == Keyboard::Shift::Off);
  kb.tap(30, 700);
  kb.tap(30, 700);
  CHECK(kb.shift() == Keyboard::Shift::Off);
  // 123, then #+=, then ABC.
  CHECK(kb.tap(100, 760).did == Keyboard::Did::Changed && kb.layout() == Keyboard::Layout::Numbers);
  CHECK(kb.tap(20, 570).ch == '1');
  CHECK(sameRect(kb.keyRect(KK::Char, '.'), {72, 672, 67, 64}));  // the third row's first, 14 hundredths
  CHECK(kb.tap(30, 700).did == Keyboard::Did::Changed && kb.layout() == Keyboard::Layout::Symbols);
  CHECK(kb.tap(20, 570).ch == '[');
  CHECK(kb.tap(100, 760).did == Keyboard::Did::Changed && kb.layout() == Keyboard::Layout::Letters);
  CHECK(kb.tap(250, 760).ch == ' ');
  CHECK(kb.tap(440, 700).did == Keyboard::Did::Delete);
  CHECK(kb.tap(440, 760).did == Keyboard::Did::Return);
  CHECK(kb.tap(30, 760).did == Keyboard::Did::Hide);
  // Inside a border: the area's width shared, docked at the area's foot.
  kb.layOut(456, 776);
  CHECK(kb.top() == 776 - 258);
  CHECK(kb.keyRect(KK::Return).right() == 456 && kb.keyRect(KK::Char, 'q').w == 45);
}

// The launcher's search (docs/wxos.md, "Search"): a tap on the field
// brings the keyboard up over the favourites, each letter redraws the
// apps that match, and a tap on one opens it.
void test_search() {
  using KK = Keyboard::KeyKind;
  Rig r;
  r.shell.bottom(r.t);
  CHECK(r.shell.screen() == Shell::Screen::Launcher && !r.shell.keyboardUp());
  const Screen before = drawn(r);
  logLines.clear();
  CHECK(r.tap(r.shell.searchField()));
  CHECK(r.shell.keyboardUp() && logged("wx: keyboard up why=search"));
  CHECK(r.shell.searchRowsPerPage() == 5);
  render(r, "launcher-keyboard");
  compareDark(r, "dark-launcher-keyboard");
  {
    // Opening the keyboard moves nothing above it: under the field, every
    // line of the grid that still fits is where it was.
    const Screen up = drawn(r);
    bool still = true;
    for (int y = r.shell.searchField().bottom(); y < r.shell.keyboard().top(); ++y)
      for (int x = 0; x < kScreenW; ++x)
        still = still && up.px[static_cast<size_t>(y) * kScreenW + x] == before.px[static_cast<size_t>(y) * kScreenW + x];
    CHECK(still);
    // The favourites are under the keyboard.
    CHECK(r.shell.keyboard().top() < r.shell.homeRuleY());
  }
  // A second tap on the field changes nothing.
  CHECK(!r.tap(r.shell.searchField()));
  // Each letter redraws the matches.
  type(r, "m");
  CHECK(r.shell.query() == "m" && r.shell.matches().size() >= 2);
  type(r, "e");
  CHECK(r.shell.query() == "me");
  CHECK(r.shell.matches() == std::vector<AppId>({AppId::Memos, AppId::Timer}));
  CHECK(logged("wx: search query=\"me\" matches=2"));
  render(r, "launcher-search");
  compareDark(r, "dark-launcher-search");
  // None.
  type(r, "x");
  CHECK(r.shell.matches().empty());
  render(r, "launcher-search-none");
  tapKey(r, KK::Delete);
  CHECK(r.shell.query() == "me" && r.shell.matches().size() == 2);
  // A tap on a match opens it, and the search is over.
  CHECK(r.tap(r.shell.searchRow(1)));
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[0].app == AppId::Timer);
  CHECK(r.shell.query().empty() && !r.shell.keyboardUp());
  // Again from the launcher: a capital by shift matches as well; many
  // matches page by a flick, with the scroll bar.
  r.shell.bottom(r.t);
  r.shell.bottom(r.t);
  CHECK(r.shell.screen() == Shell::Screen::Launcher && r.shell.query().empty());
  r.tap(r.shell.searchField());
  tapKey(r, KK::Shift);
  render(r, "launcher-keyboard-shift");
  type(r, "e");
  CHECK(r.shell.query() == "E" && r.shell.keyboard().shift() == Keyboard::Shift::Off);
  const size_t many = r.shell.matches().size();
  CHECK(many > 5);
  render(r, "launcher-search-pages");
  CHECK(r.flick(200, 400, 205, 250) && r.shell.searchPage() == 1);
  render(r, "launcher-search-page-2");
  CHECK(!r.flick(200, 400, 205, 250));
  CHECK(r.flick(200, 250, 205, 400) && r.shell.searchPage() == 0);
  // The keyboard away: the matches keep the query, more of them show, and
  // the favourites are back. A tap on the field brings it up again.
  tapKey(r, KK::Hide);
  CHECK(!r.shell.keyboardUp() && r.shell.query() == "E" && logged("wx: keyboard down why=hide"));
  CHECK(r.shell.searchRowsPerPage() == 7);
  render(r, "launcher-search-hidden");
  r.tap(r.shell.searchField());
  CHECK(r.shell.keyboardUp() && r.shell.query() == "E");
  // 123 and symbols.
  tapKey(r, KK::ToNumbers);
  CHECK(r.shell.keyboard().layout() == Keyboard::Layout::Numbers);
  render(r, "launcher-keyboard-numbers");
  tapKey(r, KK::ToSymbols);
  render(r, "launcher-keyboard-symbols");
  compareDark(r, "dark-launcher-keyboard-symbols");
  tapKey(r, KK::ToLetters);
  // Return opens the first match.
  tapKey(r, KK::Return);
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[0].app == Shell::appsMatching("E").front());
  // The pad, or the launcher's X, ends the search.
  r.shell.bottom(r.t);
  r.shell.bottom(r.t);
  r.tap(r.shell.searchField());
  type(r, "c");
  CHECK(r.shell.bottom(r.t) && r.shell.screen() == Shell::Screen::Home);
  r.shell.bottom(r.t);
  CHECK(r.shell.query().empty() && !r.shell.keyboardUp());
  // Matching: either name, any case; spaces at the ends do not count.
  CHECK(Shell::appsMatching("pref") == std::vector<AppId>({AppId::Prefs}));
  CHECK(Shell::appsMatching("PREFERENCES") == std::vector<AppId>({AppId::Prefs}));
  CHECK(Shell::appsMatching(" tim ") == std::vector<AppId>({AppId::Timer}));
  CHECK(Shell::appsMatching("  ").empty());
  // Inside a border: the keyboard at the area's foot.
  r.shell.setBorder(Border::all(12), "test");
  r.tap(r.shell.area().x + r.shell.searchField().x + 40, r.shell.area().y + r.shell.searchField().y + 20);
  CHECK(r.shell.keyboardUp() && r.shell.keyboard().top() == r.shell.area().h - Keyboard::kHeight);
  type(r, "me");
  CHECK(r.shell.matches().size() == 2);
  render(r, "edges-launcher-search");
}

// What sim/scenarios/wx-search.txt shows: on a blank flash, the launcher,
// its field, then "me".
void test_simulator_search() {
  Rig r(false);
  r.shell.bottom(r.t);
  r.tap(210, 164);
  CHECK(r.shell.keyboardUp());
  render(r, "seeded-keyboard");
  r.tap(384, 704);
  r.tap(120, 576);
  CHECK(r.shell.query() == "me");
  render(r, "seeded-search");
  std::printf("  search field at 210,164, m at 384,704, e at 120,576\n");
}

// The dialog box (docs/wxos.md, "Dialogs") and its first use, the low
// battery's alert (docs/wxos.md, "The low battery").
void test_dialog() {
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  logLines.clear();
  CHECK(r.shell.lowBattery(10));
  const wx::DialogBox& d = r.shell.dialog();
  CHECK(d.isOpen() && d.dialog().title == "Battery low" && d.dialog().message == "10% left. Plug in soon.");
  CHECK(logged("wx: dialog open key=low_battery title=\"Battery low\""));
  // In the middle of the screen, 404 px wide; one button, at the foot's right.
  const Rect box = d.box();
  CHECK(box.w == 404 && box.x == 38 && std::abs((box.y + box.h / 2) - kScreenH / 2) <= 1);
  CHECK(d.buttonCount() == 1 && d.buttonRect(0).right() == box.right() - wx::DialogBox::kInset);
  CHECK(d.buttonRect(0).bottom() == box.bottom() - 16);
  render(r, "battery-low");
  {
    // The button that acts is black, its label white; the box's border
    // 2 px and its shadow 4 px, as a menu's; nothing behind it dimmed.
    const Screen sc = drawn(r);
    const Rect b = d.buttonRect(0);
    CHECK(sc.px[static_cast<size_t>(b.y + 2) * kScreenW + b.x + 2] == kBlack);
    CHECK(sc.px[static_cast<size_t>(box.y + 1) * kScreenW + box.x + 40] == kBlack);
    CHECK(sc.px[static_cast<size_t>(box.y + 2) * kScreenW + box.x + 40] == kWhite);
    CHECK(sc.px[static_cast<size_t>(box.bottom() + 3) * kScreenW + box.x + 40] == kBlack);
    CHECK(sc.px[static_cast<size_t>(box.bottom() + 4) * kScreenW + box.x + 40] == kWhite);
  }
  compareDark(r, "dark-battery-low");
  // It takes every contact: a tap beside its button, a tap on the status
  // line, a flick, and the pad do nothing.
  CHECK(!r.tap(box.x + 20, box.bottom() - 20));
  CHECK(!r.tap(240, 10) && !r.shell.menu().open());
  CHECK(!r.tap(240, 760));
  CHECK(!r.flick(200, 600, 205, 400));
  CHECK(!r.shell.bottom(r.t) && r.shell.screen() == Shell::Screen::App);
  CHECK(logged("wx: input ignored why=dialog key=low_battery"));
  CHECK(r.shell.dialog().isOpen());
  // OK closes it.
  CHECK(r.tap(r.shell.dialog().buttonRect(0)));
  CHECK(!r.shell.dialog().isOpen() && logged("wx: dialog closed key=low_battery button=\"OK\""));
  // With a menu open it waits, and opens once the menu closes.
  r.tap(r.shell.area().ellipsisTap());
  CHECK(r.shell.menu().open());
  CHECK(!r.shell.lowBattery(9) && !r.shell.dialog().isOpen());
  CHECK(logged("wx: alert waits key=low_battery percent=9"));
  CHECK(r.tap(60, 600));
  CHECK(!r.shell.menu().open() && r.shell.dialog().isOpen());
  CHECK(r.shell.dialog().dialog().message == "9% left. Plug in soon.");
  r.tap(r.shell.dialog().buttonRect(0));
  // Asleep it waits for the wake.
  r.shell.sleep();
  CHECK(!r.shell.lowBattery(8) && !r.shell.dialog().isOpen());
  r.shell.wake();
  CHECK(r.shell.dialog().isOpen());
  // A dialog stays open through a sleep.
  r.shell.sleep();
  r.shell.wake();
  CHECK(r.shell.dialog().isOpen());
  r.tap(r.shell.dialog().buttonRect(0));

  // The shared part with two buttons, as the design drew it: Cancel
  // outlined, the one that acts black at the right.
  r.shell.openDialog({"Delete memo?", "\"Grocery list\" will be deleted. This cannot be undone.", {"Cancel", "Delete"},
                      "example"});
  CHECK(r.shell.dialog().buttonCount() == 2);
  CHECK(r.shell.dialog().buttonRect(0).right() + wx::DialogBox::kButtonGap == r.shell.dialog().buttonRect(1).x);
  render(r, "dialog-two-buttons");
  compareDark(r, "dark-dialog-two-buttons");
  CHECK(r.tap(r.shell.dialog().buttonRect(0)));
  CHECK(logged("wx: dialog closed key=example button=\"Cancel\""));

  // Over the launcher and its keyboard.
  r.shell.bottom(r.t);
  r.shell.bottom(r.t);
  r.tap(r.shell.searchField());
  r.shell.lowBattery(10);
  render(r, "battery-low-launcher");
  r.tap(r.shell.dialog().buttonRect(0));

  // Inside a border: in the middle of the area.
  r.shell.setBorder(Border::all(12), "test");
  r.shell.goHome("test");
  r.shell.lowBattery(10);
  const Rect eb = r.shell.dialog().box();
  CHECK(eb.w == 404 && eb.x == (r.shell.area().w - 404) / 2);
  render(r, "edges-battery-low");
  r.tap(r.shell.area().x + r.shell.dialog().buttonRect(0).x + 10, r.shell.area().y + r.shell.dialog().buttonRect(0).y + 10);
  CHECK(!r.shell.dialog().isOpen());
  r.shell.setBorder(Border::all(0), "test");

  // The battery's sleep: the box over the sleep picture, no button, in the
  // middle of the panel; the picture untouched outside the box and its
  // shadow, and drawn as in Light when dark.
  r.shell.setSleepPicture("arcs", "test");
  r.shell.sleep(3);
  const Screen low = drawn(r);
  const Screen pic = pictureAlone(*picture::findSleepPicture("arcs"));
  wx::DialogBox expect;
  expect.open({"Battery low", "3% left. Plug in the charger, then press the power button.", {}, "x"}, kScreenW, kScreenH);
  const Rect sb = expect.box();
  bool outside = true, inside = false;
  for (int y = 0; y < kScreenH; ++y)
    for (int x = 0; x < kScreenW; ++x) {
      const size_t i = static_cast<size_t>(y) * kScreenW + x;
      const bool covered = (x >= sb.x && x < sb.right() + 4 && y >= sb.y && y < sb.bottom() + 4);
      if (!covered) outside = outside && low.px[i] == pic.px[i];
      if (covered) inside = inside || low.px[i] != pic.px[i];
    }
  CHECK(outside && inside && expect.buttonCount() == 0);
  render(r, "sleep-battery");
  r.shell.setAppearance(Appearance::Dark, "test");
  CHECK(drawn(r).px == low.px);
  r.shell.setAppearance(Appearance::Light, "test");
  // The next wake's sleep picture is an ordinary one again.
  r.shell.wake();
  r.shell.sleep();
  CHECK(drawn(r).px == pic.px);
  r.shell.wake();
}

// What sim/scenarios/wx-battery-low-1.txt shows: Home on a blank flash
// with the alert at 10%.
void test_simulator_battery() {
  Rig r(false);
  // A minute on, the battery at 10%, as the simulator's run reaches it.
  r.t += 60000;
  r.shell.tick(r.t);
  r.shell.setBattery(10);
  r.shell.lowBattery(10);
  render(r, "seeded-battery-low");
  const Rect ok = r.shell.dialog().buttonRect(0);
  std::printf("  battery alert OK at %d,%d\n", ok.x + ok.w / 2, ok.y + ok.h / 2);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1) outDir = argv[1];
  test_home_and_launcher();
  test_home_pages();
  test_home_empty();
  test_list_paging();
  test_menu();
  test_thumbnail_sheet();
  test_simulator_screens();
  test_status_line();
  test_sleep();
  test_sleep_pictures();
  test_sleep_picture_menu();
  test_launcher_behind_favourites();
  test_device_menu();
  test_screen_edges();
  test_simulator_edges();
  test_light_menu();
  test_dark_mode();
  test_simulator_dark();
  test_splash();
  test_memo_open();
  test_simulator_memo();
  test_memo_typing();
  test_memo_live_save();
  test_memo_power_cut();
  test_memo_new_and_delete();
  test_keyboard();
  test_search();
  test_simulator_search();
  test_dialog();
  test_simulator_battery();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
