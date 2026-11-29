// Host tests for the organizer shell in src/ui/: the clock, the settings
// format, the drawing layer's output to the panel, and the App's screens and
// refresh choices. With a folder argument, also writes each screen in both
// render modes as PNG (ui-mono-*.png, ui-gray4-*.png), from the same
// presentation code the firmware uses.
//
// Build and run: scripts/host_test.sh [out-dir]

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/probe/geometry.h"
#include "../../src/ui/app.h"
#include "../../src/ui/fonts.h"
#include "portrait_png.h"

using namespace ui;

namespace {

int failures = 0;
int checks = 0;
std::string outDir;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

constexpr int kWidthBytes = probe::kPanelW / 8;
constexpr size_t kFrameBytes = static_cast<size_t>(kWidthBytes) * probe::kPanelH;

uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  return c ^ 0xFFFFFFFFu;
}

std::vector<std::string> logLines;
void collect(const char* line) { logLines.push_back(line); }
bool logged(const char* needle) {
  for (const std::string& l : logLines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}

struct Screen {
  std::vector<uint8_t> px = std::vector<uint8_t>(static_cast<size_t>(kScreenW) * kScreenH);
  Surface surface(RenderMode m) { return Surface(px.data(), m); }
};

// Draws the app and, with an output folder, writes it as the device would
// show it in that mode.
void render(const App& app, uint32_t nowMs, RenderMode mode, const char* name, Screen& out) {
  Surface s = out.surface(mode);
  app.draw(s, nowMs);
  if (outDir.empty()) return;
  const std::string path = outDir + "/ui-" + renderModeName(mode) + "-" + name + ".png";
  bool ok;
  if (mode == RenderMode::Mono) {
    std::vector<uint8_t> frame(kFrameBytes);
    presentMono(s, frame.data(), kWidthBytes);
    probe::Canvas c(frame.data(), kWidthBytes);
    ok = probe_png::writePortraitPng(path, c);
  } else {
    std::vector<uint8_t> base(kFrameBytes), lsb(kFrameBytes), msb(kFrameBytes);
    presentGray(s, base.data(), lsb.data(), msb.data(), kWidthBytes);
    ok = probe_png::writeGrayPlanesPng(path, lsb.data(), msb.data(), kWidthBytes);
  }
  CHECK(ok);
  if (ok) std::printf("  wrote %s\n", path.c_str());
}

void renderBoth(const App& app, uint32_t nowMs, const char* name) {
  Screen sc;
  render(app, nowMs, RenderMode::Mono, name, sc);
  render(app, nowMs, RenderMode::Gray4, name, sc);
}

// A sheet larger than the screen, one byte of tone per pixel, written as an
// 8-bit gray PNG.
struct Sheet {
  int w, h;
  std::vector<uint8_t> px;
  Sheet(int w_, int h_) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_, kWhite) {}
  // Copies a w x h region of the screen at (sx, sy) to (dx, dy).
  void blit(const Surface& s, int sx, int sy, int bw, int bh, int dx, int dy) {
    for (int y = 0; y < bh; ++y)
      for (int x = 0; x < bw; ++x)
        if (dx + x < w && dy + y < h) px[static_cast<size_t>(dy + y) * w + dx + x] = s.at(sx + x, sy + y);
  }
  // As the panel would show it: Mono cuts at half, Gray4 takes the nearest level.
  bool write(const std::string& path, RenderMode mode) const {
    std::vector<uint8_t> raw;
    for (int y = 0; y < h; ++y) {
      raw.push_back(0);
      for (int x = 0; x < w; ++x) {
        const uint8_t t = px[static_cast<size_t>(y) * w + x];
        raw.push_back(mode == RenderMode::Mono ? (t >= 0x80 ? kWhite : kBlack) : quantize4(t));
      }
    }
    return probe_png::writeGrayPng(path, raw, w, h, 8);
  }
};

// --- Clock and settings -------------------------------------------------------

void test_clock() {
  CHECK(daysFromCivil(2000, 1, 1) == 0);
  CHECK(daysFromCivil(2000, 3, 1) == 60);  // 2000 is a leap year
  CHECK(daysFromCivil(2001, 1, 1) == 366);
  const DateTime d = fromSeconds(kDefaultClockSeconds);
  CHECK(d.year == 2026 && d.month == 11 && d.day == 29 && d.hour == 9 && d.minute == 41 && d.second == 0);
  // Every day of the supported range round-trips.
  for (int64_t day = 0; day < daysFromCivil(2100, 1, 1); ++day) {
    const DateTime t = fromSeconds(day * 86400 + 12345);
    CHECK(toSeconds(t) == day * 86400 + 12345);
    CHECK(t.day >= 1 && t.day <= daysInMonth(t.year, t.month));
  }
  CHECK(daysInMonth(2028, 2) == 29 && daysInMonth(2100, 2) == 28 && daysInMonth(2026, 2) == 28);
  CHECK(hour12(0) == 12 && hour12(12) == 12 && hour12(13) == 1 && hour12(9) == 9);
  char buf[16];
  formatTime({2026, 11, 29, 0, 5, 0}, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "12:05 am") == 0);
  formatTime({2026, 11, 29, 21, 41, 0}, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "9:41 pm") == 0);
  formatDate({2026, 11, 29, 0, 0, 0}, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "29 Nov 26") == 0);
}

