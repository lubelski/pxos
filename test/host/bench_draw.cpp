// How long the organizer's screens take to draw on the host, for comparing
// one version of the drawing code with another. Host times are not device
// times: the ESP32-S3 is many times slower and its tone buffer is in PSRAM.
// The ratios between screens, and between before and after, are what carry
// over. Not a test: it checks nothing and its output changes run to run.
//
// Build and run: scripts/draw_bench.sh

#include <chrono>
#include <cstdio>
#include <vector>

#include "../../src/ui/app.h"

using namespace ui;

namespace {

constexpr int kWidthBytes = 800 / 8;
std::vector<uint8_t> tones(static_cast<size_t>(kScreenW) * kScreenH);
std::vector<uint8_t> frame(static_cast<size_t>(kWidthBytes) * 480);

template <typename F>
double usPer(F&& f) {
  using clock = std::chrono::steady_clock;
  int n = 0;
  const auto start = clock::now();
  auto now = start;
  do {
    f();
    ++n;
    now = clock::now();
  } while (now - start < std::chrono::milliseconds(300));
  return std::chrono::duration<double, std::micro>(now - start).count() / n;
}

struct Rig {
  uint32_t t = 1000;
  App app;
  explicit Rig(const Settings& s = Settings::defaults()) : app(s, 1000, nullptr) {}
  // (x, y) on the screen as held; the App takes portrait coordinates.
  Refresh tap(int x, int y) {
    const Point p = screenToPortrait(app.orientation(), x, y);
    return app.tap(p.x, p.y, t += 1000);
  }
};

void report(const char* what, double us) { std::printf("  %-44s %9.1f us\n", what, us); }

}  // namespace

int main() {
  std::printf("draw times on this host (mono):\n");
  Surface s(tones.data(), RenderMode::Mono);
  Rig r;
  report("launcher, full draw", usPer([&] { r.app.draw(s, r.t); }));
  r.tap(2 * 114 + 57, 56 + 2 * 131 + 60);  // Memos
  r.app.afterRefresh(r.t);
  report("memos list, full draw", usPer([&] { r.app.draw(s, r.t); }));
  r.tap(200, 94);  // the first memo
  report("memo read, full draw", usPer([&] { r.app.draw(s, r.t); }));
  r.tap(300, 64 + 52 * 7 + 26);  // the keyboard, cursor at the end
  report("memo with keyboard, full draw", usPer([&] { r.app.draw(s, r.t); }));
  report("keyboard alone", usPer([&] { keyboard::draw(s, keyboard::Layout::Letters, keyboard::Shift::Off, false); }));
  report("clear", usPer([&] { s.clear(kWhite); }));
  r.app.draw(s, r.t);
  report("present mono, whole screen", usPer([&] { presentMono(s, frame.data(), kWidthBytes); }));
  // A keypress on the cursor's line, as the firmware shows it: the App's
  // own work, the draw it asks for, and the presentation of what was drawn.
  // Alternately "a" and del, so the text stays the same length.
  bool letter = true;
  report("keypress: tap, draw and present", usPer([&] {
           r.tap(letter ? 52 : 440, letter ? 556 : 618);
           letter = !letter;
           const Rect drawn = r.app.draw(s, r.t, true);
           presentMono(s, frame.data(), kWidthBytes, drawn);
         }));
  report("keypress: tap alone (two taps, halved)", usPer([&] {
           r.tap(52, 556);
           r.tap(440, 618);
         }) / 2);

  // Turned right edge up: the same screens in 800 x 480, the panel's own
  // frame; then right edge down, the frame the other way round.
  std::printf("turned right edge up:\n");
  Settings up = Settings::defaults();
  up.orientation = Orientation::RightEdgeUp;
  Rig u(up);
  report("launcher, full draw", usPer([&] { u.app.draw(s, u.t); }));
  u.app.draw(s, u.t);
  report("present mono, whole screen", usPer([&] { presentMono(s, frame.data(), kWidthBytes); }));
  u.tap(4 * 115 + 57, 56 + 131 + 60);  // Memos
  u.app.afterRefresh(u.t);
  report("memos list, full draw", usPer([&] { u.app.draw(s, u.t); }));
  u.tap(200, 94);  // the first memo
  report("memo read, full draw", usPer([&] { u.app.draw(s, u.t); }));
  u.tap(300, 64 + 26);  // the keyboard, cursor in the first line
  report("memo with the keyboard strip, full draw", usPer([&] { u.app.draw(s, u.t); }));
  letter = true;
  report("keypress: tap, draw and present", usPer([&] {
           u.tap(letter ? 503 : 658, letter ? 72 : 24);  // a and Delete on the strip
           letter = !letter;
           const Rect drawn = u.app.draw(s, u.t, true);
           presentMono(s, frame.data(), kWidthBytes, drawn);
         }));
  std::printf("turned right edge down:\n");
  Settings down = up;
  down.orientation = Orientation::RightEdgeDown;
  Rig d(down);
  report("launcher, full draw", usPer([&] { d.app.draw(s, d.t); }));
  d.app.draw(s, d.t);
  report("present mono, whole screen", usPer([&] { presentMono(s, frame.data(), kWidthBytes); }));
  return 0;
}
