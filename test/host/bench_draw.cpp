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
#include "../../src/ui/fonts.h"
#include "../../src/ui/text.h"
#include "../../src/wx/shell.h"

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
  // Memos' Font (Memos > Options > Preferences…), each font of the
  // collection: the list, a memo read and typed in, upright and turned
  // with the strip. Every font keeps one layout.
  const struct {
    uint32_t font;
    const char* name;
    int pitch, rowH;
  } kFonts[] = {{1, "classic", 52, 62}, {2, "thin", 52, 62}, {3, "compact", 52, 62}};
  for (const auto& f : kFonts) {
    char what[64];
    for (bool turnedRig : {false, true}) {
      std::printf("font %s, %s:\n", f.name, turnedRig ? "turned right edge up" : "upright");
      Rig m(turnedRig ? up : Settings::defaults());
      AppPrefs p = m.app.appPrefs();
      p.set(p.find("memos"), kMemosPrefFont, f.font);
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

  // Kerning (docs/fonts.md): text set in Nouveau, the one font with pairs,
  // with its pairs and with them off (the same font, no pairs), and a
  // font with none, which pays one test a character.
  std::printf("text with and without kerning:\n");
  {
    const char* para =
        "The quick brown fox jumps over the lazy dog. AVATAR Fa LT To Wave. Call Dana about the move on Thursday.";
    const std::string text = para;
    Font unkerned = fonts::drafts::kNouveau;
    unkerned.kerns = nullptr;
    unkerned.kernCount = 0;
    const struct {
      const Font* f;
      const char* name;
    } kText[] = {{&fonts::drafts::kNouveau, "nouveau, kerned"},
                 {&unkerned, "nouveau, kerning off"},
                 {&fonts::block::kStandard, "block (no pairs)"},
                 {&fonts::classic::kStandard, "classic standard (no pairs)"}};
    for (const auto& k : kText) {
      char what[64];
      std::snprintf(what, sizeof(what), "%s: draw a line x10", k.name);
      report(what, usPer([&] {
               for (int i = 0; i < 10; ++i) s.text(*k.f, 0, 40 * i, para, kBlack);
             }));
      std::snprintf(what, sizeof(what), "%s: measure x10", k.name);
      volatile int sink = 0;
      report(what, usPer([&] {
               for (int i = 0; i < 10; ++i) sink = sink + Surface::textWidth(*k.f, para);
             }));
      std::snprintf(what, sizeof(what), "%s: wrap to 428 px", k.name);
      std::vector<TextLine> lines;
      report(what, usPer([&] { wrapText(*k.f, text, 428, lines); }));
    }
  }

  std::printf("turned right edge down:\n");
  Settings down = up;
  down.orientation = Orientation::RightEdgeDown;
  Rig d(down);
  report("launcher, full draw", usPer([&] { d.app.draw(s, d.t); }));
  d.app.draw(s, d.t);
  report("present mono, whole screen", usPer([&] { presentMono(s, frame.data(), kWidthBytes); }));

  // WxOS (src/wx/, docs/wxos.md): its shell draws the whole screen for every
  // change, a key included, and the glue presents the whole screen.
  std::printf("wxos, upright, no border:\n");
  {
    uint32_t t = 1000;
    wx::Shell w(t, 0, nullptr);
    auto tapW = [&](int x, int y) {
      w.press(x, y, t);
      t += 80;
      return w.release(x, y, 80, t);
    };
    w.openApp(AppId::Memos, "bench");
    report("memos list, full draw", usPer([&] { w.draw(s, t); }));
    tapW(200, 112 + 28);  // the first memo
    report("memo read, full draw", usPer([&] { w.draw(s, t); }));
    tapW(200, 680);  // below its last line: the keyboard, the cursor at the end
    report("memo with keyboard, full draw", usPer([&] { w.draw(s, t); }));
    w.draw(s, t);
    report("present mono, whole screen", usPer([&] { presentMono(s, frame.data(), kWidthBytes); }));
    // A key as the glue shows it: the shell's work for the lift, the whole
    // draw and the whole presentation. Alternately "a" and delete.
    bool a = true;
    report("keypress: tap, draw and present", usPer([&] {
             tapW(a ? 48 : 444, a ? 640 : 704);
             a = !a;
             w.draw(s, t);
             presentMono(s, frame.data(), kWidthBytes);
           }));
  }
  return 0;
}
