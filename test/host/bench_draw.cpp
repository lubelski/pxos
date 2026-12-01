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
  // Memos' four Font styles (Memos > Options > Preferences…): the list,
  // a memo read and typed in, upright and turned with the strip.
  const struct {
    MemoFont font;
    const char* name;
    int pitch, rowH;
  } kFonts[] = {{MemoFont::Standard, "standard", 52, 62},
                {MemoFont::Bold, "bold", 52, 62},
                {MemoFont::Large, "large", 64, 72},
                {MemoFont::LargeBold, "large bold", 64, 72}};
  for (const auto& f : kFonts) {
    char what[64];
    for (bool turnedRig : {false, true}) {
      std::printf("font %s, %s:\n", f.name, turnedRig ? "turned right edge up" : "upright");
      Rig m(turnedRig ? up : Settings::defaults());
      AppPrefs p = m.app.appPrefs();
      p.set(p.find("memos"), kMemosPrefFont, static_cast<uint32_t>(f.font));
      m.app.setAppPrefs(p);
      m.tap(turnedRig ? 4 * 115 + 57 : 2 * 114 + 57, turnedRig ? 56 + 131 + 60 : 56 + 2 * 131 + 60);  // Memos
      m.app.afterRefresh(m.t);
      report("memos list, full draw", usPer([&] { m.app.draw(s, m.t); }));
      m.tap(200, 64 + f.rowH / 2);  // the first memo
      report("memo read, full draw", usPer([&] { m.app.draw(s, m.t); }));
      if (turnedRig) {
        m.tap(760, 336);  // the Keyboard slot: the strip, the cursor at the end
        report("memo with the keyboard strip, full draw", usPer([&] { m.app.draw(s, m.t); }));
      } else {
        m.tap(300, 64 + f.pitch * 7 + f.pitch / 2);  // past the last line: the keyboard
        report("memo with keyboard, full draw", usPer([&] { m.app.draw(s, m.t); }));
      }
      m.app.draw(s, m.t);
      bool l = true;
      std::snprintf(what, sizeof(what), "keypress: tap, draw and present");
      report(what, usPer([&] {
               if (turnedRig) {
                 m.tap(l ? 503 : 658, l ? 72 : 24);
               } else {
                 m.tap(l ? 52 : 440, l ? 556 : 618);
               }
               l = !l;
               const Rect drawn = m.app.draw(s, m.t, true);
               presentMono(s, frame.data(), kWidthBytes, drawn);
             }));
    }
  }

  std::printf("turned right edge down:\n");
  Settings down = up;
  down.orientation = Orientation::RightEdgeDown;
  Rig d(down);
  report("launcher, full draw", usPer([&] { d.app.draw(s, d.t); }));
  d.app.draw(s, d.t);
  report("present mono, whole screen", usPer([&] { presentMono(s, frame.data(), kWidthBytes); }));
  return 0;
}
