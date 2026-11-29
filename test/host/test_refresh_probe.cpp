// Host tests for the refresh and tap probe (src/refresh_probe/): window
// geometry and the driver's alignment rule, layout, each test's flow and log
// lines, and the rule the window refresh depends on: between refreshes the
// probe changes only pixels inside the window, and never touches the
// framebuffer while a blocking refresh is running. Runs the probe against a
// fake panel with a virtual clock. With an argument, also writes each screen
// as a portrait PNG.
//
// Build and run: scripts/host_test.sh [out-dir]

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/probe/geometry.h"
#include "../../src/probe/render.h"
#include "../../src/refresh_probe/refresh_probe.h"
#include "portrait_png.h"

using namespace rprobe;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

constexpr int kWidthBytes = probe::kPanelW / 8;
constexpr size_t kFbBytes = static_cast<size_t>(kWidthBytes) * probe::kPanelH;
constexpr size_t kGuard = 64;
constexpr uint8_t kGuardByte = 0xA5;

struct Touch {
  uint32_t t;
  Point p;
};

// A panel with a virtual clock. Blocking refreshes take fixed times (a window
// the driver takes 250 ms, anything else fast 600 ms, full 1600 ms). Touches
// in `during` are delivered from inside a blocking refresh, as the busy-wait
// hook does, but only while polling is on.
class FakeDevice : public Device {
 public:
  FakeDevice() : mem_(kGuard * 2 + kFbBytes, kGuardByte), glass_(kFbBytes, 0xFF) {
    std::memset(frameBuffer(), 0xFF, kFbBytes);
  }

  uint32_t clock = 1000;
  Probe* probe = nullptr;
  bool asyncOk = true;
  bool poll = false;
  std::vector<Touch> during;
  std::vector<uint32_t> bottomDuring;
  std::vector<std::string> lines;
  int outsideWindow = 0;      // pixels changed outside the window before a window refresh
  int changedInRefresh = 0;   // framebuffer bytes changed while a blocking refresh ran
  int refreshes[4] = {};      // by Refresh kind
  int asyncStarts = 0;
  uint32_t edges = 0, groups = 0;

  uint32_t now() override { return clock; }
  void log(const char* line) override { lines.emplace_back(line); }
  uint8_t* frameBuffer() override { return mem_.data() + kGuard; }
  int widthBytes() override { return kWidthBytes; }

  Timing refresh(Refresh kind, const Rect& w) override {
    ++refreshes[static_cast<int>(kind)];
    if (kind == Refresh::Window) {
      probe::Canvas now(frameBuffer(), kWidthBytes), shown(glass_.data(), kWidthBytes);
      for (int y = 0; y < kH; ++y)
        for (int x = 0; x < kW; ++x)
          if (now.isBlack(x, y) != shown.isBlack(x, y) && !w.contains({x, y})) ++outsideWindow;
    }
    std::vector<uint8_t> before(frameBuffer(), frameBuffer() + kFbBytes);
    const uint32_t ms = kind == Refresh::Full ? 1600 : (kind == Refresh::Window && driverTakesWindow(w)) ? 250 : 600;
    const uint32_t t0 = clock, end = t0 + ms;
    Timing t{ms, ms - 40, ms - 80, 1, 0};
    if (poll && probe) {
      for (size_t i = 0; i < during.size();) {
        if (during[i].t >= t0 && during[i].t < end) {
          clock = during[i].t;
          ++t.polls;
          probe->touchDown(during[i].p);
          during.erase(during.begin() + static_cast<long>(i));
        } else {
          ++i;
        }
      }
      for (size_t i = 0; i < bottomDuring.size();) {
        if (bottomDuring[i] >= t0 && bottomDuring[i] < end) {
          clock = bottomDuring[i];
          probe->bottomButton();
          bottomDuring.erase(bottomDuring.begin() + static_cast<long>(i));
        } else {
          ++i;
        }
      }
    }
    clock = end;
    // The driver streams the framebuffer again after the wait.
    if (std::memcmp(before.data(), frameBuffer(), kFbBytes) != 0) ++changedInRefresh;
    std::memcpy(glass_.data(), frameBuffer(), kFbBytes);
    return t;
  }

  bool asyncSupported() override { return asyncOk; }
  uint32_t startAsync() override {
    ++asyncStarts;
    std::memcpy(glass_.data(), frameBuffer(), kFbBytes);
    if (!asyncOk) {  // FreeInk falls back to the blocking path
      clock += 600;
      return 600;
    }
    clock += 50;
    busyUntil_ = clock + 550;
    asyncOn_ = true;
    return 50;
  }
  bool asyncBusy() override { return asyncOn_ && clock < busyUntil_; }
  uint32_t finishAsync() override {
    if (!asyncOn_) return 0;
    if (clock < busyUntil_) clock = busyUntil_;
    clock += 50;
    asyncOn_ = false;
    return 50;
  }