void test_settings_format() {
  const Settings d = Settings::defaults();
  CHECK(d.autoOffMinutes == 2);
  CHECK(d.buttons[0] == ButtonAction::PageUp && d.buttons[1] == ButtonAction::PageDown);
  CHECK(d.buttons[2] == ButtonAction::Applications && d.buttons[3] == ButtonAction::MenuBar);

  Settings s = d;
  s.clockSeconds = toSeconds({2031, 2, 3, 23, 59, 0});
  s.autoOffMinutes = 0;
  s.buttons[2] = ButtonAction::PageDown;
  uint8_t bytes[kSettingsBytes];
  encodeSettings(s, bytes);
  Settings back = d;
  CHECK(decodeSettings(bytes, sizeof(bytes), back));
  CHECK(back == s);

  // Any single flipped bit is rejected, and the output is left alone.
  for (size_t i = 0; i < kSettingsBytes; ++i)
    for (int b = 0; b < 8; ++b) {
      uint8_t bad[kSettingsBytes];
      std::memcpy(bad, bytes, sizeof(bad));
      bad[i] ^= static_cast<uint8_t>(1u << b);
      Settings out = d;
      CHECK(!decodeSettings(bad, sizeof(bad), out));
      CHECK(out == d);
    }
  Settings out = d;
  CHECK(!decodeSettings(bytes, sizeof(bytes) - 1, out));
  CHECK(!decodeSettings(nullptr, 0, out));

  // The label style round-trips, and each choice out of range is rejected.
  CHECK(d.labels == LabelStyle::defaults());
  CHECK(d.labels.size == LabelSize::Px20 && d.labels.weight == LabelWeight::Medium);
  CHECK(d.labels.spacing == LabelSpacing::Normal && d.labels.rendering == LabelRendering::Standard);
  s.labels = {LabelSize::Px16, LabelWeight::Bold, LabelSpacing::Wide, LabelRendering::Hinted};
  encodeSettings(s, bytes);
  CHECK(bytes[4] == 2);
  back = d;
  CHECK(decodeSettings(bytes, sizeof(bytes), back));
  CHECK(back == s);
  for (int o = 0; o < kTextOptionCount; ++o) {
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, bytes, sizeof(bad));
    bad[kSettingsBytesV1 - 4 + o] = static_cast<uint8_t>(textOptionChoiceCount(static_cast<TextOption>(o)));
    const uint32_t c = crc32(bad, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out));
    CHECK(out == d);
  }

  // A v0.1 record (format 1, 22 bytes, no labels) still loads, with the
  // default labels.
  uint8_t v1[kSettingsBytesV1] = {'X', '4', 'O', 'S', 1};
  const uint64_t clock = static_cast<uint64_t>(toSeconds({2030, 5, 6, 7, 8, 0}));
  for (int b = 0; b < 8; ++b) v1[5 + b] = static_cast<uint8_t>(clock >> (8 * b));
  v1[13] = 5;
  v1[14] = 0, v1[15] = 1, v1[16] = 3, v1[17] = 1;
  const uint32_t c1 = crc32(v1, kSettingsBytesV1 - 4);
  for (int b = 0; b < 4; ++b) v1[kSettingsBytesV1 - 4 + b] = static_cast<uint8_t>(c1 >> (8 * b));
  out = s;
  CHECK(decodeSettings(v1, sizeof(v1), out));
  CHECK(out.clockSeconds == static_cast<int64_t>(clock) && out.autoOffMinutes == 5);
  CHECK(out.buttons[0] == ButtonAction::Applications && out.buttons[2] == ButtonAction::PageDown);
  CHECK(out.labels == LabelStyle::defaults());
  // A format 1 record of the new length, or format 2 of the old, is not taken.
  uint8_t mixed[kSettingsBytes];
  std::memcpy(mixed, bytes, sizeof(mixed));
  mixed[4] = 1;
  const uint32_t cm = crc32(mixed, kSettingsBytes - 4);
  for (int b = 0; b < 4; ++b) mixed[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cm >> (8 * b));
  CHECK(!decodeSettings(mixed, sizeof(mixed), out));
  v1[4] = 2;
  CHECK(!decodeSettings(v1, sizeof(v1), out));
}

// --- Drawing layer --------------------------------------------------------------

