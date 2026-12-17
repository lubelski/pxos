// Host tests for WxOS's shell (src/wx/, docs/wxos.md): what a contact does
// on Home, in the launcher, on a list and in the menu, and the screens as
// PNGs (wx-*.png) when given an output folder. Mono only, as the shell
// draws. Placeholder records only. Never talks to a device.
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/probe/render.h"
#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/ui/clock.h"
#include "../../src/wx/menu.h"
#include "../../src/wx/parts.h"
#include "../../src/wx/shell.h"
#include "portrait_png.h"

using namespace ui;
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
  CHECK(r.tap(Shell::kLauncherMark));
  CHECK(r.shell.screen() == Shell::Screen::Launcher);
  render(r, "launcher-empty");
  CHECK(r.tap(Shell::kLauncherClose));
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
  CHECK(r.tap(Shell::launcherCell(tasks)));
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards().size() == 1);
  // The pad goes Home; a favourite opens another card after the one in front.
  CHECK(r.shell.bottom(r.t));
  CHECK(r.tap(Shell::favouriteRect(0)));  // Memos
  CHECK(r.shell.cards().size() == 2 && r.shell.front() == 1 && r.shell.cards()[1].app == AppId::Memos);
  r.shell.bottom(r.t);
  r.shell.bottom(r.t);
  CHECK(r.tap(Shell::launcherCell(clock)));
  CHECK(r.shell.cards().size() == 3 && r.shell.cards()[2].app == AppId::Clock);
  render(r, "not-built");
  r.shell.bottom(r.t);
  // A flick right brings the card to the left into the middle.
  CHECK(r.flick(240, 300, 380, 305));
  CHECK(r.shell.front() == 1);
  for (wx::CardWay w : {wx::CardWay::Scaled, wx::CardWay::Dithered, wx::CardWay::Drawn}) {
    r.shell.setCardWay(w);
    render(r, (std::string("home-") + wx::cardWayName(w)).c_str());
  }
  r.shell.setCardWay(wx::CardWay::Drawn);
  render(r, "home");
  CHECK(r.shell.bottom(r.t));
  render(r, "launcher");
  r.shell.bottom(r.t);
  // A tap on the card to the right brings it to the middle; a tap on the
  // card in the middle opens it.
  CHECK(r.tap(Shell::cardRect(1).x + 30, 300));
  CHECK(r.shell.front() == 2);
  CHECK(r.tap(240, 300));
  CHECK(r.shell.screen() == Shell::Screen::App && r.shell.cards()[2].app == AppId::Clock);
  // A flick up on the card in the middle closes it.
  r.shell.bottom(r.t);
  CHECK(r.flick(240, 400, 245, 200));
  CHECK(r.shell.cards().size() == 2 && r.shell.front() == 1);
  CHECK(logged("wx: card closed app=clock"));
  (void)memos;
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
  // A tap on a row opens nothing yet, and says so.
  CHECK(!r.tap(200, 120));
  CHECK(logged("wx: not built what=open_record app=memos row=0"));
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
  CHECK(r.tap(wx::geo::kEllipsisTap));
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
  r.tap(wx::geo::kEllipsisTap);
  CHECK(r.shell.menu().layer(0).items[1].value == "Personal");
  CHECK(r.tap(60, 600));
  CHECK(!r.shell.menu().open());
  // Tasks has the same menu.
  r.shell.openApp(AppId::Tasks, "test");
  r.tap(wx::geo::kEllipsisTap);
  const Rect tcat = r.shell.menu().rowRect(0, 1);
  r.tap(tcat.x + 40, tcat.y + tcat.h / 2);
  CHECK(r.shell.menu().depth() == 2);
  render(r, "tasks-category");
}

// The card thumbnails, the three ways side by side at full size: a sheet
// to compare them by, 288 x 480 each, 24 px apart.
void test_thumbnail_sheet() {
  Rig r;
  r.shell.openApp(AppId::Memos, "test");
  r.shell.bottom(r.t);
  const int w = 288 * 3 + 24 * 4, h = 480 + 48;
  std::vector<uint8_t> sheet(static_cast<size_t>(w) * h, kWhite);
  int k = 0;
  for (wx::CardWay way : {wx::CardWay::Scaled, wx::CardWay::Dithered, wx::CardWay::Drawn}) {
    r.shell.setCardWay(way);
    Screen sc;
    Surface s(sc.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
    const Rect c = Shell::cardRect(0);
    const int dx = 24 + k * (288 + 24);
    for (int y = 0; y < c.h; ++y)
      for (int x = 0; x < c.w; ++x) sheet[static_cast<size_t>(y + 24) * w + dx + x] = s.at(c.x + x, c.y + y);
    // Its name under it.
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
  r.tap(300, 376);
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

// The power button's sleep: the menu closes, the sleep screen is drawn in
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
  render(r, "sleep");
  Screen asleep;
  {
    Surface s(asleep.px.data(), RenderMode::Mono);
    r.shell.draw(s, r.t);
  }
  // White on black: black at the corners and the middle's edges.
  CHECK(asleep.px[0] == kBlack && asleep.px.back() == kBlack);
  CHECK(asleep.px[static_cast<size_t>(kScreenW) * 400 + 2] == kBlack);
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

void test_status_line() {
  Rig r;
  // The minute shown changes once a minute.
  CHECK(!r.shell.tick(r.t + 1000));
  CHECK(r.shell.tick(r.t + 60000));
  CHECK(r.shell.setBattery(40));
  CHECK(!r.shell.setBattery(40));
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1) outDir = argv[1];
  test_home_and_launcher();
  test_list_paging();
  test_menu();
  test_thumbnail_sheet();
  test_simulator_screens();
  test_status_line();
  test_sleep();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