  void setPollDuringRefresh(bool on) override { poll = on; }
  uint32_t intEdges() override { return edges; }
  uint32_t intGroups() override { return groups; }

  bool guardsIntact() const {
    for (size_t i = 0; i < kGuard; ++i)
      if (mem_[i] != kGuardByte || mem_[kGuard + kFbBytes + i] != kGuardByte) return false;
    return true;
  }
  int count(const std::string& needle) const {
    int n = 0;
    for (const auto& l : lines) n += l.find(needle) != std::string::npos;
    return n;
  }
  int countAll(const std::string& a, const std::string& b) const {
    int n = 0;
    for (const auto& l : lines) n += l.find(a) != std::string::npos && l.find(b) != std::string::npos;
    return n;
  }
  const std::string* last(const std::string& needle) const {
    for (auto it = lines.rbegin(); it != lines.rend(); ++it)
      if (it->find(needle) != std::string::npos) return &*it;
    return nullptr;
  }

 private:
  std::vector<uint8_t> mem_;
  std::vector<uint8_t> glass_;
  bool asyncOn_ = false;
  uint32_t busyUntil_ = 0;
};

// True when rows y0..y1-1 have no black pixel: the gap that keeps a screen's
// instructions clear of the line the window refresh redraws.
bool rowsWhite(FakeDevice& d, int y0, int y1) {
  probe::Canvas c(d.frameBuffer(), kWidthBytes);
  for (int y = y0; y < y1; ++y)
    for (int x = 0; x < kW; ++x)
      if (c.isBlack(x, y)) return false;
  return true;
}

bool has(const std::string* line, const char* field) { return line && line->find(field) != std::string::npos; }

// Loop passes, 5 ms apart, with the finger up.
void run(Probe& p, FakeDevice& d, uint32_t ms) {
  for (uint32_t t = 0; t < ms; t += 5) {
    d.clock += 5;
    p.tick(false);
  }
}

// One tap as the loop sees it: the press, then the release on a later pass.
void tap(Probe& p, FakeDevice& d, Point at) {
  p.touchDown(at);
  p.tick(true);
  d.clock += 60;
  p.touchUp(60);
  p.tick(false);
}

Point center(const Rect& r) { return r.center(); }

bool overlap(const Rect& a, const Rect& b) {
  return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
}
bool inside(const Rect& r) { return r.x >= 0 && r.y >= 0 && r.x + r.w <= kW && r.y + r.h <= kH && r.w > 0 && r.h > 0; }

struct Rig {
  FakeDevice d;
  Probe p{d, "b1 abc1234"};
  Rig() {
    d.probe = &p;
    p.start();
  }
  void menu(int i) {
    run(p, d, 20);
    tap(p, d, center(menuButton(i)));
    run(p, d, 20);
  }
};

void test_panel_rects() {
  CHECK(toPanel(kLineRect) == (PanelRect{336, 0, 56, 480}));
  CHECK(toPanel(kCellRect) == (PanelRect{336, 448, 56, 24}));
  CHECK(toPanel(kTextAreaRect) == (PanelRect{56, 0, 400, 480}));
  CHECK(driverTakesWindow(kLineRect));
  CHECK(driverTakesWindow(kHalfLineRect));
  CHECK(driverTakesWindow(kCellRect));
  CHECK(driverTakesWindow(kColumnRect));
  CHECK(driverTakesWindow(kTextAreaRect));
  CHECK(!driverTakesWindow(kLineLowerRect));
  CHECK(!driverTakesWindow(kLineTallRect));
  CHECK(!driverTakesWindow(kNoRect));
  // toPanel agrees with the per-pixel transform at every corner.
  for (const TimingCase& tc : kTimingCases) {
    CHECK(inside(tc.rect));
    CHECK(tc.reps > 0 && tc.reps <= kMaxReps && tc.reps % 2 == 0);
    const PanelRect pr = toPanel(tc.rect);
    for (int cx = 0; cx < 2; ++cx)
      for (int cy = 0; cy < 2; ++cy) {
        const Point n = probe::portraitToPanel({tc.rect.x + cx * (tc.rect.w - 1), tc.rect.y + cy * (tc.rect.h - 1)});
        CHECK(n.x >= pr.x && n.x < pr.x + pr.w && n.y >= pr.y && n.y < pr.y + pr.h);
      }
  }
  int reps = 0;
  for (const TimingCase& tc : kTimingCases) reps += tc.reps;
  CHECK(reps == 46);  // the count the timing screen states
}