void test_present() {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  s.clear(kWhite);
  s.fill({0, 0, 1, 1}, kBlack);        // portrait top-left
  s.fill({479, 799, 1, 1}, 0x7F);      // just under half: black in Mono
  s.fill({100, 100, 1, 1}, 0x80);      // half: white in Mono
  std::vector<uint8_t> f(kFrameBytes);
  presentMono(s, f.data(), kWidthBytes);
  probe::Canvas c(f.data(), kWidthBytes);
  CHECK(c.isBlack(0, 0));
  CHECK(c.isBlack(479, 799));
  CHECK(!c.isBlack(100, 100));
  CHECK(!c.isBlack(1, 0));
  // Portrait (0, 0) is panel (0, 479): the last row's first byte, MSB.
  CHECK((f[479 * kWidthBytes] & 0x80) == 0);

  CHECK(quantize4(0x00) == kBlack && quantize4(0x2A) == kBlack && quantize4(0x2B) == kDark);
  CHECK(quantize4(0x7F) == kDark && quantize4(0x80) == kLight && quantize4(0xD4) == kLight);
  CHECK(quantize4(0xD5) == kWhite && quantize4(0xFF) == kWhite);

  Surface g = sc.surface(RenderMode::Gray4);
  g.clear(kWhite);
  g.fill({0, 0, 1, 1}, kBlack);
  g.fill({1, 0, 1, 1}, kDark);
  g.fill({2, 0, 1, 1}, kLight);
  std::vector<uint8_t> base(kFrameBytes), lsb(kFrameBytes), msb(kFrameBytes);
  presentGray(g, base.data(), lsb.data(), msb.data(), kWidthBytes);
  auto bit = [&](const std::vector<uint8_t>& p, int x, int y) {
    const probe::Point n = probe::portraitToPanel({x, y});
    return (p[n.y * kWidthBytes + n.x / 8] >> (7 - (n.x & 7))) & 1;
  };
  // (LSB, MSB): black (0,0), dark (1,0), light (0,1), white (1,1).
  CHECK(bit(lsb, 0, 0) == 0 && bit(msb, 0, 0) == 0);
  CHECK(bit(lsb, 1, 0) == 1 && bit(msb, 1, 0) == 0);
  CHECK(bit(lsb, 2, 0) == 0 && bit(msb, 2, 0) == 1);
  CHECK(bit(lsb, 3, 0) == 1 && bit(msb, 3, 0) == 1);
  // The 1-bit base is black where the tone is black or dark.
  CHECK(bit(base, 0, 0) == 0 && bit(base, 1, 0) == 0 && bit(base, 2, 0) == 1 && bit(base, 3, 0) == 1);
}

void test_text_and_fonts() {
  CHECK(Surface::textWidth(fonts::kBold30, "") == 0);
  CHECK(Surface::textWidth(fonts::kBold30, "9:41") > 50 && Surface::textWidth(fonts::kBold30, "9:41") < 80);
  // The ellipsis is a glyph of its own in the text fonts.
  CHECK(findGlyph(fonts::kMedium28, 0x2026) != nullptr);
  CHECK(Surface::textWidth(fonts::kMedium28, "…") > 0);
  // Line heights match Figma's "normal" for Inter (1.21 em).
  CHECK(fonts::kBold30.lineHeight == 36 && fonts::kMedium26.lineHeight == 31 && fonts::kSemiBold22.lineHeight == 27);
  // Unknown characters are skipped, not drawn.
  CHECK(Surface::textWidth(fonts::kBold23Digits, "2x9") == Surface::textWidth(fonts::kBold23Digits, "29"));
  // Tracking adds whole pixels between letters, not after the last.
  const int plain = Surface::textWidth(fonts::kMedium26, "Notes");
  CHECK(Surface::textWidth(fonts::kMedium26, "Notes", 1) == plain + 4);
  CHECK(Surface::textWidth(fonts::kMedium26, "N", 2) == Surface::textWidth(fonts::kMedium26, "N"));

  // The label fonts: the table is indexed like the settings, and every app
  // name is drawn from them with no character missing.
  constexpr int kPx[] = {16, 18, 20};
  for (int z = 0; z < 3; ++z)
    for (int w = 0; w < 3; ++w)
      for (int r = 0; r < 3; ++r) {
        const Font& f = *fonts::kLabelFonts[z][w][r];
        CHECK(f.size == kPx[z]);
        for (int a = 0; a < kAppCount; ++a)
          for (const char* c = appName(static_cast<AppId>(a)); *c; ++c) CHECK(findGlyph(f, *c) != nullptr);
        // Hinted glyphs are 1-bit: every pixel is fully on or off.
        if (r == static_cast<int>(LabelRendering::Hinted)) {
          bool binary = true;
          for (int g = 0; g < f.count; ++g) {
            const Glyph& gl = f.glyphs[g];
            for (int i = 0; i < (gl.w + 1) / 2 * gl.h; ++i) {
              const uint8_t b = f.bits[gl.offset + i];
              binary &= ((b >> 4) == 0 || (b >> 4) == 15) && ((b & 15) == 0 || (b & 15) == 15);
            }
          }
          CHECK(binary);
        }
      }
  const LabelStyle def = LabelStyle::defaults();
  CHECK(&labelFont(def) == &fonts::kLabel20MediumStandard && labelTracking(def) == 0);
  LabelStyle st = {LabelSize::Px16, LabelWeight::SemiBold, LabelSpacing::Wide, LabelRendering::Dark};
  CHECK(&labelFont(st) == &fonts::kLabel16SemiBoldDark && labelTracking(st) == 1);
  // Dark has Standard's glyph boxes and advances, with as much coverage or more.
  const Font& sd = fonts::kLabel16MediumStandard;
  const Font& dk = fonts::kLabel16MediumDark;
  CHECK(sd.count == dk.count);
  for (int g = 0; g < sd.count && g < dk.count; ++g) {
    const Glyph &a = sd.glyphs[g], &b = dk.glyphs[g];
    CHECK(a.codepoint == b.codepoint && a.w == b.w && a.h == b.h && a.advance == b.advance);
    for (int i = 0; i < (a.w + 1) / 2 * a.h; ++i) {
      const uint8_t x = sd.bits[a.offset + i], y = dk.bits[b.offset + i];
      CHECK((y >> 4) >= (x >> 4) && (y & 15) >= (x & 15));
    }
  }
}

