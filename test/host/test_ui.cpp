// Host tests for the organizer shell in src/ui/: the clock, the settings
// format, the drawing layer's output to the panel, and the App's screens and
// refresh choices. With a folder argument, also writes each screen in both
// render modes as PNG (ui-mono-*.png, ui-gray4-*.png), from the same
// presentation code the firmware uses.
//
// Build and run: scripts/host_test.sh [out-dir]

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
  test_keys_and_remapped_controls();
  test_render_modes();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