void test_menu_layout() {
  for (int i = 0; i < kMenuCount; ++i) {
    CHECK(inside(menuButton(i)));
    for (int j = i + 1; j < kMenuCount; ++j) CHECK(!overlap(menuButton(i), menuButton(j)));
  }
  const Screen want[kMenuCount] = {Screen::Timing, Screen::Typing, Screen::Taps,
                                   Screen::Taps,   Screen::Taps,   Screen::Taps};
  const TapMode modes[4] = {TapMode::Plain, TapMode::Polled, TapMode::Full, TapMode::Async};
  for (int i = 0; i < kMenuCount; ++i) {
    Rig r;
    CHECK(r.p.screen() == Screen::Menu);
    r.menu(i);
    CHECK(r.p.screen() == want[i]);
    if (i >= 2) CHECK(r.p.tapMode() == modes[i - 2]);
    r.p.bottomButton();
    CHECK(r.p.screen() == Screen::Menu);
    CHECK(r.d.guardsIntact());
  }
  // A press that was already down when the boot refresh ended is not taken.
  Rig r;
  r.p.touchDown(center(menuButton(0)));
  CHECK(r.p.screen() == Screen::Menu);
  CHECK(r.d.count("result=ignored_not_released_since_refresh") == 1);
}

void test_keys() {
  int letters[26] = {};
  for (int i = 0; i < kKeyCount; ++i) {
    const Key k = keyAt(i);
    CHECK(inside(k.r));
    CHECK(k.r.y >= kTextAreaRect.y + kTextAreaRect.h);
    CHECK(keyIndexAt(center(k.r)) == i);
    for (int j = i + 1; j < kKeyCount; ++j) CHECK(!overlap(k.r, keyAt(j).r));
    if (k.code >= 'A' && k.code <= 'Z') ++letters[k.code - 'A'];
  }
  for (int n : letters) CHECK(n == 1);
  CHECK(keyIndexAt({240, 200}) == -1);
}

int keyFor(char code) {
  for (int i = 0; i < kKeyCount; ++i)
    if (keyAt(i).code == code) return i;
  return -1;
}

void test_timing_run() {
  Rig r;
  r.menu(0);
  CHECK(r.p.screen() == Screen::Timing);
  // A tap while it runs changes nothing.
  run(r.p, r.d, 100);
  tap(r.p, r.d, {240, 600});
  CHECK(r.d.count("result=ignored_timing_running") == 1);
  for (int i = 0; i < 20000 && r.p.screen() == Screen::Timing; ++i) run(r.p, r.d, 5);
  CHECK(r.p.screen() == Screen::TimingDone);
  for (const TimingCase& tc : kTimingCases) {
    const std::string c = std::string("case=") + tc.name + " rep=";
    CHECK(r.d.count(c) == tc.reps);
    CHECK(r.d.countAll(c, std::string("kind=") + refreshName(tc.kind)) == tc.reps);
    CHECK(r.d.count(std::string("summary test=timing case=") + tc.name + " ") == 1);
  }
  CHECK(r.d.countAll("case=line rep=", "takes_window=1") == 6);
  CHECK(r.d.countAll("case=line rep=", "panel=336,0,56,480") == 6);
  CHECK(r.d.countAll("case=line_lower rep=", "takes_window=0") == 4);
  CHECK(r.d.countAll("case=line_tall rep=", "takes_window=0") == 4);
  CHECK(has(r.d.last("summary test=timing case=line "), "call_ms_med=250"));
  CHECK(has(r.d.last("summary test=timing case=fast "), "call_ms_med=600"));
  CHECK(has(r.d.last("summary test=timing case=line_lower "), "call_ms_med=600"));
  CHECK(r.d.count("summary test=timing done") == 1);
  CHECK(r.d.outsideWindow == 0);
  CHECK(r.d.changedInRefresh == 0);
  // Any tap goes back to the menu.
  run(r.p, r.d, 20);
  tap(r.p, r.d, {240, 400});
  CHECK(r.p.screen() == Screen::Menu);
}

void typeKey(Rig& r, char code) {
  tap(r.p, r.d, center(keyAt(keyFor(code)).r));
  run(r.p, r.d, 20);
}