// --- App ------------------------------------------------------------------------

struct Rig {
  uint32_t t = 1000;
  App app;
  Rig() : app(Settings::defaults(), 1000, collect) { logLines.clear(); }
  explicit Rig(const Settings& s) : app(s, 1000, collect) { logLines.clear(); }
  Refresh tap(int x, int y) { return app.tap(x, y, t += 1000); }
  Refresh key(Key k) { return app.key(k, t += 1000); }
  Refresh after() { return app.afterRefresh(t); }
  std::string where() const {
    char b[96];
    app.describe(b, sizeof(b));
    return b;
  }
  bool at(const char* prefix) const { return where().rfind(prefix, 0) == 0; }
};

// Centers of things on screen, from the design.
constexpr int kCell(int col) { return col * 114 + 57; }
constexpr int kRow(int row) { return 56 + row * 131 + 60; }
constexpr int kBarY = 760;
constexpr int kBarHome = 40, kBarMenu = 120, kBarKeyboard = 300, kBarUp = 375, kBarDown = 445;

void test_launcher_paging_and_open() {
  Rig r;
  CHECK(r.at("screen=launcher page=1/2 overlay=none"));
  renderBoth(r.app, r.t, "launcher-page1");

  // Up on page 1 does nothing and asks for no refresh.
  CHECK(r.tap(kBarUp, kBarY) == Refresh::None);
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=2/2"));
  renderBoth(r.app, r.t, "launcher-page2");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  // An empty cell on page 2 opens nothing.
  CHECK(r.tap(kCell(3), kRow(0)) == Refresh::None);
  CHECK(r.tap(kCell(0), kRow(2)) == Refresh::None);
  // The scroll arrows page too.
  CHECK(r.tap(466, 70) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/2"));

  // Tapping Memos: one fast refresh with the cell inverted, then the app.
  CHECK(r.tap(kCell(2), kRow(2)) == Refresh::Fast);
  CHECK(r.at("screen=launcher"));
  CHECK(logged("ui: press app=Memos"));
  renderBoth(r.app, r.t, "launcher-pressed-memos");
  CHECK(r.after() == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/2 overlay=none"));
  CHECK(r.after() == Refresh::None);
  renderBoth(r.app, r.t, "memos");

  // Home from an app: one fast refresh back to the launcher's page.
  CHECK(r.tap(kBarHome, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/2"));
  // Home on the launcher is a no-op.
  CHECK(r.tap(kBarHome, kBarY) == Refresh::None);

  // Every app opens. Those not built yet are placeholders.
  for (int i = 0; i < kAppCount; ++i) {
    Rig q;
    if (i >= 20) CHECK(q.tap(kBarDown, kBarY) == Refresh::Fast);
    const int cell = i % 20;
    CHECK(q.tap(kCell(cell % 4), kRow(cell / 4)) == Refresh::Fast);
    CHECK(q.after() == Refresh::Fast);
    const AppId id = static_cast<AppId>(i);
    if (id == AppId::Memos) {
      CHECK(q.at("screen=memos"));
    } else if (id == AppId::Prefs) {
      CHECK(q.at("screen=prefs:general"));
    } else {
      CHECK(q.at((std::string("screen=app:") + appName(id)).c_str()));
    }
    CHECK(q.key(Key::HomePad) == Refresh::Fast);
    CHECK(q.at("screen=launcher"));
  }

  Rig p;
  p.tap(kCell(0), kRow(0));
  p.after();
  renderBoth(p.app, p.t, "placeholder-calc");
}

void test_memos_list_and_menu() {
  Rig r;
  r.tap(kCell(2), kRow(2));
  r.after();
  // Rows are 62 px from y 64; the New button sits under them.
  CHECK(r.tap(200, 64 + 62 * 3 + 30) == Refresh::Fast);
  CHECK(logged("ui: memo tap index=4"));
  CHECK(r.at("screen=memos page=1/2 overlay=alert"));
  CHECK(r.tap(110, 660) == Refresh::Full);  // Done
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=memos page=2/2"));
  renderBoth(r.app, r.t, "memos-page2");
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast);

  // The Menu button opens the bar with the first menu; Record's items.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/2 overlay=menu"));
  CHECK(logged("ui: menu open title=Record"));
  renderBoth(r.app, r.t, "memos-menu-record");
  // Another title switches menus with a fast refresh.
  CHECK(r.tap(200, 26) == Refresh::Fast);
  CHECK(logged("ui: menu open title=Edit"));
  // A tap outside closes with a full refresh.
  CHECK(r.tap(240, 650) == Refresh::Full);
  CHECK(r.at("screen=memos page=1/2 overlay=none"));

  // An item not built yet opens the alert; closing the menu is still a full refresh.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.tap(100, 54 + 6 + 60 + 30) == Refresh::Full);  // Delete Memo…
  CHECK(logged("ui: menu item=\"Delete Memo…\""));
  CHECK(r.at("screen=memos page=1/2 overlay=alert"));
  renderBoth(r.app, r.t, "alert-delete-memo");
  // Dialogs are modal: page and keyboard taps do nothing.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::None);
  CHECK(r.tap(240, 100) == Refresh::None);
  // Home closes the dialog and goes to the launcher, with a full refresh.
  CHECK(r.tap(kBarHome, kBarY) == Refresh::Full);
  CHECK(r.at("screen=launcher page=1/2 overlay=none"));

  // The Menu button pressed again closes the bar.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  renderBoth(r.app, r.t, "launcher-menu-app");
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Full);
  // Tapping the title tab opens the bar too.
  CHECK(r.tap(30, 20) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/2 overlay=menu"));
  // Options > Preferences opens Preferences, with the full refresh.
  CHECK(r.tap(150, 26) == Refresh::Fast);
  CHECK(logged("ui: menu open title=Options"));
  CHECK(r.tap(180, 54 + 6 + 30) == Refresh::Full);
  CHECK(r.at("screen=prefs:general"));
}

void test_keyboard_box() {
  Rig r;
  r.tap(kCell(2), kRow(2));
  r.after();
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/2 overlay=alert"));
  CHECK(logged("ui: alert open title=\"Keyboard\""));
  renderBoth(r.app, r.t, "keyboard-box");
  CHECK(r.tap(110, 660) == Refresh::Full);
  CHECK(r.at("screen=memos page=1/2 overlay=none"));
}

void test_prefs_general() {
  Rig r;
  r.tap(kCell(0), kRow(3));  // Prefs
  r.after();
  CHECK(r.at("screen=prefs:general"));
  renderBoth(r.app, r.t, "prefs-general");

  // Set Time: minutes start selected; up, switch to hour, down, pm, OK.
  CHECK(r.tap(330, 112) == Refresh::Fast);
  CHECK(r.at("screen=prefs:general page=1/1 overlay=set_time"));
  renderBoth(r.app, r.t, "set-time");
  CHECK(r.tap(420, 400) == Refresh::Fast);  // up: 9:42
  CHECK(r.tap(90, 450) == Refresh::Fast);   // hour
  CHECK(r.tap(90, 450) == Refresh::None);   // already selected
  CHECK(r.tap(420, 480) == Refresh::Fast);  // down: 8:42
  CHECK(r.tap(205, 575) == Refresh::Fast);  // pm
  renderBoth(r.app, r.t, "set-time-edited");
  CHECK(r.tap(110, 660) == Refresh::Full);  // OK
  CHECK(logged("ui: set_time 8:42 pm"));
  CHECK(r.app.takeSettingsChanged());
  CHECK(!r.app.takeSettingsChanged());
  const DateTime t = r.app.now(r.t);
  CHECK(t.hour == 20 && t.minute == 42 && t.day == 29);
  // The clock runs on from the set time.
  CHECK(r.app.now(r.t + 60000).minute == 43);

  // Cancel leaves the clock alone.
  CHECK(r.tap(330, 112) == Refresh::Fast);
  r.tap(420, 400);
  CHECK(r.tap(276, 660) == Refresh::Full);
  CHECK(r.app.now(r.t).minute == 42);
  CHECK(!r.app.takeSettingsChanged());

  // 12 o'clock wraps within am/pm.
  CHECK(r.tap(330, 112) == Refresh::Fast);
  r.tap(90, 450);
  for (int i = 0; i < 4; ++i) r.tap(420, 400);  // 8 -> 12 pm
  renderBoth(r.app, r.t, "set-time-twelve");
  r.tap(110, 660);
  CHECK(r.app.now(r.t).hour == 12);

  // Set Date: day selected first; month up across a short month clamps the day.
  CHECK(r.tap(330, 194) == Refresh::Fast);
  CHECK(r.at("screen=prefs:general page=1/1 overlay=set_date"));
  renderBoth(r.app, r.t, "set-date");
  r.tap(420, 400);                          // day 30
  r.tap(420, 400);                          // day 1 (Nov has 30)
  CHECK(r.tap(180, 450) == Refresh::Fast);  // month
  r.tap(420, 480);                          // Oct
  CHECK(r.tap(300, 450) == Refresh::Fast);  // year
  r.tap(420, 400);                          // 2027
  CHECK(r.tap(110, 660) == Refresh::Full);
  CHECK(logged("ui: set_date 1 Oct 27"));
  const DateTime d = r.app.now(r.t);
  CHECK(d.year == 2027 && d.month == 10 && d.day == 1 && d.hour == 12);
  const DateTime stored = fromSeconds(r.app.settings().clockSeconds);
  CHECK(stored.year == 2027 && stored.month == 10 && stored.day == 1 && stored.hour == 12 && stored.minute == 42);

  // Auto-off popup, opening over its value; pick Never.
  r.app.takeSettingsChanged();
  CHECK(r.tap(320, 272) == Refresh::Fast);
  CHECK(r.at("screen=prefs:general page=1/1 overlay=popup"));
  renderBoth(r.app, r.t, "auto-off-popup");
  // The current choice (2 minutes, index 1) sits over the row: Never is 3 rows below.
  CHECK(r.tap(320, 272 + 15 + 60 * 3) == Refresh::Full);
  CHECK(r.app.settings().autoOffMinutes == 0);
  CHECK(r.app.takeSettingsChanged());
  // A tap outside a popup closes it and changes nothing.
  CHECK(r.tap(320, 272) == Refresh::Fast);
  CHECK(r.tap(40, 600) == Refresh::Full);
  CHECK(r.app.settings().autoOffMinutes == 0);
}

void test_prefs_buttons() {
  Rig r;
  r.tap(kCell(0), kRow(3));
  r.after();
  // The title picker switches panels.
  CHECK(r.tap(420, 26) == Refresh::Fast);
  CHECK(r.at("screen=prefs:general page=1/1 overlay=popup"));
  renderBoth(r.app, r.t, "prefs-panel-popup");
  CHECK(r.tap(400, 15 + 60 + 20) == Refresh::Full);
  CHECK(r.at("screen=prefs:buttons"));
  renderBoth(r.app, r.t, "prefs-buttons");

  // Left button: Page up -> Applications. The list would open with Page up
  // over the row, but that puts its top off the screen, so it stops at y 4:
  // Applications is the first row, from y 10.
  CHECK(r.tap(320, 108) == Refresh::Fast);
  renderBoth(r.app, r.t, "button-popup");
  CHECK(r.tap(320, 10 + 30) == Refresh::Full);
  CHECK(r.app.settings().buttons[0] == ButtonAction::Applications);
  CHECK(r.app.takeSettingsChanged());

  // The device control now does what was chosen.
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(r.at("screen=launcher"));
  CHECK(logged("ui: key left action=\"Applications\""));

  // Default restores the shipped buttons.
  r.tap(kCell(0), kRow(3));
  r.after();
  r.tap(420, 26);
  r.tap(400, 15 + 60 + 20);
  CHECK(r.tap(90, 676) == Refresh::Fast);
  CHECK(r.app.settings().buttons[0] == ButtonAction::PageUp);
  CHECK(r.app.takeSettingsChanged());
  CHECK(r.tap(90, 676) == Refresh::None);  // already default
}

void test_prefs_text() {
  Rig r;
  r.tap(kCell(0), kRow(3));
  r.after();
  // The title picker lists three panels; Text is the third.
  CHECK(r.tap(420, 26) == Refresh::Fast);
  CHECK(r.tap(400, 10 + 120 + 30) == Refresh::Full);
  CHECK(logged("ui: popup choose=\"Text\""));
  CHECK(r.at("screen=prefs:text page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "prefs-text");

  // Each row's popup opens with the current choice over the row. Row tops
  // are 96, 178, 260 and 342; a popup item is 60 px from 6 px below its box.
  // Label size: 20 px (index 2) -> 16 px (index 0).
  CHECK(r.tap(320, 108) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=text control=0"));
  renderBoth(r.app, r.t, "text-size-popup");
  // The list would start above the screen with 20 px over the row, so it
  // stops at y 4: 16 px is the first item, from y 10.
  CHECK(r.tap(320, 10 + 30) == Refresh::Full);
  CHECK(r.app.settings().labels.size == LabelSize::Px16);
  CHECK(r.app.takeSettingsChanged());
  // Weight: Medium (index 0) over the row at 178 -> SemiBold, one item down.
  CHECK(r.tap(320, 190) == Refresh::Fast);
  CHECK(r.tap(320, 190 + 60) == Refresh::Full);
  CHECK(r.app.settings().labels.weight == LabelWeight::SemiBold);
  CHECK(r.app.takeSettingsChanged());
  // Spacing: Normal -> Wide.
  CHECK(r.tap(320, 272) == Refresh::Fast);
  CHECK(r.tap(320, 272 + 60) == Refresh::Full);
  CHECK(r.app.settings().labels.spacing == LabelSpacing::Wide);
  // Rendering: Standard -> Hinted.
  CHECK(r.tap(320, 354) == Refresh::Fast);
  renderBoth(r.app, r.t, "text-rendering-popup");
  CHECK(r.tap(320, 354 + 60) == Refresh::Full);
  CHECK(logged("ui: popup choose=\"Hinted\""));
  const LabelStyle want = {LabelSize::Px16, LabelWeight::SemiBold, LabelSpacing::Wide, LabelRendering::Hinted};
  CHECK(r.app.settings().labels == want);
  CHECK(r.app.takeSettingsChanged());
  // Choosing the current value again changes nothing.
  CHECK(r.tap(320, 354) == Refresh::Fast);
  CHECK(r.tap(320, 354) == Refresh::Full);
  CHECK(!r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "prefs-text-edited");

  // The launcher draws its labels in the chosen style.
  CHECK(r.tap(kBarHome, kBarY) == Refresh::Fast);
  renderBoth(r.app, r.t, "launcher-labels-16-semibold-wide-hinted");
  Screen a, b;
  Surface sa = a.surface(RenderMode::Mono);
  r.app.draw(sa, r.t);
  Rig plain;
  Surface sb = b.surface(RenderMode::Mono);
  plain.app.draw(sb, plain.t);
  CHECK(a.px != b.px);

  // Default restores v0.1's labels; again, it changes nothing.
  r.tap(kCell(0), kRow(3));
  r.after();
  r.tap(420, 26);
  r.tap(400, 10 + 120 + 30);
  CHECK(r.tap(90, 676) == Refresh::Fast);
  CHECK(logged("ui: text default changed=1"));
  CHECK(r.app.settings().labels == LabelStyle::defaults());
  CHECK(r.app.takeSettingsChanged());
  CHECK(r.tap(90, 676) == Refresh::None);

  // The Panel menu switches panels too.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.tap(100, 54 + 6 + 30) == Refresh::Full);  // General
  CHECK(r.at("screen=prefs:general"));
  r.tap(kBarMenu, kBarY);
  CHECK(r.tap(100, 54 + 6 + 120 + 30) == Refresh::Full);  // Text
  CHECK(r.at("screen=prefs:text"));
}

// The launcher with each label style worth a whole screen, and one sheet of
// every combination the Text panel offers, as Mono and Gray4 show them.
void render_label_specimens() {
  if (outDir.empty()) return;
  struct Named {
    const char* name;
    LabelStyle style;
  };
  const Named screens[] = {
      {"16-medium-hinted", {LabelSize::Px16, LabelWeight::Medium, LabelSpacing::Normal, LabelRendering::Hinted}},
      {"16-semibold-hinted", {LabelSize::Px16, LabelWeight::SemiBold, LabelSpacing::Normal, LabelRendering::Hinted}},
      {"16-medium-dark", {LabelSize::Px16, LabelWeight::Medium, LabelSpacing::Normal, LabelRendering::Dark}},
      {"18-medium-hinted", {LabelSize::Px18, LabelWeight::Medium, LabelSpacing::Normal, LabelRendering::Hinted}},
      {"18-semibold-standard",
       {LabelSize::Px18, LabelWeight::SemiBold, LabelSpacing::Normal, LabelRendering::Standard}},
  };
  for (const Named& n : screens) {
    Settings s = Settings::defaults();
    s.labels = n.style;
    Rig r(s);
    renderBoth(r.app, r.t, (std::string("launcher-labels-") + n.name).c_str());
  }

  // Rows: each size, then each weight, then normal and wide spacing. Columns:
  // Standard, Hinted, Dark. Each cell holds two lines of app names.
  constexpr int kLabelW = 184, kColW = 230, kHeadH = 44, kPad = 8;
  constexpr const char* kLines[2] = {"Calendar Security", "World Clock Notes"};
  constexpr const char* kWeights[] = {"Medium", "SemiBold", "Bold"};
  constexpr const char* kRasters[] = {"Standard", "Hinted", "Dark"};
  constexpr int kPx[] = {16, 18, 20};
  std::vector<uint8_t> scratch(static_cast<size_t>(kScreenW) * kScreenH);
  Surface sc(scratch.data(), RenderMode::Gray4);  // tones only; the sheet applies each mode's cut
  auto rowHeight = [](int z, int w) { return 2 * fonts::kLabelFonts[z][w][0]->lineHeight + 2 * kPad; };
  int sheetH = kHeadH;
  for (int z = 0; z < 3; ++z)
    for (int w = 0; w < 3; ++w) sheetH += 2 * rowHeight(z, w) + (w == 0 ? 2 : 0);
  Sheet sheet(kLabelW + 3 * kColW, sheetH);
  for (int r = 0; r < 3; ++r) {
    sc.clear(kWhite);
    sc.text(fonts::kSemiBold22, 8, 10, kRasters[r], kBlack);
    sheet.blit(sc, 0, 0, kColW, kHeadH, kLabelW + r * kColW, 0);
  }
  int y = kHeadH;
  for (int z = 0; z < 3; ++z)
    for (int w = 0; w < 3; ++w) {
      if (w == 0) {  // a rule above each size
        auto row = sheet.px.begin() + static_cast<long>(y) * sheet.w;
        std::fill(row, row + 2L * sheet.w, kBlack);
        y += 2;
      }
      for (int sp = 0; sp < 2; ++sp) {
        const int lh = fonts::kLabelFonts[z][w][0]->lineHeight, rowH = rowHeight(z, w);
        sc.clear(kWhite);
        char label[32];
        std::snprintf(label, sizeof(label), "%d %s%s", kPx[z], kWeights[w], sp ? " wide" : "");
        sc.text(fonts::kRegular20, 8, kPad, label, kBlack);
        sheet.blit(sc, 0, 0, kLabelW, rowH, 0, y);
        for (int r = 0; r < 3; ++r) {
          sc.clear(kWhite);
          const Font& f = *fonts::kLabelFonts[z][w][r];
          for (int l = 0; l < 2; ++l) sc.text(f, 8, kPad + l * lh, kLines[l], kBlack, sp);
          sheet.blit(sc, 0, 0, kColW, rowH, kLabelW + r * kColW, y);
        }
        y += rowH;
      }
    }
  CHECK(y == sheetH);

  // The small sizes up close: three times the panel's pixels, normal spacing.
  constexpr int kZoom = 3, kZLabelW = 124, kZColW = 96, kZRowH = 32;
  Sheet near((kZLabelW + 3 * kZColW) * kZoom, (kHeadH / 2 + 4 * kZRowH) * kZoom);
  Sheet small(kZLabelW + 3 * kZColW, kHeadH / 2 + 4 * kZRowH);
  for (int r = 0; r < 3; ++r) {
    sc.clear(kWhite);
    sc.text(fonts::kRegular20, 4, 0, kRasters[r], kBlack);
    small.blit(sc, 0, 0, kZColW, kHeadH / 2, kZLabelW + r * kZColW, 0);
  }
  int row = 0;
  for (int z = 0; z < 2; ++z)
    for (int w = 0; w < 2; ++w, ++row) {
      const int top = kHeadH / 2 + row * kZRowH;
      sc.clear(kWhite);
      char label[32];
      std::snprintf(label, sizeof(label), "%d %s", kPx[z], kWeights[w]);
      sc.text(fonts::kRegular20, 4, 4, label, kBlack);
      small.blit(sc, 0, 0, kZLabelW, kZRowH, 0, top);
      for (int r = 0; r < 3; ++r) {
        sc.clear(kWhite);
        sc.text(*fonts::kLabelFonts[z][w][r], 4, 6, "Security", kBlack);
        small.blit(sc, 0, 0, kZColW, kZRowH, kZLabelW + r * kZColW, top);
      }
    }
  for (int yy = 0; yy < near.h; ++yy)
    for (int xx = 0; xx < near.w; ++xx)
      near.px[static_cast<size_t>(yy) * near.w + xx] = small.px[static_cast<size_t>(yy / kZoom) * small.w + xx / kZoom];

  for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
    for (const auto& [suffix, sh] : {std::pair<const char*, const Sheet*>{"", &sheet}, {"-zoom", &near}}) {
      const std::string path = outDir + "/ui-" + renderModeName(m) + "-label-specimen" + suffix + ".png";
      const bool ok = sh->write(path, m);
      CHECK(ok);
      if (ok) std::printf("  wrote %s\n", path.c_str());
    }
  }
}

void test_keys_and_remapped_controls() {
  Settings s = Settings::defaults();
  Rig r(s);
  // Right button pages down, Left pages up, on the launcher.
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=2/2"));
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/2"));
  // Home pad on the launcher: nothing to do.
  CHECK(r.key(Key::HomePad) == Refresh::None);
  // From a menu, the Home pad closes it and goes home with a full refresh.
  r.tap(kCell(2), kRow(2));
  r.after();
  r.tap(kBarMenu, kBarY);
  CHECK(r.key(Key::HomePad) == Refresh::Full);
  CHECK(r.at("screen=launcher page=1/2 overlay=none"));

  // A Home pad set to Menu bar opens the menu; the bar's Home button still goes home.
  s.buttons[static_cast<int>(Control::HomePad)] = ButtonAction::MenuBar;
  Rig m(s);
  m.tap(kCell(2), kRow(2));
  m.after();
  CHECK(m.key(Key::HomePad) == Refresh::Fast);
  CHECK(m.at("screen=memos page=1/2 overlay=menu"));
  CHECK(m.key(Key::HomePad) == Refresh::Full);
  CHECK(m.tap(kBarHome, kBarY) == Refresh::Fast);
  CHECK(m.at("screen=launcher"));
}

void test_render_modes() {
  // Mono has no gray: the New button's face is white and its shadow is one
  // hard pixel. Gray4 fills the face with the slight-gray checkerboard.
  Rig r;
  r.tap(kCell(2), kRow(2));
  r.after();
  Screen mono, gray;
  Surface ms = mono.surface(RenderMode::Mono);
  Surface gs = gray.surface(RenderMode::Gray4);
  r.app.draw(ms, r.t);
  r.app.draw(gs, r.t);
  int monoGray = 0;
  for (uint8_t v : mono.px) monoGray += v > 0x20 && v < 0xE0 && v != kLight;
  // Mono draws only edges with intermediate tones (anti-aliasing), no fills.
  CHECK(ms.at(40, 690) == kWhite);
  CHECK(gs.at(40, 690) == kLight || gs.at(40, 690) == kWhite);
  CHECK(gs.at(40, 690) != gs.at(41, 690));  // checkerboard
  // Hard shadow: one pixel right of the button's right edge, mid-height.
  CHECK(ms.at(16 + 130, 676) < 0x80);
  CHECK(ms.at(16 + 131, 676) >= 0x80);
  // Gray4's scroll track is light gray; Mono's is a dotted line.
  CHECK(gs.at(467, 600) == kLight);
  CHECK((ms.at(467, 600) == kBlack) != (ms.at(467, 601) == kBlack));
  // The bottom bar is solid black in both.
  CHECK(ms.at(5, 795) == kBlack && gs.at(5, 795) == kBlack);
  CHECK(monoGray < 20000);
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1) outDir = argv[1];
  test_clock();
  test_settings_format();
  test_present();
  test_text_and_fonts();
  test_launcher_paging_and_open();
  test_memos_list_and_menu();
  test_keyboard_box();
  test_prefs_general();
  test_prefs_buttons();
  test_prefs_text();
  render_label_specimens();
  test_keys_and_remapped_controls();
  test_render_modes();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