void test_typing() {
  Rig r;
  r.menu(1);
  CHECK(r.p.screen() == Screen::Typing);
  CHECK(rowsWhite(r.d, 312, kLineRect.y));
  typeKey(r, 'H');
  typeKey(r, 'I');
  CHECK(std::strcmp(r.p.typedText(), "HI") == 0);
  CHECK(r.d.countAll("why=key", "kind=window window=0,336,480,56") == 2);
  typeKey(r, kKeyDelete);
  CHECK(std::strcmp(r.p.typedText(), "H") == 0);
  typeKey(r, ' ');
  CHECK(std::strcmp(r.p.typedText(), "H ") == 0);
  CHECK(r.p.updatesSinceFull() == 4);
  // A full line starts again.
  for (int i = 0; i < kLineMaxChars; ++i) typeKey(r, 'A');
  CHECK(r.d.count("line_full") == 1);
  // "H " plus 15 letters fills the line; the 16th starts it again.
  CHECK(std::strcmp(r.p.typedText(), "AA") == 0);
  // Mode: the whole screen redraws, then keys use fast refreshes.
  typeKey(r, kKeyMode);
  CHECK(r.p.typingFast());
  CHECK(r.d.countAll("why=mode", "kind=fast") == 1);
  typeKey(r, 'B');
  CHECK(r.d.countAll("why=key", "kind=fast") == 1);
  const uint32_t before = r.p.updatesSinceFull();
  typeKey(r, kKeyClean);
  CHECK(r.p.updatesSinceFull() == 0);
  CHECK(has(r.d.last("rprobe: clean"), ("updates_since_full=" + std::to_string(before)).c_str()));
  CHECK(r.d.countAll("why=clean", "kind=full") == 1);
  // A tap between keys does nothing but log.
  tap(r.p, r.d, {240, 200});
  CHECK(r.d.count("result=no_key") == 1);
  CHECK(r.d.outsideWindow == 0);
  CHECK(r.d.changedInRefresh == 0);
}

void test_taps_plain() {
  Rig r;
  r.menu(2);
  CHECK(r.p.tapMode() == TapMode::Plain);
  CHECK(rowsWhite(r.d, 300, kLineRect.y));
  for (int i = 0; i < 5; ++i) {
    tap(r.p, r.d, center(kTapBox));
    run(r.p, r.d, 100);
  }
  CHECK(r.p.handled() == 5);
  CHECK(r.d.countAll("why=tap", "kind=window") == 5);
  // A contact that began during the refresh shows up on the next pass with
  // the finger down: rejected, as the organizer does.
  r.p.touchDown(center(kTapBox));
  r.p.touchDown(center(kTapBox));
  run(r.p, r.d, 20);
  CHECK(r.p.handled() == 6);
  CHECK(r.p.ignored() == 1);
  r.d.edges += 30;
  r.d.groups += 7;
  run(r.p, r.d, kTapsIdleMs + 100);
  CHECK(r.p.screen() == Screen::TapsDone);
  const std::string* s = r.d.last("summary test=taps");
  CHECK(has(s, "mode=plain handled=6 seen=7 during_refresh=0 ignored=1 refreshes=6 int_groups=7 int_edges=30"));
  CHECK(r.d.outsideWindow == 0);
  CHECK(r.d.changedInRefresh == 0);
  // Tap to run again: the counts start over.
  run(r.p, r.d, 20);
  tap(r.p, r.d, {240, 400});
  CHECK(r.p.screen() == Screen::Taps);
  CHECK(r.p.handled() == 0);
}

void test_taps_full() {
  Rig r;
  r.menu(4);
  CHECK(r.p.tapMode() == TapMode::Full);
  tap(r.p, r.d, center(kTapBox));
  CHECK(r.d.countAll("why=tap", "kind=fast") == 1);
  run(r.p, r.d, kTapsIdleMs + 100);
  CHECK(has(r.d.last("summary test=taps"), "mode=full handled=1 seen=1"));
}

void test_taps_polled() {
  Rig r;
  r.menu(3);
  CHECK(r.p.tapMode() == TapMode::Polled);
  CHECK(r.d.poll);
  // Three touches land during the first tap's 250 ms refresh, one during the
  // refresh that shows them.
  const uint32_t t0 = r.d.clock;
  r.d.during = {{t0 + 50, {100, 600}}, {t0 + 120, {200, 600}}, {t0 + 200, {300, 600}}, {t0 + 300, {300, 650}}};
  r.p.touchDown(center(kTapBox));
  CHECK(r.p.handled() == 5);
  CHECK(r.p.seen() == 5);
  CHECK(r.p.seenDuringRefresh() == 4);
  CHECK(r.p.tapRefreshes() == 3);
  CHECK(r.d.count("result=queued") == 4);
  CHECK(r.d.countAll("why=queued_taps", "kind=window") == 2);
  CHECK(r.d.changedInRefresh == 0);
  CHECK(r.d.outsideWindow == 0);
  run(r.p, r.d, kTapsIdleMs + 100);
  CHECK(has(r.d.last("summary test=taps"), "mode=polled handled=5 seen=5 during_refresh=4 ignored=0 refreshes=3"));
  // Polling is off outside the run.
  CHECK(!r.d.poll);
}

void test_bottom_button_during_refresh() {
  Rig r;
  r.menu(3);
  r.d.bottomDuring = {r.d.clock + 100};
  r.p.touchDown(center(kTapBox));
  CHECK(r.p.screen() == Screen::Taps);  // not inside the refresh
  r.p.tick(false);
  CHECK(r.p.screen() == Screen::Menu);
  CHECK(r.d.changedInRefresh == 0);
}

void test_taps_async() {
  Rig r;
  r.menu(5);
  CHECK(r.p.tapMode() == TapMode::Async);
  tap(r.p, r.d, center(kTapBox));
  CHECK(r.p.asyncPending());
  CHECK(r.d.asyncStarts == 1);
  // Three more taps while the panel is busy are counted at once.
  for (int i = 0; i < 3; ++i) {
    run(r.p, r.d, 80);
    tap(r.p, r.d, center(kTapBox));
  }
  CHECK(r.p.handled() == 4);
  CHECK(r.p.seenDuringRefresh() == 3);
  CHECK(r.d.asyncStarts == 1);
  // When the first finishes, one more refresh shows all three.
  run(r.p, r.d, 1000);
  CHECK(r.d.asyncStarts == 2);
  CHECK(r.d.count("kind=fast_async start_ms=50") == 2);
  run(r.p, r.d, kTapsIdleMs + 100);
  CHECK(r.p.screen() == Screen::TapsDone);
  CHECK(has(r.d.last("summary test=taps"),
            "mode=async handled=4 seen=4 during_refresh=3 ignored=0 refreshes=2"));
  CHECK(has(r.d.last("summary test=taps"), "async_supported=1"));
}

void test_taps_async_unsupported() {
  Rig r;
  r.d.asyncOk = false;
  r.menu(5);
  tap(r.p, r.d, center(kTapBox));
  tap(r.p, r.d, center(kTapBox));
  run(r.p, r.d, kTapsIdleMs + 100);
  CHECK(has(r.d.last("summary test=taps"), "mode=async handled=2"));
  CHECK(has(r.d.last("summary test=taps"), "async_supported=0"));
}

void test_text_fits() { CHECK(textOverflows() == 0); }

void save(const std::string& dir, const char* name, FakeDevice& d) {
  probe::Canvas c(d.frameBuffer(), kWidthBytes);
  const std::string path = dir + "/" + name;
  CHECK(probe_png::writePortraitPng(path, c));
  std::printf("  wrote %s\n", path.c_str());
}

void renderScreens(const std::string& dir) {
  {
    Rig r;
    save(dir, "refresh-probe-menu.png", r.d);
    r.menu(0);
    save(dir, "refresh-probe-timing.png", r.d);
    for (int i = 0; i < 20000 && r.p.screen() == Screen::Timing; ++i) run(r.p, r.d, 5);
    save(dir, "refresh-probe-timing-done.png", r.d);
  }
  {
    Rig r;
    r.menu(1);
    for (const char* s = "HELLO WORLD"; *s; ++s) typeKey(r, *s);
    save(dir, "refresh-probe-typing.png", r.d);
  }
  {
    Rig r;
    r.menu(3);
    for (int i = 0; i < 7; ++i) {
      tap(r.p, r.d, center(kTapBox));
      run(r.p, r.d, 100);
    }
    save(dir, "refresh-probe-taps.png", r.d);
    r.d.edges += 80;
    r.d.groups += 9;
    run(r.p, r.d, kTapsIdleMs + 100);
    save(dir, "refresh-probe-taps-done.png", r.d);
  }
  CHECK(textOverflows() == 0);
}

}  // namespace

int main(int argc, char** argv) {
  test_panel_rects();
  test_menu_layout();
  test_keys();
  test_timing_run();
  test_typing();
  test_taps_plain();
  test_taps_full();
  test_taps_polled();
  test_bottom_button_during_refresh();
  test_taps_async();
  test_taps_async_unsupported();
  test_text_fits();
  if (argc > 1) renderScreens(argv[1]);
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
