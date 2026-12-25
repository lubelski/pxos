// Host tests for the organizer shell in src/ui/: the clock, the settings
// format, the drawing layer's output to the panel, and the App's screens and
// refresh choices. With a folder argument, also writes each screen in both
// render modes as PNG (ui-mono-*.png, ui-gray4-*.png), from the same
// presentation code the firmware uses.
//
// Build and run: scripts/host_test.sh [out-dir]

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <tuple>
#include <vector>

#include "../../src/probe/geometry.h"
#include "../../src/storage/card.h"
#include "../../src/store/card_copy.h"
#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/ui/app.h"
#include "../../src/ui/app_layout.h"
#include "../../src/ui/text_fit.h"
#include "../../src/ui/fonts.h"
#include "fake_card.h"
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

// The system font the tests run in: Classic, or the family named with
// --family (scripts/host_test.sh runs them in each). Every App a test
// builds from the defaults starts in it.
FontFamily testFamily = FontFamily::Classic;
Settings testDefaults() {
  Settings s = Settings::defaults();
  s.fontFamily = testFamily;
  return s;
}

// The sizes the screens that follow a font's line lay out for
// (line_layout.h): the tests' font's, or font `f`'s.
LineLayout lay(FontFamily f = testFamily) { return fonts::lineLayout(f); }
// The middle of a list's row (Memos', or Tasks' with no headings).
int listRowY(int row, FontFamily f = testFamily) {
  const LineLayout l = lay(f);
  return l.listTop() + row * l.rowH() + l.rowH() / 2;
}
// A memo's sizes, as the App's MemoType: its lines' pitch and first line,
// the text area's top (where taps count from), and a line's band.
struct MemoSizes {
  int pitch, lineTop, textTop, bandH;
};
MemoSizes memoSizes(FontFamily f = testFamily) {
  const LineLayout l = lay(f);
  return {l.pitch(), l.below(80), l.below(64), (l.ruleBelow() + 20) / 8 * 8};
}
// The middle of a memo's line on screen.
int memoLineY(int row, FontFamily f = testFamily) {
  const MemoSizes m = memoSizes(f);
  return m.textTop + row * m.pitch + m.pitch / 2;
}

// The lower-left buttons' top, on the action bar: 8 px above the area's
// foot or the keyboard's rule, each as tall as a button at the line; and
// the bar's 2 px rule, 8 px above them, where the content ends.
int buttonsTop(bool keyboard = false, int areaH = 720, const LineLayout& l = lay()) {
  return keyboard ? 456 - 8 - l.buttonKeyboardH() : areaH - 8 - l.buttonH();
}
int actionBarTop(bool keyboard = false, int areaH = 720, const LineLayout& l = lay()) {
  return buttonsTop(keyboard, areaH, l) - 8 - 2;
}
// The long placeholder memo's pages, read upright (or in an area
// `areaW` x `areaH`) in the tests' font: 3 at Classic's line.
int longMemoPages(int areaW = 480, int areaH = 720) {
  std::vector<TextLine> lines;
  wrapText(*fonts::family(testFamily).standard, seedMemoText(2), areaW - 44, lines);
  const int n = static_cast<int>(lines.size());
  const int rows = (actionBarTop(false, areaH) - memoSizes().textTop) / memoSizes().pitch;
  return n <= rows ? 1 : 1 + (n - rows + rows - 2) / (rows - 1);
}

// Where a test reading the long memo upright is: "screen=memo:3/9
// page=P/N…", N its pages in the tests' font.
std::string longAt(int page, const char* rest = "") {
  return "screen=memo:3/9 page=" + std::to_string(page) + "/" + std::to_string(longMemoPages()) + rest;
}

// The Memos list's rows a page, upright: 9 at Classic's line, 5 with the
// keyboard open; 13 and 7 at Compact's.
int memoListRows(bool keyboard = false) { return (actionBarTop(keyboard) - lay().listTop()) / lay().rowH(); }
// "screen=memos page=P/N" for a list of `count` memos showing the one at
// `index`.
std::string memosAt(int index, int count, bool keyboard = false) {
  const int rows = memoListRows(keyboard);
  return "screen=memos page=" + std::to_string(index / rows + 1) + "/" + std::to_string((count + rows - 1) / rows);
}
// A memo's rows with the keyboard open, upright: 6 at Classic's line, 9 at
// Compact's.
int memoEditRows() { return std::min(12, (actionBarTop(true) - memoSizes().textTop) / memoSizes().pitch); }

// The App a rig last tapped, keyed or began: the helpers that find what it
// shows (a popup's items, a menu's) ask it, as laid out for its font.
const App* gApp = nullptr;

// Taps the screen's lower-left button `i` (New, Details…; Done, Details…;
// Done, Default; Cancel) where the app lays it out for its font.
template <class Rig>
Refresh tapLowerLeft(Rig& r, int i) {
  const Point p = r.app.tapPoint(r.app.lowerLeftButtonAt(i));
  return r.tap(p.x, p.y);
}
// Taps the open dialog's or alert's command button `i` (OK or the action
// first), or its tapped row `i` (App::overlayRowAt()), where the app lays
// it out for its font.
template <class Rig>
Refresh tapButton(Rig& r, int i) {
  const Point p = r.app.tapPoint(r.app.overlayButtonAt(i));
  return r.tap(p.x, p.y);
}
template <class Rig>
Refresh tapRow(Rig& r, int i) {
  const Point p = r.app.tapPoint(r.app.overlayRowAt(i));
  return r.tap(p.x, p.y);
}
// The middle of item `item` in a popup of `n` items that opened with item
// `sel` over the row whose top is `rowTop`: it starts 21 px above the row
// less 60 px a row, kept 4 px from the top and 8 px above the device bar.
// The open popup's, when the last app tapped has one (as laid out for its
// font).
int kPopupItem(int rowTop, int sel, int item, int n) {
  if (gApp) {
    const Rect r = gApp->popupItemRect(item);
    if (r.h > 0) return gApp->screenPoint(r).y;
  }
  const int top = std::max(4, std::min(rowTop - 21 - 60 * sel, 720 - 8 - (12 + 60 * n)));
  return top + 6 + 60 * item + 30;
}
// The middle of the open popup's items across, as the last app tapped lays
// it out; 320 when none is open.
int kPopupX() {
  if (gApp) {
    const Rect r = gApp->popupItemRect(0);
    if (r.h > 0) return gApp->screenPoint(r).x;
  }
  return 320;
}
// Taps the open menu's item `k`, as laid out for the screen's font.
template <class Rig>
Refresh tapMenu(Rig& r, int k) {
  const Point p = r.app.tapPoint(r.app.menuItemRect(k));
  return r.tap(p.x, p.y);
}

// Opens Preferences' panel picker, held upright, and taps its item `k`.
template <class Rig>
Refresh pickPanel(Rig& r, int k) {
  CHECK(r.tap(420, 26) == Refresh::Fast);
  const Point p = r.app.tapPoint(r.app.popupItemRect(k));
  return r.tap(p.x, p.y);
}

// A place on a Preferences panel (or Restore's list): Classic's `y`, laid
// out for the tests' font's line, as App::prefsY().
int prefsY(int y) { return lay().below(y); }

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

// What the person whose device it is wrote or has, as these tests have it:
// memos, tasks, events and a category typed, and books' titles and authors.
// Any log line with one of them in it fails (docs/serial-log.md).
const char* const kOwnersWords[] = {
    "grocery",    "call the garage", "milk",        "water the plants", "watering",       "buy stamps",
    "call mum",   "coffee with",     "garden",      "lamp keeper",      "notes on tides", "a. placeholder",
    "b. example", "unabridged",      "examplesworth", "lamp-keeper",    "chapter one",    "the keeper climbed"};
std::vector<std::string> logLines;
void collect(const char* line) {
  logLines.push_back(line);
  std::string lower = line;
  for (char& c : lower) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  for (const char* words : kOwnersWords) {
    const bool kept = lower.find(words) == std::string::npos;
    CHECK(kept);
    if (!kept) std::fprintf(stderr, "  logged: %s\n", line);
  }
}
bool logged(const char* needle) {
  for (const std::string& l : logLines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}

// The record store in memory, as the App keeps memos in it. Its ids count
// 1, 2, 3, ... as the simulator's do, so the placeholders are 1 to 9 and the
// next memo is 10 (0000000a).
uint32_t nextTestId = 0;
uint32_t countingId() { return ++nextTestId; }
store::Env testEnv() {
  store::Env e;
  e.random = countingId;
  return e;
}
// The categories' collection draws no ids from the count, as the
// firmware's does not from the chip (src/main.cpp).
store::Env categoriesEnv() { return store::Env(); }
struct TestStore {
  store::MemoryFiles files;
  store::Collection memos;
  store::Collection tasks;
  store::Collection categories;
  store::Collection events;
  store::Collection cardStates;
  TestStore()
      : memos("memos", &files, testEnv()), tasks("tasks", &files, testEnv()),
        categories("categories", &files, categoriesEnv()), events("events", &files, testEnv()),
        cardStates(kCardStateCollection, &files, testEnv()) {
    nextTestId = 0;
  }
  // What a restart would read from flash.
  int stored(uint32_t id, std::string* body = nullptr) {
    store::Collection c("memos", &files);
    c.load();
    const int i = c.indexOf(id);
    if (i >= 0 && body) *body = c.at(i).body;
    return i >= 0 ? 1 : 0;
  }
  int count() {
    store::Collection c("memos", &files);
    c.load();
    return c.count();
  }
};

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
    ok = probe_png::writeHeldPng(path, frame.data(), kWidthBytes, s.orientation());
  } else {
    std::vector<uint8_t> base(kFrameBytes), lsb(kFrameBytes), msb(kFrameBytes);
    presentGray(s, base.data(), lsb.data(), msb.data(), kWidthBytes);
    ok = probe_png::writeHeldGrayPng(path, lsb.data(), msb.data(), kWidthBytes, s.orientation());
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
  // The same, each pixel a k x k block.
  void blitZoom(const Surface& s, int sx, int sy, int bw, int bh, int dx, int dy, int k) {
    for (int y = 0; y < bh * k; ++y)
      for (int x = 0; x < bw * k; ++x)
        if (dx + x < w && dy + y < h) px[static_cast<size_t>(dy + y) * w + dx + x] = s.at(sx + x / k, sy + y / k);
  }
  void fill(int x0, int y0, int bw, int bh, uint8_t tone) {
    for (int y = y0; y < y0 + bh && y < h; ++y)
      for (int x = x0; x < x0 + bw && x < w; ++x) px[static_cast<size_t>(y) * w + x] = tone;
  }
  bool writeTo(const std::string& name, RenderMode mode) const {
    if (outDir.empty()) return true;
    const std::string path = outDir + "/ui-" + renderModeName(mode) + "-" + name + ".png";
    const bool ok = write(path, mode);
    if (ok) std::printf("  wrote %s\n", path.c_str());
    return ok;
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

// A popup opened in the top right corner keeps the same gap to the top as
// to the side, upright and turned; one opened clear of the edges stays put.
void test_popup_corner_gap() {
  const char* items[] = {"All", "Unfiled", "Edit Categories\xE2\x80\xA6"};
  for (const Size area : {chrome::kUprightArea, chrome::kTurnedArea}) {
    const Rect box = chrome::popupRect(area.w, -20, items, 3, area);
    CHECK(box.y == 8 && area.w - box.right() == 8);
    const Rect free = chrome::popupRect(40, 100, items, 3, area);
    CHECK(free.x == 40 && free.y == 100);
  }
}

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
  formatTime({2026, 11, 29, 0, 5, 0}, TimeFormat::TwelveHour, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "12:05 am") == 0);
  formatTime({2026, 11, 29, 21, 41, 0}, TimeFormat::TwelveHour, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "9:41 pm") == 0);
  // The two clocks (Preferences > General): midnight, half past, noon, half
  // past, an afternoon and the last minute, whole, as digits alone, and as
  // an hour alone (Datebook's week).
  CHECK(std::strcmp(amPm(0), "am") == 0 && std::strcmp(amPm(11), "am") == 0 && std::strcmp(amPm(12), "pm") == 0 &&
        std::strcmp(amPm(23), "pm") == 0);
  CHECK(std::strcmp(timeFormatName(TimeFormat::TwelveHour), "12-hour") == 0 &&
        std::strcmp(timeFormatName(TimeFormat::TwentyFourHour), "24-hour") == 0);
  struct Want {
    int hour, minute;
    const char *twelve, *twelveShort, *twentyFour;
  };
  for (const Want& w : {Want{0, 0, "12:00 am", "12:00", "0:00"}, Want{0, 30, "12:30 am", "12:30", "0:30"},
                        Want{9, 5, "9:05 am", "9:05", "9:05"}, Want{12, 0, "12:00 pm", "12:00", "12:00"},
                        Want{12, 30, "12:30 pm", "12:30", "12:30"}, Want{13, 30, "1:30 pm", "1:30", "13:30"},
                        Want{23, 59, "11:59 pm", "11:59", "23:59"}}) {
    const DateTime t = {2026, 11, 29, w.hour, w.minute, 0};
    formatTime(t, TimeFormat::TwelveHour, buf, sizeof(buf));
    CHECK(std::strcmp(buf, w.twelve) == 0);
    formatTime(t, TimeFormat::TwentyFourHour, buf, sizeof(buf));
    CHECK(std::strcmp(buf, w.twentyFour) == 0);
    formatShortTime(t, TimeFormat::TwelveHour, buf, sizeof(buf));
    CHECK(std::strcmp(buf, w.twelveShort) == 0);
    formatShortTime(t, TimeFormat::TwentyFourHour, buf, sizeof(buf));
    CHECK(std::strcmp(buf, w.twentyFour) == 0);
  }
  for (const auto& [hour, twelve, twentyFour] :
       {std::tuple<int, const char*, const char*>{0, "12a", "0:00"}, {8, "8a", "8:00"}, {12, "12p", "12:00"},
        {20, "8p", "20:00"}}) {
    formatHour(hour, TimeFormat::TwelveHour, buf, sizeof(buf));
    CHECK(std::strcmp(buf, twelve) == 0);
    formatHour(hour, TimeFormat::TwentyFourHour, buf, sizeof(buf));
    CHECK(std::strcmp(buf, twentyFour) == 0);
  }
  formatDate({2026, 11, 29, 0, 0, 0}, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "29 Nov 26") == 0);
}

void test_settings_format() {
  const Settings d = Settings::defaults();
  CHECK(d.autoSleepMinutes == 2);
  // Side buttons Page up and Page down; slots Menu, Keyboard, Time, Up,
  // Down, and a sixth with Nothing, not shown; bottom button Home.
  using A = ButtonAction;
  const A wantButtons[kControlCount] = {A::Up,   A::Down, A::Menu,    A::Keyboard, A::Time,
                                        A::Up,   A::Down, A::Nothing, A::Home};
  for (int c = 0; c < kControlCount; ++c) CHECK(d.buttons[c] == wantButtons[c]);
  CHECK(d.barSlots == 5 && d.keyboardLayout == KeyboardLayout::Qwerty);
  CHECK(std::strcmp(controlLabel(Control::BarSlot6), "Bar slot 6:") == 0);
  CHECK(std::strcmp(buttonActionName(A::Scroll), "Scroll") == 0);
  CHECK(std::strcmp(controlActionName(Control::LeftButton, A::Up), "Page up") == 0);
  CHECK(std::strcmp(controlActionName(Control::RightButton, A::Down), "Page down") == 0);
  CHECK(std::strcmp(controlActionName(Control::BarSlot4, A::Up), "Up") == 0);
  CHECK(std::strcmp(controlLabel(Control::BarSlot3), "Bar slot 3:") == 0);
  CHECK(std::strcmp(controlLabel(Control::BottomButton), "Bottom button:") == 0);

  Settings s = d;
  s.clockSeconds = toSeconds({2031, 2, 3, 23, 59, 0});
  s.autoSleepMinutes = 0;
  setControlAction(s.buttons, kDefaultBarSlots, Control::BottomButton, ButtonAction::Down);
  s.buttons[0] = ButtonAction::Nothing;
  CHECK(kSettingsBytesV3 == 30 && kSettingsBytesV4 == 31 && kSettingsBytesV5 == 34 && kSettingsBytesV6 == 36);
  CHECK(kSettingsBytesV7 == 39 && kSettingsBytesV8 == 40 && kSettingsBytesV9 == 41 && kSettingsBytesV10 == 44);
  CHECK(kSettingsBytes == 52);
  CHECK(!d.showLowercase);  // Preferences > Keyboard: off by default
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

  // The label style (spacing) round-trips in the four bytes the Text
  // panel's options always took: size, weight and rendering written as
  // v0.1's 20 px, Medium and Standard, spacing in the third.
  constexpr size_t kLabelByte = 14 + kControlCount;
  CHECK(d.labels == LabelStyle::defaults() && d.labels.spacing == LabelSpacing::Normal);
  s.labels = {LabelSpacing::Wide};
  encodeSettings(s, bytes);
  CHECK(bytes[4] == 14);
  CHECK(bytes[kLabelByte] == 2 && bytes[kLabelByte + 1] == 0 && bytes[kLabelByte + 2] == 1 &&
        bytes[kLabelByte + 3] == 0);
  back = d;
  CHECK(decodeSettings(bytes, sizeof(bytes), back));
  CHECK(back == s);
  // A record from before the options went, with 16 px, Bold and Hinted,
  // loads: its spacing kept, the rest ignored.
  {
    uint8_t old[kSettingsBytes];
    std::memcpy(old, bytes, sizeof(old));
    old[kLabelByte] = 0, old[kLabelByte + 1] = 2, old[kLabelByte + 3] = 1;
    const uint32_t c = crc32(old, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) old[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    out = d;
    CHECK(decodeSettings(old, sizeof(old), out) && out == s);
  }
  // Each of the four out of the range it had is rejected, as before.
  for (const auto& [o, value] : {std::pair<size_t, uint8_t>{0, 3}, {1, 3}, {2, 2}, {3, 3}}) {
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, bytes, sizeof(bad));
    bad[kLabelByte + o] = value;
    const uint32_t c = crc32(bad, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out));
    CHECK(out == d);
  }

  // Show lowercase letters round-trips as the byte after the labels, then
  // the bar's slot count and the keyboard layout. Any value out of range is
  // rejected.
  constexpr size_t kLowercaseByte = 14 + kControlCount + kLabelStyleBytes;
  s.showLowercase = true;
  s.barSlots = 6;
  s.keyboardLayout = KeyboardLayout::Alphabetical;
  encodeSettings(s, bytes);
  CHECK(bytes[kLowercaseByte] == 1 && bytes[kLowercaseByte + 1] == 6 && bytes[kLowercaseByte + 2] == 1);
  back = d;
  CHECK(decodeSettings(bytes, sizeof(bytes), back));
  CHECK(back == s && back.showLowercase && back.barSlots == 6);
  CHECK(back.keyboardLayout == KeyboardLayout::Alphabetical);
  for (const auto& [at, value] : {std::pair<size_t, uint8_t>{kLowercaseByte, 2}, {kLowercaseByte + 1, 3},
                                  {kLowercaseByte + 1, 7}, {kLowercaseByte + 2, 2}}) {
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, bytes, sizeof(bad));
    bad[at] = value;
    const uint32_t c = crc32(bad, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out));
    CHECK(out == d);
  }
  // Format 7 takes Full refresh (8), Rotation (9) and Light (10) on any
  // control; a twelfth value is out of range. Its orientation and last
  // turned one come before the light's three bytes; Upright is never the
  // last turned.
  {
    Settings f = s;
    f.buttons[static_cast<int>(Control::RightButton)] = A::FullRefresh;
    f.buttons[static_cast<int>(Control::BarSlot6)] = A::Rotation;
    f.orientation = Orientation::RightEdgeDown;
    f.lastTurned = Orientation::RightEdgeDown;
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    CHECK(fb[4] == 14 && fb[14 + static_cast<int>(Control::RightButton)] == 8);
    CHECK(fb[14 + static_cast<int>(Control::BarSlot6)] == 9);
    CHECK(fb[kSettingsBytes - 22] == 2 && fb[kSettingsBytes - 21] == 2);
    back = d;
    CHECK(decodeSettings(fb, sizeof(fb), back));
    CHECK(back == f);
    for (const auto& [at, value] :
         {std::pair<size_t, uint8_t>{14 + static_cast<size_t>(Control::RightButton), kButtonActionCount},
          {kSettingsBytes - 22, 3}, {kSettingsBytes - 21, 3}, {kSettingsBytes - 21, 0}}) {
      uint8_t bad[kSettingsBytes];
      std::memcpy(bad, fb, sizeof(bad));
      bad[at] = value;
      const uint32_t c = crc32(bad, kSettingsBytes - 4);
      for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
      out = d;
      CHECK(!decodeSettings(bad, sizeof(bad), out));
      CHECK(out == d);
    }
  }
  // The light: on, brightness and warmth, the three bytes before the
  // system font's. Each out of range is rejected.
  {
    Settings f = s;
    f.lightOn = true;
    f.lightBrightness = 4;
    f.lightWarmth = 0;
    f.buttons[static_cast<int>(Control::BarSlot6)] = A::Light;
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    CHECK(fb[kSettingsBytes - 20] == 1 && fb[kSettingsBytes - 19] == 4 && fb[kSettingsBytes - 18] == 0);
    CHECK(fb[14 + static_cast<int>(Control::BarSlot6)] == 10);
    back = d;
    CHECK(decodeSettings(fb, sizeof(fb), back) && back == f);
    for (const auto& [at, value] :
         {std::pair<size_t, uint8_t>{kSettingsBytes - 20, 2}, {kSettingsBytes - 19, 5}, {kSettingsBytes - 18, 5}}) {
      uint8_t bad[kSettingsBytes];
      std::memcpy(bad, fb, sizeof(bad));
      bad[at] = value;
      const uint32_t c = crc32(bad, kSettingsBytes - 4);
      for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
      out = d;
      CHECK(!decodeSettings(bad, sizeof(bad), out));
      CHECK(out == d);
    }
    // Format 6 (36 bytes) is format 7 without the light: it loads with the
    // light off at the middle steps, and never held Light.
    f.buttons[static_cast<int>(Control::BarSlot6)] = A::Rotation;
    encodeSettings(f, fb);
    uint8_t v6[kSettingsBytesV6];
    std::memcpy(v6, fb, kSettingsBytesV6 - 4);
    v6[4] = 6;
    const uint32_t c = crc32(v6, kSettingsBytesV6 - 4);
    for (int b = 0; b < 4; ++b) v6[kSettingsBytesV6 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    back = d;
    CHECK(decodeSettings(v6, sizeof(v6), back));
    CHECK(!back.lightOn && back.lightBrightness == kDefaultLightStep && back.lightWarmth == kDefaultLightStep);
    CHECK(back.buttons[static_cast<int>(Control::BarSlot6)] == A::Rotation);
    v6[14] = static_cast<uint8_t>(A::Light);
    const uint32_t c2 = crc32(v6, kSettingsBytesV6 - 4);
    for (int b = 0; b < 4; ++b) v6[kSettingsBytesV6 - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(!decodeSettings(v6, sizeof(v6), back));
    // The settings file carries the light, and a restore takes it.
    const std::string text = settingsText(f);
    CHECK(text.find("light: On\nlight-brightness: 5\nlight-warmth: Coolest\n") != std::string::npos);
    Settings applied = d;
    CHECK(applySettingsText(text.data(), text.size(), applied));
    CHECK(applied.lightOn && applied.lightBrightness == 4 && applied.lightWarmth == 0);
  }
  // The system font: the byte before the border's four, Classic by default. A family past
  // the last is rejected. Format 7 (39 bytes) is format 8 without it, and
  // loads Classic, the only font it knew.
  {
    CHECK(d.fontFamily == FontFamily::Classic);
    Settings f = s;
    f.fontFamily = FontFamily::Thin;
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    CHECK(fb[kSettingsBytes - 17] == 1);
    back = d;
    CHECK(decodeSettings(fb, sizeof(fb), back) && back == f);
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, fb, sizeof(bad));
    bad[kSettingsBytes - 17] = kFontFamilyCount;
    const uint32_t cb = crc32(bad, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cb >> (8 * b));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out) && out == d);
    uint8_t v7[kSettingsBytesV7];
    std::memcpy(v7, fb, kSettingsBytesV7 - 4);
    v7[4] = 7;
    const uint32_t c = crc32(v7, kSettingsBytesV7 - 4);
    for (int b = 0; b < 4; ++b) v7[kSettingsBytesV7 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    back = d;
    back.fontFamily = FontFamily::Thin;
    CHECK(decodeSettings(v7, sizeof(v7), back));
    Settings want = f;
    want.fontFamily = FontFamily::Classic;
    CHECK(back == want);
    // A version 7 record of 45 bytes, or a version 11 one of 39, is refused.
    uint8_t v7long[kSettingsBytes];
    std::memcpy(v7long, fb, sizeof(v7long));
    v7long[4] = 7;
    const uint32_t c2 = crc32(v7long, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) v7long[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(!decodeSettings(v7long, sizeof(v7long), back));
    v7[4] = 11;
    const uint32_t c3 = crc32(v7, kSettingsBytesV7 - 4);
    for (int b = 0; b < 4; ++b) v7[kSettingsBytesV7 - 4 + b] = static_cast<uint8_t>(c3 >> (8 * b));
    CHECK(!decodeSettings(v7, sizeof(v7), back));
    CHECK(std::strcmp(fontFamilyName(FontFamily::Classic), "Classic") == 0);
    CHECK(std::strcmp(fontFamilyName(FontFamily::Thin), "Thin") == 0);
    CHECK(std::strcmp(fontFamilyName(FontFamily::Compact), "Compact") == 0);
    CHECK(std::strcmp(fontFamilyName(FontFamily::Block), "Block") == 0);
    // Block, the fourth font, is the byte 3; the bytes the first three
    // were stored as still load as them, so a record from before Block
    // loads unchanged.
    Settings bl = s;
    bl.fontFamily = FontFamily::Block;
    uint8_t bb[kSettingsBytes];
    encodeSettings(bl, bb);
    CHECK(bb[kSettingsBytes - 17] == 3);
    back = d;
    CHECK(decodeSettings(bb, sizeof(bb), back) && back == bl);
    for (uint8_t k = 0; k < 3; ++k) {
      Settings was = s;
      was.fontFamily = static_cast<FontFamily>(k);
      uint8_t wb[kSettingsBytes];
      encodeSettings(was, wb);
      CHECK(wb[kSettingsBytes - 17] == k);
      back = d;
      CHECK(decodeSettings(wb, sizeof(wb), back) && back == was);
    }
  }
  // The black border (Preferences > Display): the four bytes before
  // developer mode's, each
  // edge's width in pixels (top, bottom, left, right), off by default; a
  // width not offered is refused.
  {
    CHECK(d.border == Border::all(0) && !d.border.any());
    Settings f = s;
    f.border = {{8, 12, 4, 0}};
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    CHECK(kSettingsBytes == 52 && fb[4] == 14);
    CHECK(fb[kSettingsBytes - 16] == 8 && fb[kSettingsBytes - 15] == 12 && fb[kSettingsBytes - 14] == 4 &&
          fb[kSettingsBytes - 13] == 0);
    back = d;
    CHECK(decodeSettings(fb, sizeof(fb), back) && back == f && back.border.width(Edge::Bottom) == 12);
    for (const uint8_t w : {1, 2, 6, 16, 255}) {
      uint8_t bad[kSettingsBytes];
      std::memcpy(bad, fb, sizeof(bad));
      bad[kSettingsBytes - 14] = w;
      const uint32_t cb = crc32(bad, kSettingsBytes - 4);
      for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cb >> (8 * b));
      out = d;
      CHECK(!decodeSettings(bad, sizeof(bad), out) && out == d);
    }
    // Format 9 (41 bytes) had one switch in the last byte: on was an 8 px
    // frame on every edge, so it loads as 8 px on every edge, and off as
    // off. A value past 1 is refused, as format 9 refused it.
    for (const uint8_t on : {0, 1, 2}) {
      uint8_t v9[kSettingsBytesV9];
      std::memcpy(v9, fb, kSettingsBytesV9 - 5);
      v9[4] = 9;
      v9[kSettingsBytesV9 - 5] = on;
      const uint32_t c = crc32(v9, kSettingsBytesV9 - 4);
      for (int b = 0; b < 4; ++b) v9[kSettingsBytesV9 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
      back = d;
      back.border = {{4, 4, 4, 4}};
      Settings want = f;
      want.border = Border::all(on == 1 ? 8 : 0);
      if (on > 1) {
        CHECK(!decodeSettings(v9, sizeof(v9), back));
      } else {
        CHECK(decodeSettings(v9, sizeof(v9), back) && back == want);
      }
    }
    // Format 8 (40 bytes) is format 9 without the switch: off.
    uint8_t v8[kSettingsBytesV8];
    std::memcpy(v8, fb, kSettingsBytesV8 - 4);
    v8[4] = 8;
    const uint32_t c = crc32(v8, kSettingsBytesV8 - 4);
    for (int b = 0; b < 4; ++b) v8[kSettingsBytesV8 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    back = d;
    back.border = Border::all(8);
    CHECK(decodeSettings(v8, sizeof(v8), back));
    Settings want = f;
    want.border = Border::all(0);
    CHECK(back == want);
    // A version 9 record of 45 bytes, or a version 11 one of 41, is refused.
    uint8_t v9long[kSettingsBytes];
    std::memcpy(v9long, fb, sizeof(v9long));
    v9long[4] = 9;
    const uint32_t c2 = crc32(v9long, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) v9long[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(!decodeSettings(v9long, sizeof(v9long), back));
    uint8_t v11short[kSettingsBytesV9];
    std::memcpy(v11short, fb, kSettingsBytesV9 - 4);
    const uint32_t c3 = crc32(v11short, kSettingsBytesV9 - 4);
    for (int b = 0; b < 4; ++b) v11short[kSettingsBytesV9 - 4 + b] = static_cast<uint8_t>(c3 >> (8 * b));
    CHECK(!decodeSettings(v11short, sizeof(v11short), back));
    // The settings file carries each edge, and a restore takes them.
    const std::string text = settingsText(f);
    CHECK(text.find("black-border-top: 8 px\nblack-border-bottom: 12 px\nblack-border-left: 4 px\n"
                    "black-border-right: Off\n") != std::string::npos);
    CHECK(text.find("black-border:") == std::string::npos);
    CHECK(settingsText(d).find("black-border-top: Off\n") != std::string::npos);
    Settings applied = d;
    CHECK(applySettingsText(text.data(), text.size(), applied) && applied.border == f.border);
    // A width not offered leaves that edge as it was.
    const std::string odd = std::string(kSettingsFirstLine) + "\nblack-border-left: 6 px\nblack-border-top: 12 px\n";
    applied = f;
    CHECK(applySettingsText(odd.data(), odd.size(), applied) && (applied.border == Border{{12, 12, 4, 0}}));
    // A snapshot from before the edges had their own widths: On is 8 px on
    // every edge, Off is off.
    for (const bool on : {true, false}) {
      const std::string old = std::string(kSettingsFirstLine) + "\nblack-border: " + (on ? "On" : "Off") + "\n";
      applied = f;
      CHECK(applySettingsText(old.data(), old.size(), applied) && applied.border == Border::all(on ? 8 : 0));
    }
  }
  // Developer mode (Preferences > General, docs/developer-mode.md): the
  // last byte, off by default; a value past 1 is refused. Format 10 (44
  // bytes) is format 11 without it, and loads with it off. It is not in
  // the settings file, so a restore leaves it as it was.
  {
    CHECK(!d.developerMode);
    Settings f = s;
    f.developerMode = true;
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    CHECK(fb[4] == 14 && fb[kSettingsBytes - 12] == 1);
    back = d;
    CHECK(decodeSettings(fb, sizeof(fb), back) && back == f && back.developerMode);
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, fb, sizeof(bad));
    bad[kSettingsBytes - 12] = 2;
    const uint32_t cb = crc32(bad, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cb >> (8 * b));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out) && out == d);
    uint8_t v10[kSettingsBytesV10];
    std::memcpy(v10, fb, kSettingsBytesV10 - 4);
    v10[4] = 10;
    const uint32_t c = crc32(v10, kSettingsBytesV10 - 4);
    for (int b = 0; b < 4; ++b) v10[kSettingsBytesV10 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    back = d;
    back.developerMode = true;
    CHECK(decodeSettings(v10, sizeof(v10), back));
    Settings want = f;
    want.developerMode = false;
    CHECK(back == want);
    // A version 10 record of 45 bytes, or a version 11 one of 44, is refused.
    uint8_t v10long[kSettingsBytes];
    std::memcpy(v10long, fb, sizeof(v10long));
    v10long[4] = 10;
    const uint32_t c2 = crc32(v10long, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) v10long[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(!decodeSettings(v10long, sizeof(v10long), back));
    v10[4] = 11;
    const uint32_t c3 = crc32(v10, kSettingsBytesV10 - 4);
    for (int b = 0; b < 4; ++b) v10[kSettingsBytesV10 - 4 + b] = static_cast<uint8_t>(c3 >> (8 * b));
    CHECK(!decodeSettings(v10, sizeof(v10), back));
    const std::string text = settingsText(f);
    CHECK(text.find("developer") == std::string::npos);
    const std::string on = std::string(kSettingsFirstLine) + "\ndeveloper-mode: On\n";
    Settings applied = d;
    CHECK(applySettingsText(on.data(), on.size(), applied) && !applied.developerMode);
    applied = f;
    CHECK(applySettingsText(text.data(), text.size(), applied) && applied.developerMode);
  }
  // The clock (Preferences > General, docs/clock.md): the byte before the
  // appearance, 0 for the 12-hour clock (the default) and 1 for the 24-hour
  // one; a value past 1 is refused. Format 12 (50 bytes) is format 13 without it, and
  // loads with the 12-hour clock. The settings file names it in the
  // panel's words, and a restore takes it; one from before it leaves the
  // clock as it was.
  {
    CHECK(d.timeFormat == TimeFormat::TwelveHour);
    CHECK(kSettingsBytesV12 == 50 && kSettingsBytesV13 == 51);
    Settings f = s;
    f.timeFormat = TimeFormat::TwentyFourHour;
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    CHECK(fb[4] == 14 && fb[kSettingsBytes - 6] == 1);
    uint8_t sb[kSettingsBytes];
    encodeSettings(s, sb);
    CHECK(sb[kSettingsBytes - 6] == 0);
    back = d;
    CHECK(decodeSettings(fb, sizeof(fb), back) && back == f && back.timeFormat == TimeFormat::TwentyFourHour);
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, fb, sizeof(bad));
    bad[kSettingsBytes - 6] = 2;
    const uint32_t cb = crc32(bad, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cb >> (8 * b));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out) && out == d);
    uint8_t v12[kSettingsBytesV12];
    std::memcpy(v12, fb, kSettingsBytesV12 - 4);
    v12[4] = 12;
    const uint32_t c = crc32(v12, kSettingsBytesV12 - 4);
    for (int b = 0; b < 4; ++b) v12[kSettingsBytesV12 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    back = d;
    back.timeFormat = TimeFormat::TwentyFourHour;
    CHECK(decodeSettings(v12, sizeof(v12), back));
    Settings want = f;
    want.timeFormat = TimeFormat::TwelveHour;
    CHECK(back == want);
    // A version 12 record of 51 bytes, or a version 13 one of 50, is refused.
    uint8_t v12long[kSettingsBytes];
    std::memcpy(v12long, fb, sizeof(v12long));
    v12long[4] = 12;
    const uint32_t c2 = crc32(v12long, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) v12long[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(!decodeSettings(v12long, sizeof(v12long), back));
    v12[4] = 13;
    const uint32_t c3 = crc32(v12, kSettingsBytesV12 - 4);
    for (int b = 0; b < 4; ++b) v12[kSettingsBytesV12 - 4 + b] = static_cast<uint8_t>(c3 >> (8 * b));
    CHECK(!decodeSettings(v12, sizeof(v12), back));
    const std::string text = settingsText(f);
    CHECK(text.find("\ntime-format: 24-hour\n") != std::string::npos);
    CHECK(settingsText(d).find("\ntime-format: 12-hour\n") != std::string::npos);
    Settings applied = d;
    CHECK(applySettingsText(text.data(), text.size(), applied) && applied.timeFormat == TimeFormat::TwentyFourHour);
    const std::string twelve = std::string(kSettingsFirstLine) + "\ntime-format: 12-hour\n";
    CHECK(applySettingsText(twelve.data(), twelve.size(), applied) && applied.timeFormat == TimeFormat::TwelveHour);
    // Before it, and a word it does not know: left as it was.
    const std::string before = std::string(kSettingsFirstLine) + "\nlight: Off\n";
    const std::string odd = std::string(kSettingsFirstLine) + "\ntime-format: 13:00\n";
    applied = f;
    CHECK(applySettingsText(before.data(), before.size(), applied) && applied.timeFormat == TimeFormat::TwentyFourHour);
    CHECK(applySettingsText(odd.data(), odd.size(), applied) && applied.timeFormat == TimeFormat::TwentyFourHour);
  }
  // The appearance (Preferences > Display, docs/display.md): the last
  // byte, 0 for Light (the default) and 1 for Dark; a value past 1 is
  // refused. Format 13 (51 bytes) is format 14 without it, and loads Light.
  // The settings file names it in the panel's words, and a restore takes
  // it; one from before it leaves the appearance as it was.
  {
    CHECK(d.appearance == Appearance::Light);
    CHECK(kSettingsBytesV13 == 51 && kSettingsBytes == 52);
    Settings f = s;
    f.appearance = Appearance::Dark;
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    CHECK(fb[4] == 14 && fb[kSettingsBytes - 5] == 1);
    uint8_t sb[kSettingsBytes];
    encodeSettings(s, sb);
    CHECK(sb[kSettingsBytes - 5] == 0);
    back = d;
    CHECK(decodeSettings(fb, sizeof(fb), back) && back == f && back.appearance == Appearance::Dark);
    uint8_t bad[kSettingsBytes];
    std::memcpy(bad, fb, sizeof(bad));
    bad[kSettingsBytes - 5] = 2;
    const uint32_t cb = crc32(bad, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) bad[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cb >> (8 * b));
    out = d;
    CHECK(!decodeSettings(bad, sizeof(bad), out) && out == d);
    uint8_t v13[kSettingsBytesV13];
    std::memcpy(v13, fb, kSettingsBytesV13 - 4);
    v13[4] = 13;
    const uint32_t c = crc32(v13, kSettingsBytesV13 - 4);
    for (int b = 0; b < 4; ++b) v13[kSettingsBytesV13 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    back = d;
    back.appearance = Appearance::Dark;
    CHECK(decodeSettings(v13, sizeof(v13), back));
    Settings want = f;
    want.appearance = Appearance::Light;
    CHECK(back == want);
    // A version 13 record of 52 bytes, or a version 14 one of 51, is refused.
    uint8_t v13long[kSettingsBytes];
    std::memcpy(v13long, fb, sizeof(v13long));
    v13long[4] = 13;
    const uint32_t c2 = crc32(v13long, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) v13long[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(!decodeSettings(v13long, sizeof(v13long), back));
    v13[4] = 14;
    const uint32_t c3 = crc32(v13, kSettingsBytesV13 - 4);
    for (int b = 0; b < 4; ++b) v13[kSettingsBytesV13 - 4 + b] = static_cast<uint8_t>(c3 >> (8 * b));
    CHECK(!decodeSettings(v13, sizeof(v13), back));
    const std::string text = settingsText(f);
    CHECK(text.find("\nappearance: Dark\n") != std::string::npos);
    CHECK(settingsText(d).find("\nappearance: Light\n") != std::string::npos);
    Settings applied = d;
    CHECK(applySettingsText(text.data(), text.size(), applied) && applied.appearance == Appearance::Dark);
    const std::string light = std::string(kSettingsFirstLine) + "\nappearance: Light\n";
    CHECK(applySettingsText(light.data(), light.size(), applied) && applied.appearance == Appearance::Light);
    // Before it, and a word it does not know: left as it was.
    const std::string before = std::string(kSettingsFirstLine) + "\nlight: Off\n";
    const std::string odd = std::string(kSettingsFirstLine) + "\nappearance: Dim\n";
    applied = f;
    CHECK(applySettingsText(before.data(), before.size(), applied) && applied.appearance == Appearance::Dark);
    CHECK(applySettingsText(odd.data(), odd.size(), applied) && applied.appearance == Appearance::Dark);
  }
  // Format 5 (34 bytes) is format 6 without the last two bytes: it loads
  // upright, turning to Right edge up. It knew Full refresh, not Rotation.
  {
    Settings f = s;
    f.buttons[static_cast<int>(Control::RightButton)] = A::FullRefresh;
    uint8_t v5[kSettingsBytesV5];
    uint8_t fb[kSettingsBytes];
    encodeSettings(f, fb);
    std::memcpy(v5, fb, kSettingsBytesV5 - 4);
    v5[4] = 5;
    const uint32_t c = crc32(v5, kSettingsBytesV5 - 4);
    for (int b = 0; b < 4; ++b) v5[kSettingsBytesV5 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    back = d;
    CHECK(decodeSettings(v5, sizeof(v5), back));
    CHECK(back == f && back.orientation == Orientation::Upright && back.lastTurned == Orientation::RightEdgeUp);
    v5[14] = static_cast<uint8_t>(A::Rotation);
    const uint32_t c2 = crc32(v5, kSettingsBytesV5 - 4);
    for (int b = 0; b < 4; ++b) v5[kSettingsBytesV5 - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(!decodeSettings(v5, sizeof(v5), back));
  }
  // Format 4 (31 bytes) stored eight controls, without the sixth slot, and
  // ended with the lowercase byte; format 3 (v0.2, 30 bytes) is format 4
  // without it. Both load with five slots, slot 6 Nothing, and QWERTY.
  {
    const A v4Buttons[8] = {A::Down, A::Up, A::Home, A::Keyboard, A::Time, A::Up, A::Menu, A::Nothing};
    uint8_t v4[kSettingsBytesV4];
    std::memcpy(v4, bytes, 14);
    v4[4] = 4;
    for (int k = 0; k < 8; ++k) v4[14 + k] = static_cast<uint8_t>(v4Buttons[k]);
    std::memcpy(v4 + 22, bytes + 14 + kControlCount, kLabelStyleBytes);
    v4[26] = 1;
    const uint32_t c = crc32(v4, kSettingsBytesV4 - 4);
    for (int b = 0; b < 4; ++b) v4[kSettingsBytesV4 - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    out = d;
    CHECK(decodeSettings(v4, sizeof(v4), out));
    Settings want = s;
    want.barSlots = 5;
    want.keyboardLayout = KeyboardLayout::Qwerty;
    const A wantV4[kControlCount] = {A::Down, A::Up, A::Home, A::Keyboard, A::Time, A::Up, A::Menu, A::Nothing,
                                     A::Nothing};
    for (int k = 0; k < kControlCount; ++k) want.buttons[k] = wantV4[k];
    CHECK(out == want);
    // Format 4 knew seven actions: an eighth (Scroll) or a ninth (Full
    // refresh) is out of range there.
    v4[14] = static_cast<uint8_t>(A::FullRefresh);
    const uint32_t cf = crc32(v4, kSettingsBytesV4 - 4);
    for (int b = 0; b < 4; ++b) v4[kSettingsBytesV4 - 4 + b] = static_cast<uint8_t>(cf >> (8 * b));
    CHECK(!decodeSettings(v4, sizeof(v4), out));
    v4[14] = static_cast<uint8_t>(A::Scroll);
    const uint32_t cs = crc32(v4, kSettingsBytesV4 - 4);
    for (int b = 0; b < 4; ++b) v4[kSettingsBytesV4 - 4 + b] = static_cast<uint8_t>(cs >> (8 * b));
    CHECK(!decodeSettings(v4, sizeof(v4), out));
    v4[14] = static_cast<uint8_t>(A::Down);

    uint8_t v3[kSettingsBytesV3];
    std::memcpy(v3, v4, kSettingsBytesV3 - 4);
    v3[4] = 3;
    const uint32_t c3 = crc32(v3, kSettingsBytesV3 - 4);
    for (int b = 0; b < 4; ++b) v3[kSettingsBytesV3 - 4 + b] = static_cast<uint8_t>(c3 >> (8 * b));
    out = d;
    CHECK(decodeSettings(v3, sizeof(v3), out));
    want.showLowercase = false;
    CHECK(out == want);
    // A format 3 record of format 4's length is not taken, nor the reverse.
    v3[4] = 4;
    const uint32_t c4 = crc32(v3, kSettingsBytesV3 - 4);
    for (int b = 0; b < 4; ++b) v3[kSettingsBytesV3 - 4 + b] = static_cast<uint8_t>(c4 >> (8 * b));
    CHECK(!decodeSettings(v3, sizeof(v3), out));
  }
  s.showLowercase = false;
  s.barSlots = 5;
  s.keyboardLayout = KeyboardLayout::Qwerty;
  encodeSettings(s, bytes);

  // Controls may share an action: a record that repeats one loads as is.
  {
    uint8_t dup[kSettingsBytes];
    std::memcpy(dup, bytes, sizeof(dup));
    dup[14 + static_cast<int>(Control::BarSlot1)] = static_cast<uint8_t>(ButtonAction::Keyboard);  // slot 2's too
    dup[14 + static_cast<int>(Control::LeftButton)] = static_cast<uint8_t>(ButtonAction::Up);
    const uint32_t c = crc32(dup, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) dup[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
    out = d;
    CHECK(decodeSettings(dup, sizeof(dup), out));
    CHECK(out.buttons[2] == ButtonAction::Keyboard && out.buttons[3] == ButtonAction::Keyboard);
    // v0.2 could drop Home. A record with Home on no control loads with
    // Home on the bottom button.
    for (int k = 0; k < kControlCount; ++k)
      if (dup[14 + k] == static_cast<uint8_t>(ButtonAction::Home)) dup[14 + k] = static_cast<uint8_t>(ButtonAction::Nothing);
    const uint32_t c2 = crc32(dup, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) dup[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
    CHECK(decodeSettings(dup, sizeof(dup), out));
    CHECK(out.buttons[static_cast<int>(Control::BottomButton)] == ButtonAction::Home);
    CHECK(hasHome(out.buttons, kDefaultBarSlots));
    // Home only on slot 6, which five slots do not show, counts as none.
    dup[14 + static_cast<int>(Control::BarSlot6)] = static_cast<uint8_t>(ButtonAction::Home);
    const uint32_t c3 = crc32(dup, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) dup[kSettingsBytes - 4 + b] = static_cast<uint8_t>(c3 >> (8 * b));
    CHECK(decodeSettings(dup, sizeof(dup), out));
    CHECK(out.buttons[static_cast<int>(Control::BottomButton)] == ButtonAction::Home);
    CHECK(out.buttons[static_cast<int>(Control::BarSlot6)] == ButtonAction::Home);
  }

  // A v0.1 record (format 1, 22 bytes, no labels) still loads, with the
  // default labels. Its four controls were Left, Right, Home pad and Menu
  // button, in v0.1's actions: Applications, Menu bar, Page up, Page down.
  uint8_t v1[kSettingsBytesV1] = {'X', '4', 'O', 'S', 1};
  const uint64_t clock = static_cast<uint64_t>(toSeconds({2030, 5, 6, 7, 8, 0}));
  for (int b = 0; b < 8; ++b) v1[5 + b] = static_cast<uint8_t>(clock >> (8 * b));
  v1[13] = 5;
  v1[14] = 0, v1[15] = 1, v1[16] = 3, v1[17] = 1;  // Applications, Menu bar, Page down, Menu bar
  const uint32_t c1 = crc32(v1, kSettingsBytesV1 - 4);
  for (int b = 0; b < 4; ++b) v1[kSettingsBytesV1 - 4 + b] = static_cast<uint8_t>(c1 >> (8 * b));
  out = s;
  CHECK(decodeSettings(v1, sizeof(v1), out));
  CHECK(out.clockSeconds == static_cast<int64_t>(clock) && out.autoSleepMinutes == 5);
  // The side buttons keep theirs as Home and Menu. The Home pad's Page down
  // goes to the bottom button, swapped with bar slot 5, which takes Home.
  // The Menu button's is dropped.
  {
    const A want[kControlCount] = {A::Home, A::Menu, A::Menu, A::Keyboard, A::Time, A::Up, A::Home, A::Nothing, A::Down};
    for (int c = 0; c < kControlCount; ++c) CHECK(out.buttons[c] == want[c]);
  }
  CHECK(out.labels == LabelStyle::defaults());
  // v0.1's shipped buttons map onto v0.2's defaults exactly.
  v1[14] = 2, v1[15] = 3, v1[16] = 0, v1[17] = 1;  // Page up, Page down, Applications, Menu bar
  const uint32_t c1d = crc32(v1, kSettingsBytesV1 - 4);
  for (int b = 0; b < 4; ++b) v1[kSettingsBytesV1 - 4 + b] = static_cast<uint8_t>(c1d >> (8 * b));
  CHECK(decodeSettings(v1, sizeof(v1), out));
  for (int c = 0; c < kControlCount; ++c) CHECK(out.buttons[c] == d.buttons[c]);
  // An old action out of range is rejected.
  v1[16] = 4;
  const uint32_t c1b = crc32(v1, kSettingsBytesV1 - 4);
  for (int b = 0; b < 4; ++b) v1[kSettingsBytesV1 - 4 + b] = static_cast<uint8_t>(c1b >> (8 * b));
  out = d;
  CHECK(!decodeSettings(v1, sizeof(v1), out));
  CHECK(out == d);
  v1[16] = 0;

  // A format 2 record (the Text panel, 26 bytes) loads with its labels and
  // its buttons mapped the same way.
  uint8_t v2[kSettingsBytesV2] = {'X', '4', 'O', 'S', 2};
  std::memcpy(v2 + 5, v1 + 5, 9);
  v2[14] = 3, v2[15] = 2, v2[16] = 2, v2[17] = 0;  // Page down, Page up, Page up, Applications
  v2[18] = 0, v2[19] = 2, v2[20] = 1, v2[21] = 2;  // 16 px, Bold, Wide, Dark
  const uint32_t c2 = crc32(v2, kSettingsBytesV2 - 4);
  for (int b = 0; b < 4; ++b) v2[kSettingsBytesV2 - 4 + b] = static_cast<uint8_t>(c2 >> (8 * b));
  out = d;
  CHECK(decodeSettings(v2, sizeof(v2), out));
  {
    const A want[kControlCount] = {A::Down, A::Up, A::Menu, A::Keyboard, A::Time, A::Home, A::Down, A::Nothing, A::Up};
    for (int c = 0; c < kControlCount; ++c) CHECK(out.buttons[c] == want[c]);
  }
  const LabelStyle v2Labels = {LabelSpacing::Wide};  // 16 px, Bold and Dark are gone
  CHECK(out.labels == v2Labels);

  // A format's version with another format's length is not taken.
  uint8_t mixed[kSettingsBytes];
  std::memcpy(mixed, bytes, sizeof(mixed));
  for (uint8_t version : {1, 2, 3}) {
    mixed[4] = version;
    const uint32_t cm = crc32(mixed, kSettingsBytes - 4);
    for (int b = 0; b < 4; ++b) mixed[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cm >> (8 * b));
    CHECK(!decodeSettings(mixed, sizeof(mixed), out));
  }
  v1[4] = 2;
  CHECK(!decodeSettings(v1, sizeof(v1), out));
  v2[4] = 3;
  CHECK(!decodeSettings(v2, sizeof(v2), out));

  // Auto-sleep: 10 minutes is a choice. 3 minutes was an Auto-off choice
  // before auto-sleep and loads as 5; 4 never was one.
  {
    char name[16];
    formatAutoSleep(10, name, sizeof(name));
    CHECK(std::strcmp(name, "10 minutes") == 0);
    formatAutoSleep(1, name, sizeof(name));
    CHECK(std::strcmp(name, "1 minute") == 0);
    formatAutoSleep(0, name, sizeof(name));
    CHECK(std::strcmp(name, "Never") == 0);
    for (const int stored : {10, 3, 4}) {
      Settings sl = d;
      uint8_t rec[kSettingsBytes];
      encodeSettings(sl, rec);
      rec[13] = static_cast<uint8_t>(stored);
      const uint32_t cs = crc32(rec, kSettingsBytes - 4);
      for (int b = 0; b < 4; ++b) rec[kSettingsBytes - 4 + b] = static_cast<uint8_t>(cs >> (8 * b));
      out = d;
      const bool ok = decodeSettings(rec, sizeof(rec), out);
      CHECK(ok == (stored != 4));
      if (stored == 10) CHECK(out.autoSleepMinutes == 10);
      if (stored == 3) CHECK(out.autoSleepMinutes == 5);
    }
  }
}

// Any control takes any action, duplicates included; Home stays on at
// least one control (owner's direction, 2026-11-29).
void test_home_rule() {
  using A = ButtonAction;
  using R = SetResult;
  ButtonAction b[kAllControlCount];
  Settings::defaultButtons(b);
  // Choosing what a control already has changes nothing.
  CHECK(setControlAction(b, kDefaultBarSlots, Control::BarSlot3, A::Time) == R::Unchanged);
  // Slot 3 to Up: slot 4 keeps its Up. Two controls may share an action.
  CHECK(setControlAction(b, kDefaultBarSlots, Control::BarSlot3, A::Up) == R::Changed);
  CHECK(b[4] == A::Up && b[5] == A::Up);
  // The bottom button has the only Home. Giving it Down is never refused
  // (owner, 2026-12-07): Home moves to bar slot 1 (homeTarget()).
  {
    ButtonAction c[kAllControlCount];
    std::copy(b, b + kAllControlCount, c);
    CHECK(setControlAction(c, kDefaultBarSlots, Control::BottomButton, A::Down) == R::HomeGiven);
    CHECK(c[static_cast<int>(Control::BottomButton)] == A::Down && c[static_cast<int>(Control::BarSlot1)] == A::Home);
    CHECK(homeTarget(Control::BottomButton, BarLayout::Navigator) == Control::NavSlot1);
    CHECK(homeTarget(Control::BarSlot3, BarLayout::Slots) == Control::BottomButton);
  }
  // With Home on slot 5 too, the bottom button takes Down and Home stays put.
  CHECK(setControlAction(b, kDefaultBarSlots, Control::BarSlot5, A::Home) == R::Changed);
  CHECK(setControlAction(b, kDefaultBarSlots, Control::BottomButton, A::Down) == R::Changed);
  {
    const A want[kControlCount] = {A::Up, A::Down, A::Menu, A::Keyboard, A::Up, A::Up, A::Home, A::Nothing, A::Down};
    for (int c = 0; c < kControlCount; ++c) CHECK(b[c] == want[c]);
  }
  // Now slot 5 has the only Home: giving it Menu moves Home to the bottom
  // button.
  {
    ButtonAction c[kAllControlCount];
    std::copy(b, b + kAllControlCount, c);
    CHECK(setControlAction(c, kDefaultBarSlots, Control::BarSlot5, A::Menu) == R::HomeGiven);
    CHECK(c[static_cast<int>(Control::BottomButton)] == A::Home);
  }
  // A side button counts as a control that holds Home.
  CHECK(setControlAction(b, kDefaultBarSlots, Control::LeftButton, A::Home) == R::Changed);
  CHECK(setControlAction(b, kDefaultBarSlots, Control::BarSlot5, A::Menu) == R::Changed);
  {
    ButtonAction c[kAllControlCount];
    std::copy(b, b + kAllControlCount, c);
    CHECK(setControlAction(c, kDefaultBarSlots, Control::LeftButton, A::Nothing) == R::HomeGiven);
    CHECK(c[static_cast<int>(Control::BottomButton)] == A::Home);
  }
  // Nothing may repeat.
  CHECK(setControlAction(b, kDefaultBarSlots, Control::BarSlot1, A::Nothing) == R::Changed);
  CHECK(setControlAction(b, kDefaultBarSlots, Control::BarSlot2, A::Nothing) == R::Changed);
  CHECK(b[2] == A::Nothing && b[3] == A::Nothing);
  // Whatever is chosen, some control keeps Home.
  for (int step = 0; step < 2000; ++step) {
    const auto c = static_cast<Control>((step * 7) % kControlCount);
    setControlAction(b, kDefaultBarSlots, c, static_cast<A>((step * 5 + step / 7) % kButtonActionCount));
    CHECK(hasHome(b, kDefaultBarSlots));
  }
}

// The bar shows 4, 5 or 6 slots. Fewer hide the last slots' actions and
// keep them; a hidden slot's Home does not count, so a count that would
// hide the only Home moves Home to the bottom button, as taking Home off
// the last shown control does while a hidden slot has one.
void test_bar_slots_rule() {
  using A = ButtonAction;
  using R = SetResult;
  Settings s = testDefaults();
  CHECK(controlShown(Control::BarSlot5, 5) && !controlShown(Control::BarSlot6, 5));
  CHECK(!controlShown(Control::BarSlot5, 4) && controlShown(Control::BarSlot6, 6));
  CHECK(controlShown(Control::LeftButton, 4) && controlShown(Control::BottomButton, 4));
  CHECK(setBarSlots(s, 5) == R::Unchanged);
  CHECK(setBarSlots(s, 3) == R::Unchanged && setBarSlots(s, 7) == R::Unchanged);
  // Down to 4: slot 5 keeps its Down, hidden; back to 5 brings it back.
  CHECK(setBarSlots(s, 4) == R::Changed && s.barSlots == 4);
  CHECK(s.buttons[static_cast<int>(Control::BarSlot5)] == A::Down);
  CHECK(setBarSlots(s, 6) == R::Changed && s.barSlots == 6);
  CHECK(s.buttons[static_cast<int>(Control::BarSlot5)] == A::Down);
  CHECK(s.buttons[static_cast<int>(Control::BarSlot6)] == A::Nothing);
  // Home on slot 6 only: 5 slots would hide it, so the bottom button takes
  // Home and the change is made, never refused (owner, 2026-12-07). Slot 6
  // keeps its Home, hidden.
  CHECK(setControlAction(s.buttons, 6, Control::BarSlot6, A::Home) == R::Changed);
  CHECK(setControlAction(s.buttons, 6, Control::BottomButton, A::Down) == R::Changed);
  {
    Settings six = s;
    CHECK(setControlAction(six.buttons, 6, Control::BarSlot6, A::Menu) == R::HomeGiven);
    CHECK(six.buttons[static_cast<int>(Control::BottomButton)] == A::Home);
  }
  {
    Settings five = s;
    CHECK(setBarSlots(five, 5) == R::HomeGiven && five.barSlots == 5);
    CHECK(five.buttons[static_cast<int>(Control::BottomButton)] == A::Home);
    CHECK(five.buttons[static_cast<int>(Control::BarSlot6)] == A::Home);
    CHECK(setBarSlots(five, 6) == R::Changed);  // nothing more to give
  }
  // Home on slot 1 too: down to 4 is allowed, and slot 6 keeps its Home,
  // which no longer counts: slot 1 cannot give up its own.
  CHECK(setControlAction(s.buttons, 6, Control::BarSlot1, A::Home) == R::Changed);
  CHECK(setBarSlots(s, 4) == R::Changed);
  CHECK(s.buttons[static_cast<int>(Control::BarSlot6)] == A::Home);
  CHECK(hasHome(s.buttons, 4) && hasHome(s.buttons, 6));
  s.buttons[static_cast<int>(Control::BarSlot1)] = A::Menu;
  CHECK(!hasHome(s.buttons, 4) && hasHome(s.buttons, 6));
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
  // Presenting a rectangle changes only its whole bytes: portrait rows 8 to
  // 15 here, for a rectangle from row 10.
  std::vector<uint8_t> part(f);
  s.fill({0, 0, kScreenW, 40}, kBlack);
  presentMono(s, part.data(), kWidthBytes, {0, 10, kScreenW, 3});
  probe::Canvas pc(part.data(), kWidthBytes);
  CHECK(!pc.isBlack(5, 7) && pc.isBlack(5, 8) && pc.isBlack(5, 15) && !pc.isBlack(5, 16));
  CHECK(pc.isBlack(479, 799) && pc.isBlack(0, 0));  // outside: as before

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

// --- App ------------------------------------------------------------------------

struct TestStorage;
// The battery every Rig starts with: the simulator's default gauge, whose
// icon is the design's three quarters.
constexpr int kRigBattery = 87;

struct Rig {
  uint32_t t = 1000;
  App app;
  Rig() : app(testDefaults(), 1000, collect) { begin(); }
  explicit Rig(const Settings& s) : app(s, 1000, collect) { begin(); }
  explicit Rig(TestStore* store)
      : app(testDefaults(), 1000, collect, "sim", &store->memos, nullptr, nullptr, &store->tasks,
            &store->categories, &store->events, &store->cardStates) {
    begin();
  }
  Rig(TestStore* store, Storage* storage)
      : app(testDefaults(), 1000, collect, "sim", store ? &store->memos : nullptr, storage, nullptr,
            store ? &store->tasks : nullptr, store ? &store->categories : nullptr,
            store ? &store->events : nullptr, store ? &store->cardStates : nullptr) {
    begin();
  }
  Rig(const Settings& s, TestStore* store, Storage* storage)
      : app(s, 1000, collect, "sim", store ? &store->memos : nullptr, storage, nullptr,
            store ? &store->tasks : nullptr, store ? &store->categories : nullptr,
            store ? &store->events : nullptr, store ? &store->cardStates : nullptr) {
    begin();
  }
  void begin() {
    app.setBattery(kRigBattery, false);
    logLines.clear();
    gApp = &app;
  }
  Refresh tap(int x, int y) {
    gApp = &app;
    const Refresh r = app.tap(x, y, t += 1000);
    // Near the right edge of a list, a tap is one once it lifts.
    return app.scrollTouch() ? moreRefresh(r, app.release(x, y, 80, t)) : r;
  }
  // The card's worker and the backups run on, and the App follows them.
  Refresh pump(TestStorage& st);
  Refresh key(Key k) {
    gApp = &app;
    return app.key(k, t += 1000);
  }
  Refresh after() { return app.afterRefresh(t); }
  std::string where() const {
    char b[160];
    app.describe(b, sizeof(b));
    return b;
  }
  bool at(const char* prefix) const { return where().rfind(prefix, 0) == 0; }
  // A tap on a panel's name on Preferences' index, upright with the
  // keyboard closed (indexName()).
  Refresh panel(const char* name);
};

// A launcher of 23 apps, as it was before the placeholder apps went
// (2026-12-01): the six there are where they were, and 17 more names, each
// opening Clock. For paging and the keyboard's jump, which six apps on one
// page no longer show.
const std::vector<LauncherApp>& longLauncher() {
  static const std::vector<LauncherApp> apps = [] {
    const char* const names[] = {"Calc",     "Calendar", "Card Game", "Clock",   "Contacts", "Converter",
                                 "Expense",  "Files",    "Journal",   "Mail",    "Memos",    "Notes",
                                 "Prefs",    "Puzzle",   "Reader",    "Security", "Sketch",  "Sync",
                                 "Tasks",    "Timer",    "Units",     "Weather", "World Clock"};
    static std::vector<std::string> keys;
    keys.reserve(32);
    std::vector<LauncherApp> v;
    for (const char* n : names) {
      AppId id = AppId::Clock;
      for (AppId a : kApps)
        if (std::strcmp(appName(a), n) == 0) id = a;
      std::string k;
      for (const char* c = n; *c; ++c)
        if (*c != ' ') k.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(*c))));
      keys.push_back(k);
      v.push_back({id, n, keys.back().c_str(), id == AppId::Prefs ? "Preferences" : n});
    }
    return v;
  }();
  return apps;
}

// The middle of panel `name` on Preferences' index (prefs_index.h) in an
// area `areaW` wide whose window ends at `bottom`, `cols` names to a line:
// by default upright with the keyboard closed. In the area's coordinates.
Point indexName(const char* name, int areaW = 480, int cols = 2, int bottom = 720,
                const PrefsCatalog& c = organizerPrefsCatalog()) {
  const PrefsIndexLayout l = layoutPrefsIndex(c, areaW, cols, lay().titleH(), bottom, lay());
  for (int i = 0; i < static_cast<int>(l.lines.size()); ++i)
    for (int k = 0; k < l.lines[static_cast<size_t>(i)].count; ++k) {
      const int e = l.order[static_cast<size_t>(l.lines[static_cast<size_t>(i)].first + k)];
      if (std::strcmp(c.entries[e].name, name) != 0) continue;
      const Rect r = l.nameRect(i, k);
      return {r.x + 40, r.y + r.h / 2};
    }
  CHECK(false);
  return {0, 0};
}

Refresh Rig::panel(const char* name) {
  const Point p = indexName(name);
  return tap(p.x, p.y);
}

// Centers of things on screen, from the design.
constexpr int kCell(int col) { return col * 114 + 57; }
constexpr int kRow(int row) { return 56 + row * 131 + 60; }
// The middle of an app's cell on the launcher with every app showing,
// upright, and turned as the screen is held.
constexpr int appPlace(AppId id) {
  int i = 0;
  while (kApps[i] != id) ++i;
  return i;
}
constexpr int kAppX(AppId id) { return kCell(appPlace(id) % 4); }
constexpr int kAppY(AppId id) { return kRow(appPlace(id) / 4); }
constexpr int kTurnedAppX(AppId id) { return appPlace(id) % 6 * 115 + 57; }
constexpr int kTurnedAppY(AppId id) { return kRow(appPlace(id) / 6); }
// The device bar's five slots by default: Menu, Keyboard, Time, Up, Down.
constexpr int kBarY = 760;
// The scroll bar's down arrow, above the device bar.
constexpr int kScrollDownX = 466, kScrollDownY = 706;
// Preferences' form, as App::formTop() lays it out for the tests' font: a
// picker's row stacked, its label on its own line and its box under it; a
// value's or a toggle's row one line. kFormRowGap is the room after a
// stacked row's box, kFormLineH a one-line row's height (app.cpp's).
constexpr int kFormRowGap = 22, kFormLineH = 60;
int formLabelH() { return fonts::kBold.lineHeight + lay().px(4); }
int formPitch() { return formLabelH() + lay().tapH(56) + lay().px(kFormRowGap); }
int formValueH() { return lay().tapH(kFormLineH); }
int formBlockTop(int stacked = 0, int values = 0) {
  return lay().titleH() + lay().px(16) + stacked * formPitch() + values * formValueH();
}
int formBoxTop(int blockTop) { return blockTop + formLabelH() + lay().px(12) + lay().tapPad(56); }
int formTop(int row) { return formBoxTop(formBlockTop(row)); }
// A toggle's row at `top`: its band, the middle of which is its line's.
int formToggleBottom(int top) { return top + fonts::kBold.lineHeight / 2 - formValueH() / 2 + formValueH(); }
[[maybe_unused]] int formHeadingH() { return fonts::kBold.lineHeight + lay().px(4) + 2 + lay().px(14); }
// The middle of the open panel's control `i` (App::prefsControlAt()), in
// the coordinates tap() takes: General's Set Time, Set Date, Auto-sleep,
// Orientation, Dev Mode; Storage's Test card, Eject, Import…, Restore…,
// Restart…; and so on.
Point prefsCtl(int i) { return gApp->tapPoint(gApp->prefsControlAt(i)); }
// The same, after paging the panel down (upright, with the scroll bar's
// Down) until the control is whole in its window.
template <class Rig>
Point prefsCtlShown(Rig& r, int i) {
  for (int k = 0; k < 6; ++k) {
    const Rect c = r.app.prefsControlAt(i);
    if (c.y >= lay().titleH() && c.y + c.h <= actionBarTop()) break;
    r.tap(466, actionBarTop() - 14);
  }
  return prefsCtl(i);
}
// Preferences > Storage: its values' lines, Test card and Eject on the
// eighth, the rule, then the store's six lines and its buttons. Its second
// page (the store) shows the panel from the store's first line, as the
// first page shows it from the card's.
int storageButtonsY() { return formBlockTop(0, 7); }
int storageRuleY() { return storageButtonsY() + lay().tapH(56) + lay().px(14); }
int storeTop() { return storageRuleY() + 2 + lay().px(14); }
int storeShift() { return storeTop() - formBlockTop(); }
int storeButtonsY() { return storeTop() + 6 * formValueH(); }
Point storeRestore() { return prefsCtl(3); }
// The Storage panel scrolled through a window ending at `windowBottom`
// (8 px above Done): its pages, and Import…'s middle on the last.
int storagePanelBottom() { return storeButtonsY() + 2 * lay().tapH(56) + lay().px(16) + lay().px(8); }
// A panel's pages, as App::prefsPages().
int panelPages(int panelBottom, int windowBottom) {
  const int over = panelBottom - windowBottom, step = windowBottom - lay().titleH() - lay().px(52);
  return over <= 0 ? 1 : 1 + (over + step - 1) / step;
}
// Paged by its parts, the card and the store, where the window holds each
// whole (as App::storagePaged()); else scrolled.
bool storagePaged(int windowBottom) {
  return storagePanelBottom() > windowBottom && storageRuleY() <= windowBottom &&
         storagePanelBottom() - storeShift() <= windowBottom;
}
int storagePages(int windowBottom) {
  return storagePaged(windowBottom) ? 2 : panelPages(storagePanelBottom(), windowBottom);
}
// General's pages, its last row Dev Mode's toggle, after four stacked
// rows and Battery's line.
int generalPages(int windowBottom) {
  return panelPages(formToggleBottom(formBlockTop(4, 1)), windowBottom);
}
// A panel's window upright with the keyboard closed: from the title row to
// 8 px above Done.
int uprightWindow() { return actionBarTop(); }
std::string generalAt(int windowBottom, const char* rest) {
  return "screen=prefs:general page=1/" + std::to_string(generalPages(windowBottom)) + rest;
}
std::string storageAt(int page, int pages, const char* rest) {
  return "screen=prefs:storage page=" + std::to_string(page) + "/" + std::to_string(pages) + rest;
}
// Preferences > Storage on any of its pages, with overlay `ov` open.
template <class Rig>
bool storageOverlay(const Rig& r, const char* ov) {
  return r.at("screen=prefs:storage page=") && r.where().find(std::string(" overlay=") + ov) != std::string::npos;
}
// Storage's pages upright with the keyboard closed.
int uprightStoragePages() { return storagePages(uprightWindow()); }
// The page shown and the page count, from the App's description.
template <class Rig>
std::pair<int, int> pageOf(const Rig& r) {
  const std::string w = r.where();
  const size_t at = w.find(" page=");
  if (at == std::string::npos) return {1, 1};
  return {std::atoi(w.c_str() + at + 6), std::atoi(w.c_str() + w.find('/', at) + 1)};
}
// Pages down to the last page, or up to the first, with the scroll bar's
// Down and the left side button.
template <class Rig>
void toLastPage(Rig& r) {
  for (int k = 0; k < 8 && pageOf(r).first < pageOf(r).second; ++k) r.tap(466, actionBarTop() - 14);
}
template <class Rig>
void toFirstPage(Rig& r) {
  for (int k = 0; k < 8 && pageOf(r).first > 1; ++k) r.key(Key::LeftButton);
}
// Taps the open panel's control `i` (prefsCtl()), upright, paging the
// panel up or down first until it is whole in its window.
template <class Rig>
Refresh tapCtl(Rig& r, int i) {
  for (int k = 0; k < 8; ++k) {
    const Rect c = r.app.prefsControlAt(i);
    if (c.y < lay().titleH()) {
      r.key(Key::LeftButton);
    } else if (c.y + c.h > uprightWindow()) {
      r.tap(466, actionBarTop() - 14);
    } else {
      break;
    }
  }
  const Point p = prefsCtl(i);
  return r.tap(p.x, p.y);
}
constexpr int kBarMenu = 48, kBarKeyboard = 144, kBarTime = 240, kBarUp = 336, kBarDown = 432;

void test_launcher_paging_and_open() {
  Rig r;
  // The apps, A to Z, on one page: no scroll bar, and Up and Down do
  // nothing.
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "launcher-page1");
  CHECK(r.tap(kBarUp, kBarY) == Refresh::None);
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  // An empty cell opens nothing.
  CHECK(r.tap(kCell(0), kRow(3)) == Refresh::None);
  CHECK(r.tap(kCell(3), kRow(3)) == Refresh::None);

  // Tapping Memos: one fast refresh with the cell inverted, then the app.
  CHECK(r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos)) == Refresh::Fast);
  CHECK(r.at("screen=launcher"));
  CHECK(logged("ui: press app=Memos"));
  renderBoth(r.app, r.t, "launcher-pressed-memos");
  CHECK(r.after() == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(r.after() == Refresh::None);
  renderBoth(r.app, r.t, "memos");

  // Home (the bottom button) from an app: leaving it is a full refresh,
  // back to the launcher on All, as it was left.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));

  // Every app opens, and only the twelve are there.
  CHECK(kAppCount == 12 && organizerLauncherApps().size() == 12);
  const char* const kScreens[kAppCount] = {"screen=calc",       "screen=clock",          "screen=datebook:day:2026-11-29",
                                   "screen=drive:idle",  "screen=files:card",   "screen=fonts:characters",
                                   "screen=memos",       "screen=prefs:index",    "screen=reader:library",
                                   "screen=sync:idle",   "screen=tasks",          "screen=timer"};
  for (int i = 0; i < kAppCount; ++i) {
    Rig q;
    CHECK(q.tap(kCell(i % 4), kRow(i / 4)) == Refresh::Fast);
    CHECK(logged((std::string("ui: press app=") + appName(kApps[i])).c_str()));
    CHECK(q.after() == Refresh::Fast);
    CHECK(q.at(kScreens[i]));
    CHECK(q.key(Key::BottomButton) == Refresh::Full);
    CHECK(q.at("screen=launcher"));
  }
  // The apps keep the numbers they had (icons.h): stored numbers stay.
  CHECK(static_cast<int>(AppId::Calc) == 0 && static_cast<int>(AppId::Clock) == 3 &&
        static_cast<int>(AppId::Memos) == 10 && static_cast<int>(AppId::Prefs) == 12 &&
        static_cast<int>(AppId::Tasks) == 18 && static_cast<int>(AppId::Timer) == 19 &&
        static_cast<int>(AppId::Fonts) == 23 && static_cast<int>(AppId::Reader) == 24 &&
        static_cast<int>(AppId::Datebook) == 25 && static_cast<int>(AppId::Drive) == 26 &&
        static_cast<int>(AppId::Files) == 27);
  CHECK(std::strcmp(appKey(AppId::Prefs), "prefs") == 0 && std::strcmp(appTitle(AppId::Prefs), "Preferences") == 0);

  // The firmware's build id sits after the battery. A long one is cut
  // with an ellipsis to end 12 px before the category picker.
  const App withId(testDefaults(), 1000, collect, "b58 0dde9f2+");
  renderBoth(withId, 1000, "launcher-build-id");
  // Long enough to be cut in every family, the narrowest too.
  const App longId(testDefaults(), 1000, collect, "b123456 0dde9f2+ dirty, a long one");
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  longId.draw(s, 1000);
  // The launcher's title row, in the default font.
  const chrome::TitleRow row = chrome::titleRow(lay(), nullptr);
  const int pickerX = chrome::titlePickerRect("All", chrome::kUprightArea, row).x;
  bool clear = true, inked = false;
  for (int y = 0; y < row.h - 6; ++y) {
    for (int x = pickerX - 12; x < pickerX; ++x) clear &= s.at(x, y) == kWhite;
    for (int x = pickerX - 30; x < pickerX - 12; ++x) inked |= s.at(x, y) == kBlack;
  }
  CHECK(clear && inked);
}

void test_memos_list_and_menu() {
  Rig r;
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  r.after();
  // Nine placeholder memos, one page: Up and Down do nothing.
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);

  // The Menu button opens the bar with the first menu: the list's Record
  // menu has New Memo only.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=menu"));
  CHECK(logged("ui: menu open title=Record"));
  renderBoth(r.app, r.t, "memos-menu-record");
  // Another title switches menus with a fast refresh. There is no Edit
  // menu until a clipboard exists: Record, then Options.
  CHECK(r.tap(200, 26) == Refresh::Fast);
  CHECK(logged("ui: menu open title=Options"));
  CHECK(!logged("ui: menu open title=Edit"));
  // A tap outside closes it: close 1.
  CHECK(r.tap(240, 650) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=none"));

  // An item that opens an alert does so as the menu closes: close 2.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.tap(200, 26) == Refresh::Fast);  // Options
  CHECK(tapMenu(r, 1) == Refresh::Fast);  // About
  CHECK(logged("ui: menu item=\"About\""));
  CHECK(r.at("screen=memos page=1/1 overlay=alert"));
  // Dialogs are modal: page and keyboard taps do nothing.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::None);
  CHECK(r.tap(240, 100) == Refresh::None);
  // Home closes the dialog and leaves the app for the launcher, with a full
  // refresh, which starts the count of closes again.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));

  // The Menu button pressed again closes the bar: close 1.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  renderBoth(r.app, r.t, "launcher-menu-app");
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  // Tapping the title tab opens the bar too.
  CHECK(r.tap(30, 20) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/1 overlay=menu"));
  // Options > Preferences opens Preferences. From the launcher, no app is
  // left: close 2, fast.
  CHECK(r.tap(150, 26) == Refresh::Fast);
  CHECK(logged("ui: menu open title=Options"));
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(r.at("screen=prefs:index"));
  // From Memos, Options > Preferences… opens Memos' own dialog over the
  // list, not the Preferences app (test_memos_preferences).
  Rig m;
  m.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  m.after();
  m.tap(kBarMenu, kBarY);
  m.tap(200, 26);  // Options
  CHECK(logged("ui: menu open title=Options"));
  CHECK(tapMenu(m, 0) == Refresh::Fast);
  CHECK(m.at("screen=memos page=1/1 overlay=app_prefs"));
}

void test_prefs_general() {
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));  // Prefs
  r.after();
  CHECK(r.at("screen=prefs:index"));
  CHECK(r.panel("General") == Refresh::Fast);
  CHECK(r.at("screen=prefs:general"));
  renderBoth(r.app, r.t, "prefs-general");

  // Set Time: minutes start selected; up, switch to hour, down, pm, OK.
  CHECK(r.tap(prefsCtl(0).x, prefsCtl(0).y) == Refresh::Fast);
  CHECK(r.at(generalAt(uprightWindow(), " overlay=set_time").c_str()));
  renderBoth(r.app, r.t, "set-time");
  CHECK(r.tap(420, 400) == Refresh::Fast);  // up: 9:42
  CHECK(r.tap(90, 450) == Refresh::Fast);   // hour
  CHECK(r.tap(90, 450) == Refresh::None);   // already selected
  CHECK(r.tap(420, 480) == Refresh::Fast);  // down: 8:42
  CHECK(r.tap(205, 575) == Refresh::Fast);  // pm
  renderBoth(r.app, r.t, "set-time-edited");
  CHECK(r.tap(110, 660) == Refresh::Fast);  // OK: close 1
  CHECK(logged("ui: set_time 8:42 pm"));
  CHECK(r.app.takeSettingsChanged());
  CHECK(!r.app.takeSettingsChanged());
  const DateTime t = r.app.now(r.t);
  CHECK(t.hour == 20 && t.minute == 42 && t.day == 29);
  // The clock runs on from the set time.
  CHECK(r.app.now(r.t + 60000).minute == 43);

  // Cancel leaves the clock alone.
  CHECK(r.tap(prefsCtl(0).x, prefsCtl(0).y) == Refresh::Fast);
  r.tap(420, 400);
  CHECK(r.tap(276, 660) == Refresh::Fast);  // Cancel: close 2
  CHECK(r.app.now(r.t).minute == 42);
  CHECK(!r.app.takeSettingsChanged());

  // 12 o'clock wraps within am/pm.
  CHECK(r.tap(prefsCtl(0).x, prefsCtl(0).y) == Refresh::Fast);
  r.tap(90, 450);
  for (int i = 0; i < 4; ++i) r.tap(420, 400);  // 8 -> 12 pm
  renderBoth(r.app, r.t, "set-time-twelve");
  r.tap(110, 660);
  CHECK(r.app.now(r.t).hour == 12);

  // Set Date: day selected first; month up across a short month clamps the day.
  CHECK(r.tap(prefsCtl(1).x, prefsCtl(1).y) == Refresh::Fast);
  CHECK(r.at(generalAt(uprightWindow(), " overlay=set_date").c_str()));
  renderBoth(r.app, r.t, "set-date");
  r.tap(420, 400);                          // day 30
  r.tap(420, 400);                          // day 1 (Nov has 30)
  CHECK(r.tap(180, 450) == Refresh::Fast);  // month
  r.tap(420, 480);                          // Oct
  CHECK(r.tap(300, 450) == Refresh::Fast);  // year
  r.tap(420, 400);                          // 2027
  CHECK(r.tap(110, 660) == Refresh::Fast);  // close 4 (12 o'clock was 3)
  CHECK(logged("ui: set_date 1 Oct 27"));
  const DateTime d = r.app.now(r.t);
  CHECK(d.year == 2027 && d.month == 10 && d.day == 1 && d.hour == 12);
  const DateTime stored = fromSeconds(r.app.settings().clockSeconds);
  CHECK(stored.year == 2027 && stored.month == 10 && stored.day == 1 && stored.hour == 12 && stored.minute == 42);

  // Auto-sleep popup, opening over its value; pick Never.
  r.app.takeSettingsChanged();
  CHECK(r.tap(prefsCtl(2).x, prefsCtl(2).y) == Refresh::Fast);
  CHECK(r.at(generalAt(uprightWindow(), " overlay=popup").c_str()));
  renderBoth(r.app, r.t, "auto-sleep-popup");
  // The current choice (2 minutes, index 1) sits over the row: Never is 3
  // rows below. Close 5: a full refresh.
  CHECK(r.tap(kPopupX(), kPopupItem(formTop(2), 1, 4, 8)) == Refresh::Full);
  CHECK(r.app.settings().autoSleepMinutes == 0);
  CHECK(r.app.takeSettingsChanged());
  // A tap outside a popup closes it and changes nothing.
  CHECK(r.tap(prefsCtl(2).x, prefsCtl(2).y) == Refresh::Fast);
  CHECK(r.tap(40, 600) == Refresh::Fast);  // close 1 after the full one
  CHECK(r.app.settings().autoSleepMinutes == 0);
}

// Preferences > Buttons' parts, where the App lays them out (app_buttons.cpp):
// a control's tile or row, the bar's layout's push buttons (0 Button Bar, 1
// 5-way Nav) and the Button Bar's count (0 for 4 slots). An action in the
// open action list is its item: the list holds every action in its order.
template <class Rig>
Refresh tapControl(Rig& r, Control c) {
  const Point p = r.app.tapPoint(r.app.buttonsControlAt(c));
  return r.tap(p.x, p.y);
}
template <class Rig>
Refresh tapBarLayout(Rig& r, int i) {
  const Point p = r.app.tapPoint(r.app.buttonsLayoutButtonAt(i));
  return r.tap(p.x, p.y);
}
template <class Rig>
Refresh tapBarSlots(Rig& r, int count) {
  const Point p = r.app.tapPoint(r.app.buttonsSlotsButtonAt(count - kMinBarSlots));
  return r.tap(p.x, p.y);
}
template <class Rig>
Refresh tapAction(Rig& r, ButtonAction a) {
  const Point p = r.app.tapPoint(r.app.popupItemRect(static_cast<int>(a)));
  return r.tap(p.x, p.y);
}
constexpr int kActions = kButtonActionCount;

void test_prefs_buttons() {
  using A = ButtonAction;
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  // The index opens the panel: the bar's layout and count as push
  // buttons, then the Bar, Side buttons and Bottom button groups, and the
  // line saying where Home is.
  CHECK(r.panel("Buttons") == Refresh::Fast);
  CHECK(r.at("screen=prefs:buttons page=1/1"));
  renderBoth(r.app, r.t, "prefs-buttons");
  // Every part keeps the touch floor.
  for (int i = 0; i < kBarLayoutCount; ++i) CHECK(r.app.buttonsLayoutButtonAt(i).h >= kTouchMin);
  for (int i = 0; i < 3; ++i) CHECK(r.app.buttonsSlotsButtonAt(i).w >= kTouchMin && r.app.buttonsSlotsButtonAt(i).h >= kTouchMin);
  for (int c = 0; c < kControlCount; ++c) {
    if (!controlShown(static_cast<Control>(c), 5)) continue;
    const Rect t = r.app.buttonsControlAt(static_cast<Control>(c));
    CHECK(t.w >= kTouchMin && t.h >= kTouchMin);
  }

  // Bar slot 1's list: the twelve actions with their icons, Menu chosen.
  CHECK(tapControl(r, Control::BarSlot1) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=button control=2"));
  renderBoth(r.app, r.t, "button-popup");
  CHECK(r.tap(474, 30) != Refresh::None);  // outside, at the title row's right: nothing changes
  CHECK(r.at("screen=prefs:buttons page=1/1 overlay=none"));
  CHECK(!r.app.takeSettingsChanged());

  // Left button: Page up -> Home. A side button may repeat a slot's action.
  CHECK(tapControl(r, Control::LeftButton) == Refresh::Fast);
  renderBoth(r.app, r.t, "button-popup-side");
  CHECK(tapAction(r, A::Home) == Refresh::Fast);
  CHECK(r.app.settings().buttons[0] == A::Home);
  CHECK(r.app.settings().buttons[static_cast<int>(Control::BottomButton)] == A::Home);
  CHECK(r.app.takeSettingsChanged());

  // The device control now does what was chosen: leaving Preferences is a
  // full refresh.
  CHECK(r.key(Key::LeftButton) == Refresh::Full);
  CHECK(r.at("screen=launcher"));
  CHECK(logged("ui: key left action=\"Home\""));

  // Default restores the shipped buttons. Preferences opens where it was
  // left, on Buttons.
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  CHECK(r.at("screen=prefs:buttons"));
  // Default, beside Done.
  CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
  CHECK(r.app.settings().buttons[0] == A::Up);
  CHECK(r.app.takeSettingsChanged());
  CHECK(tapLowerLeft(r, 1) == Refresh::None);  // already default
}

// The Up-centered arrangement, set from the Buttons panel as ordinary
// choices: the bottom button to Down, slot 5 to Home, slot 3 to Up and slot
// 4 to Time. The bottom button has the only Home at first: giving it Down
// is never refused, Home moves to bar slot 1, and the panel says so.
void test_device_bar_up_centered() {
  using A = ButtonAction;
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  r.panel("Buttons");
  CHECK(r.at("screen=prefs:buttons"));
  CHECK(r.app.settings().buttons[static_cast<int>(Control::BottomButton)] == A::Home);
  // The bottom button first: Down, and Home moves to bar slot 1.
  CHECK(tapControl(r, Control::BottomButton) == Refresh::Fast);
  CHECK(tapAction(r, A::Down) == Refresh::Fast);
  CHECK(logged("ui: buttons home_given control=bar_slot_1 why=action"));
  CHECK(r.at("screen=prefs:buttons page=1/1 overlay=none"));
  CHECK(r.app.settings().buttons[8] == A::Down && r.app.settings().buttons[2] == A::Home);
  CHECK(r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "buttons-home-moved");
  // Slot 5 to Home, then slot 1 back to Menu: Home stays on slot 5.
  CHECK(tapControl(r, Control::BarSlot5) == Refresh::Fast);
  CHECK(tapAction(r, A::Home) == Refresh::Fast);
  CHECK(tapControl(r, Control::BarSlot1) == Refresh::Fast);
  CHECK(tapAction(r, A::Menu) != Refresh::None);
  CHECK(!logged("why=action control=bottom"));
  CHECK(r.app.settings().buttons[6] == A::Home && r.app.settings().buttons[2] == A::Menu);
  // The bottom button's list.
  CHECK(tapControl(r, Control::BottomButton) == Refresh::Fast);
  renderBoth(r.app, r.t, "button-popup-bottom");
  CHECK(gApp->popupItemRect(kActions - 1).bottom() <= kBarY - 8);
  CHECK(r.tap(474, 30) != Refresh::None);  // outside
  // Slot 3 to Up, slot 4 to Time.
  CHECK(tapControl(r, Control::BarSlot3) == Refresh::Fast);
  CHECK(tapAction(r, A::Up) != Refresh::None);
  CHECK(r.app.settings().buttons[4] == A::Up && r.app.settings().buttons[5] == A::Up);
  CHECK(tapControl(r, Control::BarSlot4) == Refresh::Fast);
  CHECK(tapAction(r, A::Time) != Refresh::None);
  CHECK(logged("ui: popup choose=\"Time\""));
  const A want[kControlCount] = {A::Up, A::Down, A::Menu, A::Keyboard, A::Up, A::Time, A::Home, A::Nothing, A::Down};
  for (int c = 0; c < kControlCount; ++c) CHECK(r.app.settings().buttons[c] == want[c]);
  CHECK(r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "prefs-buttons-up-centered");

  // The device bar changed at once: slot 5 is Home, slot 3 pages up.
  CHECK(r.tap(432, kBarY) == Refresh::Full);  // Home, leaving Preferences
  CHECK(logged("ui: bar slot=5 action=\"Home\""));
  // In the long memo (Packing for the trip, 3 pages), the bottom button pages
  // down and slot 3 pages up.
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  r.after();
  CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);
  CHECK(r.at(longAt(1).c_str()));
  renderBoth(r.app, r.t, "memo-up-centered");
  CHECK(r.key(Key::BottomButton) == Refresh::Fast);  // Down
  CHECK(r.at(longAt(2).c_str()));
  CHECK(logged("ui: key bottom action=\"Down\""));
  CHECK(r.tap(kBarTime, kBarY) == Refresh::Fast);  // slot 3: Up
  CHECK(r.at(longAt(1).c_str()));
  CHECK(r.tap(336, kBarY) == Refresh::None);  // slot 4: Time does nothing
}

// "Nothing" leaves a slot blank, ignoring taps, and may sit in more than one.
void test_device_bar_nothing() {
  using A = ButtonAction;
  Settings s = testDefaults();
  setControlAction(s.buttons, kDefaultBarSlots, Control::BarSlot2, A::Nothing);
  setControlAction(s.buttons, kDefaultBarSlots, Control::BarSlot3, A::Nothing);
  Rig r(s);
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  r.after();
  renderBoth(r.app, r.t, "memos-bar-nothing");
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::None);
  CHECK(logged("ui: bar slot=2 action=\"Nothing\""));
  // Even with the menu open, a blank slot ignores the tap.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.tap(kBarTime, kBarY) == Refresh::None);
  CHECK(r.at("screen=memos page=1/1 overlay=menu"));
  // The bar is blank there: no white in slot 2 or 3.
  Screen sc;
  Surface m = sc.surface(RenderMode::Mono);
  r.app.draw(m, r.t);
  int white = 0;
  for (int y = 722; y < 800; ++y)
    for (int x = 96; x < 288; ++x) white += m.at(x, y) >= 0x80;
  CHECK(white == 0);
}

// The bar's clock stays still from minute to minute in Block, whose
// figures differ in width: its figures are set in cells (axiom 3, minimize
// jumpiness), so "1:11" and "8:08" start and end on the same columns, and
// so does the launcher's title tab when it shows the time.
void test_bar_clock_keeps_still() {
  const FontFamily was = fonts::familyInUse();
  fonts::useFamily(FontFamily::Block);
  const ButtonAction slots[1] = {ButtonAction::Time};
  auto span = [&](const char* time) {
    Screen sc;
    Surface m = sc.surface(RenderMode::Mono);
    chrome::deviceBar(m, slots, 1, time);
    int lo = 480, hi = -1;
    for (int y = 722; y < 800; ++y)
      for (int x = 0; x < 480; ++x)
        if (m.at(x, y) >= 0x80) lo = std::min(lo, x), hi = std::max(hi, x);
    return std::make_pair(lo, hi);
  };
  const auto a = span("1:11"), b = span("8:08");
  // The ink differs inside the cells; the cells' span, from the 1's or 8's
  // cell to the last, is what must not move: their centres agree.
  CHECK(a.first + a.second == b.first + b.second || std::abs((a.first + a.second) - (b.first + b.second)) <= 1);
  CHECK(Surface::textFiguresWidth(fonts::kStandard, "1:11") == Surface::textFiguresWidth(fonts::kStandard, "8:08"));
  CHECK(chrome::titleTabWidth("1:11", true) == chrome::titleTabWidth("8:08", true));
  CHECK(chrome::titleTabWidth("1:11") < chrome::titleTabWidth("1:11", true));
  fonts::useFamily(was);
  CHECK(chrome::titleTabWidth("1:11", true) == chrome::titleTabWidth("1:11") || was == FontFamily::Block);
}

// Closing an overlay is a fast refresh, and every kFullRefreshEveryNthClose-th
// close since the last full refresh is full. Leaving an app is full too.
void test_refresh_policy() {
  CHECK(kFullRefreshEveryNthClose == 5);
  Rig r;
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  r.after();
  for (int round = 0; round < 2; ++round)
    for (int i = 1; i <= kFullRefreshEveryNthClose; ++i) {
      CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
      CHECK(r.tap(kBarMenu, kBarY) == (i == kFullRefreshEveryNthClose ? Refresh::Full : Refresh::Fast));
    }
  // Leaving the app starts the count again.
  r.tap(kBarMenu, kBarY);
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);  // close 1
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  for (int i = 1; i < kFullRefreshEveryNthClose; ++i) {
    r.tap(kBarMenu, kBarY);
    CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  }
  r.tap(kBarMenu, kBarY);
  CHECK(r.tap(240, 650) == Refresh::Full);  // tap outside, the 5th close
  // Every kind of close counts: an alert's Done, a popup's choice.
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  r.after();
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(r.tap(110, 660) == Refresh::Fast);  // close 1: opening an app from the launcher leaves no app
}

// Preferences > Storage over the model card the simulator's --sd-card
// modes use, checked once as at boot, and the card copy over it, run to
// the end as the simulator's main loop runs it. Internal space counts as
// the simulator's littlefs does: the files' sizes plus 8 KB, of the data
// partition's 0xBD4000 bytes. `unreadable`: the data partition did not
// mount and was left alone.
// The clock chip, for snapshot dates: 30 November 2026, 10:00.
bool testClock(int64_t& s) {
  s = toSeconds({2026, 11, 30, 10, 0, 0});
  return true;
}
store::Env backupsEnv() {
  store::Env e;
  e.random = countingId;
  e.clock = testClock;
  e.log = collect;
  return e;
}
// The settings a snapshot holds: the App's, as the firmware's are.
const App* settingsApp = nullptr;
std::string appSettingsText() {
  return settingsApp ? settingsApp->settingsFileText() : settingsText(testDefaults());
}

struct TestStorage : Storage {
  fake_card::FakeCard fake;
  storage::Card sd;
  store::CardCopy copy;
  store::Backups snapshots;
  TestStore* st;
  bool unreadable = false;
  // The App's categories, for categories.txt (set before boot()).
  store::Categories* categories = nullptr;
  TestStorage(fake_card::Mode m, TestStore* store, bool unreadableFlash = false)
      : fake(m), sd(fake, collect), copy(sd, collect), snapshots(copy, backupsEnv()), st(store),
        unreadable(unreadableFlash) {
    sd.check();
    copy.setStoreId(0x5eed0001);
  }
  // As the firmware's setup() does once the App has loaded the memos.
  void boot() {
    if (st) {
      copy.add(&st->memos, "Memos");
      copy.add(&st->tasks, "Tasks");
      copy.add(&st->events, "Events");
      snapshots.add(&st->memos, memoRules());
      snapshots.add(&st->tasks, taskRules());
      snapshots.add(&st->events, eventRules());
    }
    copy.booted();
    snapshots.setSettings(appSettingsText);
    if (categories) snapshots.setCategories(categories);
    snapshots.booted();
    settle();
  }
  void settle() {
    for (int i = 0; i < 12; ++i) {
      copy.service();
      snapshots.service();
      while (copy.work()) {
      }
    }
  }
  // The card's files in the memos folder.
  size_t memoFiles() const {
    size_t n = 0;
    for (const auto& f : fake.files) n += f.first.rfind("/pxos/memos/", 0) == 0 ? 1 : 0;
    return n;
  }
  void eject() override { copy.eject(); }
  void useCard() override {
    copy.useCard();
    settle();
  }
  bool ejected() const override { return copy.ejected(); }
  bool otherDevice() const override { return copy.otherDevice(); }
  store::Backups* backups() override { return &snapshots; }
  const storage::CardStatus& card() const override { return copy.cardStatus(); }
  const storage::CardTest& lastCardTest() const override { return sd.lastTest(); }
  bool internalSpace(size_t& used, size_t& total) const override {
    if (unreadable || !st) return false;
    return st->files.space(used, total);
  }
  int appRecords(AppRecords* out, int max) const override {
    int n = 0;
    for (int i = 0; i < copy.collections() && n < max; ++i) out[n++] = {copy.label(i), copy.collection(i).count()};
    return n;
  }
  int cardCopyWaiting() const override { return unreadable ? -1 : copy.waiting(); }
  void testCard() override {
    sd.test();
    copy.tested();
    settle();
  }
  bool internalUnreadable() const override { return unreadable; }
};

Refresh Rig::pump(TestStorage& st) {
  st.settle();
  return app.storageChanged();
}

// Opens Preferences > Storage from the launcher.
void openStoragePanel(Rig& r) {
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));  // Prefs
  r.after();
  r.panel("Storage");
}

void test_prefs_storage() {
  using fake_card::Mode;
  const struct {
    Mode mode;
    const char* name;
    const char* testLine;
  } kCases[] = {
      {Mode::Fat32, "fat32", "ui: sd test pass=1 reason=none "},
      {Mode::None, "none", "ui: sd test pass=0 reason=no_card "},
      {Mode::ExFat, "exfat", "ui: sd test pass=0 reason=not_mounted "},
      {Mode::ReadFail, "read-fail", "ui: sd test pass=0 reason=not_mounted "},
      {Mode::WriteFail, "write-fail", "ui: sd test pass=0 reason=write "},
  };
  for (const auto& c : kCases) {
    TestStore store;
    TestStorage st(c.mode, &store);
    Rig r(&store, &st);
    st.boot();
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));  // Prefs
    r.after();
    CHECK(r.panel("Storage") == Refresh::Fast);
    CHECK(logged("ui: prefs panel=storage from=index"));
    CHECK(r.at(storageAt(1, uprightStoragePages(), " overlay=none").c_str()));
    const std::string name = std::string("storage-") + c.name;
    renderBoth(r.app, r.t, name.c_str());
    // Only the buttons take a tap.
    CHECK(r.tap(300, 100) == Refresh::None);
    CHECK(tapCtl(r, 0) == Refresh::Fast);  // Test card
    CHECK(logged("ui: storage test_card"));
    CHECK(logged(c.testLine));
    renderBoth(r.app, r.t, (name + "-tested").c_str());
    CHECK(st.fake.outsideCalls == 0);
    // Test card leaves nothing; the card copy leaves the nine memos' files.
    CHECK(st.fake.files.count(storage::kTestFile) == 0);
    CHECK(st.memoFiles() == (c.mode == Mode::Fat32 ? 9u : 0u));
    CHECK(st.copy.waiting() == (c.mode == Mode::Fat32 ? 0 : 9));
  }
  // Without a Storage the panel shows no card and the button does nothing.
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  r.panel("Storage");
  CHECK(r.at("screen=prefs:storage"));
  CHECK(r.tap(100, 476) == Refresh::None);

  // A card whose free-space count ran past the check's time limit: mounted,
  // its size not read yet.
  {
    TestStore store;
    TestStorage st(Mode::SlowFat, &store);
    Rig s(&store, &st);
    st.boot();
    CHECK(std::strcmp(st.card().gaveUp, "time") == 0);
    openStoragePanel(s);
    CHECK(s.at(storageAt(1, uprightStoragePages(), " overlay=none").c_str()));
    renderBoth(s.app, s.t, "storage-slow-fat");
  }
}

// Restart in Preferences > Storage asks first, and only Restart in that
// alert requests the restart.
void test_prefs_restart() {
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(&store, &st);
  st.boot();
  openStoragePanel(r);
  CHECK(r.at(storageAt(1, uprightStoragePages(), " overlay=none").c_str()));
  CHECK(!r.app.restartRequested());
  toLastPage(r);  // the store's page
  CHECK(storageOverlay(r, "none"));
  CHECK(tapCtl(r, 4) == Refresh::Fast);  // Restart…
  CHECK(logged("ui: alert open title=\"Restart\""));
  CHECK(storageOverlay(r, "confirm_restart"));
  renderBoth(r.app, r.t, "storage-restart-alert");
  // Taps outside the two buttons do nothing.
  CHECK(r.tap(240, 300) == Refresh::None);
  CHECK(r.tap(240, 700) == Refresh::None);
  CHECK(r.tap(273, 502) != Refresh::None);  // Cancel
  CHECK(logged("ui: close overlay=confirm_restart why=cancel"));
  CHECK(storageOverlay(r, "none"));
  CHECK(!r.app.restartRequested());
  // Without a Storage, Restart still works.
  Rig bare;
  openStoragePanel(bare);
  toLastPage(bare);
  CHECK(tapCtl(bare, 4) == Refresh::Fast);
  CHECK(bare.tap(107, 502) != Refresh::None);  // Restart
  CHECK(logged("ui: restart requested"));
  CHECK(logged("ui: close overlay=confirm_restart why=restart"));
  CHECK(bare.app.restartRequested());
  CHECK(storageOverlay(bare, "none"));
  // Nothing else asked for it.
  CHECK(!r.app.restartRequested());
}

// A data partition the firmware left alone: an alert at boot, memos in
// memory, and the Storage panel says it cannot be read.
void test_storage_unreadable() {
  TestStorage st(fake_card::Mode::Fat32, nullptr, true);
  logLines.clear();
  App app(testDefaults(), 1000, collect, "sim", nullptr, &st);
  app.setBattery(kRigBattery, false);
  CHECK(logged("ui: alert open title=\"Storage\""));
  char b[96];
  app.describe(b, sizeof(b));
  CHECK(std::string(b).rfind("screen=launcher page=1/1 overlay=alert", 0) == 0);
  renderBoth(app, 1000, "storage-unreadable-alert");
  CHECK(app.tap(110, 660, 2000) != Refresh::None);  // Done
  app.describe(b, sizeof(b));
  CHECK(std::string(b).rfind("screen=launcher page=1/1 overlay=none", 0) == 0);
  // The panel.
  app.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs), 3000);
  app.afterRefresh(3000);
  app.tap(indexName("Storage").x, indexName("Storage").y, 5000);
  app.describe(b, sizeof(b));
  CHECK(std::string(b).rfind("screen=prefs:storage", 0) == 0);
  renderBoth(app, 5000, "storage-unreadable");
  // A readable partition opens no alert.
  TestStorage ok(fake_card::Mode::Fat32, nullptr);
  logLines.clear();
  App fine(testDefaults(), 1000, collect, "sim", nullptr, &ok);
  CHECK(!logged("ui: alert open"));
}

// Eject and Use card, and the panel's two pages.
void test_storage_eject_and_pages() {
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(&store, &st);
  settingsApp = &r.app;
  st.boot();
  CHECK(logged("ui: snapshot reason=boot taken=1 number=1 folder=0001-2026-11-30 records=9 "));
  openStoragePanel(r);
  CHECK(r.at(storageAt(1, uprightStoragePages(), " overlay=none").c_str()));
  // The store's page: the records, the card copy, the newest snapshot.
  toLastPage(r);
  CHECK(storageOverlay(r, "none"));
  renderBoth(r.app, r.t, "storage-store");
  toFirstPage(r);
  CHECK(r.at(storageAt(1, uprightStoragePages(), " overlay=none").c_str()));
  // Eject: the card is powered down, safe to remove.
  CHECK(tapCtl(r, 1) == Refresh::Fast);
  CHECK(logged("ui: storage eject") && logged("ui: card eject waiting=0 flushed=3"));
  CHECK(st.ejected() && !st.fake.mounted);
  renderBoth(r.app, r.t, "storage-ejected");
  // Nothing on the store's page can use it.
  toLastPage(r);
  tapCtl(r, 2);
  CHECK(storageOverlay(r, "alert"));
  CHECK(logged("ui: import failed=not_ready"));
  renderBoth(r.app, r.t, "import-no-card");
  r.tap(110, 660);  // Done
  toFirstPage(r);
  // Use card: it is checked again and is Ready.
  logLines.clear();
  CHECK(tapCtl(r, 1) == Refresh::Fast);
  CHECK(logged("ui: storage use_card") && logged("ui: card use"));
  CHECK(!st.ejected() && st.copy.mounted());
  CHECK(logged("ui: card catchup app=memos records=9 ok=9 "));
  r.pump(st);
  // With the keyboard open, the panel scrolls through the space above it:
  // three pages at Classic's line, two at Compact's.
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  const int kbPages = storagePages(actionBarTop(true));
  CHECK(r.at(storageAt(1, kbPages, " overlay=none").c_str()));
  for (int p = 2; p <= kbPages; ++p) CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at(storageAt(kbPages, kbPages, " overlay=none").c_str()));
  renderBoth(r.app, r.t, "storage-keyboard-page3");
  settingsApp = nullptr;
  CHECK(st.fake.outsideCalls == 0);
}

// Import: the files a person changed or added on a computer, counted,
// confirmed, and brought in after a snapshot.
void test_storage_import() {
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(&store, &st);
  settingsApp = &r.app;
  st.boot();
  // On a computer: the first memo's file edited, one new file, one that
  // is not text.
  const std::string first = "/pxos/memos/00000001.txt";
  std::string edited(st.fake.files[first].begin(), st.fake.files[first].end());
  edited.replace(edited.find("Milk"), 4, "Oat milk");
  st.fake.files[first].assign(edited.begin(), edited.end());
  const std::string mine = "Ideas for the weekend\r\nA walk by the river\r\n";
  st.fake.files["/pxos/memos/weekend.txt"].assign(mine.begin(), mine.end());
  st.fake.files["/pxos/memos/photo.jpg"] = {0xFF, 0xD8};
  openStoragePanel(r);
  toLastPage(r);
  logLines.clear();
  CHECK(tapCtl(r, 2) == Refresh::Fast);
  CHECK(logged("ui: storage import"));
  CHECK(storageOverlay(r, "busy"));
  renderBoth(r.app, r.t, "import-busy");
  // Home waits for it.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::None);
  CHECK(r.key(Key::BottomButton) == Refresh::None && logged("ui: home busy"));
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(storageOverlay(r, "confirm_import"));
  CHECK(logged("ui: alert open title=\"Import\" changed=1 new=1 skipped=1"));
  renderBoth(r.app, r.t, "import-question");
  // Taps outside the two buttons do nothing.
  CHECK(r.tap(240, 300) == Refresh::None);
  CHECK(r.tap(107, 572) == Refresh::Fast);  // Import
  CHECK(storageOverlay(r, "busy"));
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(storageOverlay(r, "alert"));
  CHECK(logged("ui: import done app=memos changed=1 new=1 unchanged=0 refused=0 skipped=1 stored=1 snapshot=1"));
  renderBoth(r.app, r.t, "import-done");
  CHECK(store.memos.count() == 10 && store.memos.at(0).body.find("Oat milk") != std::string::npos);
  CHECK(store.memos.at(9).body == "Ideas for the weekend\nA walk by the river");
  CHECK(r.tap(110, 660) != Refresh::None);  // Done
  CHECK(storageOverlay(r, "none"));
  // The new file is the new memo's now, and the card copy is up to date.
  st.settle();
  CHECK(st.fake.files.count("/pxos/memos/weekend.txt") == 0);
  CHECK(st.memoFiles() == 11 && st.copy.waiting() == 0);  // ten memos and photo.jpg
  // Again: nothing to import.
  tapCtl(r, 2);
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(storageOverlay(r, "alert"));
  renderBoth(r.app, r.t, "import-nothing");
  r.tap(110, 660);
  // A question cancelled changes nothing.
  st.fake.files["/pxos/memos/later.txt"].assign(mine.begin(), mine.end());
  tapCtl(r, 2);
  r.pump(st);
  CHECK(storageOverlay(r, "confirm_import"));
  CHECK(r.tap(273, 572) != Refresh::None);  // Cancel
  CHECK(storageOverlay(r, "none"));
  CHECK(store.memos.count() == 10 && st.snapshots.op() == store::Backups::Op::None);
  settingsApp = nullptr;
  CHECK(st.fake.outsideCalls == 0);
}

// Restore: the list of snapshots, the question with its settings
// checkbox, and the memos put back as the snapshot held them.
void test_storage_restore() {
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(&store, &st);
  settingsApp = &r.app;
  st.boot();  // snapshot 1: the nine placeholders
  // Twenty saves later, snapshot 2: the first memo deleted, one added.
  CHECK(store.memos.remove(1));
  bool stored;
  uint32_t added = 0;
  for (int i = 0; i < store::kSnapshotEverySaves; ++i) {
    const int at = store.memos.put(added, 1, "Added", {}, "Added, draft " + std::to_string(i), stored);
    added = store.memos.at(at).id;
  }
  st.settle();
  CHECK(logged("ui: snapshot reason=saves taken=1 number=2 "));
  openStoragePanel(r);
  toLastPage(r);
  renderBoth(r.app, r.t, "storage-store-two");
  logLines.clear();
  CHECK(tapCtl(r, 3) == Refresh::Fast);
  CHECK(storageOverlay(r, "busy"));
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(r.at("screen=restore page=1/1 overlay=none"));
  CHECK(logged("ui: open restore snapshots=2"));
  renderBoth(r.app, r.t, "restore-list");
  // Cancel goes back to the panel's store page.
  CHECK(r.tap(91, 676) == Refresh::Fast);
  CHECK(storageOverlay(r, "none"));
  CHECK(st.snapshots.op() == store::Backups::Op::None);
  tapCtl(r, 3);
  r.pump(st);
  // The older one, snapshot 1, is the second row.
  CHECK(r.tap(200, listRowY(1)) == Refresh::Fast);
  CHECK(r.at("screen=restore page=1/1 overlay=confirm_restore"));
  CHECK(logged("ui: alert open title=\"Restore\" number=1"));
  renderBoth(r.app, r.t, "restore-question");
  CHECK(tapRow(r, 0) == Refresh::Fast);  // the settings checkbox
  CHECK(logged("ui: restore settings=1"));
  renderBoth(r.app, r.t, "restore-question-settings");
  CHECK(tapRow(r, 0) == Refresh::Fast);
  CHECK(logged("ui: restore settings=0"));
  CHECK(tapButton(r, 0) == Refresh::Fast);  // Restore
  CHECK(r.at("screen=restore page=1/1 overlay=busy"));
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(storageOverlay(r, "alert"));
  CHECK(logged("ui: snapshot reason=restore taken=0 why=unchanged newest=2"));
  CHECK(logged("ui: restore number=1 app=memos changed=0 added=1 removed=1 unchanged=8 refused=0 stored=1 snapshot=2"));
  renderBoth(r.app, r.t, "restore-done");
  CHECK(store.memos.count() == 9 && store.memos.indexOf(1) == 0 && store.memos.indexOf(added) < 0);
  r.tap(110, 660);
  st.settle();
  CHECK(st.copy.waiting() == 0 && st.memoFiles() == 9);
  // Home from the list leaves it.
  tapCtl(r, 3);
  r.pump(st);
  CHECK(r.at("screen=restore"));
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher") && st.snapshots.op() == store::Backups::Op::None);
  settingsApp = nullptr;
  CHECK(st.fake.outsideCalls == 0);
}

void test_prefs_text() {
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  // The title picker lists three panels; Text is the third.
  CHECK(r.panel("Text") == Refresh::Fast);
  CHECK(logged("ui: prefs panel=text from=index"));
  CHECK(r.at("screen=prefs:text page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "prefs-text");

  // Default font, the first row (top 96): its popup lists the fonts
  // with the one in use over the row.
  // Another font: the next one up the list, so it is on screen above or
  // below the one in use.
  const FontFamily other = testFamily == FontFamily::Thin ? FontFamily::Classic : FontFamily::Thin;
  // The list opens with the family in use over the row (its middle at
  // 108 at Classic's line; the row is laid out for the family in use),
  // kept 4 px below the screen's top; its items are a popup's apart.
  auto rowY = [](FontFamily inUse) {
    const LineLayout l = fonts::lineLayout(inUse);
    return l.titleH() + l.px(16) + fonts::family(inUse).bold->lineHeight + l.px(4) + l.px(12) + l.tapPad(56) + 8;
  };
  CHECK(fonts::familyInUse() == testFamily);
  Screen before;
  Surface sbefore = before.surface(RenderMode::Mono);
  r.app.draw(sbefore, r.t);
  CHECK(r.tap(320, rowY(testFamily)) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=text control=0"));
  renderBoth(r.app, r.t, "text-default-font-popup");
  // Each family's name is drawn in that family's Standard, as a font menu
  // shows each font in itself: the list differs from one drawn all in the
  // family in use.
  {
    Screen sc;
    Surface sf = sc.surface(RenderMode::Mono);
    r.app.draw(sf, r.t);
    const char* names[kFontFamilyCount];
    for (int k = 0; k < kFontFamilyCount; ++k) names[k] = fontFamilyName(static_cast<FontFamily>(k));
    const Rect box = chrome::popupRect(0, 0, names, kFontFamilyCount);
    CHECK(box.w >= 160);
    Screen plain;
    Surface sp = plain.surface(RenderMode::Mono);
    sp.clear(kWhite);
    const Font* own[kFontFamilyCount];
    for (int k = 0; k < kFontFamilyCount; ++k) own[k] = fonts::family(static_cast<FontFamily>(k)).standard;
    chrome::popupList(sp, {0, 0, box.w, box.h}, names, kFontFamilyCount, -1);
    Screen mine;
    Surface sm = mine.surface(RenderMode::Mono);
    sm.clear(kWhite);
    chrome::popupList(sm, {0, 0, box.w, box.h}, names, kFontFamilyCount, -1, -1, chrome::kPopupItemH, own);
    CHECK(plain.px != mine.px);
  }
  // Choosing another family draws every screen in it at once: this panel
  // and its preview change as the popup closes, and it is stored.
  CHECK(r.tap(kPopupX(), kPopupItem(0, 0, static_cast<int>(other), 0)) == Refresh::Fast);
  CHECK(logged((std::string("ui: popup choose=\"") + fontFamilyName(other) + "\"").c_str()));
  CHECK(logged((std::string("ui: default font font=") + fontFamilyName(other) + " why=preferences").c_str()));
  CHECK(r.app.settings().fontFamily == other && fonts::familyInUse() == other);
  CHECK(fonts::kStandard.glyphs == fonts::family(other).standard->glyphs);
  CHECK(fonts::kBold.glyphs == fonts::family(other).bold->glyphs);
  CHECK(r.app.takeSettingsChanged());
  Screen after;
  Surface safter = after.surface(RenderMode::Mono);
  r.app.draw(safter, r.t);
  CHECK(before.px != after.px);
  renderBoth(r.app, r.t, "prefs-text-other-font");
  // Choosing it again changes nothing.
  CHECK(r.tap(320, rowY(other)) == Refresh::Fast);
  CHECK(r.tap(kPopupX(), kPopupItem(0, 0, static_cast<int>(other), 0)) != Refresh::None);
  CHECK(!r.app.takeSettingsChanged());
  // An App started from settings that hold a family draws in it.
  {
    Settings held = testDefaults();
    held.fontFamily = other;
    Rig again(held);
    CHECK(fonts::familyInUse() == other);
  }
  // Back to the family the tests run in.
  CHECK(r.tap(320, rowY(other)) == Refresh::Fast);
  CHECK(r.tap(kPopupX(), kPopupItem(0, 0, static_cast<int>(testFamily), 0)) == Refresh::Fast);
  CHECK(fonts::familyInUse() == testFamily && r.app.settings().fontFamily == testFamily);
  CHECK(r.app.takeSettingsChanged());

  // Default restores Classic; again, it changes nothing. In Classic, Thin
  // first, so it has something to restore.
  if (testFamily == FontFamily::Classic) {
    r.tap(320, rowY(FontFamily::Classic));
    r.tap(kPopupX(), kPopupItem(0, 0, static_cast<int>(FontFamily::Thin), 0));
    CHECK(r.app.settings().fontFamily == FontFamily::Thin);
  }
  logLines.clear();
  CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
  CHECK(logged("ui: default font font=Classic why=default"));
  CHECK(fonts::familyInUse() == FontFamily::Classic);
  CHECK(logged("ui: text default changed=1"));
  CHECK(r.app.settings().fontFamily == FontFamily::Classic);
  CHECK(r.app.takeSettingsChanged());
  CHECK(tapLowerLeft(r, 1) == Refresh::None);
  fonts::useFamily(testFamily);

  // The panel picker switches panels, in the index's order: Display,
  // General, Light, Storage, Wi-Fi, Buttons, Keyboard, Text.
  CHECK(pickPanel(r, 1) != Refresh::None);  // General (fast, or full on a 5th close)
  CHECK(r.at("screen=prefs:general"));
  CHECK(logged("ui: prefs panel=general from=picker"));
  CHECK(pickPanel(r, 7) != Refresh::None);  // Text
  CHECK(r.at("screen=prefs:text"));
}

// The pixel fonts (docs/fonts.md): every family's four text styles and the
// display digits, their names in the specimen, and what each must hold.
struct NamedFont {
  const Font* font;
  const char* name;
  bool text;  // one of the four text styles, with every glyph
};
std::vector<NamedFont> familyFonts(FontFamily fam) {
  const fonts::Family& f = fonts::family(fam);
  return {{f.standard, "Standard", true}, {f.bold, "Bold", true}};
}
const NamedFont kDigitFonts[] = {
    {&fonts::kDigitsMedium, "Digits Medium", false},
    {&fonts::kDigitsLarge, "Digits Large", false},
};
std::vector<NamedFont> allFonts() {
  std::vector<NamedFont> out;
  for (int k = 0; k < kFontFamilyCount; ++k)
    for (const NamedFont& n : familyFonts(static_cast<FontFamily>(k))) out.push_back(n);
  for (const NamedFont& n : kDigitFonts) out.push_back(n);
  out.push_back({&fonts::kGlance, "Glance", false});
  return out;
}
// The line each font lays out for (line_layout.h, docs/layout.md): its own
// line height; Classic's sizes at a 33 px line, and the touch floor under
// anything tapped at a shorter one.
void test_line_layout() {
  for (int k = 0; k < kFontFamilyCount; ++k) {
    const fonts::Family& f = fonts::family(static_cast<FontFamily>(k));
    CHECK(f.layoutLine == f.standard->lineHeight);
    CHECK(f.layoutLine == f.bold->lineHeight);
  }
  const LineLayout c = fonts::lineLayout(FontFamily::Classic);
  CHECK(c.titleH() == chrome::kTitleH && c.titleTextTop() == 11 && c.titleMid() == 28);
  CHECK(c.listTop() == 64 && c.rowH() == 62 && c.pitch() == 52 && c.ruleBelow() == 38);
  for (int v = 0; v < 800; ++v) CHECK(c.px(v) == v && c.below(v + 56) == v + 56);
  for (FontFamily f : {FontFamily::Thin, FontFamily::Block})
    CHECK(fonts::lineLayout(f).line == c.line);
  const LineLayout k = fonts::lineLayout(FontFamily::Compact);
  CHECK(k.line == 22);
  CHECK(k.titleH() == 48 && k.titleTextTop() == 11 && k.titleMid() == 24);
  CHECK(k.listTop() == 53 && k.rowH() == kTouchMin && k.pitch() == 35 && k.ruleBelow() == 25);
  // The floor binds a list's row (41 px by the line) and the title's band (35).
  CHECK(k.px(62) == 41 && k.px(52) == 35 && k.tapPad(62) == 1);
}

// Each family's stems, across, in its regular and its bold styles ("l").
struct FamilyStems {
  int regular, bold;
};
constexpr FamilyStems kFamilyStems[kFontFamilyCount] = {{3, 5}, {2, 3}, {2, 3}, {3, 5}};

// A glyph's ink: its bitmap's box, from the baseline (negative up).
struct Ink {
  int top, bottom;  // bottom: one past the lowest row
};
Ink inkOf(const Font& f, uint32_t cp) {
  const Glyph* g = findGlyph(f, cp);
  if (!g) return {0, 0};
  return {g->top, g->top + g->h};
}

void test_text_and_fonts() {
  CHECK(Surface::textWidth(fonts::kBold, "") == 0);
  // Every font has its glyphs in code order (findGlyph searches),
  // with the empty box as the fallback.
  for (const NamedFont& n : allFonts()) {
    const Font& f = *n.font;
    CHECK(f.fallback != nullptr && f.fallback->codepoint == 0xFFFD);
    for (int i = 1; i < f.count; ++i) CHECK(f.glyphs[i - 1].codepoint < f.glyphs[i].codepoint);
    for (int i = 0; i < f.count; ++i) {
      const Glyph& g = f.glyphs[i];
      // Every glyph keeps its ink inside the line and ends in a blank
      // column, its spacing; advances are whole pixels.
      CHECK(g.advance % 64 == 0);
      if (g.w == 0) continue;
      CHECK(g.left >= 0 && g.left + g.w < g.advance / 64);
      CHECK(g.top >= -f.ascent && g.top + g.h <= f.lineHeight - f.ascent);
    }
  }
  // The metrics. Classic and Thin: Palm's system fonts tripled. Standard
  // and Bold: a 33 px line, the baseline 27 px down, capitals 21 px,
  // x-height 15. Compact, Palm's doubled: 22, 18, 14 and 10. Block:
  // Classic's line, baseline and capitals with an x-height of 16. A family
  // is those two styles: Palm's Large and Large Bold were dropped
  // (2026-12-03).
  struct Metrics {
    int line, ascent, caps, xheight, descent;
  };
  // Glance, for text to glance at (Datebook's week bars): Palm's stdFont at
  // 1.5 times, a 16 px line, the baseline 13 px down, capitals 10 and a
  // descender of 3. One style, a limited set: a-z, A-Z, 0-9, space and
  // . , : ' - / & ( ), and the box; capitals and figures on the baseline at
  // the cap height, figures one width.
  {
    const Font& g = fonts::kGlance;
    CHECK(g.lineHeight == 16 && g.ascent == 13 && g.caps == 10 && g.descent == 3);
    std::string set = " &'(),-./0123456789:";
    for (char c = 'A'; c <= 'Z'; ++c) set += c;
    for (char c = 'a'; c <= 'z'; ++c) set += c;
    CHECK(g.count == static_cast<int>(set.size()) + 1);
    for (char c : set) CHECK(findGlyph(g, static_cast<unsigned char>(c)) != nullptr);
    CHECK(findGlyph(g, 0xE9) == nullptr);  // no accents: é draws as the box
    for (const char* c = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"; *c; ++c) {
      const Ink ink = inkOf(g, static_cast<unsigned char>(*c));
      CHECK(ink.top == -10 && ink.bottom == 0);
    }
    for (const char* c = "0123456789"; *c; ++c)
      CHECK(findGlyph(g, static_cast<unsigned char>(*c))->advance == findGlyph(g, '0')->advance);
  }
  const Metrics kText = {33, 27, 21, 15, 6};
  const Metrics kCompact = {22, 18, 14, 10, 4};
  const Metrics kBlock = {33, 27, 21, 16, 6};
  for (int fam = 0; fam < kFontFamilyCount; ++fam) {
    const std::vector<NamedFont> styles = familyFonts(static_cast<FontFamily>(fam));
    const FontFamily family = static_cast<FontFamily>(fam);
    CHECK(styles.size() == 2);
    const Metrics& m = family == FontFamily::Compact ? kCompact : family == FontFamily::Block ? kBlock : kText;
    for (int k = 0; k < 2; ++k) {
      const Font& f = *styles[static_cast<size_t>(k)].font;
      CHECK(f.lineHeight == m.line && f.ascent == m.ascent && f.caps == m.caps && f.descent == m.descent);
      // Every family holds the same characters as Classic, and the same
      // fallback box.
      const Font& classic = *familyFonts(FontFamily::Classic)[static_cast<size_t>(k)].font;
      CHECK(f.count == classic.count);
      for (int i = 0; i < f.count && i < classic.count; ++i) CHECK(f.glyphs[i].codepoint == classic.glyphs[i].codepoint);
      // Capitals and figures stand on the baseline at the cap height, and
      // the figures are all one width, so numbers line up; Block's
      // Standard and Bold give each figure its own width (owner,
      // 2026-12-03: "block-y, not monospaced"), its 1 narrower than its 0.
      for (const char* c = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"; *c; ++c) {
        const Ink ink = inkOf(f, static_cast<unsigned char>(*c));
        CHECK(ink.top == -m.caps && ink.bottom == 0);
      }
      const bool proportional = family == FontFamily::Block && k < 2;
      for (const char* c = "0123456789"; *c; ++c)
        CHECK(proportional || findGlyph(f, static_cast<unsigned char>(*c))->advance == findGlyph(f, '0')->advance);
      if (proportional) CHECK(findGlyph(f, '1')->advance < findGlyph(f, '0')->advance);
      // A number set in figure cells keeps its width whatever its figures
      // (the bar's clock), and in a font of one-width figures that is its
      // plain width.
      CHECK(Surface::textFiguresWidth(f, "1:11") == Surface::textFiguresWidth(f, "8:08"));
      CHECK(proportional ? Surface::textWidth(f, "1:11") < Surface::textFiguresWidth(f, "1:11")
                         : Surface::textWidth(f, "1:11") == Surface::textFiguresWidth(f, "1:11"));
      // Over i the accents are narrowed to the letter: ì and í take at most
      // 1 px more than i, î and ï at most 5; Ì and Í at most 1 px more than I.
      if (k < 2) {
        const int i = findGlyph(f, 'i')->advance / 64, I = findGlyph(f, 'I')->advance / 64;
        for (uint32_t c : {0xECu, 0xEDu}) CHECK(findGlyph(f, c)->advance / 64 <= i + 1);
        for (uint32_t c : {0xEEu, 0xEFu}) CHECK(findGlyph(f, c)->advance / 64 <= i + 5);
        for (uint32_t c : {0xCCu, 0xCDu}) CHECK(findGlyph(f, c)->advance / 64 <= I + 1);
      }
      for (const char* c = "acemnorsuvwxz"; *c; ++c) {
        const Ink ink = inkOf(f, static_cast<unsigned char>(*c));
        CHECK(ink.top == -m.xheight && ink.bottom == 0);
      }
      for (const char* c = "bdhkl"; *c; ++c) {
        const Ink ink = inkOf(f, static_cast<unsigned char>(*c));
        CHECK(ink.top == -m.caps && ink.bottom == 0);
      }
      for (const char* c = "gjpqy"; *c; ++c) CHECK(inkOf(f, static_cast<unsigned char>(*c)).bottom == m.descent);
      // Stems: Classic's Standard 3 px across, its Bold 5; Thin's 2 and 3;
      // Compact's 2 and 3; Block's 3 and 5 ("I", since its "l" has a foot;
      // Compact's l has one too, so there it is "i", whose dot is as wide).
      const Glyph* l = findGlyph(f, family == FontFamily::Block     ? 'I'
                                    : family == FontFamily::Compact ? 'i'
                                                                    : 'l');
      CHECK(l->w == (k == 1 ? kFamilyStems[fam].bold : kFamilyStems[fam].regular));
      // The text styles hold printable ASCII, Latin-1 and every other
      // character the firmware draws.
      for (uint32_t c = 0x20; c < 0x7F; ++c) CHECK(findGlyph(f, c) != nullptr);
      for (uint32_t c = 0xA0; c <= 0xFF; ++c) CHECK(findGlyph(f, c) != nullptr);
      for (uint32_t c : {0x2013u, 0x2014u, 0x2018u, 0x2019u, 0x201Cu, 0x201Du, 0x2022u, 0x2026u, 0x20ACu, 0x2122u,
                         0x2190u, 0x2191u, 0x2192u, 0x2193u, 0x2212u, 0x25B2u, 0x25BCu})
        CHECK(findGlyph(f, c) != nullptr);
    }
    // The bold is wider by its stems, never narrower.
    CHECK(Surface::textWidth(*styles[1].font, "Memos") > Surface::textWidth(*styles[0].font, "Memos"));
  }
  // Thin is lighter than Classic: less ink in both styles, on the same
  // metrics.
  for (int k = 0; k < 2; ++k) {
    auto ink = [](const Font& f) {
      long n = 0;
      for (int i = 0; i < f.count; ++i)
        for (int b = 0; b < f.glyphs[i].w * f.glyphs[i].h; ++b)
          n += (f.bits[f.glyphs[i].offset + b / 8] >> (7 - b % 8)) & 1;
      return n;
    };
    CHECK(ink(*familyFonts(FontFamily::Thin)[static_cast<size_t>(k)].font) <
          ink(*familyFonts(FontFamily::Classic)[static_cast<size_t>(k)].font));
  }
  // Block's Standard and Bold are its own, and set wider than Classic's.
  CHECK(fonts::family(FontFamily::Block).standard == &fonts::block::kStandard);
  CHECK(fonts::family(FontFamily::Block).bold == &fonts::block::kBold);
  for (int k = 0; k < 2; ++k) {
    const Font& b = *familyFonts(FontFamily::Block)[static_cast<size_t>(k)].font;
    const Font& c = *familyFonts(FontFamily::Classic)[static_cast<size_t>(k)].font;
    CHECK(Surface::textWidth(b, "The quick brown fox jumps over the lazy dog") >
          Surface::textWidth(c, "The quick brown fox jumps over the lazy dog"));
  }

  // Compact is the small family: a line of it is shorter and narrower than
  // Classic's, so more text fits.
  for (int k = 0; k < 2; ++k) {
    const Font& m = *familyFonts(FontFamily::Compact)[static_cast<size_t>(k)].font;
    const Font& c = *familyFonts(FontFamily::Classic)[static_cast<size_t>(k)].font;
    CHECK(m.lineHeight < c.lineHeight);
    CHECK(Surface::textWidth(m, "The quick brown fox jumps over the lazy dog") <
          Surface::textWidth(c, "The quick brown fox jumps over the lazy dog"));
  }

  // The family in use is the tests' (testFamily), and its two styles are
  // the fonts every screen draws in.
  CHECK(fonts::familyInUse() == testFamily);
  CHECK(fonts::kStandard.glyphs == fonts::family(testFamily).standard->glyphs);
  CHECK(fonts::kBold.glyphs == fonts::family(testFamily).bold->glyphs);
  CHECK(fonts::kBold.lineHeight == fonts::family(testFamily).bold->lineHeight);
  // useFamily rewrites them in place: a pointer held across a change
  // draws in the new family.
  {
    const Font* held = &fonts::kStandard;
    fonts::useFamily(FontFamily::Thin);
    CHECK(held->glyphs == fonts::thin::kStandard.glyphs && fonts::familyInUse() == FontFamily::Thin);
    fonts::useFamily(FontFamily::Classic);
    CHECK(held->glyphs == fonts::classic::kStandard.glyphs && fonts::familyInUse() == FontFamily::Classic);
    fonts::useFamily(testFamily);
  }

  // The display digits: the time's and Calc's characters.
  for (const char* c = "0123456789:.-"; *c; ++c) {
    CHECK(findGlyph(fonts::kDigitsLarge, static_cast<unsigned char>(*c)) != nullptr);
    CHECK(findGlyph(fonts::kDigitsMedium, static_cast<unsigned char>(*c)) != nullptr);
  }
  CHECK(findGlyph(fonts::kDigitsLarge, 0x2212) && findGlyph(fonts::kDigitsMedium, 0x2212));
  for (uint32_t c = 0x20; c < 0x7F; ++c) CHECK(findGlyph(fonts::kDigitsMedium, c) != nullptr);
  // The big digits: 87 px, Clock's and Set Time's, in the box Inter's had.
  CHECK(inkOf(fonts::kDigitsLarge, '8').top == -87 && inkOf(fonts::kDigitsLarge, '8').bottom == 0);
  CHECK(inkOf(fonts::kDigitsMedium, '8').top == -36 && inkOf(fonts::kDigitsMedium, '8').bottom == 0);

  // A character the font lacks draws as the empty box, and is measured so.
  const int box = fonts::kStandard.fallback->advance / 64;
  CHECK(Surface::textWidth(fonts::kStandard, "\xE4\xB8\xAD") == box);  // U+4E2D
  CHECK(Surface::textWidth(fonts::kDigitsLarge, "2x9") ==
        Surface::textWidth(fonts::kDigitsLarge, "29") + fonts::kDigitsLarge.fallback->advance / 64);
  // Tracking adds whole pixels between letters, not after the last.
  const int plain = Surface::textWidth(fonts::kStandard, "Notes");
  CHECK(Surface::textWidth(fonts::kStandard, "Notes", 1) == plain + 4);
  CHECK(Surface::textWidth(fonts::kStandard, "N", 2) == Surface::textWidth(fonts::kStandard, "N"));

  // Drawn as whole pixels: "l" in Standard is a block of the stem's width
  // (3 px in Classic and Block, 2 in Thin and Compact) and the cap height
  // (21 px, 14 in Compact) on the baseline, in Mono and Gray4 alike. In
  // Block, whose "l" has a foot, "I". Compact's "l" has a foot too, in its
  // last 2 rows, which this leaves out: the stem is the block above it.
  const int stem = kFamilyStems[static_cast<int>(testFamily)].regular;
  const char stemChar = testFamily == FontFamily::Block ? 'I' : 'l';
  const char stemText[2] = {stemChar, 0};
  const Glyph* lg = findGlyph(fonts::kStandard, static_cast<unsigned char>(stemChar));
  const int base = fonts::kStandard.ascent, caps = -lg->top;
  CHECK(caps == (testFamily == FontFamily::Compact ? 14 : 21));
  const int foot = testFamily == FontFamily::Compact ? 2 : 0;
  for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
    Screen sc;
    Surface s = sc.surface(m);
    s.clear(kWhite);
    CHECK(s.text(fonts::kStandard, 10, 100, stemText, kBlack) == 10 + lg->advance / 64);
    int ink = 0;
    for (int y = 90; y < 140; ++y)
      for (int x = 5; x < 20; ++x) {
        if (y >= 100 + base - foot && y < 100 + base) continue;
        const bool in = x >= 10 + lg->left && x < 10 + lg->left + stem && y >= 100 + base - caps && y < 100 + base;
        CHECK(s.at(x, y) == (in ? kBlack : kWhite));
        ink += s.at(x, y) == kBlack;
      }
    CHECK(ink == stem * (caps - foot));
    // A clip cuts a glyph at whole pixels.
    s.clear(kWhite);
    s.setClip({0, 0, 11 + lg->left, 800});
    s.text(fonts::kStandard, 10, 100, stemText, kBlack);
    CHECK(s.at(10 + lg->left, 110) == kBlack && s.at(11 + lg->left, 110) == kWhite);
  }

  // The launcher's labels: a pixel apart with Wide spacing.
  CHECK(labelTracking(LabelSpacing::Normal) == 0 && labelTracking(LabelSpacing::Wide) == 1);
  for (AppId a : kApps)
    for (const char* c = appName(a); *c; ++c) CHECK(findGlyph(fonts::kStandard, *c) != nullptr);
}

// Text measuring and the editor's caret with the 3x fonts and UTF-8: a
// character's width is on its first byte, the caret never lands inside
// one, and Delete takes a whole character.
// A text too long for its place is cut between characters, however many
// bytes each is: what is left of it is the beginning of it, and the next
// byte begins a character.
void test_text_cut() {
  for (const char* letter : {"a", "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x90\xA8"}) {  // a, é, €, and one of four bytes
    std::string text;
    for (int i = 0; i < 24; ++i) text += i % 5 == 4 ? " " : letter;
    for (const FontFamily fam : {FontFamily::Classic, FontFamily::Thin, FontFamily::Compact, FontFamily::Block}) {
      const Font& f = *fonts::family(fam).standard;
      const int whole = Surface::textWidth(f, text.c_str());
      CHECK(fitted(f, text, whole) == text);
      for (int w = Surface::textWidth(f, "\xE2\x80\xA6"); w < whole; ++w) {
        const std::string cut = fitted(f, text, w);
        CHECK(cut.size() >= 3 && cut.substr(cut.size() - 3) == "\xE2\x80\xA6");  // …
        const std::string left = cut.substr(0, cut.size() - 3);
        CHECK(text.compare(0, left.size(), left) == 0 && left.size() < text.size());
        CHECK((static_cast<unsigned char>(text[left.size()]) & 0xC0) != 0x80);
        CHECK(Surface::textWidth(f, cut.c_str()) <= w);
      }
    }
  }
  std::string s = "\xC3\xA9\xE2\x82\xAC\xF0\x9F\x90\xA8z";
  for (const size_t left : {9, 5, 2, 0, 0}) {
    dropLastCharacter(s);
    CHECK(s.size() == left);
  }
}

void test_text_utf8() {
  const Font& f = fonts::kStandard;
  const std::string s = "caf\xC3\xA9 ok";  // "café ok"
  const int e = findGlyph(f, 0xE9)->advance / 64;
  CHECK(textSpanWidth(f, s, 0, 5) == Surface::textWidth(f, "caf\xC3\xA9"));
  CHECK(textSpanWidth(f, s, 3, 5) == e);
  std::vector<TextLine> lines;
  wrapText(f, s, 400, lines);
  CHECK(lines.size() == 1 && lines[0].start == 0 && lines[0].end == static_cast<int>(s.size()));
  // Every x lands on a character's start, never on the é's second byte.
  for (int x = 0; x < 120; ++x) CHECK(offsetAtX(f, s, lines[0], x) != 4);
  const int cafW = textSpanWidth(f, s, 0, 3);
  CHECK(offsetAtX(f, s, lines[0], cafW + 1) == 3);
  CHECK(offsetAtX(f, s, lines[0], cafW + e - 1) == 5);
  CHECK(charStartBefore(s, 5) == 3 && charStartBefore(s, 3) == 2 && charStartBefore(s, 0) == 0);
  // A word too long for its line breaks between characters, not inside one.
  const std::string longWord = "\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9\xC3\xA9";
  wrapText(f, longWord, 3 * e, lines);
  CHECK(lines.size() == 2 && lines[0].end == 6 && lines[1].start == 6);
  // The width text draws and the width the editor measures agree.
  const std::string mixed = "Tasks \xE2\x80\x94 \xC2\xBD done\xE2\x80\xA6";
  CHECK(textSpanWidth(f, mixed, 0, static_cast<int>(mixed.size())) == Surface::textWidth(f, mixed.c_str()));
}

// Every glyph of every font, 1:1, a sheet for each family's four styles
// (ui-mono-font-specimen-<family>.png) and one for the display digits
// (ui-mono-font-specimen-digits.png), and each font at 4x
// (ui-mono-font-specimen-<family>-<font>-4x.png), as Mono and Gray4 show
// them. Written once, in the run in Classic: they do not depend on the
// family in use.
void render_font_specimen() {
  if (outDir.empty() || testFamily != FontFamily::Classic) return;
  constexpr int kW = 480, kPad = 8, kHeadH = 40, kGap = 2;
  std::vector<uint8_t> scratch(static_cast<size_t>(kScreenW) * kScreenH);
  Surface sc(scratch.data(), RenderMode::Mono);
  // Lays out one font's glyphs in rows across kW: each row's glyph indices.
  auto rowsOf = [&](const Font& f) {
    std::vector<std::vector<int>> rows(1);
    int x = kPad;
    for (int i = 0; i < f.count; ++i) {
      const int adv = f.glyphs[i].advance / 64 + kGap;
      if (x + adv > kW - kPad && !rows.back().empty()) {
        rows.emplace_back();
        x = kPad;
      }
      rows.back().push_back(i);
      x += adv;
    }
    return rows;
  };
  auto drawRow = [&](const Font& f, const std::vector<int>& idx) {
    sc.clear(kWhite);
    int x = kPad;
    for (int i : idx) {
      char utf8[5] = {};
      const uint32_t cp = f.glyphs[i].codepoint;
      if (cp < 0x80) {
        utf8[0] = static_cast<char>(cp);
      } else if (cp < 0x800) {
        utf8[0] = static_cast<char>(0xC0 | (cp >> 6));
        utf8[1] = static_cast<char>(0x80 | (cp & 0x3F));
      } else {
        utf8[0] = static_cast<char>(0xE0 | (cp >> 12));
        utf8[1] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        utf8[2] = static_cast<char>(0x80 | (cp & 0x3F));
      }
      // A light tick under each glyph's advance shows its spacing.
      sc.fill({x, f.lineHeight, f.glyphs[i].advance / 64, 1}, kLight);
      sc.text(f, x, 0, utf8, kBlack);
      x += f.glyphs[i].advance / 64 + kGap;
    }
  };
  auto sheetOf = [&](const std::vector<NamedFont>& set, const std::string& name) {
    int total = 0;
    for (const NamedFont& n : set) total += kHeadH + static_cast<int>(rowsOf(*n.font).size()) * (n.font->lineHeight + 4);
    Sheet sheet(kW, total);
    int y = 0;
    for (const NamedFont& n : set) {
      const Font& f = *n.font;
      sc.clear(kWhite);
      char head[64];
      std::snprintf(head, sizeof(head), "%s, %d glyphs", n.name, f.count);
      sc.text(fonts::kBold, kPad, 4, head, kBlack);
      sc.fill({0, kHeadH - 3, kW, 2}, kBlack);
      sheet.blit(sc, 0, 0, kW, kHeadH, 0, y);
      y += kHeadH;
      const auto rows = rowsOf(f);
      // The same rows 4x, a sheet of their own.
      constexpr int kZ = 4;
      Sheet zoom(kW * kZ, static_cast<int>(rows.size()) * (f.lineHeight + 4) * kZ);
      int zy = 0;
      for (const auto& r : rows) {
        drawRow(f, r);
        sheet.blit(sc, 0, 0, kW, f.lineHeight + 4, 0, y);
        zoom.blitZoom(sc, 0, 0, kW, f.lineHeight + 4, 0, zy, kZ);
        y += f.lineHeight + 4;
        zy += (f.lineHeight + 4) * kZ;
      }
      std::string slug = n.name;
      for (char& c : slug) c = c == ' ' ? '-' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (slug.rfind(name + "-", 0) == 0) slug.erase(0, name.size() + 1);  // "digits-large", not "digits-digits-large"
      const std::string file = slug == name ? name : name + "-" + slug;  // "glance", not "glance-glance"
      for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) CHECK(zoom.writeTo("font-specimen-" + file + "-4x", m));
    }
    CHECK(y == total);
    for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) CHECK(sheet.writeTo("font-specimen-" + name, m));
  };
  for (int k = 0; k < kFontFamilyCount; ++k) {
    std::string name = fontFamilyName(static_cast<FontFamily>(k));
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    sheetOf(familyFonts(static_cast<FontFamily>(k)), name);
  }
  sheetOf({kDigitFonts[0], kDigitFonts[1]}, "digits");
  sheetOf({{&fonts::kGlance, "Glance", false}}, "glance");
  // The accents over i, narrowed to the letter: a line in each font's
  // Standard and Bold at the panel's pixels (ui-mono-accents-over-i.png),
  // and the same at 2x (ui-mono-accents-over-i-2x.png).
  {
    const char* line = "naïve, Ísland, ìtem, ímpar";
    constexpr int kLineH = 40, kZ = 2;
    const int n = kFontFamilyCount * 2;
    Sheet one(kW, n * kLineH), two(kW * kZ, n * kLineH * kZ);
    for (int k = 0; k < kFontFamilyCount; ++k)
      for (int b = 0; b < 2; ++b) {
        const Font& f = *familyFonts(static_cast<FontFamily>(k))[static_cast<size_t>(b)].font;
        sc.clear(kWhite);
        sc.text(f, kPad, 0, line, kBlack);
        const int y = (k * 2 + b) * kLineH;
        one.blit(sc, 0, 0, kW, kLineH, 0, y);
        two.blitZoom(sc, 0, 0, kW, kLineH, 0, y * kZ, kZ);
      }
    CHECK(one.writeTo("accents-over-i", RenderMode::Mono));
    CHECK(two.writeTo("accents-over-i-2x", RenderMode::Mono));
  }
}

void test_keys_and_remapped_controls() {
  Settings s = testDefaults();
  Rig r(s);
  // Right button pages down, Left pages up, on a launcher of two pages.
  r.app.setLauncherApps(longLauncher());
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=2/2"));
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/2"));
  CHECK(logged("ui: key right action=\"Page down\""));
  r.app.setLauncherApps(organizerLauncherApps());
  // The bottom button on the launcher steps through its categories
  // (test_launcher_categories).
  // From a menu, the bottom button closes it and leaves the app, with a
  // full refresh.
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  r.after();
  r.tap(kBarMenu, kBarY);
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  // From a menu on the launcher, Home only closes it: a close.
  r.tap(kBarMenu, kBarY);
  CHECK(r.key(Key::BottomButton) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  // Side keys do nothing while a menu is open; a bar slot's page closes it.
  r.tap(kBarMenu, kBarY);
  CHECK(r.key(Key::RightButton) == Refresh::None);
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));

  // A bottom button set to Menu opens the menu; slot 1, given Home first,
  // goes home.
  CHECK(setControlAction(s.buttons, kDefaultBarSlots, Control::BarSlot1, ButtonAction::Home) == SetResult::Changed);
  CHECK(setControlAction(s.buttons, kDefaultBarSlots, Control::BottomButton, ButtonAction::Menu) == SetResult::Changed);
  Rig m(s);
  m.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  m.after();
  CHECK(m.key(Key::BottomButton) == Refresh::Fast);
  CHECK(m.at("screen=memos page=1/1 overlay=menu"));
  CHECK(m.key(Key::BottomButton) == Refresh::Fast);
  CHECK(m.tap(kBarMenu, kBarY) == Refresh::Full);
  CHECK(m.at("screen=launcher"));
  renderBoth(m.app, m.t, "launcher-bar-home-in-slot-1");
  // A side button set to Keyboard opens the keyboard, and closes it; Time
  // does nothing.
  setControlAction(s.buttons, kDefaultBarSlots, Control::LeftButton, ButtonAction::Keyboard);
  setControlAction(s.buttons, kDefaultBarSlots, Control::RightButton, ButtonAction::Time);
  Rig k(s);
  CHECK(k.key(Key::RightButton) == Refresh::None);
  CHECK(k.key(Key::LeftButton) == Refresh::Fast);
  CHECK(k.where() == "screen=launcher page=1/1 overlay=none kb=letters");
  CHECK(k.key(Key::LeftButton) == Refresh::Fast);
  CHECK(k.where() == "screen=launcher page=1/1 overlay=none");
}

// --- Memos ------------------------------------------------------------------------

void test_text_wrap() {
  const Font& f = fonts::kStandard;
  std::vector<TextLine> l;
  wrapText(f, "", 436, l);
  CHECK(l.size() == 1 && l[0].start == 0 && l[0].end == 0);
  wrapText(f, "Rice\nTea\n", 436, l);
  CHECK(l.size() == 3);
  CHECK(l[0].start == 0 && l[0].end == 4 && l[1].start == 5 && l[1].end == 8 && l[2].start == 9 && l[2].end == 9);
  // A long line wraps after its last space that fits; the space hangs.
  const std::string t = "Keys to leave with a neighbour and a note for the plants";
  wrapText(f, t, 436, l);
  // Two lines in Classic, Thin and Compact; three in Block, which is wider.
  CHECK(l.size() == (testFamily == FontFamily::Block ? 3u : 2u));
  for (size_t i = 0; i + 1 < l.size(); ++i) {
    CHECK(t[static_cast<size_t>(l[i].end - 1)] == ' ' && l[i + 1].start == l[i].end);
    CHECK(textSpanWidth(f, t, l[i].start, l[i].end - 1) <= 436);
  }
  // A word wider than the line breaks where it stops fitting.
  const std::string w(60, 'm');
  wrapText(f, w, 436, l);
  CHECK(l.size() >= 2 && textSpanWidth(f, w, l[0].start, l[0].end) <= 436 && l[1].start == l[0].end);
  // The cursor's line, and the offset nearest a point.
  wrapText(f, "Rice\nTea", 436, l);
  CHECK(lineOfOffset(l, 0) == 0 && lineOfOffset(l, 4) == 0 && lineOfOffset(l, 5) == 1 && lineOfOffset(l, 8) == 1);
  CHECK(offsetAtX(f, "Rice\nTea", l[0], 0) == 0);
  CHECK(offsetAtX(f, "Rice\nTea", l[0], 400) == 4);
  CHECK(offsetAtX(f, "Rice\nTea", l[1], textSpanWidth(f, "Rice\nTea", 5, 6) + 1) == 6);
}

void test_memo_records() {
  Memo m;
  m.id = 42;
  m.text = "Grocery list\nTea";
  std::vector<uint8_t> b;
  encodeMemo(m, b);
  CHECK(memoRecordName(42) == "memo-0000002a");
  CHECK(b.size() == 4 + 1 + 4 + 4 + m.text.size() + 4);
  CHECK(b[4] == kMemoFormatVersion);
  Memo back;
  CHECK(decodeMemo(b.data(), b.size(), back));
  CHECK(back.id == 42 && back.text == m.text);
  // Any flipped bit, a short record, or another version is rejected.
  for (size_t i = 0; i < b.size(); ++i) {
    std::vector<uint8_t> bad = b;
    bad[i] ^= 0x10;
    Memo out;
    CHECK(!decodeMemo(bad.data(), bad.size(), out));
  }
  CHECK(!decodeMemo(b.data(), b.size() - 1, back));

  // A first run seeds the placeholders as ordinary memos, in one write.
  TestStore store;
  MemoBook book(&store.memos, nullptr, collect);
  MemoBook::LoadReport r = book.load();
  CHECK(r.storeOk && r.seeded && r.loaded == 0 && r.damaged == 0);
  CHECK(book.count() == seedMemoCount() && book.count() == 9);
  CHECK(store.files.files.size() == 1 && store.files.files.count("memos.db") == 1);
  CHECK(book.at(2).text.rfind("Packing for the trip\n", 0) == 0);
  CHECK(book.at(0).id == 1 && book.at(8).id == 9);
  CHECK(store.memos.at(0).title == "Grocery list" && store.memos.at(0).rev == 1);
  // A restart loads them, and seeds nothing.
  store::Collection again("memos", &store.files, testEnv());
  MemoBook againBook(&again);
  r = againBook.load();
  CHECK(!r.seeded && r.loaded == 9 && againBook.count() == 9);
  // Saving a new memo gives a new id; editing one keeps its id and moves
  // its rev on.
  bool stored = false;
  const int i = againBook.save(0, "New one", stored);
  CHECK(stored && i == 9 && againBook.at(i).id == 10);
  CHECK(againBook.save(1, "Grocery list\nMilk", stored) == 0 && stored);
  CHECK(again.at(0).rev == 2);
  // Deleting every memo leaves them deleted after a restart: the file says
  // this is not a first run.
  while (againBook.count() > 0) CHECK(againBook.remove(againBook.at(0).id));
  store::Collection emptied("memos", &store.files, testEnv());
  MemoBook empty(&emptied);
  r = empty.load();
  CHECK(!r.seeded && empty.count() == 0);
  // Ids are not reused after a delete while the deletion is remembered:
  // the counting source gives 1 to 10 again, all taken, so 11.
  nextTestId = 0;
  CHECK(empty.at(empty.save(0, "After", stored)).id == 11);
  // With no collection, memos live in memory, from the placeholders.
  MemoBook memory(nullptr);
  r = memory.load();
  CHECK(r.seeded && memory.count() == 9);
  CHECK(memory.at(memory.save(0, "Kept", stored)).text == "Kept" && stored);
  // A store that refuses writes: the memo stays in memory, not stored.
  TestStore refusing;
  MemoBook refused(&refusing.memos);
  refused.load();
  refusing.files.failAll = true;
  CHECK(refused.save(0, "Kept in memory", stored) == 9 && !stored);
  CHECK(refused.count() == 10);
}

// Moving the old memo files into the store: every memo that decodes, with
// its id and order; read back from flash; only then the old files removed.
void test_memo_migration() {
  auto oldFile = [](MemoryRecordStore& legacy, uint32_t id, const char* text) {
    Memo m;
    m.id = id;
    m.text = text;
    std::vector<uint8_t> b;
    encodeMemo(m, b);
    legacy.records[memoRecordName(id)] = b;
  };
  MemoryRecordStore legacy;
  oldFile(legacy, 3, "Third\nmade third");
  oldFile(legacy, 1, "First");
  oldFile(legacy, 12, "Typed by the owner\nkeep me");
  legacy.records["memos"] = {'X', '4', 'M', 'B', 1, 13, 0, 0, 0, 0, 0, 0, 0};
  legacy.records["memo-00000063"] = {1, 2, 3};  // damaged: left where it is
  legacy.records["notes.txt"] = {'x'};          // not a memo: left alone
  TestStore store;
  logLines.clear();
  MemoBook book(&store.memos, &legacy, collect);
  MemoBook::LoadReport r = book.load();
  CHECK(r.legacyFound == 3 && r.legacyDamaged == 1 && r.legacyMoved == 3 && r.legacyVerified == 3);
  // Three memo files and the book record removed; the rest left.
  CHECK(r.legacyRemoved == 4);
  CHECK(logged("ui: memos migrate found=3 damaged=1 moved=3 verified=3 removed=4 wrote=1 read_back=1"));
  CHECK(legacy.records.size() == 2 && legacy.records.count("memo-00000063") && legacy.records.count("notes.txt"));
  // Not a first run: nothing seeded. In their old order, with their ids.
  CHECK(!r.seeded && book.count() == 3);
  CHECK(book.at(0).id == 1 && book.at(1).id == 3 && book.at(2).id == 12);
  CHECK(book.at(2).text == "Typed by the owner\nkeep me");
  CHECK(store.memos.at(2).title == "Typed by the owner");
  // No times: they were not known.
  CHECK(store.memos.at(0).created == store::kNoTime);
  // Every one waits for its card copy.
  CHECK(store.memos.pendingCount() == 3);
  // A restart: they are there, and nothing moves again.
  store::Collection again("memos", &store.files, testEnv());
  MemoBook second(&again, &legacy, collect);
  r = second.load();
  CHECK(r.legacyFound == 0 && r.legacyMoved == 0 && second.count() == 3);

  // A run cut off after the write, before the removals: the next run adds
  // nothing twice, and removes the old files then.
  MemoryRecordStore legacy2;
  oldFile(legacy2, 1, "One");
  oldFile(legacy2, 2, "Two");
  TestStore store2;
  {
    MemoBook first(&store2.memos, nullptr);
    std::vector<store::Record> recs(1);
    recs[0].id = 1;
    recs[0].body = "One";
    store2.memos.load();
    store2.memos.insert(recs);
  }
  store::Collection c2("memos", &store2.files, testEnv());
  MemoBook resumed(&c2, &legacy2, collect);
  r = resumed.load();
  CHECK(r.legacyFound == 2 && r.legacyMoved == 1 && r.legacyVerified == 2 && r.legacyRemoved == 2);
  CHECK(resumed.count() == 2 && legacy2.records.empty());

  // A flash that refuses the write: nothing is removed.
  MemoryRecordStore legacy3;
  oldFile(legacy3, 5, "Five");
  TestStore store3;
  store3.files.failAll = true;
  MemoBook refused(&store3.memos, &legacy3, collect);
  r = refused.load();
  CHECK(r.legacyFound == 1 && r.legacyRemoved == 0 && legacy3.records.size() == 1);
  CHECK(refused.count() == 1 && refused.at(0).text == "Five");

  // Only a book record, every memo deleted before this build: no memos,
  // nothing seeded, now or after a restart.
  MemoryRecordStore legacy4;
  legacy4.records["memos"] = {'X', '4', 'M', 'B', 1, 13, 0, 0, 0, 0, 0, 0, 0};
  TestStore store4;
  MemoBook emptyBook(&store4.memos, &legacy4, collect);
  r = emptyBook.load();
  CHECK(!r.seeded && emptyBook.count() == 0 && legacy4.records.empty());
  store::Collection c4("memos", &store4.files, testEnv());
  MemoBook emptyAgain(&c4);
  CHECK(!emptyAgain.load().seeded && emptyAgain.count() == 0);
}

// A memo's rows: line `row` of the text area, and its text top.
int kMemoRowY(int row) { return memoLineY(row); }
// Key centers in the letters layout (design row 1b).
struct KeyAt {
  int x, y;
};
KeyAt keyOf(char c) {
  for (keyboard::Layout l : {keyboard::Layout::Letters, keyboard::Layout::Numbers, keyboard::Layout::Symbols})
    for (int i = 0; i < keyboard::keyCount(l); ++i) {
      const keyboard::Key& k = keyboard::keyAt(l, i);
      if (k.kind == keyboard::KeyKind::Char && k.ch == c) return {k.box.x + k.box.w / 2, k.box.y + k.box.h / 2};
    }
  return {0, 0};
}
constexpr KeyAt kShift = {41, 618}, kDel = {440, 618}, kSpace = {217, 680}, kReturn = {430, 680};
constexpr KeyAt kLayoutKey = {51, 680};   // 123 / ABC
constexpr KeyAt kHideKey = {120, 680};    // Hide, between 123 and space
constexpr KeyAt kSymbolsKey = {40, 618};  // #+= / 123 on the numbers and symbols layouts

void test_keyboard_layout() {
  using keyboard::Layout;
  // Letters: ten keys of 45 x 56 across the top row, 2 px apart, QWERTY.
  CHECK(keyboard::keyCount(Layout::Letters) == 10 + 9 + 9 + 5);
  // The bottom row: 123, Hide (a key's width, from the space bar), space,
  // a full stop and return, in every layout.
  for (Layout l : {Layout::Letters, Layout::Numbers, Layout::Symbols, Layout::LettersAbc}) {
    const keyboard::Key* hide = keyboard::keyHit(l, kHideKey.x, kHideKey.y);
    CHECK(hide && hide->kind == keyboard::KeyKind::Hide && hide->box.x == 98 && hide->box.w == 45);
    const keyboard::Key* space = keyboard::keyHit(l, kSpace.x, kSpace.y);
    CHECK(space && space->kind == keyboard::KeyKind::Space && space->box.x == 145 && space->box.right() == 337);
    // A dialog's keyboard, without Hide: the space bar from 98 to 337, a
    // tap where Hide would be on it, and one key fewer.
    CHECK(keyboard::keyCount(l, false) == keyboard::keyCount(l) - 1);
    for (const KeyAt at : {kHideKey, kSpace}) {
      const keyboard::Key* k = keyboard::keyHit(l, at.x, at.y, false);
      CHECK(k && k->kind == keyboard::KeyKind::Space && k->box.x == 98 && k->box.right() == 337);
    }
    for (int i = 0; i < keyboard::keyCount(l, false); ++i)
      CHECK(keyboard::keyAt(l, i, false).kind != keyboard::KeyKind::Hide);
  }
  for (int i = 0; i < 10; ++i) {
    const keyboard::Key& k = keyboard::keyAt(Layout::Letters, i);
    CHECK(k.box.w == 45 && k.box.h == 56 && k.box.x == 6 + 47 * i && k.box.y == 466);
    CHECK(k.ch == "qwertyuiop"[i]);
  }
  // Every key sits between the dock's rule and the device bar.
  for (Layout l : {Layout::Letters, Layout::Numbers, Layout::Symbols})
    for (int i = 0; i < keyboard::keyCount(l); ++i) {
      const Rect& r = keyboard::keyAt(l, i).box;
      CHECK(r.y >= 460 && r.bottom() <= 720 && r.x >= 0 && r.right() <= 480);
      // A tap at a key's center hits it.
      CHECK(keyboard::keyHit(l, r.x + r.w / 2, r.y + r.h / 2) == &keyboard::keyAt(l, i));
    }
  // A tap in the gap between two keys still hits one of them.
  CHECK(keyboard::keyHit(Layout::Letters, 52, 494) != nullptr);
  CHECK(keyboard::keyHit(Layout::Letters, 240, 400) == nullptr);
  // Every character the keyboard types is in the memo font.
  for (Layout l : {Layout::Letters, Layout::Numbers, Layout::Symbols})
    for (int i = 0; i < keyboard::keyCount(l); ++i) {
      const keyboard::Key& k = keyboard::keyAt(l, i);
      if (k.kind != keyboard::KeyKind::Char) continue;
      CHECK(findGlyph(fonts::kStandard, static_cast<unsigned char>(k.ch)) != nullptr);
      CHECK(findGlyph(fonts::kStandard, static_cast<unsigned char>(k.ch)) != nullptr);
      CHECK(findGlyph(fonts::kStandard, static_cast<unsigned char>(keyboard::keyChar(k, keyboard::Shift::Once))));
    }
  // The fonts' glyphs are in code order, as findGlyph's search needs.
  for (const Font* f : {&fonts::kStandard, &fonts::kBold})
    for (int i = 1; i < f->count; ++i) CHECK(f->glyphs[i - 1].codepoint < f->glyphs[i].codepoint);
  // The layout keys' labels are in their font. Shift, delete, space and
  // return have no label: they draw icons.
  for (const char* label : {"123", "ABC", "#+="})
    for (const char* c = label; *c; ++c) CHECK(findGlyph(fonts::kStandard, static_cast<unsigned char>(*c)) != nullptr);
  for (Layout l : {Layout::Letters, Layout::Numbers, Layout::Symbols})
    for (int i = 0; i < keyboard::keyCount(l); ++i) {
      const keyboard::Key& k = keyboard::keyAt(l, i);
      const bool icon = k.kind == keyboard::KeyKind::Shift || k.kind == keyboard::KeyKind::Delete ||
                        k.kind == keyboard::KeyKind::Space || k.kind == keyboard::KeyKind::Return;
      const bool layoutKey = k.kind == keyboard::KeyKind::ToLetters || k.kind == keyboard::KeyKind::ToNumbers ||
                             k.kind == keyboard::KeyKind::ToSymbols;
      if (icon) CHECK(k.label == nullptr);
      if (layoutKey) CHECK(k.label != nullptr);
    }

  // The second row (A to L, and the numbers' and symbols' second rows) is
  // nine standard keys, inset half a key at each end: A and L are 45 px
  // wide like the rest. A tap in the blank half key at either end goes to
  // the end key.
  for (Layout l : {Layout::Letters, Layout::Numbers, Layout::Symbols}) {
    const keyboard::Key& first = keyboard::keyAt(l, 10);
    const keyboard::Key& last = keyboard::keyAt(l, 18);
    CHECK(first.box.x == 30 && first.box.w == 45 && first.box.y == 528);
    CHECK(last.box.right() == 451 && last.box.w == 45 && last.box.y == 528);
    for (int x : {0, 14, 27, 29}) CHECK(keyboard::keyHit(l, x, 556) == &first);
    for (int x : {452, 465, 479}) CHECK(keyboard::keyHit(l, x, 556) == &last);
  }
  CHECK(keyboard::keyAt(Layout::Letters, 10).ch == 'a' && keyboard::keyAt(Layout::Letters, 18).ch == 'l');
}

// How many pixels of `r` are ink: darker than a quarter, so neither white
// nor Gray4's light gray (nor the checker of the two) counts.
int inkIn(const Surface& s, const Rect& r) {
  int n = 0;
  for (int y = r.y; y < r.bottom(); ++y)
    for (int x = r.x; x < r.right(); ++x) n += s.at(x, y) < 0x40;
  return n;
}

// The dividers at the second row's ends, the icons on Shift, Delete, Space
// and Return in both render modes, and what the letter keys show under
// Preferences > Keyboard's "Show lowercase letters".
void test_keyboard_drawing() {
  using keyboard::Layout;
  using keyboard::Shift;
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    for (Layout l : {Layout::Letters, Layout::Numbers, Layout::Symbols}) {
      Screen sc;
      Surface s = sc.surface(mode);
      s.clear();
      keyboard::draw(s, l, Shift::Off, false);
      // A divider left of A (x 28) and right of L (x 451), as between keys,
      // and the half key beyond each is blank.
      const Rect rowBand = {0, 527, kScreenW, 58};
      for (int x : {28, 451}) {
        int marked = 0;
        for (int y = rowBand.y; y < rowBand.bottom(); ++y) marked += s.at(x, y) != kWhite;
        CHECK(marked >= 25);
      }
      CHECK(inkIn(s, {0, 528, 28, 56}) == 0 && inkIn(s, {452, 528, 28, 56}) == 0);
      for (int y = 528; y < 584; ++y)
        for (int x = 0; x < 28; ++x) CHECK(s.at(x, y) == kWhite && s.at(479 - x, y) == kWhite);
    }
    // Each icon key draws a mark of some weight, inside its key with a
    // margin, in both modes. Shift on is the key inverted: black, with a
    // white arrow in it.
    for (Shift shift : {Shift::Off, Shift::Once}) {
      Screen sc;
      Surface s = sc.surface(mode);
      s.clear();
      keyboard::draw(s, Layout::Letters, shift, false);
      for (int i = 0; i < keyboard::keyCount(Layout::Letters); ++i) {
        const keyboard::Key& k = keyboard::keyAt(Layout::Letters, i);
        if (k.label || k.kind == keyboard::KeyKind::Char) continue;
        const Rect& r = k.box;
        const Rect inner = {r.x + 4, r.y + 4, r.w - 8, r.h - 8};
        const bool inverted = k.kind == keyboard::KeyKind::Shift && shift == Shift::Once;
        if (inverted) {
          int white = 0;
          for (int y = inner.y; y < inner.bottom(); ++y)
            for (int x = inner.x; x < inner.right(); ++x) white += s.at(x, y) >= 0xC0;
          CHECK(white > 120 && white < 400);
          CHECK(inkIn(s, inner) > inner.w * inner.h - 400);
        } else {
          CHECK(inkIn(s, inner) > 80);
          // Nothing of the icon reaches the key's 4 px margin.
          CHECK(inkIn(s, r) == inkIn(s, inner));
        }
      }
    }
  }

  // Show lowercase letters. Off (the default): the letter keys show
  // capitals whether shift is on or not, so the two draws differ only in
  // the shift key. On: lower case with shift off, and with shift on exactly
  // the same capitals as when it is off.
  auto drawn = [](Shift shift, bool lowercase) {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    s.clear();
    keyboard::draw(s, Layout::Letters, shift, lowercase);
    return sc.px;
  };
  auto sameOutside = [](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, const Rect& except) {
    for (int y = 0; y < kScreenH; ++y)
      for (int x = 0; x < kScreenW; ++x)
        if (!except.contains(x, y) && a[static_cast<size_t>(y) * kScreenW + x] != b[static_cast<size_t>(y) * kScreenW + x])
          return false;
    return true;
  };
  const Rect shiftKey = keyboard::keyAt(Layout::Letters, 19).box;
  CHECK(keyboard::keyAt(Layout::Letters, 19).kind == keyboard::KeyKind::Shift);
  const std::vector<uint8_t> capsOff = drawn(Shift::Off, false), capsOn = drawn(Shift::Once, false);
  const std::vector<uint8_t> lowerOff = drawn(Shift::Off, true), lowerOn = drawn(Shift::Once, true);
  CHECK(capsOff != capsOn && sameOutside(capsOff, capsOn, shiftKey));
  CHECK(lowerOn == capsOn);
  CHECK(lowerOff != capsOff && !sameOutside(lowerOff, capsOff, shiftKey));
  CHECK(sameOutside(lowerOff, lowerOn, {0, 466, kScreenW, 56 * 3 + 12}));  // the bottom row is the same
  // The numbers and symbols have no letters: the setting changes nothing.
  for (Layout l : {Layout::Numbers, Layout::Symbols}) {
    Screen a, b;
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    sa.clear();
    sb.clear();
    keyboard::draw(sa, l, Shift::Off, false);
    keyboard::draw(sb, l, Shift::Off, true);
    CHECK(a.px == b.px);
  }
  // What a key types depends on shift alone.
  const keyboard::Key& q = keyboard::keyAt(Layout::Letters, 0);
  CHECK(keyboard::keyChar(q, Shift::Off) == 'q' && keyboard::keyChar(q, Shift::Once) == 'Q');
}

// The editor's text ends, at the cursor, in `text`.
bool typed(const Rig& r, const std::string& text) {
  const std::string all = r.app.typedText();
  return all.size() >= text.size() && all.compare(all.size() - text.size(), text.size(), text) == 0;
}

int lineDraws = 0;  // draws that redrew only the cursor's line, in every rig

struct MemoRig : Rig {
  using Rig::Rig;
  // Draws before each keypress, as the firmware shows each one: what a
  // press redraws is counted from the last draw. The draw keeps the last
  // one, as the firmware's tone buffer does, and must equal a whole draw.
  bool showEach = true;
  RenderMode mode = RenderMode::Mono;
  Screen kept, whole;
  // The panel's frame as the firmware keeps it: each draw presents only
  // what it drew.
  std::vector<uint8_t> keptFrame = std::vector<uint8_t>(kFrameBytes), wholeFrame = std::vector<uint8_t>(kFrameBytes);
  void show() {
    Surface k = kept.surface(mode);
    const Rect drawn = app.draw(k, t, true);
    if (drawn.h < k.height()) {
      ++lineDraws;
      // On whole bytes of the panel's native x axis, held either way.
      const Rect n = panelRect(app.orientation(), drawn);
      CHECK(drawn.h == app.cursorLineBand().h && n.x % 8 == 0 && n.w % 8 == 0);
      CHECK(turned(app.orientation()) ? n.x == 0 && n.w == 472 : drawn.x == 0 && drawn.w == kScreenW && drawn.y % 8 == 0);
    }
    Surface w = whole.surface(mode);
    app.draw(w, t);
    CHECK(kept.px == whole.px);
    if (mode != RenderMode::Mono) return;
    presentMono(k, keptFrame.data(), kWidthBytes, drawn);
    presentMono(w, wholeFrame.data(), kWidthBytes);
    CHECK(keptFrame == wholeFrame);
  }
  Refresh press(KeyAt k) {
    if (showEach) show();
    return tap(k.x, k.y);
  }
  Refresh type(const char* text) {
    Refresh r = Refresh::None;
    for (const char* c = text; *c; ++c) {
      if (*c == ' ') {
        r = moreRefresh(r, press(kSpace));
      } else {
        r = moreRefresh(r, press(keyOf(*c)));
      }
    }
    return r;
  }
  void openMemos() {
    tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
    after();
  }
};

void test_memo_reading_and_paging() {
  MemoRig r;
  r.openMemos();
  renderBoth(r.app, r.t, "memos-list");
  // A row opens its memo to read: the text on dotted lines, Done and Details….
  CHECK(r.tap(200, 64 + 30) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=off"));
  renderBoth(r.app, r.t, "memo-read");
  // Done goes back to the list.
  CHECK(r.tap(80, 676) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1"));
  // The long memo: three pages, Down and Up a page at a time, the last line
  // of a page shown again at the top of the next.
  CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);
  CHECK(r.at(longAt(1).c_str()));
  renderBoth(r.app, r.t, "memo-long-page1");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at(longAt(2).c_str()));
  renderBoth(r.app, r.t, "memo-long-page2");
  // The page's first line is the one that ended page 1 ("Notebook").
  {
    Screen sc;
    Surface m = sc.surface(RenderMode::Mono);
    r.app.draw(m, r.t);
    Rig ref;
    (void)ref;
  }
  // Compact's line fits it in two pages: the last is the second.
  const int last = longMemoPages();
  if (last == 3) {
    CHECK(r.key(Key::RightButton) == Refresh::Fast);
    CHECK(r.at(longAt(3).c_str()));
    renderBoth(r.app, r.t, "memo-long-page3");
  }
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  // The scroll bar's arrows page too: the down arrow sits above the buttons.
  CHECK(r.tap(466, lay().titleH() + 14) == Refresh::Fast);
  CHECK(r.at(longAt(last - 1).c_str()));
  CHECK(r.tap(466, buttonsTop() - 14) == Refresh::Fast);
  CHECK(r.at(longAt(last).c_str()));
  // Reading changes nothing: no write.
  CHECK(r.tap(80, 676) == Refresh::Fast);
  CHECK(!logged("ui: memo saved"));
}

void test_memo_typing() {
  TestStore store;
  MemoRig r(&store);
  r.openMemos();
  r.tap(200, 64 + 30);  // Grocery list
  // Tapping the text opens the keyboard with the cursor at the tap: here
  // past the end of the last line, "Bananas, lemons: 6" (line 8).
  CHECK(r.tap(300, kMemoRowY(7)) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=letters"));
  CHECK(logged("ui: keyboard open cursor=98"));
  renderBoth(r.app, r.t, "memo-keyboard");
  // A letter changes only the cursor's line.
  CHECK(r.press(kSpace) == Refresh::CursorLine);
  CHECK(r.type("and") == Refresh::CursorLine);
  // The band is the cursor's line: 6 rows from line 3, the cursor on row 6
  // (at Compact's line, 9 rows from line 1, the cursor on row 8).
  const Rect band = r.app.cursorLineBand();
  const int cursorRow = std::min(7, memoEditRows() - 1);
  CHECK(band.x == 0 && band.w == 480 && band.h == memoSizes().bandH &&
        band.y == (memoSizes().lineTop + cursorRow * memoSizes().pitch - 4) / 8 * 8 && band.y % 8 == 0);
  // Shift: one capital, drawn gray (a heavier frame in Mono); the keys'
  // row changes too, so a fast refresh.
  CHECK(r.press(kShift) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=letters-shift"));
  renderBoth(r.app, r.t, "memo-keyboard-shift");
  CHECK(r.press(keyOf('k')) == Refresh::Fast);  // K, and shift goes off
  CHECK(r.where() == "screen=memo:1/9 page=1/1 overlay=none kb=letters");
  // There is no caps lock: shift tapped again before a letter turns it off,
  // and the next letter is lower case.
  CHECK(r.press(kShift) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=letters-shift"));
  logLines.clear();
  CHECK(r.press(kShift) == Refresh::Fast);
  CHECK(r.where() == "screen=memo:1/9 page=1/1 overlay=none kb=letters");
  CHECK(logged("ui: kb shift=letters"));
  // Shift, i, w: one capital, then shift is off again: "Iw".
  r.press(kShift);
  CHECK(r.type("i") == Refresh::Fast);
  CHECK(r.where() == "screen=memo:1/9 page=1/1 overlay=none kb=letters");
  CHECK(r.type("w") == Refresh::CursorLine);
  CHECK(typed(r, "Iw"));
  // del removes the character before the cursor.
  CHECK(r.press(kDel) == Refresh::CursorLine);
  // Numbers and symbols.
  CHECK(r.press(kLayoutKey) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=numbers"));
  renderBoth(r.app, r.t, "memo-keyboard-numbers");
  CHECK(r.press(keyOf('2')) == Refresh::CursorLine);
  CHECK(r.press(kSymbolsKey) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=symbols"));
  renderBoth(r.app, r.t, "memo-keyboard-symbols");
  CHECK(r.press(keyOf('+')) == Refresh::CursorLine);
  CHECK(r.press(kLayoutKey) == Refresh::Fast);  // ABC
  CHECK(r.where() == "screen=memo:1/9 page=1/1 overlay=none kb=letters");
  // Two keypresses on the same line before one refresh: still one line.
  // A return starts a new line: two rows change, a fast refresh.
  CHECK(r.press(kReturn) == Refresh::Fast);
  // The new line is below the six rows: the view scrolls with the cursor.
  r.press(kShift);
  CHECK(r.type("f") == Refresh::Fast);  // F, and shift goes off
  CHECK(r.type("igs") == Refresh::CursorLine);
  renderBoth(r.app, r.t, "memo-keyboard-scrolled");
  // Done saves and goes back to the list, as it does without the keyboard.
  CHECK(r.tap(80, 426) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(logged("ui: keyboard close why=done"));
  CHECK(logged("ui: memo close"));
  const std::string want = std::string(seedMemoText(0)) + " andKI2+\nFigs";
  CHECK(logged("ui: memo saved id=00000001 index=1 bytes=111 ok=1"));
  renderBoth(r.app, r.t, "memo-after-done");
  std::string saved;
  CHECK(store.stored(1, &saved) == 1);
  CHECK(saved == want);

  // A restart with the same store shows the edit.
  MemoRig again(&store);
  again.openMemos();
  again.tap(200, 64 + 30);
  CHECK(again.at("screen=memo:1/9"));
  CHECK(logged("ui: memo open id=00000001 index=1 bytes=111"));

  // Tapping a word in the text moves the cursor there, on the same row: a
  // line refresh. To another row: two rows change, fast.
  CHECK(again.tap(17, kMemoRowY(1)) == Refresh::Fast);  // opens the keyboard at "Milk"
  CHECK(logged("ui: keyboard open cursor=13"));
  {
    Screen sc;
    Surface m = sc.surface(RenderMode::Mono);
    again.app.draw(m, again.t);  // shown
  }
  CHECK(again.tap(120, kMemoRowY(1)) == Refresh::CursorLine);
  CHECK(again.tap(120, kMemoRowY(2)) == Refresh::Fast);
  // The Keyboard control closes the keyboard too, saving nothing unchanged.
  logLines.clear();
  CHECK(again.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(again.at("screen=memo:1/9 page=1/1 overlay=none kb=off"));
  CHECK(!logged("ui: memo saved"));
  // And opens it again, the cursor at the end.
  CHECK(again.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(logged("ui: keyboard open cursor=111"));
}

// Preferences > Keyboard: one row, "Show lowercase letters", Off by
// default, and the keyboard in a memo following it.
void test_prefs_keyboard() {
  TestStore store;
  MemoRig r(&store);
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));  // Prefs
  r.after();
  CHECK(r.panel("Keyboard") == Refresh::Fast);
  CHECK(logged("ui: prefs panel=keyboard from=index"));
  CHECK(r.at("screen=prefs:keyboard page=1/1 overlay=none"));
  CHECK(!r.app.settings().showLowercase);
  renderBoth(r.app, r.t, "prefs-keyboard");
  // Layout first, then Show lowercase letters, its label on a line of its
  // own and its picker under it, Yes and No. Its popup opens with No over
  // the row.
  CHECK(r.tap(200, 400) == Refresh::None);  // below the rows: nothing
  CHECK(r.tap(prefsCtl(1).x, prefsCtl(1).y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=lowercase control=0"));
  renderBoth(r.app, r.t, "lowercase-popup");
  CHECK(r.tap(kPopupX(), kPopupItem(0, 1, 0, 2)) == Refresh::Fast);
  CHECK(logged("ui: popup choose=\"Yes\""));
  CHECK(r.app.settings().showLowercase);
  CHECK(r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "prefs-keyboard-on");
  // Yes again, now over the row: nothing to save.
  CHECK(r.tap(prefsCtl(1).x, prefsCtl(1).y) == Refresh::Fast);
  CHECK(r.tap(kPopupX(), kPopupItem(0, 0, 0, 2)) == Refresh::Fast);
  CHECK(r.app.settings().showLowercase);
  CHECK(!r.app.takeSettingsChanged());

  // A memo's keyboard now shows lower case, and capitals while shift is on.
  // What is typed is the same as with the setting off.
  r.key(Key::BottomButton);  // Home
  r.openMemos();
  r.tap(200, 64 + 30);
  CHECK(r.tap(300, kMemoRowY(7)) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=letters"));
  renderBoth(r.app, r.t, "memo-keyboard-lowercase");
  CHECK(r.press(kShift) == Refresh::Fast);
  renderBoth(r.app, r.t, "memo-keyboard-lowercase-shift");
  CHECK(r.type("a") == Refresh::Fast);
  CHECK(r.type("b") == Refresh::CursorLine);
  CHECK(typed(r, "Ab"));
}

// A sync session while a memo is open (App::beforeSync, afterSync): what
// was typed reaches the store before the session, so it goes to the
// desktop as the device's change, and the memo on screen shows what the
// store holds after it. The desktop's writes are applied here as the
// session applies them (store::Collection::applySyncWrite).
void test_sync_guard() {
  TestStore store;
  MemoRig r(&store);
  r.openMemos();
  r.tap(200, 64 + 30);  // Grocery list, 00000001
  CHECK(r.tap(300, kMemoRowY(7)) == Refresh::Fast);
  r.type("xy");
  logLines.clear();
  // Typed, not saved: the guard saves it, and the keyboard stays up.
  r.app.beforeSync();
  CHECK(logged("ui: sync guard memo=00000001 saved=1"));
  std::string body;
  CHECK(store.stored(1, &body) && body == std::string(seedMemoText(0)) + "xy");
  // A desktop write expecting the revision before the typing is refused.
  const int i = store.memos.indexOf(1);
  CHECK(store.memos.at(i).rev == 2);
  CHECK(!store.memos.applySyncWrite(1, 1, 1, "x", {}, "From the desktop").applied);
  CHECK(r.app.afterSync() == Refresh::None);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=letters"));
  // Nothing typed since: a desktop write that applies shows in the editor,
  // and typing goes on from it.
  logLines.clear();
  r.app.beforeSync();
  CHECK(!logged("ui: sync guard"));
  CHECK(store.memos.applySyncWrite(1, 2, 1, "From the desktop", {}, "From the desktop").applied);
  CHECK(store.memos.flush());
  CHECK(r.app.afterSync() == Refresh::Fast);
  CHECK(logged("ui: sync guard memo=00000001 reloaded=1 bytes=16"));
  r.type("z");
  CHECK(r.tap(80, 426) == Refresh::Fast);  // Done
  CHECK(store.stored(1, &body) && body == "From the desktopz");
  // Deleted on the desktop while open and unchanged here: back to the list.
  r.tap(200, 64 + 30);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none"));
  logLines.clear();
  r.app.beforeSync();
  const int j = store.memos.indexOf(1);
  CHECK(store.memos.applySyncDelete(1, store.memos.at(j).rev).applied);
  CHECK(r.app.afterSync() == Refresh::Fast);
  CHECK(logged("ui: sync guard memo=00000001 gone=1"));
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
}

void test_memo_new_and_delete() {
  TestStore store;
  MemoRig r(&store);
  r.openMemos();
  // New opens an empty memo with the keyboard up, numbered after the last.
  CHECK(r.tap(80, 676) == Refresh::Fast);
  CHECK(r.at("screen=memo:10/10 page=1/1 overlay=none kb=letters"));
  renderBoth(r.app, r.t, "memo-new");
  // Done on an empty memo throws it away, back to the list.
  CHECK(r.tap(80, 426) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1"));
  CHECK(logged("ui: memo discarded id=new reason=empty"));
  CHECK(store.count() == 9);
  // A new memo with text is stored as the tenth: the list has two pages.
  r.tap(80, 676);
  r.press(kShift);
  r.type("call the garage");
  CHECK(r.tap(80, 426) == Refresh::Fast);
  CHECK(logged("ui: memo saved id=0000000a index=10 bytes=15 ok=1"));
  // Done shows the list on the memo's page (the second at Classic's line,
  // the only one at Compact's).
  CHECK(r.at(memosAt(9, 10).c_str()));
  renderBoth(r.app, r.t, "memos-page2-new");

  // Record > New Memo from a memo, and Record > Delete Memo… there.
  CHECK(r.tap(200, listRowY(9 % memoListRows())) == Refresh::Fast);
  CHECK(r.at("screen=memo:10/10"));
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  renderBoth(r.app, r.t, "memo-menu-record");
  CHECK(tapMenu(r, 1) == Refresh::Fast);  // Delete Memo…
  CHECK(r.at("screen=memo:10/10 page=1/1 overlay=confirm_delete"));
  renderBoth(r.app, r.t, "memo-delete-alert");
  // The alert is modal; Cancel keeps the memo.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  CHECK(r.tap(273, 502) == Refresh::Fast);
  CHECK(r.at("screen=memo:10/10 page=1/1 overlay=none"));
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 1);
  CHECK(r.tap(107, 502) != Refresh::None);  // Delete
  CHECK(logged("ui: memo deleted id=0000000a stored=1 count=9"));
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(store.stored(10) == 0);

  // Emptying a stored memo and pressing Done throws it away too.
  r.tap(200, listRowY(3));  // Sample memo
  CHECK(r.at("screen=memo:4/9"));
  r.tap(kBarKeyboard, kBarY);  // the keyboard, the cursor at the end
  for (int i = 0; i < 80; ++i) r.press(kDel);
  CHECK(r.tap(80, 426) == Refresh::Fast);
  CHECK(logged("ui: memo discarded id=00000004 reason=empty stored=1"));
  CHECK(r.at("screen=memos page=1/1"));
  CHECK(store.stored(4) == 0);

  // Home while typing saves the memo first.
  r.tap(80, 676);
  r.type("note");
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(logged("ui: memo saved id=0000000b index=9 bytes=4 ok=1"));

  // A full or missing store: the memo stays in memory and an alert says so.
  store.files.failAll = true;
  r.openMemos();
  // Memos reopens in the memo it was left in, typing: Done goes to the list.
  CHECK(r.at("screen=memo:9/9 page=1/1 overlay=none kb=letters"));
  r.tap(80, 426);
  r.tap(200, 64 + 30);
  r.tap(300, kMemoRowY(7));
  r.type("x");
  CHECK(r.tap(80, 426) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=alert"));
  CHECK(logged("ui: memo saved id=00000001 index=1 bytes=99 ok=0"));
  renderBoth(r.app, r.t, "memo-not-saved");
}

// Sleep (docs/power.md): the sleep screen, what is saved before it, the
// wake back to the same screen, and the restore after a deep sleep, on a
// new App as the boot makes it.
void test_sleep() {
  {
    // The second page of a launcher of two: asleep, the sleep screen,
    // then back.
    Rig r;
    r.app.setLauncherApps(longLauncher());
    r.tap(kBarDown, kBarY);
    CHECK(r.at("screen=launcher page=2/2"));
    const int64_t before = r.app.clockMs(r.t);
    r.app.sleep(r.t, 87);
    CHECK(r.app.asleep());
    CHECK(r.at("screen=sleep page=1/1 overlay=none"));
    renderBoth(r.app, r.t, "sleep");
    // The sleep screen is drawn whole, whatever the panel held.
    Screen sc;
    Surface surf = sc.surface(RenderMode::Mono);
    CHECK(r.app.draw(surf, r.t, true).h == kScreenH);
    const ResumeState st = r.app.resumeState(r.t);
    CHECK(st.screen == 0 && st.launcherPage == 1 && st.memoId == 0);
    CHECK(st.clockMs == before);
    // Three hours later by the clock chip.
    const int64_t later = before + 3 * 3600 * 1000 + 250;
    CHECK(r.app.wake(r.t + 5000, later) == Refresh::Full);
    CHECK(!r.app.asleep());
    CHECK(r.at("screen=launcher page=2/2 overlay=none"));
    CHECK(r.app.clockMs(r.t + 5000) == later);
    CHECK(r.app.clockMs(r.t + 6000) == later + 1000);
    const DateTime t = r.app.now(r.t + 5000);
    CHECK(t.hour == 12 && t.minute == 41);
    // A wake does not save the clock: Set Time does.
    CHECK(!r.app.takeSettingsChanged());
  }
  {
    // No battery reading: the line is left out.
    Rig r;
    r.app.sleep(r.t, -1);
    renderBoth(r.app, r.t, "sleep-no-battery");
    // pm, and a long date.
    Settings s = testDefaults();
    s.clockSeconds = toSeconds({2027, 9, 22, 23, 58, 0});
    Rig late(s);
    late.app.sleep(late.t, 5);
    renderBoth(late.app, late.t, "sleep-pm");
  }
  {
    // A menu or a dialog closes.
    Rig r;
    r.tap(kBarMenu, kBarY);
    CHECK(r.at("screen=launcher page=1/1 overlay=menu"));
    r.app.sleep(r.t, 50);
    CHECK(logged("ui: close overlay=menu why=sleep"));
    r.app.wake(r.t, r.app.clockMs(r.t));
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  }
  {
    // Typing: saved as Done saves it, the keyboard closed, the memo open.
    TestStore store;
    MemoRig r(&store);
    r.openMemos();
    r.tap(80, 676);  // New
    r.type("milk");
    CHECK(r.at("screen=memo:10/10 page=1/1 overlay=none kb=letters"));
    r.app.sleep(r.t, 87);
    CHECK(logged("ui: keyboard close why=sleep"));
    CHECK(logged("ui: memo saved id=0000000a index=10 bytes=4 ok=1"));
    CHECK(store.stored(10) == 1);
    const ResumeState st = r.app.resumeState(r.t);
    CHECK(st.screen == 2 && st.memoId == 10 && st.memoPage == 0);
    CHECK(r.app.wake(r.t, r.app.clockMs(r.t)) == Refresh::Full);
    CHECK(r.at("screen=memo:10/10 page=1/1 overlay=none kb=off"));
    renderBoth(r.app, r.t, "memo-after-wake");

    // After a deep sleep: a new App on the same store, as the boot makes it.
    MemoRig boot(&store);
    const int64_t clock = toSeconds({2026, 11, 29, 12, 41, 7}) * 1000;
    boot.app.restore(st, boot.t, clock);
    CHECK(boot.at("screen=memo:10/10 page=1/1 overlay=none kb=off"));
    CHECK(logged("ui: restore screen=memo:10/10 page=1/1 overlay=none kb=off"));
    CHECK(boot.app.clockMs(boot.t) == clock);
    CHECK(boot.tap(200, 100) == Refresh::Fast);  // the text: the keyboard, at its end
    CHECK(boot.at("screen=memo:10/10 page=1/1 overlay=none kb=letters"));
    CHECK(logged("ui: keyboard open cursor=4"));

    // A memo deleted since: the list.
    ResumeState gone = st;
    gone.memoId = 77;
    MemoRig boot2(&store);
    boot2.app.restore(gone, boot2.t, clock);
    CHECK(boot2.at((memosAt(0, 10) + " overlay=none").c_str()));
    CHECK(logged("ui: restore memo_missing id=0000004d"));
  }
  {
    // An empty new memo is thrown away, as Done does: the list.
    TestStore store;
    MemoRig r(&store);
    r.openMemos();
    r.tap(80, 676);
    r.app.sleep(r.t, 87);
    CHECK(logged("ui: memo discarded id=new reason=empty"));
    r.app.wake(r.t, r.app.clockMs(r.t));
    CHECK(r.at("screen=memos page=1/1 overlay=none"));
  }
  {
    // A long memo read on its second page comes back on it.
    TestStore store;
    MemoRig r(&store);
    r.openMemos();
    r.tap(200, listRowY(2));  // the long memo
    CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
    CHECK(r.at(longAt(2).c_str()));
    r.app.sleep(r.t, 87);
    const ResumeState st = r.app.resumeState(r.t);
    CHECK(st.memoPage == 1);
    MemoRig boot(&store);
    boot.app.restore(st, boot.t, st.clockMs);
    CHECK(boot.at(longAt(2, " overlay=none kb=off").c_str()));
  }
  {
    // Preferences > Storage, a placeholder app's screen from a record made
    // before they went (the launcher), and a launcher page past the last.
    Rig r;
    ResumeState st;
    st.screen = 3;
    st.prefsPanel = 3;
    st.clockMs = kDefaultClockSeconds * 1000;
    r.app.restore(st, r.t, st.clockMs);
    CHECK(r.at(storageAt(1, uprightStoragePages(), " overlay=none").c_str()));
    st.screen = 4;
    st.placeholder = 21;  // Weather's number
    logLines.clear();
    r.app.restore(st, r.t, st.clockMs);
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    CHECK(logged("ui: restore retired_screen=4"));
    // And it is written 0 from now on.
    CHECK(r.app.resumeState(r.t).placeholder == 0);
    st.screen = 0;
    st.launcherPage = 9;
    r.app.restore(st, r.t, st.clockMs);
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  }
  {
    // The Auto-sleep picker on a fresh Preferences, as the simulator
    // shows it before a choice.
    Rig r;
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    r.after();
    r.panel("General");
    CHECK(r.tap(prefsCtl(2).x, prefsCtl(2).y) == Refresh::Fast);
    CHECK(logged("ui: popup open kind=auto_sleep control=0"));
    renderBoth(r.app, r.t, "auto-sleep-picker");
    // 10 minutes: two rows below 2 minutes.
    r.tap(kPopupX(), kPopupItem(prefsY(260), 1, 3, 8));
    CHECK(r.app.settings().autoSleepMinutes == 10);
    renderBoth(r.app, r.t, "prefs-general-10-minutes");
  }
  {
    // Developer mode (docs/developer-mode.md): off by default, a toggle
    // on a line under Battery's. A tap on its label flips it, saved and
    // logged; a tap on a word selects that one, and the one already
    // selected does nothing.
    Rig r;
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    r.after();
    r.panel("General");
    CHECK(r.at(generalAt(uprightWindow(), " overlay=none").c_str()));
    CHECK(!r.app.settings().developerMode);
    r.app.takeSettingsChanged();
    CHECK(r.tap(prefsCtlShown(r, 4).x, prefsCtlShown(r, 4).y) == Refresh::Fast);
    CHECK(r.app.settings().developerMode);
    CHECK(logged("ui: toggle name=developer_mode on=1"));
    CHECK(logged("ui: developer_mode on why=preferences"));
    CHECK(r.app.takeSettingsChanged());
    CHECK(r.at("screen=prefs:general page=") && r.where().find(" overlay=none") != std::string::npos);
    renderBoth(r.app, r.t, "prefs-general-developer-mode-on");
    // The words: Yes, already selected; then No, to each end of its target.
    const Rect no = r.app.prefsToggleWordAt(4, 0), yes = r.app.prefsToggleWordAt(4, 1);
    for (const Point p : {Point{yes.x, yes.y}, Point{yes.right() - 1, yes.bottom() - 1}}) {
      CHECK(r.tap(p.x, p.y) == Refresh::None);
      CHECK(r.app.settings().developerMode && !r.app.takeSettingsChanged());
    }
    CHECK(r.tap(no.right() - 1, no.y) == Refresh::Fast);
    CHECK(!r.app.settings().developerMode && r.app.takeSettingsChanged());
    CHECK(logged("ui: developer_mode off why=preferences"));
    CHECK(r.tap(no.x, no.bottom() - 1) == Refresh::None);
    // Left of No, the label: it flips, and back.
    CHECK(r.tap(no.x - 1, no.y) == Refresh::Fast);
    CHECK(r.app.settings().developerMode);
    CHECK(r.tap(0, no.y) == Refresh::Fast);
    CHECK(!r.app.settings().developerMode);
    CHECK(r.tap(yes.x, yes.y) == Refresh::Fast);
    CHECK(r.app.settings().developerMode);
  }
}

// A keypress on the cursor's line redraws only that line's band, in both
// render modes, and leaves the screen equal to a whole draw byte for byte
// (MemoRig::show checks every draw). Tall and deep glyphs, a wrap, shift,
// the layouts and a return go through it too.
void test_line_redraw() {
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    MemoRig r;
    r.mode = mode;
    r.openMemos();
    r.tap(200, 64 + 30);
    r.tap(300, kMemoRowY(7));
    const int before = lineDraws;
    r.type("jog quietly by the pyramid then wrap onto a new line");
    r.press(kShift);
    r.type("q");
    r.press(kDel);
    r.press(kLayoutKey);  // numbers
    r.press(keyOf('('));
    r.press(keyOf('7'));
    r.press(kSymbolsKey);  // symbols
    r.press(keyOf('{'));
    r.press(keyOf('|'));
    r.press(keyOf('_'));
    r.press(kReturn);
    r.press(keyOf('@'));
    r.show();
    CHECK(lineDraws - before >= 45);
    // The cursor moved on its line by a tap: a line draw too.
    CHECK(r.tap(17, kMemoRowY(memoEditRows() - 1)) == Refresh::CursorLine);
    const int n = lineDraws;
    r.show();
    CHECK(lineDraws == n + 1);
    // A new minute between the keypress and the draw: the device bar
    // changes outside the band, so the whole screen is drawn.
    CHECK(r.press(keyOf('@')) == Refresh::CursorLine);
    r.t += 60000;
    r.show();
    CHECK(lineDraws == n + 1);
    // An overlay opened in the same batch as a line change: the whole screen.
    CHECK(r.press(keyOf('@')) == Refresh::CursorLine);
    CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
    r.show();
    CHECK(lineDraws == n + 1);
  }
}

// Keypresses queued during one refresh: each on the cursor's line keeps the
// refresh to that line; one on another line makes it the whole screen.
void test_queued_keypresses() {
  MemoRig r;
  r.openMemos();
  r.tap(200, 64 + 30);
  r.tap(300, kMemoRowY(7));
  Screen sc;
  Surface m = sc.surface(RenderMode::Mono);
  r.showEach = false;
  r.app.draw(m, r.t);  // shown
  Refresh batch = Refresh::None;
  for (char c : std::string("abc")) batch = moreRefresh(batch, r.press(keyOf(c)));
  CHECK(batch == Refresh::CursorLine);
  r.app.draw(m, r.t);
  batch = moreRefresh(r.press(keyOf('d')), r.press(kReturn));
  CHECK(batch == Refresh::Fast);
  // After a draw, a line change on the new row is a line refresh again.
  r.app.draw(m, r.t);
  CHECK(r.press(keyOf('e')) == Refresh::CursorLine);
  // But a line refresh on one row and then another, before a draw, is not.
  r.app.draw(m, r.t);
  CHECK(r.press(keyOf('f')) == Refresh::CursorLine);
  CHECK(r.tap(30, kMemoRowY(4)) == Refresh::Fast);
  // A new minute in the device bar since the last draw: the bar changes
  // outside the line's band, so the keypress is fast.
  r.app.draw(m, r.t);
  CHECK(r.press(keyOf('g')) == Refresh::CursorLine);
  r.app.draw(m, r.t);
  r.t += 60000;
  CHECK(r.press(keyOf('h')) == Refresh::Fast);
  CHECK(moreRefresh(Refresh::CursorLine, Refresh::Fast) == Refresh::Fast);
  CHECK(moreRefresh(Refresh::None, Refresh::CursorLine) == Refresh::CursorLine);
  CHECK(moreRefresh(Refresh::Full, Refresh::CursorLine) == Refresh::Full);
}

// The command button (owner, 2026-12-04): a 2 px border with each corner
// cut by a 4 px chamfer, the stroke two pixels in every row of the cut, as
// down the sides. Drawn at Classic's line and at Compact's, primary and
// not, in both modes; written at 1x and as a 4x crop of the corners.
void test_command_buttons() {
  struct Case {
    FontFamily family;
    const char* label;
    bool primary;
  };
  const Case cases[] = {{FontFamily::Classic, "OK", true},
                        {FontFamily::Classic, "Cancel", false},
                        {FontFamily::Compact, "OK", true},
                        {FontFamily::Compact, "Cancel", false}};
  constexpr int kGap = 16;
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    Screen sc;
    Surface s = sc.surface(mode);
    s.clear(kWhite);
    // Classic's pair above Compact's, OK and Cancel at a dialog's widths.
    Rect drawn[4];
    int x = kGap, sheetW = 0;
    for (int i = 0; i < 4; ++i) {
      const Case& c = cases[i];
      const LineLayout l = fonts::lineLayout(c.family);
      fonts::useFamily(c.family);
      if (i == 2) x = kGap;
      const int w = l.buttonW(i % 2 == 0 ? 140 : 160, Surface::textWidth(fonts::kStandard, c.label));
      drawn[i] = {x, i < 2 ? kGap : 56 + 2 * kGap, w, l.buttonH()};
      chrome::commandButton(s, drawn[i], c.label, c.primary, l);
      x += w + l.buttonGap();
      sheetW = std::max(sheetW, x + kGap);
    }
    fonts::useFamily(testFamily);
    for (const Rect& b : drawn) {
      // Each row's black pixels in the left eight columns: the whole row
      // past the cut in the top and bottom two rows, else exactly two.
      for (int j = 0; j < b.h; ++j) {
        const int k = std::min(j, b.h - 1 - j);
        const int inset = k < chrome::kButtonChamfer ? chrome::kButtonChamfer - k : 0;
        int black = 0, first = -1;
        for (int dx = 0; dx < 8; ++dx)
          if (s.at(b.x + dx, b.y + j) == kBlack) {
            ++black;
            if (first < 0) first = dx;
          }
        CHECK(first == inset);
        CHECK(black == (k < chrome::kButtonBorder ? 8 - inset : chrome::kButtonBorder));
      }
      // Nothing in the cut corner, and no shadow past the bottom right one.
      CHECK(s.at(b.x, b.y) >= 0xC0 && s.at(b.x + 1, b.y + 1) >= 0xC0);
      CHECK(s.at(b.right(), b.bottom()) == kWhite && s.at(b.right() - 1, b.bottom()) == kWhite &&
            s.at(b.right(), b.bottom() - 1) == kWhite);
    }
    // Classic's button is 56 px tall, Compact's raised to the touch floor.
    CHECK(drawn[0].h == 56 && drawn[2].h == kTouchMin);
    const int sheetH = drawn[2].bottom() + kGap;
    Sheet one(sheetW, sheetH);
    one.blit(s, 0, 0, sheetW, sheetH, 0, 0);
    CHECK(one.writeTo("command-buttons", mode));
    // The top-left 24 x 16 px of each button, at 4x, side by side.
    constexpr int kZ = 4, kCropW = 24, kCropH = 16;
    Sheet zoom(4 * (kCropW * kZ + kGap) + kGap, kCropH * kZ + 2 * kGap);
    zoom.fill(0, 0, zoom.w, zoom.h, kWhite);
    for (int i = 0; i < 4; ++i)
      zoom.blitZoom(s, drawn[i].x - 4, drawn[i].y - 4, kCropW, kCropH, kGap + i * (kCropW * kZ + kGap), kGap, kZ);
    CHECK(zoom.writeTo("command-buttons-4x", mode));
  }
}

void test_render_modes() {
  // Mono has no gray: the New button's face is white. Gray4 fills the face
  // with the slight-gray checkerboard. Neither draws a shadow.
  Rig r;
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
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
  CHECK(gs.at(40, 690) == kWhite);  // every button white in Gray4 too
  // No shadow (owner, 2026-12-05) and one 1 px border (2026-12-08): the
  // pixel inside the right and bottom edges is white, and so are the ones
  // past them, in both modes.
  const Rect newButton = r.app.lowerLeftButtonAt(0);
  const int midY = newButton.y + newButton.h / 2, midX = newButton.x + newButton.w / 2;
  for (const Surface* sf : {&ms, &gs}) {
    CHECK(sf->at(newButton.right() - 1, midY) < 0x80 && sf->at(newButton.right() - 2, midY) >= 0xE0);
    CHECK(sf->at(newButton.right(), midY) >= 0xE0 && sf->at(newButton.right() + 1, midY) >= 0xE0);
    CHECK(sf->at(midX, newButton.bottom() - 1) < 0x80 && sf->at(midX, newButton.bottom() - 2) >= 0xE0);
    CHECK(sf->at(midX, newButton.bottom()) >= 0xE0 && sf->at(midX, newButton.bottom() + 1) >= 0xE0);
  }
  // Gray4's scroll track is light gray; Mono's is a dotted line (the
  // launcher's, which has two pages).
  Rig l;
  l.app.setLauncherApps(longLauncher());
  l.app.draw(ms, l.t);
  l.app.draw(gs, l.t);
  // The scroll bar (restyled 2026-12-01): Gray4 a 2 px light track and a 4
  // px dark thumb; Mono a 1 px solid track and a 4 px black thumb.
  CHECK(gs.at(468, 600) == kLight && gs.at(467, 600) == kLight && gs.at(466, 600) == kWhite &&
        gs.at(469, 600) == kWhite);
  CHECK(ms.at(468, 600) == kBlack && ms.at(468, 601) == kBlack && ms.at(467, 600) == kWhite &&
        ms.at(469, 600) == kWhite);
  CHECK(gs.at(468, 200) == kDark && gs.at(466, 200) == kDark && gs.at(465, 200) == kWhite &&
        gs.at(470, 200) == kWhite);
  CHECK(ms.at(466, 200) == kBlack && ms.at(469, 200) == kBlack && ms.at(465, 200) == kWhite &&
        ms.at(470, 200) == kWhite);
  r.app.draw(ms, r.t);
  // The bottom bar is solid black in both.
  CHECK(ms.at(5, 795) == kBlack && gs.at(5, 795) == kBlack);
  CHECK(monoGray < 20000);
}

}  // namespace

// --- The keyboard on every screen, Alphabetical, bar slots, Scroll ---------------

// A key's center in any layout.
KeyAt keyIn(keyboard::Layout l, keyboard::KeyKind kind, char c = 0) {
  for (int i = 0; i < keyboard::keyCount(l); ++i) {
    const keyboard::Key& k = keyboard::keyAt(l, i);
    if (k.kind == kind && (kind != keyboard::KeyKind::Char || k.ch == c))
      return {k.box.x + k.box.w / 2, k.box.y + k.box.h / 2};
  }
  return {0, 0};
}

// The Keyboard control opens the keyboard on any screen, the screen above
// it laid out in the 400 px left, and closes it again. The launcher jumps
// to an app by its first letter; typing in the Memos list starts a memo;
// elsewhere keys do nothing.
void test_keyboard_anywhere() {
  TestStore store;
  MemoRig r(&store);
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(r.where() == "screen=launcher page=1/1 overlay=none kb=letters");
  CHECK(logged("ui: keyboard open screen=launcher page=1/1 overlay=none kb=letters"));
  renderBoth(r.app, r.t, "launcher-keyboard");
  // Three rows of four a page: the six apps fit one. A launcher of 23
  // takes two pages, Up and Down as usual.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  r.app.setLauncherApps(longLauncher());
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=2/2"));
  renderBoth(r.app, r.t, "launcher-keyboard-page2");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  // The scroll bar's down arrow ends at the keyboard's rule.
  CHECK(r.tap(466, 70) == Refresh::Fast);
  CHECK(r.tap(466, 442) == Refresh::Fast);
  CHECK(r.at("screen=launcher page=2/2"));

  // A letter jumps to the page of the first app whose name starts with it.
  CHECK(r.press(keyOf('c')) == Refresh::Fast);
  CHECK(logged("ui: launcher jump key=c app=Calc page=1/2"));
  CHECK(r.press(keyOf('m')) == Refresh::None);  // Mail, already on page 1
  CHECK(logged("ui: launcher jump key=m app=Mail page=1/2"));
  CHECK(r.press(keyOf('w')) == Refresh::Fast);
  CHECK(logged("ui: launcher jump key=w app=Weather page=2/2"));
  CHECK(r.at("screen=launcher page=2/2"));
  renderBoth(r.app, r.t, "launcher-keyboard-jump-w");
  CHECK(r.press(keyOf('z')) == Refresh::None);
  CHECK(logged("ui: launcher jump key=z app=none"));
  // Other keys do nothing there.
  CHECK(r.press(kShift) == Refresh::None);
  CHECK(r.press(kLayoutKey) == Refresh::None);
  CHECK(r.press(kSpace) == Refresh::None);
  CHECK(r.where() == "screen=launcher page=2/2 overlay=none kb=letters");
  // Among the six, a letter finds its app on the one page.
  r.app.setLauncherApps(organizerLauncherApps());
  CHECK(r.press(keyOf('t')) == Refresh::None);
  CHECK(logged("ui: launcher jump key=t app=Tasks page=1/1"));

  // An app opens from its icon as before, the keyboard still open: Memos
  // is the first row's third cell.
  CHECK(r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos)) == Refresh::Fast);
  CHECK(logged("ui: press app=Memos"));
  CHECK(r.after() == Refresh::Fast);
  CHECK(r.where() == "screen=memos page=1/2 overlay=none kb=letters");
  renderBoth(r.app, r.t, "memos-keyboard");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=memos page=2/2"));
  renderBoth(r.app, r.t, "memos-keyboard-page2");
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast);

  // Typing in the list starts a new memo with what was typed, in the
  // shift and layout it was typed in.
  CHECK(r.press(kShift) == Refresh::Fast);
  CHECK(r.press(keyOf('h')) == Refresh::Fast);
  CHECK(logged("ui: memos typed new memo"));
  CHECK(r.where() == "screen=memo:10/10 page=1/1 overlay=none kb=letters");
  CHECK(r.type("i") == Refresh::CursorLine);
  renderBoth(r.app, r.t, "memos-typed-new-memo");
  // Done saves it and closes the keyboard: the list takes the full height.
  CHECK(r.tap(81, 426) == Refresh::Fast);
  CHECK(logged("ui: memo saved id=0000000a index=10 bytes=2 ok=1"));
  // Saved through the record store, as any memo is: a restart reads it.
  {
    std::string body;
    CHECK(store.stored(10, &body) == 1 && body == "Hi");
    CHECK(store.count() == 10);
  }
  CHECK(r.where() == memosAt(9, 10) + " overlay=none");
  // New above the keyboard is where Done is.
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  // The list keeps its page: the second (the first at Compact's line,
  // where the ten fit one page without the keyboard).
  const int kept = 9 / memoListRows();
  const int keptPages = (10 + memoListRows(true) - 1) / memoListRows(true);
  CHECK(r.where() == "screen=memos page=" + std::to_string(kept + 1) + "/" + std::to_string(keptPages) +
                         " overlay=none kb=letters");
  // A memo opened from the list with the keyboard up is ready to type in:
  // the first row on that page, memo 6 (memo 1 at Compact's line).
  const std::string second =
      "screen=memo:" + std::to_string(kept * memoListRows(true) + 1) + "/10 page=1/1 overlay=none kb=letters";
  CHECK(r.tap(200, 64 + 30) == Refresh::Fast);
  CHECK(r.where() == second);
  // Leaving the memo leaves the keyboard open.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.where() == "screen=launcher page=1/1 overlay=none kb=letters");
  r.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  r.after();
  // Memos reopens in the memo it was left in, to be typed in; Record > New
  // Memo starts another.
  CHECK(r.where() == second);
  r.tap(kBarMenu, kBarY);
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(r.where() == "screen=memo:11/11 page=1/1 overlay=none kb=letters");
  r.key(Key::BottomButton);  // an empty memo is thrown away

  // Preferences, from the Options menu: the keyboard stays open and keys
  // do nothing. A menu draws over the keyboard as over any screen.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  renderBoth(r.app, r.t, "launcher-keyboard-menu");
  r.tap(150, 26);  // Options
  CHECK(tapMenu(r, 0) != Refresh::None);
  // Its index: the six names fit above the keyboard, where they are at
  // full height.
  CHECK(r.where() == "screen=prefs:index page=1/1 overlay=none kb=letters");
  renderBoth(r.app, r.t, "prefs-index-keyboard");
  CHECK(r.press(keyOf('a')) == Refresh::None);
  CHECK(logged("ui: kb ignored screen=prefs"));
  CHECK(r.press(kShift) == Refresh::None);
  CHECK(r.panel("General") == Refresh::Fast);
  CHECK(r.where() == generalAt(actionBarTop(true), " overlay=none kb=letters"));
  renderBoth(r.app, r.t, "prefs-keyboard-open");
  // The Buttons panel is taller than the space: two pages.
  CHECK(pickPanel(r, 5) != Refresh::None);  // Buttons, the sixth
  CHECK(r.where() == "screen=prefs:buttons page=1/2 overlay=none kb=letters");
  renderBoth(r.app, r.t, "prefs-buttons-keyboard");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=prefs:buttons page=2/2"));
  renderBoth(r.app, r.t, "prefs-buttons-keyboard-page2");
  // Scrolled to its bottom, the bottom button's row is where the App says;
  // its list opens over it there.
  CHECK(tapControl(r, Control::BottomButton) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=button control=8"));
  renderBoth(r.app, r.t, "prefs-buttons-keyboard-popup");
  CHECK(r.tap(474, 30) != Refresh::None);  // outside, at the title row's right
  CHECK(r.at("screen=prefs:buttons page=2/2 overlay=none"));
  // Closing it gives Preferences its full height back, on its first page.
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(logged("ui: keyboard close why=keyboard_button"));
  CHECK(r.where() == "screen=prefs:buttons page=1/1 overlay=none");
  // The keyboard's Hide key closes it as the Keyboard control does.
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  logLines.clear();
  CHECK(r.tap(kHideKey.x, kHideKey.y) == Refresh::Fast);
  CHECK(logged("ui: kb key=hide") && logged("ui: keyboard close why=hide_key"));
  CHECK(r.where() == "screen=prefs:buttons page=1/1 overlay=none");

  // Opened and closed, the launcher is drawn as it was, byte for byte.
  Rig a, b;
  CHECK(b.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(b.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(b.where() == "screen=launcher page=1/1 overlay=none");
  for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
    Screen sa, sb;
    Surface fa = sa.surface(m), fb = sb.surface(m);
    a.app.draw(fa, b.t);
    b.app.draw(fb, b.t);
    CHECK(sa.px == sb.px);
  }
  // Page 2 above the keyboard (apps 12 to 23) is page 1 again when it
  // closes: the first app shown, Prefs, is on it.
  Rig c;
  c.tap(kBarKeyboard, kBarY);
  c.tap(kBarDown, kBarY);
  c.tap(kBarKeyboard, kBarY);
  CHECK(c.where() == "screen=launcher page=1/1 overlay=none");
  // Sleep closes it.
  Rig d;
  d.tap(kBarKeyboard, kBarY);
  d.app.sleep(d.t += 1000, 80);
  d.app.wake(d.t += 1000, d.app.clockMs(d.t));
  CHECK(d.where() == "screen=launcher page=1/1 overlay=none");
}

// Preferences > Keyboard > Layout: QWERTY or Alphabetical, the same grid.
// In a memo, Hide saves what was typed and gives the memo its full height
// back, as the Keyboard control does; Done is still on the action bar.
void test_keyboard_hide_key() {
  TestStore store;
  MemoRig r(&store);
  r.openMemos();
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);  // New, with the keyboard open
  r.showEach = false;
  r.type("hi");
  CHECK(r.where().find(" kb=letters") != std::string::npos);
  renderBoth(r.app, r.t, "memo-hide-key");
  logLines.clear();
  CHECK(r.press(kHideKey) == Refresh::Fast);
  CHECK(logged("ui: kb key=hide") && logged("ui: keyboard close why=hide_key"));
  CHECK(r.where() == "screen=memo:10/10 page=1/1 overlay=none kb=off");
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);  // Done
  CHECK(r.where().find("screen=memos ") == 0);
}

void test_keyboard_alphabetical() {
  using keyboard::Layout;
  CHECK(keyboard::keyCount(Layout::LettersAbc) == keyboard::keyCount(Layout::Letters));
  for (int i = 0; i < keyboard::keyCount(Layout::Letters); ++i) {
    const keyboard::Key& q = keyboard::keyAt(Layout::Letters, i);
    const keyboard::Key& a = keyboard::keyAt(Layout::LettersAbc, i);
    CHECK(q.box.x == a.box.x && q.box.y == a.box.y && q.box.w == a.box.w && q.box.h == a.box.h);
    CHECK(q.kind == a.kind);
    if (q.kind != keyboard::KeyKind::Char || (q.ch >= 'a' && q.ch <= 'z') != true) CHECK(q.ch == a.ch);
  }
  // A to J, K to S (inset half a key at each end), Shift, T to Z, Delete.
  const char* abc = "abcdefghijklmnopqrs";
  for (int i = 0; i < 19; ++i) CHECK(keyboard::keyAt(Layout::LettersAbc, i).ch == abc[i]);
  CHECK(keyboard::keyAt(Layout::LettersAbc, 10).box.x == 30);
  CHECK(keyboard::keyAt(Layout::LettersAbc, 19).kind == keyboard::KeyKind::Shift);
  for (int i = 0; i < 7; ++i) CHECK(keyboard::keyAt(Layout::LettersAbc, 20 + i).ch == "tuvwxyz"[i]);
  CHECK(keyboard::keyAt(Layout::LettersAbc, 27).kind == keyboard::KeyKind::Delete);
  CHECK(keyboard::keyAt(Layout::LettersAbc, 28).kind == keyboard::KeyKind::ToNumbers);
  for (int i = 0; i < keyboard::keyCount(Layout::LettersAbc); ++i) {
    const Rect& r = keyboard::keyAt(Layout::LettersAbc, i).box;
    CHECK(keyboard::keyHit(Layout::LettersAbc, r.x + r.w / 2, r.y + r.h / 2) == &keyboard::keyAt(Layout::LettersAbc, i));
  }
  CHECK(std::strcmp(keyboard::layoutName(Layout::LettersAbc, keyboard::Shift::Off), "abc") == 0);
  CHECK(std::strcmp(keyboard::layoutName(Layout::LettersAbc, keyboard::Shift::Once), "abc-shift") == 0);

  // Choosing it in Preferences > Keyboard.
  TestStore store;
  MemoRig r(&store);
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));  // Prefs
  r.after();
  CHECK(r.panel("Keyboard") == Refresh::Fast);
  CHECK(r.tap(prefsCtl(0).x, prefsCtl(0).y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=keyboard_layout control=0"));
  renderBoth(r.app, r.t, "keyboard-layout-popup");
  // QWERTY (index 0) over the row; Alphabetical under it.
  CHECK(r.tap(kPopupX(), kPopupItem(0, 0, 1, 2)) == Refresh::Fast);
  CHECK(logged("ui: popup choose=\"Alphabetical\""));
  CHECK(r.app.settings().keyboardLayout == KeyboardLayout::Alphabetical);
  CHECK(r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "prefs-keyboard-abc");

  // A memo's keyboard is now A to Z. Numbers come back to it.
  r.key(Key::BottomButton);
  r.openMemos();
  r.tap(200, 64 + 30);
  CHECK(r.tap(300, kMemoRowY(7)) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=abc"));
  renderBoth(r.app, r.t, "memo-keyboard-abc");
  CHECK(r.press(keyIn(Layout::LettersAbc, keyboard::KeyKind::Char, 'q')) == Refresh::CursorLine);
  CHECK(typed(r, "q"));
  CHECK(r.press(kShift) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=abc-shift"));
  renderBoth(r.app, r.t, "memo-keyboard-abc-shift");
  CHECK(r.press(keyIn(Layout::LettersAbc, keyboard::KeyKind::Char, 'z')) == Refresh::Fast);
  CHECK(typed(r, "Z"));
  CHECK(r.press(kLayoutKey) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=numbers"));
  CHECK(r.press(kLayoutKey) == Refresh::Fast);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=abc"));

  // Show lowercase letters applies to it too; the launcher's jump works.
  Settings s = testDefaults();
  s.keyboardLayout = KeyboardLayout::Alphabetical;
  s.showLowercase = true;
  MemoRig l(s);
  CHECK(l.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(l.where() == "screen=launcher page=1/1 overlay=none kb=abc");
  renderBoth(l.app, l.t, "launcher-keyboard-abc-lowercase");
  l.app.setLauncherApps(longLauncher());
  CHECK(l.press(keyIn(Layout::LettersAbc, keyboard::KeyKind::Char, 't')) == Refresh::Fast);
  CHECK(logged("ui: launcher jump key=t app=Tasks page=2/2"));

  // The panel picker lists the panels as the index does, Keyboard after
  // Buttons. The sleep record keeps each panel's own number: Storage is
  // still 3.
  Rig m;
  m.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  m.after();
  m.panel("General");
  CHECK(pickPanel(m, 6) != Refresh::None);
  CHECK(logged("ui: prefs panel=keyboard from=picker"));
  CHECK(m.at("screen=prefs:keyboard"));
  ResumeState rs = m.app.resumeState(m.t);
  CHECK(rs.prefsPanel == 4);
  rs.prefsPanel = 3;
  Rig n;
  n.app.restore(rs, n.t, rs.clockMs);
  CHECK(n.at("screen=prefs:storage"));
}

// Preferences > Buttons > Slots: 4, 5 or 6 equal slots, as push buttons.
void test_bar_slots_panel() {
  using A = ButtonAction;
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  r.panel("Buttons");
  CHECK(r.at("screen=prefs:buttons"));
  CHECK(tapBarSlots(r, 6) == Refresh::Fast);
  CHECK(logged("ui: bar slots=6"));
  CHECK(r.app.settings().barSlots == 6);
  CHECK(r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "bar-6-slots");
  // Six slots of 80 px; the sixth is Nothing until set.
  CHECK(r.tap(440, kBarY) == Refresh::None);
  CHECK(logged("ui: bar slot=6 action=\"Nothing\""));
  CHECK(r.tap(79, kBarY) == Refresh::Fast);  // slot 1, Menu
  CHECK(logged("ui: bar slot=1 action=\"Menu\""));
  r.tap(79, kBarY);
  // Slot 6 to Scroll, the eighth action.
  CHECK(tapControl(r, Control::BarSlot6) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=button control=7"));
  CHECK(tapAction(r, A::Scroll) != Refresh::None);
  CHECK(r.app.settings().buttons[static_cast<int>(Control::BarSlot6)] == A::Scroll);
  renderBoth(r.app, r.t, "bar-6-slots-scroll");
  // Down to 4: the last two slots' actions are hidden and kept.
  CHECK(tapBarSlots(r, 4) == Refresh::Fast);
  CHECK(r.app.settings().barSlots == 4);
  CHECK(r.app.settings().buttons[static_cast<int>(Control::BarSlot5)] == A::Down);
  CHECK(r.app.settings().buttons[static_cast<int>(Control::BarSlot6)] == A::Scroll);
  renderBoth(r.app, r.t, "bar-4-slots");
  CHECK(r.tap(420, kBarY) == Refresh::None);  // slot 4 of 120 px: Up, page 1 of 1
  CHECK(logged("ui: bar slot=4 action=\"Up\""));
  // Back to 5: slot 5 has its Down again.
  CHECK(tapBarSlots(r, 5) == Refresh::Fast);
  CHECK(r.tap(432, kBarY) == Refresh::None);
  CHECK(logged("ui: bar slot=5 action=\"Down\""));
  // Home on slot 5 only: 4 slots would hide it, so the bottom button takes
  // Home, with no alert.
  tapControl(r, Control::BarSlot5);
  tapAction(r, A::Home);
  tapControl(r, Control::BottomButton);
  tapAction(r, A::Down);
  CHECK(r.app.settings().buttons[static_cast<int>(Control::BottomButton)] == A::Down);
  CHECK(tapBarSlots(r, 4) == Refresh::Fast);
  CHECK(logged("ui: buttons home_given control=bottom_button why=bar_slots"));
  CHECK(r.at("screen=prefs:buttons page=1/1 overlay=none"));
  CHECK(r.app.settings().barSlots == 4);
  CHECK(r.app.settings().buttons[static_cast<int>(Control::BottomButton)] == A::Home);
  renderBoth(r.app, r.t, "bar-slots-home-given");
  // Default: five slots and the shipped buttons.
  r.app.takeSettingsChanged();
  CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
  CHECK(r.app.settings() == testDefaults());

  // Every action's icon fits a slot of 80 px: nothing white on or beside
  // the line between two slots.
  for (int a = 0; a < kButtonActionCount; ++a) {
    Settings s = testDefaults();
    s.barSlots = 6;
    for (int k = 0; k < 6; ++k) s.buttons[static_cast<int>(barSlot(k))] = static_cast<A>(a);
    s.buttons[static_cast<int>(Control::BottomButton)] = A::Home;
    const App app(s, 1000, collect);
    for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
      Screen sc;
      Surface f = sc.surface(m);
      app.draw(f, 1000);
      int edge = 0, inside = 0;
      for (int y = 720; y < 800; ++y)
        for (int x = 0; x < kScreenW; ++x) {
          const bool white = f.at(x, y) >= 0x80;
          const int fromEdge = x % 80;
          if (fromEdge < 4 || fromEdge >= 76) edge += white;
          inside += white;
        }
      CHECK(edge == 0);
      CHECK((inside == 0) == (static_cast<A>(a) == A::Nothing));
    }
  }
  Settings icons = testDefaults();
  icons.barSlots = 6;
  const A six[6] = {A::Home, A::Menu, A::Keyboard, A::Time, A::Scroll, A::Down};
  for (int k = 0; k < 6; ++k) icons.buttons[static_cast<int>(barSlot(k))] = six[k];
  const App iconApp(icons, 1000, collect);
  renderBoth(iconApp, 1000, "bar-6-slots-icons");
}

// Scroll on a bar slot: a flick up over it pages up, a flick down pages
// down, a tap on its upper half pages up and on its lower half down; each
// contact is logged with the rule that decided it.
void test_flick() {
  constexpr int kMid = 760;  // the upright slot's middle
  auto is = [](const FlickResult& f, Flick want, const char* reason) {
    return f.flick == want && std::strcmp(f.reason, reason) == 0;
  };
  // Up needs 24 px; 23 is a tap, here on the lower half.
  CHECK(is(classifyFlick(0, 760, 0, 736, 100, kMid), Flick::Up, "flick"));
  CHECK(is(classifyFlick(0, 760, 0, 737, 100, kMid), Flick::Down, "tap_lower"));
  // Down needs 8 px; 7 is a tap, here on the upper half.
  CHECK(is(classifyFlick(0, 750, 0, 758, 100, kMid), Flick::Down, "flick"));
  CHECK(is(classifyFlick(0, 750, 0, 757, 100, kMid), Flick::Up, "tap_upper"));
  // A tap: the middle row is the lower half.
  CHECK(is(classifyFlick(10, 759, 10, 759, 80, kMid), Flick::Up, "tap_upper"));
  CHECK(is(classifyFlick(10, 760, 10, 760, 80, kMid), Flick::Down, "tap_lower"));
  // Slow: past 600 ms, a flick or a tap.
  CHECK(is(classifyFlick(0, 760, 0, 700, kFlickMaxMs, kMid), Flick::Up, "flick"));
  CHECK(is(classifyFlick(0, 760, 0, 700, kFlickMaxMs + 1, kMid), Flick::None, "slow"));
  CHECK(is(classifyFlick(0, 760, 0, 760, kFlickMaxMs, kMid), Flick::Down, "tap_lower"));
  CHECK(is(classifyFlick(0, 760, 0, 760, kFlickMaxMs + 1, kMid), Flick::None, "slow"));
  // Sideways: a flick moving more across than up or down, a tap more than
  // 16 px across.
  CHECK(is(classifyFlick(0, 760, 30, 730, 100, kMid), Flick::Up, "flick"));  // as far up as across
  CHECK(is(classifyFlick(0, 760, 31, 730, 100, kMid), Flick::None, "sideways"));
  CHECK(is(classifyFlick(0, 750, 8, 758, 100, kMid), Flick::Down, "flick"));
  CHECK(is(classifyFlick(0, 750, 9, 758, 100, kMid), Flick::None, "sideways"));
  CHECK(is(classifyFlick(0, 750, 16, 750, 100, kMid), Flick::Up, "tap_upper"));
  CHECK(is(classifyFlick(0, 750, -17, 750, 100, kMid), Flick::None, "sideways"));

  using A = ButtonAction;
  Settings s = testDefaults();
  s.buttons[static_cast<int>(Control::BarSlot3)] = A::Scroll;

  // Every contact on the slot in a device log (Scroll in slot 3 of 5,
  // upright), measured before this rule: before, only the flick up lines
  // and the 38 px flick down paged. Now each pages the way it was meant.
  struct Contact {
    int sx, sy, ex, ey;
    uint32_t ms;
    const char* result;
    const char* reason;
  };
  const Contact fromDevice[] = {
      {257, 765, 257, 765, 66, "down", "tap_lower"},  {259, 758, 257, 776, 88, "down", "flick"},
      {261, 757, 261, 768, 138, "down", "flick"},     {259, 760, 259, 760, 88, "down", "tap_lower"},
      {252, 758, 252, 766, 121, "down", "flick"},     {257, 762, 281, 645, 116, "up", "flick"},
      {259, 758, 251, 781, 94, "down", "flick"},      {258, 759, 252, 775, 292, "down", "flick"},
      {263, 744, 258, 782, 154, "down", "flick"},     {264, 767, 264, 767, 83, "down", "tap_lower"},
      {268, 755, 276, 693, 105, "up", "flick"},
  };
  {
    Rig dr(s);
    for (const Contact& c : fromDevice) {
      logLines.clear();
      CHECK(dr.tap(c.sx, c.sy) == Refresh::None);
      CHECK(classifyFlick(c.sx, c.sy, c.ex, c.ey, c.ms, kMid).flick != Flick::None);
      dr.app.release(c.ex, c.ey, c.ms, dr.t += c.ms);
      char want[128];
      std::snprintf(want, sizeof(want), "ui: flick slot=3 start=%d,%d end=%d,%d dy=%d ms=%lu result=%s reason=%s", c.sx,
                    c.sy, c.ex, c.ey, c.ey - c.sy, static_cast<unsigned long>(c.ms), c.result, c.reason);
      CHECK(logged(want));
    }
  }

  MemoRig r(s);
  r.openMemos();
  CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);  // the long memo, 3 pages
  CHECK(r.at(longAt(1).c_str()));
  renderBoth(r.app, r.t, "memo-bar-scroll");
  // A flick down starting on the slot: Down.
  CHECK(r.tap(kBarTime, 730) == Refresh::None);
  CHECK(logged("ui: bar slot=3 action=\"Scroll\""));
  CHECK(r.app.release(kBarTime, 790, 120, r.t += 120) == Refresh::Fast);
  CHECK(logged("ui: flick slot=3 start=240,730 end=240,790 dy=60 ms=120 result=down reason=flick"));
  CHECK(r.at(longAt(2).c_str()));
  // A flick up that leaves the bar still counts: it started on the slot.
  CHECK(r.tap(kBarTime, 770) == Refresh::None);
  CHECK(r.app.release(236, 600, 150, r.t += 150) == Refresh::Fast);
  CHECK(logged("ui: flick slot=3 start=240,770 end=236,600 dy=-170 ms=150 result=up reason=flick"));
  CHECK(r.at(longAt(1).c_str()));
  // A tap on the lower half pages down, on the upper half up.
  CHECK(r.tap(kBarTime, kBarY) == Refresh::None);
  CHECK(r.app.release(kBarTime, kBarY, 80, r.t += 80) == Refresh::Fast);
  CHECK(logged("ui: flick slot=3 start=240,760 end=240,760 dy=0 ms=80 result=down reason=tap_lower"));
  CHECK(r.at(longAt(2).c_str()));
  CHECK(r.tap(kBarTime, kBarY - 1) == Refresh::None);
  CHECK(r.app.release(kBarTime, kBarY - 1, 80, r.t += 80) == Refresh::Fast);
  CHECK(logged("ui: flick slot=3 start=240,759 end=240,759 dy=0 ms=80 result=up reason=tap_upper"));
  CHECK(r.at(longAt(1).c_str()));
  // The edges. Down: 8 px is a flick, 7 a tap (here on the upper half, so
  // Up). Up: 24 px is a flick, 23 a tap (here on the lower half, so Down).
  r.tap(kBarTime, 750);
  CHECK(r.app.release(kBarTime, 758, 100, r.t += 100) == Refresh::Fast);
  CHECK(logged("start=240,750 end=240,758 dy=8 ms=100 result=down reason=flick"));
  CHECK(r.at(longAt(2).c_str()));
  r.tap(kBarTime, 750);
  CHECK(r.app.release(kBarTime, 757, 100, r.t += 100) == Refresh::Fast);
  CHECK(logged("start=240,750 end=240,757 dy=7 ms=100 result=up reason=tap_upper"));
  CHECK(r.at(longAt(1).c_str()));
  r.tap(kBarTime, 770);
  CHECK(r.app.release(kBarTime, 747, 100, r.t += 100) == Refresh::Fast);
  CHECK(logged("start=240,770 end=240,747 dy=-23 ms=100 result=down reason=tap_lower"));
  CHECK(r.at(longAt(2).c_str()));
  r.tap(kBarTime, 770);
  CHECK(r.app.release(kBarTime, 746, 100, r.t += 100) == Refresh::Fast);
  CHECK(logged("start=240,770 end=240,746 dy=-24 ms=100 result=up reason=flick"));
  CHECK(r.at(longAt(1).c_str()));
  // 600 ms counts, 601 is too slow, for a flick or a tap; a tap that moves
  // more than 16 px across is sideways.
  r.tap(kBarTime, 740);
  CHECK(r.app.release(kBarTime, 790, 600, r.t += 600) == Refresh::Fast);
  CHECK(r.at(longAt(2).c_str()));
  r.tap(kBarTime, 740);
  CHECK(r.app.release(kBarTime, 790, 601, r.t += 601) == Refresh::None);
  CHECK(logged("dy=50 ms=601 result=none reason=slow"));
  r.tap(kBarTime, kBarY);
  CHECK(r.app.release(kBarTime, kBarY, 601, r.t += 601) == Refresh::None);
  CHECK(logged("dy=0 ms=601 result=none reason=slow"));
  r.tap(kBarTime, kBarY);
  CHECK(r.app.release(kBarTime + 17, kBarY, 100, r.t += 100) == Refresh::None);
  CHECK(logged("end=257,760 dy=0 ms=100 result=none reason=sideways"));
  CHECK(r.at(longAt(2).c_str()));
  r.tap(kBarTime, 780);
  CHECK(r.app.release(kBarTime, 700, 600, r.t += 600) == Refresh::Fast);
  CHECK(r.at(longAt(1).c_str()));
  // A release whose contact did not start on the slot does nothing, and
  // logs nothing.
  const size_t lines = logLines.size();
  r.tap(kBarDown, kBarY);
  CHECK(r.app.release(kBarDown, 600, 100, r.t += 100) == Refresh::None);
  CHECK(r.app.release(kBarTime, 600, 100, r.t += 100) == Refresh::None);
  for (size_t i = lines; i < logLines.size(); ++i) CHECK(logLines[i].find("ui: flick") == std::string::npos);
  // With the menu open, a flick closes it, as a tap on Up or Down does.
  r.tap(kBarMenu, kBarY);
  CHECK(r.at(longAt(2, " overlay=menu").c_str()));
  r.tap(kBarTime, 770);
  CHECK(r.app.release(kBarTime, 700, 100, r.t += 100) == Refresh::Fast);
  CHECK(r.at(longAt(2, " overlay=none").c_str()));
  // A button set to Scroll does nothing.
  Settings k = testDefaults();
  k.buttons[static_cast<int>(Control::LeftButton)] = A::Scroll;
  Rig kr(k);
  CHECK(kr.key(Key::LeftButton) == Refresh::None);
  CHECK(logged("ui: key left action=\"Scroll\""));
}

// Full refresh: any control may take it. It redraws the screen as it is,
// whatever is open over it, with a full refresh, and changes nothing else.
void test_full_refresh() {
  using A = ButtonAction;
  CHECK(std::strcmp(buttonActionName(A::FullRefresh), "Full refresh") == 0);
  CHECK(std::strcmp(controlActionName(Control::LeftButton, A::FullRefresh), "Full refresh") == 0);
  // No control has it by default.
  const Settings d = testDefaults();
  for (int c = 0; c < kControlCount; ++c) CHECK(d.buttons[c] != A::FullRefresh);

  Settings s = d;
  s.buttons[static_cast<int>(Control::BarSlot3)] = A::FullRefresh;
  s.buttons[static_cast<int>(Control::LeftButton)] = A::FullRefresh;
  MemoRig r(s);
  r.openMemos();
  CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);  // the long memo, 3 pages
  CHECK(r.at(longAt(1, " overlay=none").c_str()));
  renderBoth(r.app, r.t, "memo-bar-full-refresh");
  // The screen after it is the screen before it, byte for byte.
  Screen before, after;
  Surface b = before.surface(RenderMode::Mono);
  r.app.draw(b, r.t);
  const std::string where = r.where();
  CHECK(r.tap(kBarTime, kBarY) == Refresh::Full);
  CHECK(logged("ui: bar slot=3 action=\"Full refresh\""));
  CHECK(logged("ui: full refresh asked"));
  CHECK(r.where() == where);
  Surface a = after.surface(RenderMode::Mono);
  CHECK(r.app.draw(a, r.t, true).h == kScreenH);
  CHECK(before.px == after.px);
  // A side button set to it does the same.
  CHECK(r.key(Key::LeftButton) == Refresh::Full);
  CHECK(logged("ui: key left action=\"Full refresh\""));
  CHECK(r.where() == where);
  // It starts the count of closes again: the fifth close after it is the
  // next full one.
  for (int i = 1; i <= kFullRefreshEveryNthClose; ++i) {
    CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
    CHECK(r.tap(kBarMenu, kBarY) == (i == kFullRefreshEveryNthClose ? Refresh::Full : Refresh::Fast));
  }
  // With a menu open, it refreshes the menu too and leaves it open, from
  // the bar and from a button.
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.at(longAt(1, " overlay=menu").c_str()));
  CHECK(r.tap(kBarTime, kBarY) == Refresh::Full);
  CHECK(r.at(longAt(1, " overlay=menu").c_str()));
  CHECK(r.key(Key::LeftButton) == Refresh::Full);
  CHECK(r.at(longAt(1, " overlay=menu").c_str()));
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::Fast);
  CHECK(r.at(longAt(1, " overlay=none").c_str()));

  // While typing, it refreshes the whole screen, not the cursor's line,
  // and the keyboard stays open with the memo as typed.
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  r.type(" ok");
  r.show();
  const std::string typing = r.where();
  CHECK(r.tap(kBarTime, kBarY) == Refresh::Full);
  CHECK(r.where() == typing);
  Surface k = r.kept.surface(RenderMode::Mono);
  CHECK(r.app.draw(k, r.t, true).h == kScreenH);
  renderBoth(r.app, r.t, "memo-typing-bar-full-refresh");
}

// --- Turned (docs/orientation.md) -------------------------------------------

// The transform: every corner of the screen, held each way, to the portrait
// frame the touch controller reports in and the panel the display draws,
// and back.
void test_orientation_transform() {
  using O = Orientation;
  CHECK(screenWidth(O::Upright) == 480 && screenHeight(O::Upright) == 800);
  CHECK(screenWidth(O::RightEdgeUp) == 800 && screenHeight(O::RightEdgeUp) == 480);
  CHECK(screenWidth(O::RightEdgeDown) == 800 && screenHeight(O::RightEdgeDown) == 480);
  // Right edge up: the reader's top-left is the device's top-right corner
  // (portrait 479, 0), their top-right its bottom-right (479, 799), with
  // the bar; the screen is the panel's own frame.
  struct Corner {
    O o;
    Point screen, portrait, panel;
  };
  const Corner corners[] = {
      {O::Upright, {0, 0}, {0, 0}, {0, 479}},
      {O::Upright, {479, 0}, {479, 0}, {0, 0}},
      {O::Upright, {0, 799}, {0, 799}, {799, 479}},
      {O::Upright, {479, 799}, {479, 799}, {799, 0}},
      {O::RightEdgeUp, {0, 0}, {479, 0}, {0, 0}},
      {O::RightEdgeUp, {799, 0}, {479, 799}, {799, 0}},
      {O::RightEdgeUp, {0, 479}, {0, 0}, {0, 479}},
      {O::RightEdgeUp, {799, 479}, {0, 799}, {799, 479}},
      // Right edge down: the reader's top-left is the device's bottom-left
      // (0, 799), by the bar; their bottom-right its top-right (479, 0).
      {O::RightEdgeDown, {0, 0}, {0, 799}, {799, 479}},
      {O::RightEdgeDown, {799, 0}, {0, 0}, {0, 479}},
      {O::RightEdgeDown, {0, 479}, {479, 799}, {799, 0}},
      {O::RightEdgeDown, {799, 479}, {479, 0}, {0, 0}},
  };
  for (const Corner& c : corners) {
    CHECK(screenToPortrait(c.o, c.screen.x, c.screen.y) == c.portrait);
    CHECK(portraitToScreen(c.o, c.portrait.x, c.portrait.y) == c.screen);
    CHECK(screenToPanel(c.o, c.screen.x, c.screen.y) == c.panel);
  }
  // Every pixel goes there and back, and no two land on one.
  for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown}) {
    std::vector<uint8_t> hit(static_cast<size_t>(kPanelW) * kPanelH, 0);
    int bad = 0;
    for (int y = 0; y < screenHeight(o); ++y)
      for (int x = 0; x < screenWidth(o); ++x) {
        const Point p = screenToPortrait(o, x, y);
        const Point b = portraitToScreen(o, p.x, p.y);
        const Point n = screenToPanel(o, x, y);
        bad += !(b.x == x && b.y == y) || p.x < 0 || p.x >= 480 || p.y < 0 || p.y >= 800;
        bad += hit[static_cast<size_t>(n.y) * kPanelW + n.x]++ != 0;
      }
    CHECK(bad == 0);
  }
  // A pixel drawn at each corner reaches the panel there: presentMono and
  // the PNG writers go through the same transform.
  for (const Corner& c : corners) {
    Screen sc;
    Surface f = sc.surface(RenderMode::Mono);
    f.setOrientation(c.o);
    f.clear(kWhite);
    f.fill({c.screen.x, c.screen.y, 1, 1}, kBlack);
    std::vector<uint8_t> frame(kFrameBytes, 0xFF);
    presentMono(f, frame.data(), kWidthBytes);
    int black = 0;
    for (uint8_t b : frame) black += 8 - __builtin_popcount(b);
    CHECK(black == 1);
    CHECK(!(frame[static_cast<size_t>(c.panel.y) * kWidthBytes + c.panel.x / 8] & (0x80 >> (c.panel.x & 7))));
    // The gray planes too: black is (0, 0).
    std::vector<uint8_t> base(kFrameBytes), lsb(kFrameBytes), msb(kFrameBytes);
    presentGray(f, base.data(), lsb.data(), msb.data(), kWidthBytes);
    CHECK(base == frame);
  }
  // A band presented alone writes what a whole present writes there.
  for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown}) {
    Screen sc;
    Surface f = sc.surface(RenderMode::Mono);
    f.setOrientation(o);
    for (int y = 0; y < f.height(); ++y)
      for (int x = 0; x < f.width(); ++x) f.fill({x, y, 1, 1}, ((x * 7 + y * 13) % 5) ? kWhite : kBlack);
    std::vector<uint8_t> whole(kFrameBytes), part(kFrameBytes, 0xAA);
    presentMono(f, whole.data(), kWidthBytes);
    const Rect band = {0, 120, f.width(), 56};
    presentMono(f, part.data(), kWidthBytes, band);
    const Rect n = panelRect(o, band);
    int bad = 0;
    for (int y = n.y; y < n.bottom(); ++y)
      for (int b = n.x / 8; b < (n.right() + 7) / 8; ++b)
        bad += part[static_cast<size_t>(y) * kWidthBytes + b] != whole[static_cast<size_t>(y) * kWidthBytes + b];
    CHECK(bad == 0);
    // Turned, the band runs along the panel's x axis, its ends on bytes.
    if (turned(o)) CHECK(n.x == 0 && n.w == 800 && n.h == 56);
  }
  CHECK(panelRect(O::Upright, {0, 80, 480, 56}).x == 80 && panelRect(O::Upright, {0, 80, 480, 56}).w == 56);
  CHECK(panelRect(O::RightEdgeDown, {0, 80, 800, 56}).y == 480 - 136);
}

// A tap at screen point (x, y) as the reader sees it: the touch controller
// reports it in portrait coordinates.
Refresh tapSeen(Rig& r, int x, int y) {
  const Point p = screenToPortrait(r.app.orientation(), x, y);
  return r.tap(p.x, p.y);
}

Settings heldAs(Orientation o) {
  Settings s = testDefaults();
  s.orientation = o;
  if (turned(o)) s.lastTurned = o;
  return s;
}

// A panel's name at the right of its title row is a picker of panels: its
// list holds every panel, in the index's order, the one shown chosen, and a
// choice goes straight to that panel's first page.
void test_prefs_panel_picker() {
  using O = Orientation;
  const PrefsCatalog& c = organizerPrefsCatalog();
  const std::vector<int> order = prefsIndexOrder(c);
  const auto itemOf = [&](const char* name) {
    for (size_t k = 0; k < order.size(); ++k)
      if (std::strcmp(c.entries[order[k]].name, name) == 0) return static_cast<int>(k);
    return -1;
  };
  const int n = static_cast<int>(order.size());
  const auto choose = [&](Rig& r, const char* name) {
    const Point p = r.app.tapPoint(r.app.popupItemRect(itemOf(name)));
    return r.tap(p.x, p.y);
  };
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(testDefaults(), &store, &st);
  settingsApp = &r.app;
  st.boot();
  ResumeState at;
  at.screen = 3;  // Preferences
  at.prefsIndex = true;
  at.clockMs = kDefaultClockSeconds * 1000;
  r.app.restore(at, r.t, at.clockMs);
  CHECK(r.at("screen=prefs:index"));
  CHECK(r.panel("Storage") == Refresh::Fast);
  // Storage's last page: the picker opens over it.
  toLastPage(r);
  CHECK(pageOf(r).first == pageOf(r).second && pageOf(r).second > 1);
  CHECK(r.tap(420, 26) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=prefs_panel control=0"));
  CHECK(r.where().find(" overlay=popup") != std::string::npos);
  // Every panel, the one shown chosen; the list kept on the screen.
  for (int k = 0; k < n; ++k) CHECK(r.app.popupItemRect(k).h > 0 && r.app.popupItemRect(k).y >= 4);
  renderBoth(r.app, r.t, "prefs-panel-picker");
  // The panel shown: the list closes and the page stays.
  CHECK(choose(r, "Storage") != Refresh::None);
  CHECK(logged("ui: popup choose=\"Storage\""));
  CHECK(r.at(storageAt(uprightStoragePages(), uprightStoragePages(), " overlay=none").c_str()));
  // Another: straight there, on its first page.
  CHECK(r.tap(420, 26) == Refresh::Fast);
  CHECK(choose(r, "Display") != Refresh::None);
  CHECK(logged("ui: prefs panel=display from=picker"));
  CHECK(r.at("screen=prefs:display page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "prefs-panel-picker-chosen");
  // Done still goes back to the index, which has no picker.
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);
  CHECK(r.at("screen=prefs:index page=1/1 overlay=none"));
  CHECK(r.tap(420, 26) == Refresh::None);
  settingsApp = nullptr;

  // Turned: the list fits the area beside the bar.
  Rig t(heldAs(O::RightEdgeUp));
  at.prefsIndex = false;
  at.prefsPanel = 0;  // General
  t.app.restore(at, t.t, at.clockMs);
  CHECK(t.at("screen=prefs:general"));
  const Point name = t.app.tapPoint({720 - 60, 10, 20, 20});
  CHECK(t.tap(name.x, name.y) == Refresh::Fast);
  CHECK(t.where().find(" overlay=popup") != std::string::npos);
  for (int k = 0; k < n; ++k) {
    const Point p = t.app.screenPoint(t.app.popupItemRect(k));
    CHECK(p.x > 0 && p.x < 720 && p.y > 0 && p.y < 480);
  }
  renderBoth(t.app, t.t, "turned-prefs-panel-picker");
  CHECK(choose(t, "Wi-Fi") != Refresh::None);
  CHECK(t.at("screen=prefs:wifi page=1/"));
}

// Preferences > Storage held turned: too tall for the area, it scrolls in
// three pages, and Import's question and Restore's list fit it.
void test_turned_storage() {
  using O = Orientation;
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(heldAs(O::RightEdgeUp), &store, &st);
  settingsApp = &r.app;
  st.boot();
  const std::string mine = "Weekend\nA walk";
  st.fake.files["/pxos/memos/weekend.txt"].assign(mine.begin(), mine.end());
  ResumeState at;
  at.screen = 3;      // Preferences
  at.prefsPanel = 3;  // Storage
  at.clockMs = kDefaultClockSeconds * 1000;
  r.app.restore(at, r.t, at.clockMs);
  const int pages = storagePages(480 - 72 - 8);
  CHECK(r.at(storageAt(1, pages, " overlay=none held=right_edge_up").c_str()));
  renderBoth(r.app, r.t, "turned-storage-page1");
  for (int p = 2; p <= pages; ++p) CHECK(tapSeen(r, 760, 48) == Refresh::Fast);  // slot 5, at the top: Down
  CHECK(r.at(storageAt(pages, pages, " overlay=none").c_str()));
  renderBoth(r.app, r.t, "turned-storage-page3");
  // Import…, on its last page (its window ends above Done).
  const auto seen = [&r](int i) { return r.app.screenPoint(r.app.prefsControlAt(i)); };
  CHECK(tapSeen(r, seen(2).x, seen(2).y) == Refresh::Fast);
  CHECK(logged("ui: storage import"));
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(r.at(storageAt(pages, pages, " overlay=confirm_import").c_str()));
  renderBoth(r.app, r.t, "turned-import-question");
  // Cancel, where the centered question puts it.
  CHECK(tapButton(r, 1) != Refresh::None);
  CHECK(r.at(storageAt(pages, pages, " overlay=none").c_str()));
  // Restore…: the list.
  CHECK(tapSeen(r, seen(3).x, seen(3).y) == Refresh::Fast);
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(r.at("screen=restore page=1/1 overlay=none held=right_edge_up"));
  renderBoth(r.app, r.t, "turned-restore-list");
  settingsApp = nullptr;
  CHECK(st.fake.outsideCalls == 0);
}

// The turned bar: each slot where it is on the device, 96 px a slot by
// default, icons upright. Right edge up the bar is at the reader's right,
// slot 1 at the bottom; right edge down at the reader's left, slot 1 at the
// top.
void test_turned_bar_and_launcher() {
  using A = ButtonAction;
  using O = Orientation;
  Rig r(heldAs(O::RightEdgeUp));
  CHECK(r.at("screen=launcher page=1/1 overlay=none held=right_edge_up"));
  renderBoth(r.app, r.t, "turned-launcher-page1");
  // Slots run bottom to top: Menu, Keyboard, Time, Up, Down.
  CHECK(tapSeen(r, 760, 432) == Refresh::Fast);
  CHECK(logged("ui: bar slot=1 action=\"Menu\""));
  CHECK(r.at("screen=launcher page=1/1 overlay=menu"));
  renderBoth(r.app, r.t, "turned-launcher-menu");
  CHECK(tapSeen(r, 760, 432) != Refresh::None);
  // The six apps fill the first row: one page. A launcher of 23 takes two.
  CHECK(tapSeen(r, 760, 48) == Refresh::None);  // slot 5: Down
  r.app.setLauncherApps(longLauncher());
  CHECK(tapSeen(r, 760, 48) == Refresh::Fast);
  CHECK(logged("ui: bar slot=5 action=\"Down\""));
  CHECK(r.at("screen=launcher page=2/2"));
  renderBoth(r.app, r.t, "turned-launcher-long-page2");
  CHECK(tapSeen(r, 760, 144) == Refresh::Fast);  // slot 4: Up
  CHECK(r.at("screen=launcher page=1/2"));
  // 6 across in cells of 115, 3 rows of 131 from y 56: Memos is the 11th.
  CHECK(tapSeen(r, 4 * 115 + 57, 56 + 131 + 60) == Refresh::Fast);
  CHECK(logged("ui: press app=Memos"));
  r.after();
  CHECK(r.at("screen=memos page=1/2 overlay=none held=right_edge_up"));
  renderBoth(r.app, r.t, "turned-memos");
  // The list's scroll arrows sit at the area's right, by the bar.
  CHECK(tapSeen(r, 706, actionBarTop(false, 480) - 14) == Refresh::Fast);
  CHECK(r.at("screen=memos page=2/2"));

  // Four and six slots: 120 and 80 px tall.
  Settings six = heldAs(O::RightEdgeUp);
  six.barSlots = 6;
  six.buttons[static_cast<int>(Control::BarSlot6)] = A::Rotation;
  Rig r6(six);
  renderBoth(r6.app, r6.t, "turned-launcher-6-slots");
  CHECK(chrome::deviceBarSlot(5, 6, O::RightEdgeUp).y == 0 && chrome::deviceBarSlot(5, 6, O::RightEdgeUp).h == 80);
  CHECK(chrome::deviceBarSlot(0, 6, O::RightEdgeUp).y == 400);
  CHECK(tapSeen(r6, 760, 0) == Refresh::Full);  // slot 6, the top: Rotation
  CHECK(logged("ui: bar slot=6 action=\"Rotation\""));
  CHECK(r6.at("screen=launcher page=1/1 overlay=none"));
  CHECK(r6.app.orientation() == O::Upright);

  // Every action's icon, turned, stays clear of an 80 x 80 slot's edges.
  for (int a = 0; a < kButtonActionCount; ++a) {
    Settings s = heldAs(O::RightEdgeUp);
    s.barSlots = 6;
    for (int k = 0; k < 6; ++k) s.buttons[static_cast<int>(barSlot(k))] = static_cast<A>(a);
    s.buttons[static_cast<int>(Control::BottomButton)] = A::Home;
    const App app(s, 1000, collect);
    Screen sc;
    Surface f = sc.surface(RenderMode::Mono);
    app.draw(f, 1000);
    int edge = 0, inside = 0;
    for (int y = 0; y < 480; ++y)
      for (int x = 720; x < 800; ++x) {
        const bool white = f.at(x, y) >= 0x80;
        const int fromEdge = y % 80;
        if (fromEdge < 4 || fromEdge >= 76 || x < 724 || x >= 796) edge += white;
        inside += white;
      }
    CHECK(edge == 0);
    CHECK((inside == 0) == (static_cast<A>(a) == A::Nothing));
  }
  Settings icons = heldAs(O::RightEdgeUp);
  icons.barSlots = 6;
  const A all[6] = {A::Home, A::Scroll, A::FullRefresh, A::Rotation, A::Up, A::Down};
  for (int k = 0; k < 6; ++k) icons.buttons[static_cast<int>(barSlot(k))] = all[k];
  renderBoth(App(icons, 1000, collect), 1000, "turned-bar-icons");
  Settings upIcons = icons;
  upIcons.orientation = O::Upright;
  renderBoth(App(upIcons, 1000, collect), 1000, "bar-6-slots-new-icons");

  // Right edge down: the bar at the reader's left, slot 1 at the top, the
  // area beside it; the same launcher, moved 80 px.
  Rig d(heldAs(O::RightEdgeDown));
  renderBoth(d.app, d.t, "turned-down-launcher-page1");
  d.app.setLauncherApps(longLauncher());
  CHECK(tapSeen(d, 40, 432) == Refresh::Fast);  // slot 5: Down
  CHECK(d.at("screen=launcher page=2/2 overlay=none held=right_edge_down"));
  CHECK(tapSeen(d, 40, 336) == Refresh::Fast);
  CHECK(tapSeen(d, 80 + 4 * 115 + 57, 56 + 131 + 60) == Refresh::Fast);
  CHECK(logged("ui: press app=Memos"));
  {
    // The area drawn right edge down is the area drawn right edge up, 80
    // px across. Each slot keeps its place on the device, so the strip
    // runs the other way: a slot's icon is the same, upright, wherever it
    // is (Menu, Time, Up and Down; the Keyboard's arrow points the
    // other way).
    Rig u(heldAs(O::RightEdgeUp));
    Screen su, sd;
    Surface fu = su.surface(RenderMode::Mono), fd = sd.surface(RenderMode::Mono);
    u.app.draw(fu, u.t);
    Rig d2(heldAs(O::RightEdgeDown));
    d2.app.draw(fd, u.t);
    int bad = 0;
    for (int y = 0; y < 480; ++y)
      for (int x = 0; x < 720; ++x) bad += fu.at(x, y) != fd.at(x + 80, y);
    for (int slot : {0, 2, 3, 4}) {
      const Rect a = chrome::deviceBarSlot(slot, 5, O::RightEdgeUp), b = chrome::deviceBarSlot(slot, 5, O::RightEdgeDown);
      CHECK(a.x == 720 && b.x == 0 && a.y == 480 - b.bottom());
      for (int y = 0; y < a.h; ++y)
        for (int x = 0; x < a.w; ++x) bad += fu.at(a.x + x, a.y + y) != fd.at(b.x + x, b.y + y);
    }
    CHECK(bad == 0);
  }
}

// Rotation and Preferences > General > Orientation: one full refresh each
// time, the same screen after it.
void test_rotation() {
  using A = ButtonAction;
  using O = Orientation;
  const Settings d = testDefaults();
  CHECK(d.orientation == O::Upright && d.lastTurned == O::RightEdgeUp);
  for (int c = 0; c < kControlCount; ++c) CHECK(d.buttons[c] != A::Rotation);
  CHECK(std::strcmp(buttonActionName(A::Rotation), "Rotation") == 0);
  CHECK(rotated(d) == O::RightEdgeUp);
  Settings s = d;
  CHECK(setOrientation(s, O::RightEdgeDown) == SetResult::Changed);
  CHECK(s.lastTurned == O::RightEdgeDown && rotated(s) == O::Upright);
  CHECK(setOrientation(s, O::Upright) == SetResult::Changed);
  CHECK(s.lastTurned == O::RightEdgeDown && rotated(s) == O::RightEdgeDown);
  CHECK(setOrientation(s, O::Upright) == SetResult::Unchanged);

  // The side buttons: right edge up they trade, right edge down they do not.
  CHECK(controlForKey(Key::LeftButton, O::Upright) == Control::LeftButton);
  CHECK(controlForKey(Key::RightButton, O::RightEdgeUp) == Control::LeftButton);
  CHECK(controlForKey(Key::LeftButton, O::RightEdgeUp) == Control::RightButton);
  CHECK(controlForKey(Key::LeftButton, O::RightEdgeDown) == Control::LeftButton);
  CHECK(controlForKey(Key::BottomButton, O::RightEdgeUp) == Control::BottomButton);
  CHECK(std::strcmp(controlLabel(Control::LeftButton, O::RightEdgeUp), "Upper button:") == 0);
  CHECK(std::strcmp(controlLabel(Control::RightButton, O::RightEdgeDown), "Lower button:") == 0);
  CHECK(std::strcmp(controlLabel(Control::RightButton, O::Upright), "Right button:") == 0);

  // A memo three pages long, read on its second page, then the bottom
  // button set to Rotation.
  Settings rs = d;
  rs.buttons[static_cast<int>(Control::BottomButton)] = A::Rotation;
  rs.buttons[static_cast<int>(Control::BarSlot5)] = A::Home;
  MemoRig r(rs);
  r.openMemos();
  CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);
  CHECK(r.key(Key::RightButton) == Refresh::Fast);  // Page down
  CHECK(r.at(longAt(2, " overlay=none kb=off").c_str()));
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(logged("ui: key bottom action=\"Rotation\""));
  CHECK(logged("ui: orientation=right_edge_up why=rotation"));
  CHECK(r.app.takeSettingsChanged());
  CHECK(r.app.orientation() == O::RightEdgeUp);
  // Upright, page 2 started at line 10; turned, 5 lines a page step, so
  // that line starts page 3 of 5... or is on it. At Compact's line, page 2
  // starts at line 17, on page 2 turned (9 lines a step), and back upright
  // the first line shown is on page 1.
  const bool shortLine = lay().line < kClassicLine;
  const int turnedPage = shortLine ? 2 : 3, backPage = shortLine ? 1 : 2;
  CHECK(r.at(("screen=memo:3/9 page=" + std::to_string(turnedPage) + "/").c_str()));
  renderBoth(r.app, r.t, "turned-memo-read");
  // The side buttons trade: the Right button, now on top, pages back.
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  CHECK(logged("ui: key right action=\"Page up\""));
  CHECK(r.at(("screen=memo:3/9 page=" + std::to_string(turnedPage - 1) + "/").c_str()));
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(logged("ui: key left action=\"Page down\""));
  // The text wraps to the wider area: fewer lines.
  // Back upright, on the page holding the first line shown.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.app.orientation() == O::Upright);
  CHECK(r.at(longAt(backPage, " overlay=none kb=off").c_str()));

  // A menu closes; a dialog stays and is centered in the turned area.
  r.tap(40, kBarY);
  CHECK(r.at(longAt(backPage, " overlay=menu").c_str()));
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=memo:3/9 page=") && r.where().find("overlay=none") != std::string::npos);
  CHECK(logged("ui: close overlay=menu why=rotation"));
  // Delete Memo… from the Record menu: its alert, turned.
  CHECK(tapSeen(r, 40, 20) == Refresh::Fast);
  CHECK(tapMenu(r, 1) == Refresh::Fast);
  CHECK(r.where().find("overlay=confirm_delete") != std::string::npos);
  renderBoth(r.app, r.t, "turned-delete-alert");
  // Cancel, centered: upright at (198, 474), here 120 across and up by
  // (480 - 330) / 2 - 230.
  CHECK(tapButton(r, 1) == Refresh::Fast);
  CHECK(r.where().find("overlay=none") != std::string::npos);
  // The keyboard stays open through a turn, with the cursor's line in view.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=memo:3/9 page=1/1 overlay=none kb=letters"));
  r.type(" ok");
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  // Turned, the keyboard is the alphabetical strip, whatever Layout says.
  CHECK(r.at("screen=memo:3/9 page=1/") && r.where().find("kb=abc held=right_edge_up") != std::string::npos);
  renderBoth(r.app, r.t, "turned-memo-keyboard");
  r.show();
  // Typing turned: e on the strip (472 + 31, 48 * 2 + 24), then the
  // cursor's line alone.
  CHECK(tapSeen(r, 472 + 31, 120) == Refresh::CursorLine);
  CHECK(typed(r, "e"));
  r.show();
  // Back upright: QWERTY again, the keyboard below.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=memo:3/9 page=1/1 overlay=none kb=letters"));
}

// Each bar slot keeps its place on the device however it is held: the
// slot drawn, the slot hit, and the slot upright are the same place on the
// panel, at every slot, held each way, with 4, 5 and 6 slots.
void test_bar_slots_stay_put() {
  using A = ButtonAction;
  using O = Orientation;
  for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown}) {
    for (int count = kMinBarSlots; count <= kMaxBarSlots; ++count) {
      const int len = chrome::deviceBarSlotW(count);
      const Rect bar = chrome::deviceBarRect(o);
      int covered = 0;
      for (int i = 0; i < count; ++i) {
        const Rect r = chrome::deviceBarSlot(i, count, o);
        CHECK(r.x >= bar.x && r.y >= bar.y && r.right() <= bar.right() && r.bottom() <= bar.bottom());
        CHECK(r.w * r.h == len * chrome::kBarW);
        covered += r.w * r.h;
        // Every pixel of the slot hits it, and is on the upright slot's
        // place on the panel.
        int bad = 0;
        for (int y = r.y; y < r.bottom(); ++y)
          for (int x = r.x; x < r.right(); ++x) {
            bad += chrome::deviceBarSlotAt(x, y, count, o) != i;
            const Point p = screenToPortrait(o, x, y);
            bad += p.x / len != i || p.y < kBarY - 40;
          }
        CHECK(bad == 0);
      }
      CHECK(covered == bar.w * bar.h);
      CHECK(chrome::deviceBarSlotAt(bar.x - 1, bar.y, count, o) == -1 || bar.x == 0);
      // Slot 1: upright at the left; right edge up at the bottom of the
      // strip; right edge down at the top.
      const Rect first = chrome::deviceBarSlot(0, count, o);
      if (o == O::Upright) CHECK(first.x == 0 && first.y == kBarY - 40);
      if (o == O::RightEdgeUp) CHECK(first.x == 720 && first.bottom() == 480);
      if (o == O::RightEdgeDown) CHECK(first.x == 0 && first.y == 0);
      // The App: a finger at one place on the panel is on the same slot
      // held any way, and runs that slot's action. Home on slot i only.
      for (int i = 0; i < count; ++i) {
        Settings s = heldAs(o);
        s.barSlots = static_cast<uint8_t>(count);
        for (int k = 0; k < kMaxBarSlots; ++k) s.buttons[static_cast<int>(barSlot(k))] = A::Nothing;
        s.buttons[static_cast<int>(barSlot(i))] = A::Home;
        s.buttons[static_cast<int>(Control::BottomButton)] = A::Menu;
        Rig r(s);
        char want[48];
        std::snprintf(want, sizeof(want), "ui: bar slot=%d action=\"Home\"", i + 1);
        r.tap(i * len + len / 2, 760);  // portrait, as the touch controller reports
        CHECK(logged(want));
        // The icon is drawn in that slot and nowhere else on the bar.
        Screen sc;
        Surface f = sc.surface(RenderMode::Mono);
        r.app.draw(f, r.t);
        const Rect slot = chrome::deviceBarSlot(i, count, o);
        int inside = 0, outside = 0;
        for (int y = bar.y; y < bar.bottom(); ++y)
          for (int x = bar.x; x < bar.right(); ++x)
            if (f.at(x, y) >= 0x80) (slot.contains(x, y) ? inside : outside)++;
        CHECK(inside > 0 && outside == 0);
      }
    }
  }
  // A flick on a Scroll slot is up or down as the reader sees it: right
  // edge up, on slot 1 at the bottom of the strip.
  Settings s = heldAs(O::RightEdgeUp);
  s.buttons[static_cast<int>(Control::BarSlot1)] = A::Scroll;
  Rig r(s);
  r.app.setLauncherApps(longLauncher());
  CHECK(r.at("screen=launcher page=1/2"));
  auto release = [&](int x, int y) {
    const Point p = screenToPortrait(O::RightEdgeUp, x, y);
    return r.app.release(p.x, p.y, 100, r.t += 100);
  };
  CHECK(tapSeen(r, 760, 470) == Refresh::None);
  CHECK(logged("ui: bar slot=1 action=\"Scroll\""));
  CHECK(release(760, 400) == Refresh::None);  // up, on the first page
  CHECK(logged("result=up reason=flick"));
  CHECK(tapSeen(r, 760, 400) == Refresh::None);
  CHECK(release(760, 470) == Refresh::Fast);  // down
  CHECK(logged("result=down reason=flick"));
  CHECK(r.at("screen=launcher page=2/2"));
}

// A tap on a Scroll slot's upper half pages up and on its lower half down,
// as the reader sees the slot: upright, held either way turned, with 4, 5
// and 6 slots, on every slot.
void test_flick_tap_halves() {
  using A = ButtonAction;
  using O = Orientation;
  for (const O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown}) {
    for (int count = 4; count <= 6; ++count) {
      for (int i = 0; i < count; ++i) {
        Settings s = heldAs(o);
        s.barSlots = static_cast<uint8_t>(count);
        s.buttons[static_cast<int>(barSlot(i))] = A::Scroll;
        s.buttons[static_cast<int>(Control::BottomButton)] = A::Home;
        Rig r(s);
        const Rect slot = chrome::deviceBarSlot(i, count, o);
        const int x = slot.x + slot.w / 2;
        auto contact = [&](int y) {
          logLines.clear();
          CHECK(tapSeen(r, x, y) == Refresh::None);
          const Point p = screenToPortrait(o, x, y);
          r.app.release(p.x, p.y, 80, r.t += 80);
        };
        char want[64];
        std::snprintf(want, sizeof(want), "ui: flick slot=%d ", i + 1);
        contact(slot.y + slot.h / 4);
        CHECK(logged(want) && logged("dy=0 ms=80 result=up reason=tap_upper"));
        contact(slot.y + slot.h / 2 - 1);
        CHECK(logged("result=up reason=tap_upper"));
        contact(slot.y + slot.h / 2);
        CHECK(logged("result=down reason=tap_lower"));
        contact(slot.y + slot.h * 3 / 4);
        CHECK(logged(want) && logged("dy=0 ms=80 result=down reason=tap_lower"));
      }
    }
  }
  // Turned, a flick down needs 8 px too, and a flick up 24, on any slot:
  // right edge up, slot 1 is at the bottom of the strip, slot 5 at its top.
  Settings s = heldAs(O::RightEdgeUp);
  s.buttons[static_cast<int>(Control::BarSlot1)] = A::Scroll;
  s.buttons[static_cast<int>(Control::BarSlot5)] = A::Scroll;
  Rig r(s);
  auto flick = [&](int x, int y, int y2) {
    logLines.clear();
    tapSeen(r, x, y);
    const Point p = screenToPortrait(O::RightEdgeUp, x, y2);
    r.app.release(p.x, p.y, 100, r.t += 100);
  };
  flick(760, 440, 448);
  CHECK(logged("ui: flick slot=1 start=760,440 end=760,448 dy=8 ms=100 result=down reason=flick"));
  flick(760, 20, 28);
  CHECK(logged("ui: flick slot=5 start=760,20 end=760,28 dy=8 ms=100 result=down reason=flick"));
  flick(760, 60, 37);
  CHECK(logged("ui: flick slot=5 start=760,60 end=760,37 dy=-23 ms=100 result=down reason=tap_lower"));
  flick(760, 60, 36);
  CHECK(logged("ui: flick slot=5 start=760,60 end=760,36 dy=-24 ms=100 result=up reason=flick"));
}

// What the Rotation and Keyboard icons show, from how the screen is held,
// the turned orientation last chosen and whether the keyboard is open.
void test_bar_icon_states() {
  using A = ButtonAction;
  using O = Orientation;
  // The device turns anticlockwise to right edge up and clockwise to right
  // edge down (orientation.h), and back the other way.
  CHECK(deviceTurn(O::Upright, O::RightEdgeUp) == Turn::Anticlockwise);
  CHECK(deviceTurn(O::Upright, O::RightEdgeDown) == Turn::Clockwise);
  CHECK(deviceTurn(O::RightEdgeUp, O::Upright) == Turn::Clockwise);
  CHECK(deviceTurn(O::RightEdgeDown, O::Upright) == Turn::Anticlockwise);
  CHECK(deviceTurn(O::RightEdgeUp, O::RightEdgeDown) == Turn::Half);
  CHECK(deviceTurn(O::Upright, O::Upright) == Turn::None);
  // Rotation: upright, the turn to the last turned one, right edge up
  // until one has been chosen; turned, the turn back.
  struct Case {
    O held, last;
    O to;
    Turn turn;
  };
  const Case cases[] = {
      {O::Upright, O::RightEdgeUp, O::RightEdgeUp, Turn::Anticlockwise},
      {O::Upright, O::RightEdgeDown, O::RightEdgeDown, Turn::Clockwise},
      {O::RightEdgeUp, O::RightEdgeUp, O::Upright, Turn::Clockwise},
      {O::RightEdgeDown, O::RightEdgeDown, O::Upright, Turn::Anticlockwise},
  };
  for (const Case& c : cases) {
    Settings s = testDefaults();
    s.orientation = c.held;
    s.lastTurned = c.last;
    const App app(s, 1000, collect);
    const chrome::BarState b = app.barState();
    CHECK(b.held == c.held && b.rotatesTo == c.to && !b.keyboardOpen);
    CHECK(deviceTurn(b.held, b.rotatesTo) == c.turn);
  }
  CHECK(Rig().app.barState().rotatesTo == O::RightEdgeUp);  // the default
  // The Rotation action turns the way its icon showed: upright with right
  // edge down last, a clockwise turn to it; then back, anticlockwise.
  {
    Settings s = testDefaults();
    s.lastTurned = O::RightEdgeDown;
    s.buttons[static_cast<int>(Control::BarSlot3)] = A::Rotation;
    Rig r(s);
    const Turn shown = deviceTurn(r.app.barState().held, r.app.barState().rotatesTo);
    CHECK(shown == Turn::Clockwise);
    CHECK(r.tap(240, 760) == Refresh::Full);
    CHECK(deviceTurn(O::Upright, r.app.orientation()) == shown);
    CHECK(deviceTurn(r.app.barState().held, r.app.barState().rotatesTo) == Turn::Anticlockwise);
  }
  // The four Rotation icons differ from one another, and each draws the
  // screen it will become: its band, solid white, on the side the bar will
  // be (the bottom when it turns to upright, the right toward right edge
  // up, the left toward right edge down).
  auto icon = [](O held, O to, RenderMode m = RenderMode::Mono) {
    std::vector<uint8_t> px(static_cast<size_t>(kScreenW) * kScreenH);
    Surface f(px.data(), m);
    f.clear(kBlack);
    drawRotationIcon(f, 240, 400, held, to);
    return px;
  };
  const auto up = icon(O::Upright, O::RightEdgeUp), down = icon(O::Upright, O::RightEdgeDown);
  const auto fromUp = icon(O::RightEdgeUp, O::Upright), fromDown = icon(O::RightEdgeDown, O::Upright);
  CHECK(up != down && up != fromUp && fromUp != fromDown && down != fromDown);
  auto whiteAt = [](const std::vector<uint8_t>& px, int x, int y) { return px[y * kScreenW + x] >= 0x80; };
  // The band, centered on (240, 400): x 247 to 260 (right) or 221 to 234
  // (left), y 397 to 420, when the next screen is wide; y 407 to 420 when
  // it is tall.
  CHECK(whiteAt(up, 254, 412) && !whiteAt(up, 228, 412));
  CHECK(whiteAt(down, 228, 412) && !whiteAt(down, 254, 412));
  CHECK(whiteAt(fromUp, 230, 414) && !whiteAt(fromUp, 230, 395));
  CHECK(whiteAt(fromDown, 250, 414) && !whiteAt(fromDown, 250, 395));
  // The outline of the screen held now is faint: light gray in Gray4,
  // nothing white in its place but dots in Mono, with black between them.
  {
    const auto g = icon(O::Upright, O::RightEdgeUp, RenderMode::Gray4);
    int light = 0;
    for (uint8_t v : g) light += v == kLight;
    CHECK(light > 40);
    // Mono: the faint tall outline's left side above the solid one, x 221
    // to 223, y 382 to 397, is dots and gaps.
    int dotted = 0, gaps = 0;
    for (int y = 383; y < 396; ++y) (whiteAt(up, 222, y) ? dotted : gaps)++;
    CHECK(dotted > 0 && gaps > 0);
  }

  // Keyboard: the way it goes back when it closes.
  CHECK(keyboardCloseArrow(O::Upright) == Arrow::Down);
  CHECK(keyboardCloseArrow(O::RightEdgeUp) == Arrow::Right);
  CHECK(keyboardCloseArrow(O::RightEdgeDown) == Arrow::Left);
  // Closed, the keyboard alone; open, the same keyboard and a chevron in
  // its kept place on the side it closes toward, which does not touch the
  // keyboard. The keyboard never moves: the two differ only there.
  for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
    for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown}) {
      auto draw = [&](bool open) {
        std::vector<uint8_t> px(static_cast<size_t>(kScreenW) * kScreenH);
        Surface f(px.data(), m);
        f.clear(kBlack);
        drawKeyboardIcon(f, 240, 400, o, open);
        return px;
      };
      const auto closed = draw(false), open = draw(true);
      const Rect b = keyboardChevronBox(240, 400, keyboardCloseArrow(o));
      // The keyboard's outline: x 221.25 to 258.75, y 390 to 411.25.
      const Rect board = {221, 390, 38, 22};
      CHECK(!(b.x < board.right() && board.x < b.right() && b.y < board.bottom() && board.y < b.bottom()));
      int outside = 0, inB = 0, closedInB = 0, closedOff = 0;
      for (int y = 0; y < kScreenH; ++y)
        for (int x = 0; x < kScreenW; ++x) {
          const size_t i = static_cast<size_t>(y) * kScreenW + x;
          const bool kb = b.contains(x, y);
          if (!kb) outside += closed[i] != open[i];
          inB += kb && open[i] != kBlack;
          closedInB += kb && closed[i] != kBlack;
          // Closed, nothing but the keyboard.
          closedOff += !board.contains(x, y) && closed[i] != kBlack;
        }
      CHECK(outside == 0 && inB > 0 && closedInB == 0 && closedOff == 0);
      // Upright the chevron is below the keyboard; turned, on the bar's
      // side of it: right edge up at its right, right edge down at its left.
      if (o == O::Upright) CHECK(b.y >= board.bottom());
      if (o == O::RightEdgeUp) CHECK(b.x >= board.right());
      if (o == O::RightEdgeDown) CHECK(b.right() <= board.x);
    }
  }
  // Every state of every bar icon stays inside an 80 x 80 slot with 6 px
  // clear on each side, in both render modes.
  for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
    std::vector<uint8_t> px(static_cast<size_t>(kScreenW) * kScreenH);
    Surface f(px.data(), m);
    auto clear = [&](auto draw) {
      f.clear(kBlack);
      draw(f, 240.0f, 400.0f);
      int out = 0, in = 0;
      for (int y = 0; y < kScreenH; ++y)
        for (int x = 0; x < kScreenW; ++x) {
          if (px[static_cast<size_t>(y) * kScreenW + x] == kBlack) continue;
          const bool inside = x >= 206 && x < 274 && y >= 366 && y < 434;
          (inside ? in : out)++;
        }
      return out == 0 && in > 0;
    };
    const O turns[4][2] = {{O::Upright, O::RightEdgeUp}, {O::Upright, O::RightEdgeDown},
                           {O::RightEdgeUp, O::Upright}, {O::RightEdgeDown, O::Upright}};
    for (const auto& t : turns)
      CHECK(clear([&](Surface& g, float x, float y) { drawRotationIcon(g, x, y, t[0], t[1]); }));
    for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown})
      for (bool open : {false, true})
        CHECK(clear([&](Surface& g, float x, float y) { drawKeyboardIcon(g, x, y, o, open); }));
    CHECK(clear([](Surface& g, float x, float y) { drawMenuIcon(g, x, y); }));
    CHECK(clear([](Surface& g, float x, float y) { drawFullRefreshIcon(g, x, y); }));
    CHECK(clear([](Surface& g, float x, float y) { drawHomeIcon(g, x, y); }));
    CHECK(clear([](Surface& g, float x, float y) { drawLightIcon(g, x, y); }));
  }
  // Opening and closing it redraws the bar with and without the chevron;
  // typing leaves the bar alone.
  for (O o : {O::Upright, O::RightEdgeUp, O::RightEdgeDown}) {
    MemoRig r(heldAs(o));
    const Rect kb = chrome::deviceBarSlot(1, 5, o);  // slot 2, Keyboard
    const Point at = screenToPortrait(o, kb.x + kb.w / 2, kb.y + kb.h / 2);
    Screen closed, open;
    Surface c = closed.surface(RenderMode::Mono);
    r.app.draw(c, r.t);
    CHECK(r.tap(at.x, at.y) == Refresh::Fast);
    CHECK(r.app.barState().keyboardOpen);
    Surface k = open.surface(RenderMode::Mono);
    CHECK(r.app.draw(k, r.t).h == screenHeight(o));
    int changed = 0;
    for (int y = kb.y; y < kb.bottom(); ++y)
      for (int x = kb.x; x < kb.right(); ++x) changed += c.at(x, y) != k.at(x, y);
    CHECK(changed > 0);
    CHECK(r.tap(at.x, at.y) == Refresh::Fast);
    CHECK(!r.app.barState().keyboardOpen);
    Screen fresh;
    Surface f = fresh.surface(RenderMode::Mono);
    r.app.draw(f, r.t);
    int same = 0;
    for (int y = kb.y; y < kb.bottom(); ++y)
      for (int x = kb.x; x < kb.right(); ++x) same += f.at(x, y) != c.at(x, y);
    CHECK(same == 0);
  }
}

// The bar held each way, and every icon state up close, for review.
void render_bar_states() {
  if (outDir.empty()) return;
  using A = ButtonAction;
  using O = Orientation;
  struct Bar {
    int count;
    bool kbOpen;
    O last;
    const char* label;
  };
  const Bar bars[] = {
      {4, false, O::RightEdgeUp, "4 slots, keyboard closed, Rotation to right edge up"},
      {4, true, O::RightEdgeDown, "4 slots, keyboard open, Rotation to right edge down"},
      {6, false, O::RightEdgeDown, "6 slots, keyboard closed, Rotation to right edge down"},
      {6, true, O::RightEdgeUp, "6 slots, keyboard open, Rotation to right edge up"},
  };
  const A four[4] = {A::Menu, A::Keyboard, A::Rotation, A::FullRefresh};
  const A six[6] = {A::Menu, A::Keyboard, A::Time, A::Rotation, A::Up, A::Down};
  auto settingsFor = [&](const Bar& b, O held) {
    Settings s = testDefaults();
    s.orientation = held;
    s.lastTurned = turned(held) ? held : b.last;
    s.barSlots = static_cast<uint8_t>(b.count);
    for (int k = 0; k < b.count; ++k) s.buttons[static_cast<int>(barSlot(k))] = b.count == 4 ? four[k] : six[k];
    s.buttons[static_cast<int>(Control::BottomButton)] = A::Home;
    return s;
  };
  // Whole screens: the launcher held each way, 6 slots, keyboard open and
  // closed.
  for (O held : {O::Upright, O::RightEdgeUp, O::RightEdgeDown}) {
    for (const Bar& b : {bars[2], bars[3]}) {
      Settings s = settingsFor(b, held);
      Rig r(s);
      if (b.kbOpen) {
        const Rect kb = chrome::deviceBarSlot(1, b.count, held);
        const Point p = screenToPortrait(held, kb.x + kb.w / 2, kb.y + kb.h / 2);
        r.tap(p.x, p.y);
        CHECK(r.app.barState().keyboardOpen);
      }
      const char* heldName = held == O::Upright ? "upright" : held == O::RightEdgeUp ? "right-edge-up" : "right-edge-down";
      const std::string name = std::string("bar-stays-") + heldName + (b.kbOpen ? "-keyboard-open" : "");
      renderBoth(r.app, r.t, name.c_str());
    }
  }

  // One sheet per render mode: the upright bars, then the strips held
  // each way, each slot numbered beside it.
  constexpr int kLabelH = 40, kGap = 24, kNum = 28, kStripColW = 80 + kNum + 150;
  for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
    const int uprightH = kLabelH + 4 * (kLabelH + kNum + 80 + kGap);
    const int stripH = kLabelH * 3 + 480 + kGap;
    Sheet sheet(kGap + 4 * kStripColW + kGap, kGap + uprightH + 2 * stripH);
    const int textW = sheet.w - kGap;
    std::vector<uint8_t> scratch(static_cast<size_t>(kScreenW) * kScreenH);
    Surface label(scratch.data(), RenderMode::Gray4, O::RightEdgeUp);  // 800 px wide, for the headings
    auto text = [&](int x, int y, int w, const char* str) {
      label.clear(kWhite);
      label.text(fonts::kBold, 0, 4, str, kBlack);
      sheet.blit(label, 0, 0, std::min(w, label.width()), kLabelH, x, y);
    };
    auto number = [&](int cx, int cy, int n) {
      label.clear(kWhite);
      char d[4];
      std::snprintf(d, sizeof(d), "%d", n);
      label.textCentered(fonts::kBold, 0, kNum, 0, d, kBlack);
      sheet.blit(label, 0, 0, kNum, kNum, cx - kNum / 2, cy - kNum / 2 + 2);
    };
    int y = kGap;
    text(kGap, y, textW, "Upright: slot 1 at the left");
    y += kLabelH;
    for (const Bar& b : bars) {
      text(kGap, y, textW, b.label);
      y += kLabelH;
      Settings s = settingsFor(b, O::Upright);
      Rig r(s);
      if (b.kbOpen) r.tap(chrome::deviceBarSlotW(b.count) * 3 / 2, 760);
      Screen sc;
      Surface f = sc.surface(m);
      r.app.draw(f, r.t);
      for (int i = 0; i < b.count; ++i) {
        const Rect slot = chrome::deviceBarSlot(i, b.count, O::Upright);
        number(kGap + slot.x + slot.w / 2, y + kNum / 2, i + 1);
      }
      y += kNum;
      sheet.blit(f, 0, kBarY - 40, 480, 80, kGap, y);
      y += 80 + kGap;
    }
    for (O held : {O::RightEdgeUp, O::RightEdgeDown}) {
      text(kGap, y, textW,
           held == O::RightEdgeUp ? "Right edge up: the bar at the reader's right, slot 1 at the bottom"
                                  : "Right edge down: the bar at the reader's left, slot 1 at the top");
      y += kLabelH;
      int x = kGap;
      for (const Bar& b : bars) {
        Settings s = settingsFor(b, held);
        Rig r(s);
        const Rect kb = chrome::deviceBarSlot(1, b.count, held);
        if (b.kbOpen) {
          const Point p = screenToPortrait(held, kb.x + kb.w / 2, kb.y + kb.h / 2);
          r.tap(p.x, p.y);
        }
        Screen sc;
        Surface f = sc.surface(m);
        f.setOrientation(held);
        r.app.draw(f, r.t);
        char l1[24];
        std::snprintf(l1, sizeof(l1), "%d slots", b.count);
        text(x, y, kStripColW, l1);
        text(x, y + kLabelH, kStripColW, b.kbOpen ? "keyboard open" : "keyboard closed");
        const Rect bar = chrome::deviceBarRect(held);
        const int stripX = held == O::RightEdgeUp ? x : x + kNum;
        sheet.blit(f, bar.x, bar.y, 80, 480, stripX, y + 2 * kLabelH);
        for (int i = 0; i < b.count; ++i) {
          const Rect slot = chrome::deviceBarSlot(i, b.count, held);
          const int nx = held == O::RightEdgeUp ? stripX + 80 + kNum / 2 : x + kNum / 2;
          number(nx, y + 2 * kLabelH + slot.y + slot.h / 2, i + 1);
        }
        x += kStripColW;
      }
      y += stripH - kLabelH;
    }
    CHECK(y == sheet.h);
    CHECK(sheet.writeTo("bar-stays-sheet", m));
  }

  // Every icon state, three times the panel's pixels, on an 80 x 80 slot,
  // and the Keyboard's again at four times.
  struct Tile {
    const char* line1;
    const char* line2;
    int kind;  // 0 Rotation, 1 Keyboard, 2 other
    O held;
    O to;
    bool open;
    A action;
  };
  const std::vector<Tile> keyboardRow = {
      {"Upright,", "closed", 1, O::Upright, O::Upright, false, A::Keyboard},
      {"Upright,", "open", 1, O::Upright, O::Upright, true, A::Keyboard},
      {"Right edge up,", "closed", 1, O::RightEdgeUp, O::Upright, false, A::Keyboard},
      {"Right edge up,", "open", 1, O::RightEdgeUp, O::Upright, true, A::Keyboard},
      {"Right edge down,", "closed", 1, O::RightEdgeDown, O::Upright, false, A::Keyboard},
      {"Right edge down,", "open", 1, O::RightEdgeDown, O::Upright, true, A::Keyboard}};
  const std::vector<std::vector<Tile>> rows = {
      {{"Upright,", "to right edge up", 0, O::Upright, O::RightEdgeUp, false, A::Rotation},
       {"Upright,", "to right edge down", 0, O::Upright, O::RightEdgeDown, false, A::Rotation},
       {"Right edge up,", "to upright", 0, O::RightEdgeUp, O::Upright, false, A::Rotation},
       {"Right edge down,", "to upright", 0, O::RightEdgeDown, O::Upright, false, A::Rotation}},
      keyboardRow,
      {{"Menu", "", 2, O::Upright, O::Upright, false, A::Menu},
       {"Full refresh", "", 2, O::Upright, O::Upright, false, A::FullRefresh},
       {"Home", "", 2, O::Upright, O::Upright, false, A::Home}},
      {{"Up", "", 2, O::Upright, O::Upright, false, A::Up},
       {"Down", "", 2, O::Upright, O::Upright, false, A::Down},
       {"Scroll", "", 2, O::Upright, O::Upright, false, A::Scroll},
       {"Light", "", 2, O::Upright, O::Upright, false, A::Light}},
  };
  const char* const rowNames[] = {"Rotation", "Keyboard", "Redrawn", "Unchanged"};
  auto iconSheet = [&](const std::vector<std::vector<Tile>>& sheetRows, const char* const* names, int zoom,
                       const char* name) {
    constexpr int kTile = 80, kHead = 170;
    const int colW = kTile * zoom + 40, rowH = kTile * zoom + 2 * kLabelH + 30;
    for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
      Sheet sheet(kHead + 6 * colW, kGap + static_cast<int>(sheetRows.size()) * rowH);
      std::vector<uint8_t> scratch(static_cast<size_t>(kScreenW) * kScreenH);
      Surface label(scratch.data(), RenderMode::Gray4);
      std::vector<uint8_t> tilePx(static_cast<size_t>(kScreenW) * kScreenH);
      Surface tile(tilePx.data(), m);
      auto text = [&](int x, int y, int w, const char* str) {
        label.clear(kWhite);
        label.text(fonts::kBold, 0, 4, str, kBlack);
        sheet.blit(label, 0, 0, w, kLabelH, x, y);
      };
      for (size_t r = 0; r < sheetRows.size(); ++r) {
        const int top = kGap + static_cast<int>(r) * rowH;
        text(kGap, top + kTile * zoom / 2 - kLabelH / 2, kHead - kGap, names[r]);
        for (size_t c = 0; c < sheetRows[r].size(); ++c) {
          const Tile& t = sheetRows[r][c];
          tile.clear(kWhite);
          tile.fill({0, 0, kTile, kTile}, kBlack);
          const float cx = kTile / 2.0f, cy = kTile / 2.0f;
          switch (t.kind) {
            case 0:
              drawRotationIcon(tile, cx, cy, t.held, t.to);
              break;
            case 1:
              drawKeyboardIcon(tile, cx, cy, t.held, t.open);
              break;
            default:
              if (t.action == A::Menu) drawMenuIcon(tile, cx, cy);
              if (t.action == A::FullRefresh) drawFullRefreshIcon(tile, cx, cy);
              if (t.action == A::Home) drawHomeIcon(tile, cx, cy);
              if (t.action == A::Up) drawUpIcon(tile, cx, cy);
              if (t.action == A::Down) drawDownIcon(tile, cx, cy);
              if (t.action == A::Scroll) drawScrollIcon(tile, cx, cy);
              if (t.action == A::Light) drawLightIcon(tile, cx, cy);
              break;
          }
          const int left = kHead + static_cast<int>(c) * colW;
          sheet.blitZoom(tile, 0, 0, kTile, kTile, left, top, zoom);
          text(left, top + kTile * zoom + 6, colW, t.line1);
          text(left, top + kTile * zoom + 6 + kLabelH - 10, colW, t.line2);
        }
      }
      CHECK(sheet.writeTo(name, m));
    }
  };
  iconSheet(rows, rowNames, 3, "bar-icon-states");
  iconSheet({keyboardRow}, rowNames + 1, 4, "keyboard-icon-states");
}

// Preferences > General > Orientation, and the panels turned.
// The turned keyboard: the 4e strip, 4 across and 10 rows of 62 x 48 px.
void test_keyboard_strip() {
  using keyboard::KeyKind;
  using keyboard::Layout;
  // The letters: Tab and Delete two keys wide on top; A to Z, a comma and a
  // full stop, four a row; Shift, 123 and a two-key Return; Space four keys
  // wide. Any letters layout is the alphabetical strip.
  CHECK(keyboard::stripKeyCount(Layout::Letters) == 34 && keyboard::stripKeyCount(Layout::LettersAbc) == 34);
  auto box = [](Layout l, int i) { return keyboard::stripKeyAt(l, i).box; };
  auto same = [](const Rect& a, const Rect& b) { return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h; };
  CHECK(keyboard::stripKeyAt(Layout::Letters, 0).kind == KeyKind::Tab && same(box(Layout::Letters, 0), {0, 0, 124, 48}));
  CHECK(keyboard::stripKeyAt(Layout::Letters, 1).kind == KeyKind::Delete && same(box(Layout::Letters, 1), {124, 0, 124, 48}));
  const char* order = "abcdefghijklmnopqrstuvwxyz,.";
  for (int i = 0; i < 28; ++i) {
    const keyboard::Key& k = keyboard::stripKeyAt(Layout::Letters, 2 + i);
    CHECK(k.kind == KeyKind::Char && k.ch == order[i]);
    CHECK(same(k.box, {(i % 4) * 62, 48 + (i / 4) * 48, 62, 48}));
  }
  CHECK(keyboard::stripKeyAt(Layout::Letters, 30).kind == KeyKind::Shift && same(box(Layout::Letters, 30), {0, 384, 62, 48}));
  CHECK(keyboard::stripKeyAt(Layout::Letters, 31).kind == KeyKind::ToNumbers);
  CHECK(std::strcmp(keyboard::stripKeyAt(Layout::Letters, 31).label, "123") == 0);
  CHECK(keyboard::stripKeyAt(Layout::Letters, 32).kind == KeyKind::Return && same(box(Layout::Letters, 32), {124, 384, 124, 48}));
  CHECK(keyboard::stripKeyAt(Layout::Letters, 33).kind == KeyKind::Space && same(box(Layout::Letters, 33), {0, 432, 248, 48}));
  // Numbers and symbols: the same places for Tab, Delete, Return and
  // Space, the layout keys where Shift and 123 are, and the upright
  // layouts' character keys in their upright order, less the bottom row's
  // full stop (the third row has one).
  struct Want {
    Layout l;
    KeyKind first, second;
  };
  for (const Want& w : {Want{Layout::Numbers, KeyKind::ToSymbols, KeyKind::ToLetters},
                        Want{Layout::Symbols, KeyKind::ToNumbers, KeyKind::ToLetters}}) {
    std::string upright, strip;
    for (int i = 0; i < keyboard::keyCount(w.l); ++i) {
      const keyboard::Key& k = keyboard::keyAt(w.l, i);
      if (k.kind == KeyKind::Char && k.box.y != keyAt(w.l, keyboard::keyCount(w.l) - 1).box.y) upright += k.ch;
    }
    const int n = keyboard::stripKeyCount(w.l);
    for (int i = 0; i < n; ++i)
      if (keyboard::stripKeyAt(w.l, i).kind == KeyKind::Char) strip += keyboard::stripKeyAt(w.l, i).ch;
    CHECK(strip == upright && strip.size() == 24);
    CHECK(keyboard::stripKeyAt(w.l, 0).kind == KeyKind::Tab && keyboard::stripKeyAt(w.l, 1).kind == KeyKind::Delete);
    CHECK(keyboard::stripKeyAt(w.l, n - 4).kind == w.first && same(keyboard::stripKeyAt(w.l, n - 4).box, {0, 384, 62, 48}));
    CHECK(keyboard::stripKeyAt(w.l, n - 3).kind == w.second && same(keyboard::stripKeyAt(w.l, n - 3).box, {62, 384, 62, 48}));
    CHECK(keyboard::stripKeyAt(w.l, n - 2).kind == KeyKind::Return && keyboard::stripKeyAt(w.l, n - 1).kind == KeyKind::Space);
    // The seventh row is empty: no key there.
    CHECK(keyboard::stripKeyHit(w.l, 100, 7 * 48 + 20) == nullptr);
  }
  // Every key's middle hits it, in every layout; the gap between keys
  // hits the nearer one; off the keys, nothing.
  for (Layout l : {Layout::Letters, Layout::Numbers, Layout::Symbols}) {
    int bad = 0;
    for (int i = 0; i < keyboard::stripKeyCount(l); ++i) {
      const keyboard::Key& k = keyboard::stripKeyAt(l, i);
      bad += keyboard::stripKeyHit(l, k.box.x + k.box.w / 2, k.box.y + k.box.h / 2) != &k;
      bad += keyboard::stripKeyHit(l, k.box.x, k.box.y) != &k;
    }
    CHECK(bad == 0);
    CHECK(keyboard::stripKeyHit(l, -1, 100) == nullptr && keyboard::stripKeyHit(l, 248, 100) == nullptr);
  }

  // In a memo, turned right edge up: the strip at x 472, its rule at 468,
  // the text in the 468 px beside it, keeping the full height.
  Settings s = heldAs(Orientation::RightEdgeUp);
  s.keyboardLayout = KeyboardLayout::Qwerty;
  MemoRig r(s);
  auto key = [&](int col, int row) { return tapSeen(r, 472 + col * 62 + 31, row * 48 + 24); };
  tapSeen(r, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));  // Memos
  r.after();
  CHECK(tapSeen(r, 200, 94) == Refresh::Fast);  // the first memo
  CHECK(tapSeen(r, 760, 336) == Refresh::Fast);  // slot 2, the Keyboard
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=abc held=right_edge_up"));
  r.show();
  renderBoth(r.app, r.t, "strip-letters");
  // Tab: four spaces.
  const std::string before = r.where();
  CHECK(key(0, 0) == Refresh::CursorLine);
  CHECK(logged("ui: kb key=tab"));
  r.show();
  CHECK(key(1, 2) != Refresh::None);  // f
  CHECK(typed(r, "f"));
  r.show();
  CHECK(key(3, 0) != Refresh::None);  // Delete
  CHECK(logged("ui: kb key=del"));
  r.show();
  CHECK(key(3, 7) != Refresh::None);  // full stop
  CHECK(typed(r, "."));
  r.show();
  // Shift: one capital, its key inverted.
  CHECK(key(0, 8) == Refresh::Fast);
  CHECK(logged("ui: kb shift=abc-shift"));
  renderBoth(r.app, r.t, "strip-letters-shift");
  CHECK(key(2, 6) == Refresh::Fast);  // W, and shift off
  CHECK(typed(r, "W"));
  r.show();
  // 123, then #+=, then ABC.
  CHECK(key(1, 8) == Refresh::Fast);
  CHECK(logged("ui: kb layout=numbers"));
  renderBoth(r.app, r.t, "strip-numbers");
  CHECK(key(1, 1) != Refresh::None);  // 2
  CHECK(typed(r, "2"));
  CHECK(key(0, 8) == Refresh::Fast);
  CHECK(logged("ui: kb layout=symbols"));
  renderBoth(r.app, r.t, "strip-symbols");
  CHECK(key(2, 3) != Refresh::None);  // the 11th symbol: _ \ | ~ ... is "_" at 10: row 3, column 2
  CHECK(key(1, 8) == Refresh::Fast);
  CHECK(logged("ui: kb layout=abc"));
  CHECK(key(0, 9) != Refresh::None);  // Space
  CHECK(logged("ui: kb key=space"));
  CHECK(key(2, 8) != Refresh::None);  // Return
  CHECK(logged("ui: kb key=return"));
  r.show();
  // Done saves.
  CHECK(tapSeen(r, 80, 408 + 28) == Refresh::Fast);
  CHECK(r.at("screen=memos"));
  (void)before;

  // Lower case on the strip, as upright.
  Settings lower = heldAs(Orientation::RightEdgeUp);
  lower.showLowercase = true;
  MemoRig lr(lower);
  tapSeen(lr, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));
  lr.after();
  tapSeen(lr, 200, 94);
  tapSeen(lr, 760, 336);
  renderBoth(lr.app, lr.t, "strip-lowercase");

  // Right edge down: the strip beside the bar at the reader's left, its
  // rule on the text's side; the text after it.
  MemoRig d(heldAs(Orientation::RightEdgeDown));
  tapSeen(d, 80 + kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));
  d.after();
  CHECK(tapSeen(d, 80 + 200, 94) == Refresh::Fast);
  CHECK(tapSeen(d, 40, 144) == Refresh::Fast);  // the Keyboard slot
  CHECK(d.at("screen=memo:1/9 page=1/1 overlay=none kb=abc held=right_edge_down"));
  renderBoth(d.app, d.t, "strip-right-edge-down");
  d.show();
  CHECK(tapSeen(d, 80 + 31, 48 + 24) == Refresh::CursorLine);  // a
  CHECK(typed(d, "a"));
  d.show();
  {
    Screen sc;
    Surface f = sc.surface(RenderMode::Mono);
    d.app.draw(f, d.t);
    // The rule at 328 to 332, black; the text starts at 332.
    int black = 0;
    for (int y = 0; y < 480; ++y)
      for (int x = 328; x < 332; ++x) black += f.at(x, y) < 0x80;
    CHECK(black == 4 * 480);
  }

  // The strip on the other screens: the launcher, 4 across beside it; the
  // Memos list, typing a new memo; Preferences.
  Rig l(heldAs(Orientation::RightEdgeUp));
  CHECK(tapSeen(l, 760, 336) == Refresh::Fast);
  CHECK(l.at("screen=launcher page=1/1 overlay=none kb=abc held=right_edge_up"));
  renderBoth(l.app, l.t, "strip-launcher");
  // The launcher's cells beside the strip: 4 of 114 px, 3 rows, 12 a page.
  // In a launcher of 23, a w jumps to page 2, which starts at the 13th
  // app, Prefs; Puzzle is beside it.
  l.app.setLauncherApps(longLauncher());
  CHECK(tapSeen(l, 472 + 31 + 62 * 2, 6 * 48 + 24) == Refresh::Fast);  // w
  CHECK(logged("ui: launcher jump key=w app=Weather page=2/2"));
  CHECK(tapSeen(l, 114 + 57, 56 + 60) == Refresh::Fast);
  CHECK(logged("ui: press app=Puzzle"));
  Rig m(heldAs(Orientation::RightEdgeUp));
  tapSeen(m, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));
  m.after();
  CHECK(tapSeen(m, 760, 336) == Refresh::Fast);
  renderBoth(m.app, m.t, "strip-memos");
  CHECK(tapSeen(m, 472 + 31, 48 * 3 + 24) == Refresh::Fast);  // i: a new memo
  CHECK(logged("ui: memos typed new memo"));
  Rig p(heldAs(Orientation::RightEdgeUp));
  tapSeen(p, kTurnedAppX(AppId::Prefs), kTurnedAppY(AppId::Prefs));
  p.after();
  CHECK(tapSeen(p, 760, 336) == Refresh::Fast);
  // Preferences' index: three to a line in closer columns beside it.
  renderBoth(p.app, p.t, "strip-prefs");
  CHECK(p.at("screen=prefs:index page=1/1 overlay=none kb=abc"));
}

// Taps the open panel's control `i` held turned (Right edge up), paging
// the panel with the bar's Down and Up (slots 5 and 4) until it is whole in
// its window, which ends above Done.
template <class Rig>
Refresh tapSeenCtl(Rig& r, int i) {
  for (int k = 0; k < 8; ++k) {
    const Rect c = r.app.prefsControlAt(i);
    if (c.y < lay().titleH()) {
      tapSeen(r, 760, 144);
    } else if (c.y + c.h > 480 - 72 - 8) {
      tapSeen(r, 760, 48);
    } else {
      break;
    }
  }
  const Point p = r.app.screenPoint(r.app.prefsControlAt(i));
  return tapSeen(r, p.x, p.y);
}

void test_turned_prefs() {
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  r.panel("General");
  CHECK(r.at("screen=prefs:general"));
  renderBoth(r.app, r.t, "prefs-general-orientation");
  // The Orientation row at y 330: its list opens with Upright over it.
  CHECK(r.tap(prefsCtl(3).x, prefsCtl(3).y) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=orientation control=0"));
  renderBoth(r.app, r.t, "orientation-popup");
  // Right edge up, the second item: the screen turns, still on Preferences.
  CHECK(r.tap(kPopupX(), kPopupItem(0, 0, 1, 4)) == Refresh::Full);
  CHECK(logged("ui: popup choose=\"Right edge up\""));
  CHECK(logged("ui: orientation=right_edge_up why=preferences"));
  // Two pages now, its window ending above Done (one at Compact's line).
  CHECK(r.at(generalAt(480 - 72 - 8, " overlay=none held=right_edge_up").c_str()));
  CHECK(r.app.takeSettingsChanged());
  renderBoth(r.app, r.t, "turned-prefs-general");
  // Its list, turned.
  CHECK(tapSeenCtl(r, 3) == Refresh::Fast);
  renderBoth(r.app, r.t, "turned-orientation-popup");
  // The one held already closes the list as any choice does.
  const Point held = r.app.screenPoint(r.app.prefsControlAt(3));
  CHECK(tapSeen(r, held.x, held.y) == Refresh::Fast);
  CHECK(r.at("screen=prefs:general") && r.where().find(" overlay=none") != std::string::npos);
  // Set Time, centered.
  CHECK(tapSeenCtl(r, 0) == Refresh::Fast);
  CHECK(r.where().find("overlay=set_time") != std::string::npos);
  renderBoth(r.app, r.t, "turned-set-time");
  // Cancel: upright (196, 632, 160 x 56), here 120 across and
  // (480 - 412) / 2 - 300 = -266 down.
  CHECK(tapSeen(r, 196 + 120 + 40, 632 - 266 + 20) != Refresh::None);
  CHECK(r.at(generalAt(480 - 72 - 8, " overlay=none").c_str()));
  // Buttons, from the panel picker: two pages, the side buttons named by
  // where they are.
  CHECK(tapSeen(r, 660, 26) == Refresh::Fast);
  const Point buttons = r.app.tapPoint(r.app.popupItemRect(5));
  CHECK(r.tap(buttons.x, buttons.y) == Refresh::Fast);
  CHECK(r.at("screen=prefs:buttons page=1/2 overlay=none"));
  renderBoth(r.app, r.t, "turned-prefs-buttons");
  // Bar slot 1's list of twelve, in two columns.
  CHECK(tapControl(r, Control::BarSlot1) == Refresh::Fast);
  renderBoth(r.app, r.t, "turned-button-popup");
  CHECK(r.where().find("overlay=popup") != std::string::npos);
  r.tap(0, 0);  // closes it (a tap outside)
  CHECK(tapSeen(r, 760, 48) == Refresh::Fast);  // slot 5, Down: page 2
  CHECK(r.at("screen=prefs:buttons page=2/2"));
  renderBoth(r.app, r.t, "turned-prefs-buttons-page2");

  // Asleep turned: the sleep screen's lines, white on black, centered on
  // the 800 x 480 screen, drawn whole.
  Rig z(heldAs(Orientation::RightEdgeDown));
  z.app.sleep(z.t, 87);
  Screen sc;
  Surface f = sc.surface(RenderMode::Mono);
  const Rect drawn = z.app.draw(f, z.t, true);
  CHECK(drawn.w == 800 && drawn.h == 480);
  renderBoth(z.app, z.t, "turned-sleep");
  int top = 480, bottom = 0;
  for (int y = 0; y < 480; ++y)
    for (int x = 0; x < 800; ++x)
      if (f.at(x, y) >= 0x80) {  // white on black
        top = std::min(top, y);
        bottom = std::max(bottom, y);
      }
  CHECK(top > 0 && bottom < 479 && std::abs((top + bottom) / 2 - 240) < 20);
  CHECK(z.app.wake(z.t + 1000, z.app.clockMs(z.t)) == Refresh::Full);
  CHECK(z.at("screen=launcher page=1/1 overlay=none held=right_edge_down"));
}

// --- The clock chip and the battery (docs/power.md) ---------------------------

namespace {

// A clock chip in memory, whose time runs on the rig's ms clock.
struct FakeChip : ClockChip {
  const uint32_t* ms;
  ChipTime state = ChipTime::Good;
  int64_t base = toSeconds({2026, 11, 29, 15, 4, 5});
  uint32_t baseMs;
  int reads = 0, writes = 0;
  int64_t written = -1;
  explicit FakeChip(const uint32_t* clock) : ms(clock), baseMs(*clock) {}
  int64_t time() const { return base + static_cast<int64_t>((*ms - baseMs) / 1000); }
  ChipTime read(int64_t& seconds) override {
    ++reads;
    if (state == ChipTime::Good) seconds = time();
    return state;
  }
  bool write(int64_t seconds) override {
    ++writes;
    written = seconds;
    if (state == ChipTime::NoAnswer) return false;
    base = seconds;
    baseMs = *ms;
    state = ChipTime::Good;
    return true;
  }
};

// Set Time's and Set Date's fields on Preferences > General.
Point timeFieldAt() { return prefsCtl(0); }
Point dateFieldAt() { return prefsCtl(1); }
constexpr Point kDialogOk = {110, 660}, kSpinUpAt = {420, 400};

// Preferences > General, from the launcher and the index.
void openPrefs(Rig& r) {
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  r.panel("General");
  CHECK(r.at("screen=prefs:general"));
}

}  // namespace

void test_clock_from_chip() {
  {
    // A good time at boot is the clock, whatever was set last.
    Rig r;
    FakeChip chip(&r.t);
    r.app.useClockChip(&chip, r.t);
    CHECK(logged("ui: clock boot read=good chip=2026-11-29T15:04:05 clock=2026-11-29T15:04:05 source=chip"));
    CHECK(r.app.clockKnown());
    DateTime t = r.app.now(r.t);
    CHECK(t.hour == 15 && t.minute == 4 && t.second == 5);
    CHECK(r.app.now(r.t + 60000).minute == 5);
    CHECK(!r.app.takeSettingsChanged());

    // Set Time writes the chip: 3:05 pm, from its minute.
    openPrefs(r);
    CHECK(r.tap(timeFieldAt().x, timeFieldAt().y) == Refresh::Fast);
    CHECK(r.tap(kSpinUpAt.x, kSpinUpAt.y) == Refresh::Fast);  // minute 5
    CHECK(tapButton(r, 0) != Refresh::None);
    CHECK(chip.writes == 1 && chip.written == toSeconds({2026, 11, 29, 15, 5, 0}));
    CHECK(logged("ui: set_time 3:05 pm"));
    CHECK(logged("ui: clock chip_write ok=1 clock=2026-11-29T15:05:00"));
    // The settings keep it too, for a chip that stops answering.
    CHECK(r.app.takeSettingsChanged());
    CHECK(r.app.settings().clockSeconds == toSeconds({2026, 11, 29, 15, 5, 0}));

    // Set Date writes the chip, the time of day kept to the second.
    r.t += 7000;
    CHECK(r.tap(dateFieldAt().x, dateFieldAt().y) == Refresh::Fast);
    CHECK(r.tap(kSpinUpAt.x, kSpinUpAt.y) == Refresh::Fast);  // day 30
    CHECK(tapButton(r, 0) != Refresh::None);
    CHECK(chip.writes == 2);
    const DateTime w = fromSeconds(chip.written);
    CHECK(w.year == 2026 && w.month == 11 && w.day == 30 && w.hour == 15 && w.minute == 5 && w.second == 10);
    CHECK(fromSeconds(r.app.clockMs(r.t) / 1000).day == 30);

    // A wake takes the chip's time, not the time worked out from the sleep.
    r.app.sleep(r.t, 87);
    r.t += 5000;
    chip.base += 3600;  // the chip says an hour more than the sleep's sum
    const int64_t fallback = r.app.clockMs(r.t);
    CHECK(r.app.wake(r.t, fallback) == Refresh::Full);
    CHECK(r.app.clockMs(r.t) == chip.time() * 1000);
    // A chip that stops answering: the sum.
    r.app.sleep(r.t, 87);
    chip.state = ChipTime::NoAnswer;
    r.app.wake(r.t, 123456789000);
    CHECK(r.app.clockMs(r.t) == 123456789000);
    CHECK(r.app.clockKnown());
  }
  {
    // After a deep sleep: the chip's time too.
    TestStore store;
    Rig boot(&store);
    FakeChip chip(&boot.t);
    boot.app.useClockChip(&chip, boot.t);
    ResumeState st;
    st.screen = 1;
    st.clockMs = kDefaultClockSeconds * 1000;
    boot.app.restore(st, boot.t, st.clockMs);
    CHECK(boot.at("screen=memos"));
    CHECK(boot.app.clockMs(boot.t) == chip.time() * 1000);
  }
  {
    // Once a minute: the clock moves to the chip, and a difference of more
    // than a second is logged.
    Rig r;
    FakeChip chip(&r.t);
    r.app.useClockChip(&chip, r.t);
    r.t += 60000;
    r.app.syncClock(r.t);
    CHECK(!logged("ui: clock sync"));
    chip.base += 5;
    r.app.syncClock(r.t);
    CHECK(logged("ui: clock sync chip=2026-11-29T15:05:10 clock=2026-11-29T15:05:05 diff_s=5"));
    CHECK(r.app.now(r.t).second == 10);
    logLines.clear();
    chip.base -= 1;  // a second: moved, not logged
    r.app.syncClock(r.t);
    CHECK(!logged("ui: clock sync"));
    CHECK(r.app.now(r.t).second == 9);
    // Not answering: logged once, the clock left alone.
    chip.state = ChipTime::NoAnswer;
    r.app.syncClock(r.t);
    r.app.syncClock(r.t + 60000);
    int n = 0;
    for (const std::string& l : logLines) n += l == "ui: clock sync read=no_answer";
    CHECK(n == 1);
    CHECK(r.app.now(r.t).second == 9);
  }
  {
    // A chip that does not answer at boot: the time last set, as before.
    Settings s = testDefaults();
    s.clockSeconds = toSeconds({2027, 1, 2, 3, 4, 5});
    Rig r(s);
    FakeChip chip(&r.t);
    chip.state = ChipTime::NoAnswer;
    r.app.useClockChip(&chip, r.t);
    CHECK(logged("ui: clock boot read=no_answer chip=none clock=2027-01-02T03:04:05 source=settings"));
    CHECK(r.app.clockKnown() && r.app.now(r.t).year == 2027);
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    // Set Time still saves the time, and says the chip took none of it.
    openPrefs(r);
    r.tap(timeFieldAt().x, timeFieldAt().y);
    tapButton(r, 0);
    CHECK(logged("ui: clock chip_write ok=0 "));
    CHECK(r.app.takeSettingsChanged());
  }
}

void test_clock_not_set() {
  {
    // The chip lost its time: Set Time, then Set Date, then the chip is
    // written, and only then.
    Rig r;
    FakeChip chip(&r.t);
    chip.state = ChipTime::NotSet;
    r.app.useClockChip(&chip, r.t);
    CHECK(logged("ui: clock boot read=not_set chip=none clock=none source=none"));
    CHECK(logged("ui: dialog open name=set_time why=clock_not_set"));
    CHECK(r.at("screen=launcher page=1/1 overlay=set_time"));
    CHECK(!r.app.clockKnown());
    renderBoth(r.app, r.t, "first-set-time");
    // The time the dialog starts at is the one last set: 9:41. To 9:42.
    CHECK(r.tap(kSpinUpAt.x, kSpinUpAt.y) == Refresh::Fast);
    CHECK(tapButton(r, 0) == Refresh::Fast);
    CHECK(logged("ui: set_time 9:42 am"));
    CHECK(logged("ui: dialog open name=set_date why=clock_not_set"));
    CHECK(r.at("screen=launcher page=1/1 overlay=set_date"));
    CHECK(chip.writes == 0 && !r.app.clockKnown());
    renderBoth(r.app, r.t, "first-set-date");
    CHECK(r.tap(kSpinUpAt.x, kSpinUpAt.y) == Refresh::Fast);  // day 30
    CHECK(tapButton(r, 0) != Refresh::None);
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    CHECK(chip.writes == 1 && chip.written == toSeconds({2026, 11, 30, 9, 42, 0}));
    CHECK(r.app.clockKnown() && chip.state == ChipTime::Good);
    CHECK(r.app.takeSettingsChanged());
    // From now on the chip's time, read every minute, is the clock.
    r.t += 60000;
    r.app.syncClock(r.t);
    CHECK(r.app.now(r.t).minute == 43);
  }
  {
    // Turned: the same question, centered.
    Rig r(heldAs(Orientation::RightEdgeUp));
    FakeChip chip(&r.t);
    chip.state = ChipTime::NotSet;
    r.app.useClockChip(&chip, r.t);
    CHECK(r.where().find("overlay=set_time") != std::string::npos);
    renderBoth(r.app, r.t, "turned-first-set-time");
  }
  {
    // Cancel: the clock stays not set, shown as --:--, and Preferences says
    // so. Either field asks for both again.
    Rig r;
    FakeChip chip(&r.t);
    chip.state = ChipTime::NotSet;
    r.app.useClockChip(&chip, r.t);
    CHECK(tapButton(r, 1) != Refresh::None);
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    CHECK(!r.app.clockKnown() && chip.writes == 0);
    renderBoth(r.app, r.t, "clock-not-set-launcher");
    openPrefs(r);
    renderBoth(r.app, r.t, "clock-not-set-prefs");
    logLines.clear();
    CHECK(r.tap(dateFieldAt().x, dateFieldAt().y) == Refresh::Fast);
    CHECK(logged("ui: dialog open name=set_time why=prefs"));
    // Cancel again, then sleep: no time to show.
    tapButton(r, 1);
    r.app.sleep(r.t, 50);
    renderBoth(r.app, r.t, "sleep-clock-not-set");
    // The wake asks again while the chip has no time.
    logLines.clear();
    r.app.wake(r.t, r.app.clockMs(r.t));
    CHECK(logged("ui: dialog open name=set_time why=clock_not_set"));
    CHECK(r.where().find("overlay=set_time") != std::string::npos);
  }
  {
    // The storage alert at boot comes first; the question after its Done.
    TestStorage st(fake_card::Mode::Fat32, nullptr, true);
    logLines.clear();
    uint32_t t = 1000;
    App app(testDefaults(), t, collect, "sim", nullptr, &st);
    FakeChip chip(&t);
    chip.state = ChipTime::NotSet;
    app.useClockChip(&chip, t);
    char b[96];
    app.describe(b, sizeof(b));
    CHECK(std::string(b).rfind("screen=launcher page=1/1 overlay=alert", 0) == 0);
    CHECK(app.tap(kDialogOk.x, kDialogOk.y, 2000) == Refresh::Fast);  // Done
    app.describe(b, sizeof(b));
    CHECK(std::string(b).rfind("screen=launcher page=1/1 overlay=set_time", 0) == 0);
  }
}

// The sleep screen, white on black (docs/power.md): checks a drawn one in
// both render modes. The whole screen is black but for the lines, which
// are white, inside it with a margin, and centered down it within 20 px.
void checkSleepScreen(const App& app, uint32_t t) {
  for (RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
    Screen sc;
    Surface f = sc.surface(m);
    app.draw(f, t);
    const int w = f.width(), h = f.height();
    int top = h, bottom = -1, left = w, right = -1, other = 0;
    for (int y = 0; y < h; ++y)
      for (int x = 0; x < w; ++x) {
        const uint8_t v = f.at(x, y);
        if (v == kBlack) continue;
        if (v != kWhite) ++other;
        top = std::min(top, y), bottom = std::max(bottom, y);
        left = std::min(left, x), right = std::max(right, x);
      }
    CHECK(other == 0);  // 1 bit: black and white only
    CHECK(bottom >= 0);
    CHECK(top >= 12 && bottom < h - 12 && left >= 12 && right < w - 12);
    CHECK(std::abs((top + bottom) / 2 - h / 2) < 20);
    for (int k = 0; k < 8; ++k)
      CHECK(f.at(k, k) == kBlack && f.at(w - 1 - k, k) == kBlack && f.at(k, h - 1 - k) == kBlack &&
            f.at(w - 1 - k, h - 1 - k) == kBlack);
  }
}

// Every kind of sleep screen, upright and turned: the date large and the
// time it fell asleep small, the battery, a timer running or gone off, the
// sleep at 3%, no battery reading, a long date in the evening, and no
// clock. Renders ui-<mode>-sleep-screen-<kind>.png and
// ui-<mode>-turned-sleep-screen-<kind>.png.
void test_sleep_screens() {
  for (Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    const std::string pre = o == Orientation::Upright ? "sleep-screen-" : "turned-sleep-screen-";
    auto shoot = [&](Rig& r, uint32_t t, const char* kind) {
      CHECK(r.at("screen=sleep"));
      checkSleepScreen(r.app, t);
      renderBoth(r.app, t, (pre + kind).c_str());
    };
    {
      Rig r(heldAs(o));
      r.app.sleep(r.t, 87);
      shoot(r, r.t, "battery");
    }
    {
      Rig r(heldAs(o));
      r.app.sleep(r.t, -1);
      shoot(r, r.t, "no-battery");
    }
    {
      // The longest weekday and month, in the evening.
      Settings s = heldAs(o);
      s.clockSeconds = toSeconds({2027, 9, 22, 23, 58, 0});
      Rig r(s);
      r.app.sleep(r.t, 5);
      shoot(r, r.t, "pm-long-date");
    }
    {
      Rig r(heldAs(o));
      r.app.sleep(r.t, 3, true);
      shoot(r, r.t, "low-battery");
    }
    {
      Rig r(heldAs(o));
      r.app.startTimer(600, r.t, "serial");
      r.app.sleep(r.t, 80);
      shoot(r, r.t, "timer");
    }
    {
      Rig r(heldAs(o));
      r.app.startTimer(60, r.t, "serial");
      CHECK(r.app.tick(r.t + 60000) != Refresh::None);
      r.app.sleep(r.t + 61000, 80);
      shoot(r, r.t + 61000, "timer-done");
    }
    {
      Rig r(heldAs(o));
      FakeChip chip(&r.t);
      chip.state = ChipTime::NotSet;
      r.app.useClockChip(&chip, r.t);
      CHECK(!r.app.clockKnown());
      r.app.sleep(r.t, 50);
      shoot(r, r.t, "clock-not-set");
    }
  }
  // The sleep screen's fonts are fixed: the date in Classic, the rest in
  // Compact, so it draws the same whatever the default font is (the
  // owner, 2026-12-03). Each variant, upright and turned, in every family.
  for (Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    for (int variant = 0; variant < 3; ++variant) {
      Rig r(heldAs(o));
      if (variant == 1) {
        FakeChip chip(&r.t);
        chip.state = ChipTime::NotSet;
        r.app.useClockChip(&chip, r.t);
      }
      r.app.sleep(r.t, variant == 2 ? 3 : 87, variant == 2);
      std::vector<uint8_t> first;
      for (int fam = 0; fam < kFontFamilyCount; ++fam) {
        fonts::useFamily(static_cast<FontFamily>(fam));
        Screen sc;
        Surface f = sc.surface(RenderMode::Mono);
        r.app.draw(f, r.t);
        if (fam == 0) first = sc.px;
        CHECK(sc.px == first);
      }
      fonts::useFamily(testFamily);
    }
  }
  // The date is on one line in Classic: in Bold if the widest date there can
  // be fits with 12 px to spare each side, which it does not (Wednesday,
  // September, the widest figures), so in Standard, where it does.
  CHECK(Surface::textWidth(fonts::classic::kBold, "Wednesday 28 September 2028") > kScreenW - 24);
  CHECK(Surface::textWidth(fonts::classic::kStandard, "Wednesday 28 September 2028") <= kScreenW - 24);
  CHECK(Surface::textWidth(fonts::compact::kStandard, "then press the power button.") <= kScreenW - 40);
}

// The launcher's title row for each battery state, one under another, in
// both render modes, upright and turned.
void renderBatteryStates() {
  const struct {
    int percent;
    bool charging;
  } kStates[] = {{100, false}, {87, false}, {62, false}, {37, false}, {12, false},
                 {50, true},   {100, true}, {5, true},   {-1, false}};
  constexpr int n = sizeof(kStates) / sizeof(kStates[0]);
  for (const bool turnedRow : {false, true}) {
    for (const RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
      const int rowW = turnedRow ? 720 : kScreenW, rowH = 56, gap = 8;
      Sheet sheet(rowW, n * (rowH + gap));
      for (int i = 0; i < n; ++i) {
        Rig r(heldAs(turnedRow ? Orientation::RightEdgeUp : Orientation::Upright));
        r.app.setBattery(kStates[i].percent, kStates[i].charging);
        Screen sc;
        Surface s = sc.surface(mode);
        r.app.draw(s, r.t);
        sheet.blit(s, 0, 0, rowW, rowH, 0, i * (rowH + gap));
      }
      if (outDir.empty()) continue;
      const std::string path =
          outDir + "/ui-" + renderModeName(mode) + (turnedRow ? "-turned" : "") + "-battery-states.png";
      CHECK(sheet.write(path, mode));
      std::printf("  wrote %s\n", path.c_str());
    }
  }
}

void test_battery_icon() {
  CHECK(batteryBars(-1) == -1 && batteryBars(0) == 0 && batteryBars(12) == 0 && batteryBars(13) == 1);
  CHECK(batteryBars(37) == 1 && batteryBars(38) == 2 && batteryBars(87) == 3 && batteryBars(88) == 4);
  CHECK(batteryBars(100) == 4 && batteryBars(140) == 4);
  char buf[24];
  formatBattery(87, true, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "87%, charging") == 0);
  formatBattery(87, false, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "87%") == 0);
  formatBattery(-1, false, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "Unknown") == 0);
  formatBattery(-1, true, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "Charging") == 0);

  {
    // On the launcher: a refresh only when the icon changes.
    Rig r;
    CHECK(r.app.batteryPercent() == kRigBattery);
    CHECK(r.app.setBattery(87, false) == Refresh::None);
    CHECK(r.app.setBattery(80, false) == Refresh::None);  // still three quarters
    CHECK(r.app.setBattery(60, false) == Refresh::Fast);
    CHECK(r.app.setBattery(60, true) == Refresh::Fast);
    renderBoth(r.app, r.t, "launcher-battery-charging");
    CHECK(r.app.setBattery(-1, false) == Refresh::Fast);
    renderBoth(r.app, r.t, "launcher-battery-unknown");
    CHECK(r.app.setBattery(200, false) == Refresh::None);  // out of range: not known
    CHECK(r.app.batteryPercent() == -1);
    // A menu over it: kept for the next draw, no refresh now.
    r.app.setBattery(87, false);
    r.tap(kBarMenu, kBarY);
    CHECK(r.app.setBattery(10, false) == Refresh::None);
    // Elsewhere (the memo list): nothing to show.
    Rig m;
    m.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
    m.after();
    CHECK(m.at("screen=memos"));
    CHECK(m.app.setBattery(10, true) == Refresh::None);
  }
  {
    // Preferences > General's Battery row: every change of the number.
    Rig r;
    openPrefs(r);
    CHECK(r.app.setBattery(86, false) == Refresh::Fast);
    CHECK(r.app.setBattery(86, true) == Refresh::Fast);
    CHECK(r.app.setBattery(86, true) == Refresh::None);
    renderBoth(r.app, r.t, "prefs-general-battery");
    Rig turnedRig(heldAs(Orientation::RightEdgeUp));
    tapSeen(turnedRig, kTurnedAppX(AppId::Prefs), kTurnedAppY(AppId::Prefs));
    turnedRig.after();
    tapSeen(turnedRig, indexName("General", 720, 3, 480).x, indexName("General", 720, 3, 480).y);
    turnedRig.app.setBattery(86, true);
    CHECK(turnedRig.at("screen=prefs:general"));
    renderBoth(turnedRig.app, turnedRig.t, "turned-prefs-general-battery");
    Rig turnedLauncher(heldAs(Orientation::RightEdgeUp));
    turnedLauncher.app.setBattery(50, true);
    renderBoth(turnedLauncher.app, turnedLauncher.t, "turned-launcher-battery-charging");
  }
  renderBatteryStates();
}

void test_low_battery() {
  {
    // A minute after the boot, as the simulator's first reading after it.
    Rig r;
    r.t += 60000;
    r.app.setBattery(10, false);
    CHECK(r.app.lowBattery() == Refresh::Fast);
    CHECK(logged("ui: alert open title=\"Battery\""));
    CHECK(r.at("screen=launcher page=1/1 overlay=alert"));
    renderBoth(r.app, r.t, "low-battery-alert");
    CHECK(tapButton(r, 0) != Refresh::None);  // Done
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  }
  {
    // Over a menu: it waits for the menu to close.
    Rig r;
    r.tap(kBarMenu, kBarY);
    CHECK(r.at("screen=launcher page=1/1 overlay=menu"));
    CHECK(r.app.lowBattery() == Refresh::None);
    CHECK(!logged("ui: alert open title=\"Battery\""));
    CHECK(r.tap(240, 600) != Refresh::None);  // outside the menu
    CHECK(r.at("screen=launcher page=1/1 overlay=alert"));
    CHECK(logged("ui: alert open title=\"Battery\""));
  }
  {
    // Over a dialog: it opens when the dialog closes.
    Rig r;
    openPrefs(r);
    r.tap(timeFieldAt().x, timeFieldAt().y);
    CHECK(r.app.lowBattery() == Refresh::None);
    CHECK(r.app.setBattery(9, false) == Refresh::None);
    tapButton(r, 1);
    CHECK(r.where().find("overlay=alert") != std::string::npos);
  }
  {
    Rig r(heldAs(Orientation::RightEdgeUp));
    r.app.setBattery(10, false);
    r.app.lowBattery();
    renderBoth(r.app, r.t, "turned-low-battery-alert");
  }
  {
    // The sleep at 3%: why, and what to do.
    Rig r;
    r.app.sleep(r.t, 3, true);
    CHECK(r.at("screen=sleep"));
    renderBoth(r.app, r.t, "sleep-low-battery");
    Rig t(heldAs(Orientation::RightEdgeUp));
    t.app.sleep(t.t, 3, true);
    renderBoth(t.app, t.t, "turned-sleep-low-battery");
    // Every line fits the screen with a margin.
    for (const char* line :
         {"The battery is low (3%).", "Memos are saved.", "Plug in the charger,", "then press the power button."})
      CHECK(Surface::textWidth(fonts::kStandard, line) <= kScreenW - 40);
  }
}

// --- The frontlight (docs/light.md) --------------------------------------------

namespace {
// Preferences > Light's rows (Light's toggle, then Brightness and
// Warmth, stacked), and where a popup's item is when it opened over a row
// at `rowTop` with `sel` chosen (kept 4 px from the top).
int lightRow(int row) { return row == 0 ? formBlockTop() - 12 : formBoxTop(formBlockTop(row - 1, 1)) - 12; }
int lightItem(int rowTop, int sel, int item) {
  if (gApp) {
    const Rect r = gApp->popupItemRect(item);
    if (r.h > 0) return gApp->screenPoint(r).y;
  }
  return std::max(4, rowTop - 21 - 60 * sel) + 6 + 60 * item + 30;
}
}  // namespace

// Preferences > Wi-Fi (app_wifi.cpp, docs/wifi.md) over a radio that answers
// at once: the switch, a scan's networks, the password typed on the keyboard
// and never logged, a network by name, rejoin and Forget.
class FakeWifi : public Wifi {
 public:
  bool enabled() const override { return on; }
  void setEnabled(bool v) override { on = v; }
  std::string network() const override { return net; }
  void scan() override {
    ++scans;
    st.job = WifiState::Job::Scanning;
  }
  void join(const std::string& n, const std::string& p) override {
    joinedName = n;
    joinedPassword = p;
    st.job = WifiState::Job::Joining;
    st.joiningName = n;
  }
  void rejoin() override { ++rejoins; }
  void forget() override {
    net.clear();
    ++forgets;
  }
  const WifiState& state() const override { return st; }
  void finishScan() {
    st.job = WifiState::Job::None;
    st.scanned = true;
    st.networks = {{"Placeholder Net", -48, true}, {"Corner Cafe", -71, false}, {"Upstairs", -84, true}};
  }
  bool on = false;
  std::string net;
  WifiState st;
  int scans = 0, rejoins = 0, forgets = 0;
  std::string joinedName, joinedPassword;
};

// The Sync app (app_sync.cpp, docs/sync-app.md): the button asks main.cpp
// for a session, the steps and the end are drawn as main.cpp reports them,
// Stop is read during a session and every other tap ignored, the Macs to
// choose from, the way to Preferences > Wi-Fi, Forget This Mac… and its
// question, the last sync and the log kept (as-sync) across a restart, and
// pairing: not paired, the code shown while it pairs, and its ends.
void test_sync_app() {
  constexpr Point kSyncIcon = {kAppX(AppId::Sync), kAppY(AppId::Sync)}, kSyncButton = {240, 128}, kWifiButton = {91, 676};
  Rig r;
  r.tap(kSyncIcon.x, kSyncIcon.y);
  r.after();
  CHECK(r.at("screen=sync:idle page=1/1 overlay=none"));
  // Before any pairing: the Mac's row and the sentence say so.
  renderBoth(r.app, r.t, "sync-not-paired");
  r.app.setSyncPaired(true);
  renderBoth(r.app, r.t, "sync-never");
  std::string mac = "x";
  CHECK(!r.app.takeSyncRequest(mac));
  CHECK(r.tap(kSyncButton.x, kSyncButton.y) == Refresh::None);
  CHECK(r.app.takeSyncRequest(mac) && mac.empty());
  CHECK(!r.app.takeSyncRequest(mac));  // taken once
  // A session: its steps as main.cpp reports them.
  CHECK(r.app.syncBegan(r.t) == Refresh::Fast);
  CHECK(r.at("screen=sync:session"));
  r.app.syncStep("Joining Placeholder Net…", "");
  r.app.syncStep("Looking for a Mac…", "Joined Placeholder Net");
  CHECK(r.app.syncStep("Connecting…", "Found Placeholder Mac") == Refresh::Fast);
  renderBoth(r.app, r.t, "sync-session");
  // Anything but Stop is ignored, and says so; Stop reads Stopping….
  logLines.clear();
  CHECK(!r.app.syncTapDuringSession(240, 600));
  CHECK(logged("ui: tap ignored reason=syncing x=240 y=600"));
  CHECK(r.app.syncTapDuringSession(kSyncButton.x, kSyncButton.y) && r.app.syncStopping());
  CHECK(!r.app.syncTapDuringSession(kSyncButton.x, kSyncButton.y));  // once
  renderBoth(r.app, r.t, "sync-stopping");
  SyncEnd e;
  e.outcome = SyncOutcome::Stopped;
  CHECK(r.app.syncEnded(e, r.t) == Refresh::Fast);
  CHECK(!r.app.syncRunning() && !r.app.syncStopping() && r.at("screen=sync:idle"));
  // Done: the Mac named and kept on screen, the last sync, the log.
  r.app.syncBegan(r.t);
  e = {};
  e.outcome = SyncOutcome::Done;
  e.mac = "Placeholder Mac";
  e.sent = 9;
  r.app.syncEnded(e, r.t);
  CHECK(logged("ui: sync app end outcome=done sent=9 received=0 macs=0"));
  renderBoth(r.app, r.t, "sync-done");
  // Every end has its sentence, in three lines at most however it is held;
  // turned, four in Block where Wi-Fi… is not shown under it.
  for (int o = 0; o < kSyncOutcomeCount; ++o) {
    SyncEnd x;
    x.outcome = static_cast<SyncOutcome>(o);
    x.network = "Placeholder Net";
    x.mac = "Placeholder Mac";
    x.joinReason = "refused";
    x.macs = 2;
    const std::string words = syncSentence(x);
    CHECK(!words.empty() && words.find("…") == std::string::npos);
    CHECK(wrapLines(fonts::kStandard, words, 448, 4).size() <= 3);
    const size_t turnedLines = testFamily == FontFamily::Block && !syncOutcomeNeedsWifi(x.outcome) ? 4 : 3;
    CHECK(wrapLines(fonts::kStandard, words, 348, 5).size() <= turnedLines);
    CHECK(std::strlen(syncOutcomeName(x.outcome)) > 0);
  }
  // Wi-Fi off: the way to the panel, at the lower left.
  e = {};
  e.outcome = SyncOutcome::WifiOff;
  r.app.syncEnded(e, r.t);
  renderBoth(r.app, r.t, "sync-wifi-off");
  CHECK(r.tap(kWifiButton.x, kWifiButton.y) == Refresh::Full);
  CHECK(r.at("screen=prefs:wifi"));
  r.key(Key::BottomButton);
  r.tap(kSyncIcon.x, kSyncIcon.y);
  r.after();
  // Several Macs: the list; a tap chooses one, and asks for a session with it.
  e = {};
  e.outcome = SyncOutcome::Choose;
  e.macs = 2;
  r.app.syncEnded(e, r.t, {"Placeholder Mac", "Spare Mac"});
  CHECK(r.at("screen=sync:choose"));
  renderBoth(r.app, r.t, "sync-choose");
  r.tap(240, 478 + 48 + 24);
  CHECK(r.app.takeSyncRequest(mac) && mac == "Spare Mac");
  // Options > Forget This Mac…: a question first; Cancel keeps it.
  r.tap(kBarMenu, kBarY);
  CHECK(logged("ui: menu open title=Options"));
  tapMenu(r, 0);
  CHECK(logged("ui: menu item=\"Forget This Mac…\""));
  CHECK(r.at("screen=sync:choose page=1/1 overlay=confirm_forget_mac") && logged("ui: alert open title=\"Forget This Mac\""));
  CHECK(!r.app.takeForgetMac());
  renderBoth(r.app, r.t, "sync-forget-question");
  tapButton(r, 1);
  CHECK(!r.app.takeForgetMac());
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  tapButton(r, 0);
  CHECK(r.app.takeForgetMac() && !r.app.takeForgetMac());
  // Forgotten: not paired.
  renderBoth(r.app, r.t, "sync-forgotten");
  // Pairing: the code in the steps' place while the Mac waits for it, then
  // the steps again.
  r.app.syncBegan(r.t);
  r.app.syncStep("Joining Placeholder Net…", "");
  r.app.syncStep("Looking for a Mac…", "Joined Placeholder Net");
  r.app.syncStep("Connecting…", "Found Placeholder Mac");
  r.app.setSyncMac("Placeholder Mac");
  r.app.syncStep("Pairing…", "Connected");
  logLines.clear();
  CHECK(r.app.syncPairing("482913") == Refresh::Fast);
  CHECK(logged("ui: sync app pairing code=shown"));
  CHECK(!logged("482913"));
  renderBoth(r.app, r.t, "sync-pairing-code");
  CHECK(r.app.syncPairing("") == Refresh::Fast);
  r.app.setSyncPaired(true);
  r.app.syncStep("Sending changes…", "Paired");
  renderBoth(r.app, r.t, "sync-paired-session");
  e = {};
  e.outcome = SyncOutcome::CodeWrong;
  e.mac = "Placeholder Mac";
  r.app.syncEnded(e, r.t);
  renderBoth(r.app, r.t, "sync-code-wrong");
  // This device's own encryption failing is said as its own, not the Mac's.
  e.outcome = SyncOutcome::DeviceCrypto;
  r.app.syncEnded(e, r.t);
  CHECK(logged("ui: sync app end outcome=device_crypto "));
  renderBoth(r.app, r.t, "sync-device-crypto");
  // A restore the Mac offers (docs/sync.md, step 7): asked here, at the end
  // of the sync that found it. The settings box is off for this store's
  // backup, ticked for another store's (an erased device).
  e = {};
  e.outcome = SyncOutcome::Done;
  e.mac = "Placeholder Mac";
  e.store = 0x5eed0001;
  e.restore = "offered";
  e.offer.state = 0x00000000000abcdeull;
  e.offer.store = 0x5eed0001;
  e.offer.taken = "2026-12-05T10:29:51";
  e.offer.settings = true;
  e.offer.memos = 14;
  e.offer.tasks = 3;
  e.offer.events = 2;
  r.app.setSyncMac("Placeholder Mac");
  logLines.clear();
  CHECK(r.app.syncEnded(e, r.t) == Refresh::Fast);
  CHECK(r.at("screen=sync:idle page=1/1 overlay=confirm_mac_restore"));
  CHECK(logged("ui: alert open title=\"Restore\" from=mac store=same settings=0"));
  renderBoth(r.app, r.t, "sync-restore-question");
  bool settings = true;
  CHECK(r.app.takeSyncRestore(settings) == 0);
  // Cancel: nothing asked for; the Mac goes on offering it.
  tapButton(r, 1);
  CHECK(r.at("screen=sync:idle page=1/1 overlay=none") && r.app.takeSyncRestore(settings) == 0);
  // Another store's: ticked, and the question says why.
  e.offer.store = 0x0a0a0a0a;
  r.app.syncEnded(e, r.t);
  CHECK(logged("ui: alert open title=\"Restore\" from=mac store=other settings=1"));
  renderBoth(r.app, r.t, "sync-restore-question-erased");
  // The box untick, then Restore: a sync is asked for, with the restore.
  tapRow(r, 0);
  CHECK(logged("ui: sync restore settings=0"));
  tapButton(r, 0);
  CHECK(r.at("screen=sync:idle page=1/1 overlay=none") && r.app.takeSyncRequest(mac));
  CHECK(r.app.takeSyncRestore(settings) == 0x00000000000abcdeull && !settings);
  CHECK(r.app.takeSyncRestore(settings) == 0);  // taken once
  // How it ended: applied, or refused with nothing changed.
  e.restore = "applied";
  e.restoreChanged = 1;
  e.restoreAdded = 2;
  e.restoreRemoved = 1;
  r.app.syncEnded(e, r.t);
  CHECK(r.at("screen=sync:idle page=1/1 overlay=alert") && logged("ui: sync app end outcome=done sent=0 received=0 macs=0 restore=applied"));
  renderBoth(r.app, r.t, "sync-restored");
  tapButton(r, 0);
  for (const char* why : {"battery", "newer"}) {
    e.restore = "refused";
    e.restoreFailed = why;
    r.app.syncEnded(e, r.t);
    CHECK(r.at("screen=sync:idle page=1/1 overlay=alert"));
    renderBoth(r.app, r.t, (std::string("sync-restore-refused-") + why).c_str());
    tapButton(r, 0);
  }
  // A restore's settings from an older build read through the old words
  // (its first line, Compact's old name under the old key), as Restore
  // snapshot reads them.
  Refresh turn = Refresh::None;
  CHECK(r.app.applyRestoredSettings("x4-pro-organizer settings\nsystem-font: Mini\nlowercase-letters: On\n",
                                    "sync restore", turn));
  CHECK(r.app.settings().fontFamily == FontFamily::Compact && r.app.settings().showLowercase);
  CHECK(!r.app.applyRestoredSettings("not settings\n", "sync restore", turn));
  // Every question and alert fits: five lines of question.
  for (const uint32_t store : {0x5eed0001u, 0x0a0a0a0au}) {
    e.restore = "offered";
    e.offer.store = store;
    e.mac = "A Rather Long Mac Name Here";
    r.app.setSyncMac(e.mac);
    r.app.syncEnded(e, r.t);
    CHECK(r.at("screen=sync:idle page=1/1 overlay=confirm_mac_restore"));
    tapButton(r, 1);
  }
  // Kept across a restart: the last sync and the log.
  Rig b;
  b.app.setAppPrefs(r.app.appPrefs());
  b.tap(kSyncIcon.x, kSyncIcon.y);
  b.after();
  CHECK(logged("ui: sync app open mac=none last="));
  CHECK(!logged("ui: sync app open mac=none last=0"));
  renderBoth(b.app, b.t, "sync-after-restart");
  // Turned: the steps and the log beside the button.
  Rig t(heldAs(Orientation::RightEdgeUp));
  const Point icon = screenToPortrait(Orientation::RightEdgeUp, kTurnedAppX(AppId::Sync), kTurnedAppY(AppId::Sync));
  t.tap(icon.x, icon.y);
  t.after();
  CHECK(t.at("screen=sync:idle"));
  t.app.syncBegan(t.t);
  t.app.syncStep("Joining Placeholder Net…", "");
  t.app.syncStep("Sending changes…", "Joined Placeholder Net");
  renderBoth(t.app, t.t, "turned-sync-session");
  t.app.syncStep("Pairing…", "Connected");
  t.app.syncPairing("482913");
  renderBoth(t.app, t.t, "turned-sync-pairing-code");
  t.app.syncPairing("");
  const Point stop = screenToPortrait(Orientation::RightEdgeUp, 190, 122);
  CHECK(t.app.syncTapDuringSession(stop.x, stop.y));
}

void test_wifi_panel() {
  Rig r;
  FakeWifi w;
  r.app.setWifi(&w);
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  CHECK(r.panel("Wi-Fi") == Refresh::Fast);
  CHECK((r.at("screen=prefs:wifi page=") && r.where().find(" overlay=none") != std::string::npos));
  renderBoth(r.app, r.t, "prefs-wifi-off");
  // Wi-Fi's toggle: on, which scans.
  CHECK(tapCtl(r, 0) == Refresh::Fast);
  CHECK(logged("ui: toggle name=wifi on=1"));
  CHECK(w.on && w.scans == 1);
  CHECK(r.app.wifiChanged() == Refresh::Fast);
  renderBoth(r.app, r.t, "prefs-wifi-scanning");
  w.finishScan();
  CHECK(r.app.wifiChanged() == Refresh::Fast);
  CHECK((r.at("screen=prefs:wifi page=") && r.where().find(" overlay=none") != std::string::npos));
  renderBoth(r.app, r.t, "prefs-wifi-networks");
  // Placeholder Net asks for its password; it is typed, shown as typed,
  // and never logged.
  logLines.clear();
  CHECK(tapCtl(r, 4) == Refresh::Fast);
  CHECK((r.where().find(" overlay=wifi_text") != std::string::npos));
  for (char c : std::string("secret")) {
    const KeyAt k = keyOf(c);
    r.tap(k.x, k.y);
  }
  renderBoth(r.app, r.t, "prefs-wifi-password");
  tapButton(r, 0);  // Join
  CHECK(w.joinedName == "Placeholder Net" && w.joinedPassword == "secret");
  CHECK((r.at("screen=prefs:wifi page=") && r.where().find(" overlay=none") != std::string::npos));
  for (const std::string& l : logLines) CHECK(l.find("secret") == std::string::npos && l.find("kb key=s") == std::string::npos);
  CHECK(logged("ui: kb key=*"));
  // Corner Cafe, open: it joins without asking.
  w.st.job = WifiState::Job::None;
  tapCtl(r, 5);
  CHECK(w.joinedName == "Corner Cafe" && w.joinedPassword.empty());
  // Joined: the network remembered, Forget shown, the line bold; tapping
  // it rejoins with the saved password.
  w.st.job = WifiState::Job::None;
  w.net = "Placeholder Net";
  w.st.joined = WifiState::Joined::Ok;
  w.st.joinedName = "Placeholder Net";
  w.st.joinedRssi = -48;
  r.app.wifiChanged();
  renderBoth(r.app, r.t, "prefs-wifi-joined");
  tapCtl(r, 4);
  CHECK(w.rejoins == 1);
  // Other…: a name, then its password.
  CHECK(tapCtl(r, 2) == Refresh::Fast);
  CHECK((r.where().find(" overlay=wifi_text") != std::string::npos));
  for (char c : std::string("office")) {
    const KeyAt k = keyOf(c);
    r.tap(k.x, k.y);
  }
  tapButton(r, 0);  // Next
  CHECK(logged("ui: dialog open name=wifi_password"));
  tapButton(r, 0);  // Join, with no password: an open network
  CHECK(w.joinedName == "office" && w.joinedPassword.empty());
  // Forget.
  w.st.job = WifiState::Job::None;
  tapCtl(r, 3);
  CHECK(w.forgets == 1 && w.net.empty());
  // Off: the list goes.
  tapCtl(r, 0);
  CHECK(!w.on);
}

void test_light() {
  {
    // The Light panel, from the Panel picker: the sixth and last.
    Rig r;
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    r.after();
    CHECK(r.panel("Light") == Refresh::Fast);
    CHECK(r.at("screen=prefs:light page=1/1 overlay=none"));
    CHECK(!r.app.settings().lightOn);
    renderBoth(r.app, r.t, "prefs-light");
    // Light, its toggle: on, by its label.
    CHECK(r.tap(100, lightRow(0) + 12) == Refresh::Fast);
    CHECK(logged("ui: toggle name=light on=1"));
    CHECK(r.app.settings().lightOn);
    CHECK(logged("ui: light set on=1 brightness=3 warmth=Neutral why=preferences"));
    CHECK(r.app.takeSettingsChanged());
    // Brightness: 5, the brightest.
    CHECK(r.tap(260, lightRow(1) + 12) == Refresh::Fast);
    renderBoth(r.app, r.t, "light-brightness-popup");
    r.tap(kPopupX(), lightItem(lightRow(1), 2, 4));
    CHECK(r.app.settings().lightBrightness == 4);
    // Warmth: Warmest.
    CHECK(r.tap(260, lightRow(2) + 12) == Refresh::Fast);
    renderBoth(r.app, r.t, "light-warmth-popup");
    r.tap(kPopupX(), lightItem(lightRow(2), 2, 4));
    CHECK(r.app.settings().lightWarmth == 4);
    CHECK(logged("ui: light set on=1 brightness=5 warmth=Warmest why=preferences"));
    renderBoth(r.app, r.t, "prefs-light-on");
    // The Light action on this panel shows the change: off.
    CHECK(r.app.toggleLight("power_button", r.t) == Refresh::Fast);
    CHECK(!r.app.settings().lightOn);
    CHECK(logged("ui: light set on=0 brightness=5 warmth=Warmest why=power_button"));
    // With the light off, a warmth turns it on, so the choice is seen.
    r.tap(260, lightRow(2) + 12);
    r.tap(kPopupX(), lightItem(lightRow(2), 4, 0));  // Coolest
    CHECK(r.app.settings().lightOn && r.app.settings().lightWarmth == 0);
    // The one already chosen changes nothing.
    r.app.takeSettingsChanged();
    r.tap(260, lightRow(2) + 12);
    r.tap(kPopupX(), lightItem(lightRow(2), 0, 0));
    CHECK(!r.app.takeSettingsChanged());
    // After a deep sleep on this panel, back to it.
    ResumeState st = r.app.resumeState(r.t);
    CHECK(st.prefsPanel == 5);
    Rig boot;
    boot.app.restore(st, boot.t, st.clockMs);
    CHECK(boot.at("screen=prefs:light"));
  }
  {
    // Turned: the panel centered in the area.
    Rig r(heldAs(Orientation::RightEdgeUp));
    ResumeState st;
    st.screen = 3;
    st.prefsPanel = 5;
    st.clockMs = kDefaultClockSeconds * 1000;
    r.app.restore(st, r.t, st.clockMs);
    r.app.toggleLight("button", r.t);
    CHECK(r.at("screen=prefs:light"));
    renderBoth(r.app, r.t, "turned-prefs-light");
  }
  {
    // The Light action on bar slot 3 and the left button: on, off, each
    // logged, nothing else changes on the launcher.
    Settings s = testDefaults();
    s.buttons[static_cast<int>(Control::BarSlot3)] = ButtonAction::Light;
    s.buttons[static_cast<int>(Control::LeftButton)] = ButtonAction::Light;
    Rig r(s);
    renderBoth(r.app, r.t, "bar-light");
    CHECK(r.tap(kBarTime, kBarY) == Refresh::None);
    CHECK(r.app.settings().lightOn);
    CHECK(logged("ui: light set on=1 brightness=3 warmth=Neutral why=bar"));
    CHECK(r.app.takeSettingsChanged());
    CHECK(r.key(Key::LeftButton) == Refresh::None);
    CHECK(!r.app.settings().lightOn);
    CHECK(logged("ui: light set on=0 brightness=3 warmth=Neutral why=button"));
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    // Over an open menu too: the menu stays.
    r.tap(kBarMenu, kBarY);
    CHECK(r.tap(kBarTime, kBarY) == Refresh::None);
    CHECK(r.app.settings().lightOn && r.at("screen=launcher page=1/1 overlay=menu"));
    Rig t(heldAs(Orientation::RightEdgeUp));
    Settings ts = heldAs(Orientation::RightEdgeUp);
    ts.buttons[static_cast<int>(Control::BarSlot3)] = ButtonAction::Light;
    Rig turnedBar(ts);
    renderBoth(turnedBar.app, turnedBar.t, "turned-bar-light");
  }
  {
    // The Buttons panel lists Light last, for every control.
    Rig r;
    r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    r.after();
    r.panel("Buttons");
    CHECK(r.at("screen=prefs:buttons"));
    CHECK(tapControl(r, Control::BarSlot3) == Refresh::Fast);
    renderBoth(r.app, r.t, "button-popup-light");
    CHECK(tapAction(r, ButtonAction::Light) != Refresh::None);
    CHECK(logged("ui: popup choose=\"Light\""));
    CHECK(r.app.settings().buttons[static_cast<int>(Control::BarSlot3)] == ButtonAction::Light);
  }
}

namespace {

// --- Each app's own preferences (app_prefs.h), and Memos' --------------------

// A second app beside Memos, as To Do might declare its preferences, and
// its state, which is never in a snapshot.
constexpr const char* kTodoShowNames[] = {"Off", "On"};
constexpr const char* kTodoDueNames[] = {"Never", "Today", "This week"};
constexpr AppPref kTodoPrefList[] = {
    {"show-done", "Show done:", kTodoShowNames, 2, 1},
    {"due", "Due:", kTodoDueNames, 3, 0},
};
constexpr AppPref kTodoStateList[] = {
    {"record", nullptr, nullptr, 0, 0},
    {"page", nullptr, nullptr, 0, 0},
};
const AppPrefsSpec kTodoPrefs = {"todo", "To Do Preferences", 1, kTodoPrefList, 2};
const AppPrefsSpec kTodoState = {"todo", nullptr, 1, kTodoStateList, 2, AppPrefsKind::Unsaved};
const AppPrefsSpec* const kTwoApps[] = {&kMemosPrefs, &kTodoPrefs, &kTodoState};

void test_app_prefs() {
  AppPrefs p(kTwoApps, 3);
  CHECK(p.apps() == 3 && p.find("memos") == 0 && p.find("todo") == 1 && p.find("nothing") == -1);
  // The defaults.
  CHECK(p.get(0, kMemosPrefFont) == fonts::kAppFontSystem);
  CHECK(p.get(0, kMemosPrefSortBy) == static_cast<uint32_t>(MemoSort::Created));
  CHECK(p.get(1, 0) == 1 && p.get(1, 1) == 0 && p.get(2, 0) == 0);
  CHECK(appPrefsKey(kMemosPrefs) == "ap-memos" && appPrefsKey(kTodoPrefs) == "ap-todo" &&
        appPrefsKey(kTodoState) == "as-todo");
  // A choice out of range, or the one already set, changes nothing.
  CHECK(!p.set(0, kMemosPrefFont, 5) && !p.set(0, kMemosPrefFont, 0));
  CHECK(p.set(0, kMemosPrefFont, 2) && p.set(0, kMemosPrefSortBy, 1));
  CHECK(p.set(1, 0, 0) && p.set(1, 1, 2));
  CHECK(p.set(2, 0, 0x3f9a0c12u) && p.set(2, 1, 4));

  // Save and load, each app on its own: two apps side by side.
  std::vector<uint8_t> memos, todo, state;
  p.encode(0, memos);
  p.encode(1, todo);
  p.encode(2, state);
  CHECK(memos.size() == 4 + 1 + 1 + 2 + 4 && todo.size() == 12 && state.size() == 4 + 1 + 1 + 8 + 4);
  CHECK(memos[0] == 'X' && memos[3] == 'P' && memos[4] == 3 && memos[5] == 2 && memos[6] == 2 && memos[7] == 1);
  AppPrefs q(kTwoApps, 3);
  CHECK(q.decode(1, todo.data(), todo.size()) == AppPrefsLoad::Loaded);
  CHECK(q.get(1, 0) == 0 && q.get(1, 1) == 2);
  CHECK(q.get(0, kMemosPrefFont) == 0);  // Memos untouched by To Do's record
  CHECK(q.decode(0, memos.data(), memos.size()) == AppPrefsLoad::Loaded);
  CHECK(q.decode(2, state.data(), state.size()) == AppPrefsLoad::Loaded);
  CHECK(q == p && q.get(2, 0) == 0x3f9a0c12u);

  // Nothing saved: the defaults.
  CHECK(q.decode(0, nullptr, 0) == AppPrefsLoad::None && q.get(0, kMemosPrefFont) == 0);
  // A version this build does not know: the defaults.
  std::vector<uint8_t> v4 = memos;
  v4[4] = 4;
  v4.resize(v4.size() - 4);
  ui::putU32(v4, ui::crc32(v4.data(), v4.size()));
  q.set(0, kMemosPrefFont, 3);
  CHECK(q.decode(0, v4.data(), v4.size()) == AppPrefsLoad::OldVersion);
  CHECK(q.get(0, kMemosPrefFont) == 0 && q.get(0, kMemosPrefSortBy) == 0);
  // Damaged: a byte changed, too short, not ours.
  std::vector<uint8_t> bad = memos;
  bad[6] ^= 1;
  CHECK(q.decode(0, bad.data(), bad.size()) == AppPrefsLoad::Damaged && q.get(0, kMemosPrefFont) == 0);
  CHECK(q.decode(0, memos.data(), 5) == AppPrefsLoad::Damaged);
  bad = memos;
  bad[0] = 'Y';
  CHECK(q.decode(0, bad.data(), bad.size()) == AppPrefsLoad::Damaged);
  // A record from before a preference was added at the end: it loads, the
  // new one at its default. One from a later build with one more: the
  // extra value is left. A choice out of range keeps its default.
  auto record = [](std::vector<uint8_t> values, uint8_t version = 3) {
    std::vector<uint8_t> r = {'X', '4', 'A', 'P', version, static_cast<uint8_t>(values.size())};
    r.insert(r.end(), values.begin(), values.end());
    ui::putU32(r, ui::crc32(r.data(), r.size()));
    return r;
  };
  const std::vector<uint8_t> shorter = record({2}), longer = record({0, 2, 7}), outOfRange = record({9, 1});
  CHECK(q.decode(0, shorter.data(), shorter.size()) == AppPrefsLoad::Loaded);
  CHECK(q.get(0, kMemosPrefFont) == 2 && q.get(0, kMemosPrefSortBy) == 0);
  CHECK(q.decode(0, longer.data(), longer.size()) == AppPrefsLoad::Loaded);
  CHECK(q.get(0, kMemosPrefFont) == 0 && q.get(0, kMemosPrefSortBy) == 2);
  CHECK(q.decode(0, outOfRange.data(), outOfRange.size()) == AppPrefsLoad::Loaded);
  CHECK(q.get(0, kMemosPrefFont) == 0 && q.get(0, kMemosPrefSortBy) == 1);
  // Version 1, before Palm's four styles: Font was Small, Medium or Large
  // (0, 1, 2). Version 2, before the font collection: Standard, Bold,
  // Large or Large Bold (0 to 3). Each loads as Default, the other values
  // as they were.
  for (uint8_t version : {1, 2}) {
    for (uint8_t old : {0, 1, 2, 3}) {
      if (version == 1 && old == 3) continue;
      const std::vector<uint8_t> older = record({old, 2}, version);
      q.set(0, kMemosPrefFont, 3);
      CHECK(q.decode(0, older.data(), older.size()) == AppPrefsLoad::Loaded);
      CHECK(q.get(0, kMemosPrefFont) == fonts::kAppFontSystem && q.get(0, kMemosPrefSortBy) == 2);
    }
  }
  // A version 1 record of To Do's, which has no upgrade, is a version it
  // does not know.
  const std::vector<uint8_t> todoV0 = [&] {
    std::vector<uint8_t> r = todo;
    r[4] = 0;
    r.resize(r.size() - 4);
    ui::putU32(r, ui::crc32(r.data(), r.size()));
    return r;
  }();
  CHECK(q.decode(1, todoV0.data(), todoV0.size()) == AppPrefsLoad::OldVersion);

  // As settings.txt lines: the saved preferences, not the state.
  const std::string text = appPrefsText(p);
  CHECK(text == "memos-font: Thin\nmemos-sort-by: Title\ntodo-show-done: Off\ntodo-due: This week\n");
  AppPrefs back(kTwoApps, 3);
  const std::string file = std::string(kSettingsFirstLine) + "\nauto-sleep: 2 minutes\n" + text +
                           "todo-record: 5\nmemos-font: Huge\nmemos-other: Small\n";
  CHECK(applyAppPrefsText(file.data(), file.size(), back));
  CHECK(back.get(0, kMemosPrefFont) == 2 && back.get(0, kMemosPrefSortBy) == 1);
  // An older settings.txt's Font words, sizes and styles, are System, and
  // so is "Default", System's name before it.
  for (const char* word : {"Small", "Medium", "Standard", "Bold", "Large", "Large Bold", "Default"}) {
    AppPrefs old(kTwoApps, 3);
    old.set(0, kMemosPrefFont, 3);
    // Such a file has the first line from before the rename to PxOS.
    const std::string f = std::string(kOldSettingsFirstLine) + "\nmemos-font: " + word + "\n";
    CHECK(applyAppPrefsText(f.data(), f.size(), old) && old.get(0, kMemosPrefFont) == 0);
  }
  // Each font of the collection, and System, by name.
  for (int i = 0; i < fonts::kAppFontChoiceCount; ++i) {
    AppPrefs now(kTwoApps, 3);
    now.set(0, kMemosPrefFont, i == 0 ? 1 : 0);
    const std::string f = std::string(kSettingsFirstLine) + "\nmemos-font: " + fonts::kAppFontChoices[i] + "\n";
    CHECK(applyAppPrefsText(f.data(), f.size(), now) && now.get(0, kMemosPrefFont) == static_cast<uint32_t>(i));
  }
  // Block, the fourth font, is choice 4, after the places the first three
  // were stored in: written as its name, and kept in the record.
  {
    CHECK(fonts::kAppFontChoiceCount == 5 && std::string(fonts::kAppFontChoices[4]) == "Block");
    CHECK(fonts::appFont(4, FontFamily::Classic) == FontFamily::Block);
    AppPrefs b(kTwoApps, 3);
    CHECK(b.set(0, kMemosPrefFont, 4));
    CHECK(appPrefsText(b).find("memos-font: Block\n") != std::string::npos);
    std::vector<uint8_t> rec;
    b.encode(0, rec);
    AppPrefs bb(kTwoApps, 3);
    CHECK(bb.decode(0, rec.data(), rec.size()) == AppPrefsLoad::Loaded && bb.get(0, kMemosPrefFont) == 4);
  }
  CHECK(back.get(1, 0) == 0 && back.get(1, 1) == 2);
  CHECK(back.get(2, 0) == 0 && back.get(2, 1) == 0);  // state is not restored
  // A file that names no preference of an app leaves it as it is.
  AppPrefs kept = back;
  const std::string none = std::string(kSettingsFirstLine) + "\nauto-sleep: 2 minutes\n";
  CHECK(applyAppPrefsText(none.data(), none.size(), kept) && kept == back);
  CHECK(!applyAppPrefsText("memos\n", 6, kept));

  // The organizer's own list: Memos' preferences, then Memos' and
  // Preferences' state, then Tasks' preferences and state, then Calc's,
  // Timer's, the launcher's, Fonts' and Sync's state, then the launcher's
  // Display Options. No app's lines can be taken for a device setting's,
  // or the other way round.
  const AppPrefs org = organizerAppPrefs();
  CHECK(org.apps() == 16 && org.find("memos") == 0);
  CHECK(org.find("reader") == 11 && appPrefsKey(org.spec(11)) == "ap-reader");
  CHECK(org.find("reader", AppPrefsKind::Unsaved) == 12 && appPrefsKey(org.spec(12)) == "as-reader");
  CHECK(org.find("launcher") == 10 && appPrefsKey(org.spec(10)) == "ap-launcher");
  CHECK(org.find("sync", AppPrefsKind::Unsaved) == 9 && appPrefsKey(org.spec(9)) == "as-sync");
  CHECK(org.find("fonts", AppPrefsKind::Unsaved) == 8 && appPrefsKey(org.spec(8)) == "as-fonts");
  CHECK(org.find("launcher", AppPrefsKind::Unsaved) == 7 && appPrefsKey(org.spec(7)) == "as-launcher");
  CHECK(org.find("timer", AppPrefsKind::Unsaved) == 6 && appPrefsKey(org.spec(6)) == "as-timer");
  CHECK(org.find("calc", AppPrefsKind::Unsaved) == 5 && appPrefsKey(org.spec(5)) == "as-calc");
  CHECK(org.find("tasks") == 3 && org.find("tasks", AppPrefsKind::Unsaved) == 4);
  CHECK(appPrefsKey(org.spec(3)) == "ap-tasks" && appPrefsKey(org.spec(4)) == "as-tasks");
  CHECK(org.find("memos", AppPrefsKind::Unsaved) == 1 && org.find("prefs", AppPrefsKind::Unsaved) == 2);
  CHECK(org.find("prefs") == -1);
  CHECK(appPrefsKey(org.spec(1)) == "as-memos" && appPrefsKey(org.spec(2)) == "as-prefs");
  const std::string device = settingsText(testDefaults());
  for (int a = 0; a < org.apps(); ++a) {
    CHECK(appPrefsKey(org.spec(a)).size() <= 15);  // NVS keys
    CHECK(device.find(std::string("\n") + org.spec(a).app + "-") == std::string::npos);
  }
  Settings applied = testDefaults();
  const std::string both = device + appPrefsText(p);
  CHECK(applySettingsText(both.data(), both.size(), applied) && applied == testDefaults());
}

// The memos' first lines in list order.
std::string listOrder(const MemoBook& b) {
  std::string out;
  for (int i = 0; i < b.count(); ++i) out += memoTitle(b.at(i).text) + "|";
  return out;
}

void test_memo_sort() {
  TestStore store;
  MemoBook b(&store.memos);
  b.load();
  const std::string made = listOrder(b);
  CHECK(made.rfind("Grocery list|Book ideas|Packing for the trip|Sample memo|Gift ideas|", 0) == 0);
  b.setOrder(MemoSort::Title);
  CHECK(listOrder(b) ==
        "Book ideas|Car service dates|Garden plan|Gift ideas|Grocery list|Meeting notes|Packing for the trip|"
        "Recipes to try|Sample memo|");
  // A memo edited after it was made: Created keeps its place, Title follows
  // its new first line, Last edited puts it first.
  bool stored;
  const uint32_t gift = b.at(3).id;
  CHECK(b.save(gift, "apples to buy\nfrom the market", stored) == 0 && stored);  // lower case sorts as A
  CHECK(listOrder(b).rfind("apples to buy|Book ideas|", 0) == 0);
  b.setOrder(MemoSort::Created);
  CHECK(b.indexOf(gift) == 4 && memoTitle(b.at(4).text) == "apples to buy");
  b.setOrder(MemoSort::LastEdited);
  CHECK(b.indexOf(gift) == 0);
  // Then one made after it, and an older one edited: newest change first.
  const int fresh = b.save(0, "Zebra crossing", stored);
  CHECK(fresh == 0);
  const uint32_t grocery = store.memos.at(0).id;
  CHECK(b.save(grocery, "Grocery list\nMilk", stored) == 0);
  CHECK(listOrder(b).rfind("Grocery list|Zebra crossing|apples to buy|", 0) == 0);
  // The order outlives a restart: it is the store's sequence of changes.
  store::Collection again("memos", &store.files);
  MemoBook b2(&again);
  b2.load();
  b2.setOrder(MemoSort::LastEdited);
  CHECK(listOrder(b2) == listOrder(b));
  // A change made in the collection itself (Import, Restore) reorders too.
  CHECK(store.memos.remove(grocery));
  CHECK(listOrder(b).rfind("Zebra crossing|apples to buy|", 0) == 0);
  b.setOrder(MemoSort::Title);
  CHECK(listOrder(b).rfind("apples to buy|Book ideas|", 0) == 0 && b.count() == 9);
}

// The Memos Preferences dialog, held upright with the keyboard closed:
// bottom-anchored as Set Time is, 328 px tall, its rows at y 480 and 552.
constexpr int kPrefsRowFont = 480, kPrefsRowSort = 552;
// A picker's popup item, the list kept above `bottom` (the area's, or the
// keyboard's rule).
// A popup's item `item` on the screen: the open popup's, as the app laid it
// out, or else where Classic's would be.
int kDialogItem(int rowTop, int sel, int item, int n, int bottom = 720) {
  if (gApp) {
    const Rect r = gApp->popupItemRect(item);
    if (r.h > 0) return gApp->screenPoint(r).y;
  }
  const int top = std::max(4, std::min(rowTop - 21 - 60 * sel, bottom - 8 - (12 + 60 * n)));
  return top + 6 + 60 * item + 30;
}

// Opens Options in Memos (the list or a memo) and its Preferences….
void openMemosPrefs(Rig& r) {
  r.tap(kBarMenu, kBarY);
  r.tap(200, 26);  // Options
  tapMenu(r, 0);
}

void test_memos_preferences() {
  TestStore store;
  MemoRig r(&store);
  r.openMemos();
  // Options: Preferences… (Memos' own) and About.
  r.tap(kBarMenu, kBarY);
  CHECK(r.tap(200, 26) == Refresh::Fast);
  CHECK(logged("ui: menu open title=Options"));
  renderBoth(r.app, r.t, "memos-menu-options");
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(logged("ui: menu item=\"Preferences…\""));
  CHECK(logged("ui: dialog open name=app_prefs app=memos"));
  CHECK(r.at("screen=memos page=1/1 overlay=app_prefs"));
  renderBoth(r.app, r.t, "memos-prefs");
  // Modal: the list under it, the keyboard and the pages do nothing.
  CHECK(r.tap(200, 94) == Refresh::None);
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::None);
  CHECK(r.tap(kBarMenu, kBarY) == Refresh::None);
  // Font: its list opens with Default over the row, each font's name in
  // that font.
  CHECK(tapRow(r, 0) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=popup") && logged("ui: popup open kind=app_pref control=0"));
  renderBoth(r.app, r.t, "memos-prefs-font-popup");
  CHECK(r.tap(300, kDialogItem(kPrefsRowFont, 0, 3, 5)) == Refresh::Fast);  // Compact
  CHECK(r.at("screen=memos page=1/1 overlay=app_prefs") && logged("ui: popup choose=\"Compact\""));
  // Nothing shows until OK: Cancel drops the change.
  CHECK(tapButton(r, 1) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=none") && logged("ui: dialog cancel name=app_prefs app=memos"));
  CHECK(r.app.appPrefs() == organizerAppPrefs() && r.app.takeAppPrefsChanged() == 0);
  // Opened again, it shows what is set, not the choice dropped.
  openMemosPrefs(r);
  CHECK(r.at("screen=memos page=1/1 overlay=app_prefs"));
  // A tap outside a picker's list goes back to the dialog.
  tapRow(r, 1);
  CHECK(r.at("screen=memos page=1/1 overlay=popup"));
  renderBoth(r.app, r.t, "memos-prefs-sort-popup");
  CHECK(r.tap(40, 200) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/1 overlay=app_prefs"));
  // Sort by Title, Font Compact, OK.
  tapRow(r, 1);
  CHECK(r.tap(300, kDialogItem(kPrefsRowSort, 0, 1, 3)) == Refresh::Fast);
  tapRow(r, 0);
  r.tap(300, kDialogItem(kPrefsRowFont, 0, 3, 5));
  renderBoth(r.app, r.t, "memos-prefs-edited");
  logLines.clear();
  CHECK(tapButton(r, 0) != Refresh::None);
  CHECK(logged("ui: app prefs app=memos font=Compact sort-by=Title why=ok"));
  CHECK(logged("ui: dialog ok name=app_prefs app=memos changed=1"));
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(r.app.takeAppPrefsChanged() == 1u && r.app.takeAppPrefsChanged() == 0);
  const int memos = r.app.appPrefs().find("memos");
  CHECK(r.app.appPrefs().get(memos, kMemosPrefFont) == 3 && r.app.appPrefs().get(memos, kMemosPrefSortBy) == 1);
  // The list in Compact, laid out for Compact's line (line_layout.h): by
  // title, Book ideas first. The title row follows it, in Compact's Bold;
  // the device bar stays in the default font.
  renderBoth(r.app, r.t, "memos-compact");
  CHECK(r.tap(200, listRowY(0, FontFamily::Compact) + 14) == Refresh::Fast);
  CHECK(logged("ui: memo open id=00000002 index=1"));
  CHECK(r.at("screen=memo:1/9"));
  renderBoth(r.app, r.t, "memo-compact");
  // OK with nothing changed saves nothing.
  openMemosPrefs(r);
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=app_prefs"));
  CHECK(tapButton(r, 0) != Refresh::None);
  CHECK(logged("ui: dialog ok name=app_prefs app=memos changed=0") && r.app.takeAppPrefsChanged() == 0);
  // The settings file a snapshot takes holds them, after the settings.
  const std::string file = r.app.settingsFileText();
  CHECK(file.find("\nmemos-font: Compact\nmemos-sort-by: Title\n") != std::string::npos);
  CHECK(file.rfind(settingsText(r.app.settings()), 0) == 0);
  // Home closes the dialog and drops what it held.
  openMemosPrefs(r);
  tapRow(r, 0);
  r.tap(300, kDialogItem(kPrefsRowFont, 3, 0, 5));
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.at("screen=launcher") && r.app.appPrefs().get(memos, kMemosPrefFont) == 3);

  // As the firmware sets them at boot: nothing to save.
  Rig b;
  AppPrefs loaded = organizerAppPrefs();
  loaded.set(0, kMemosPrefFont, 0);
  b.app.setAppPrefs(loaded);
  CHECK(b.app.appPrefs() == loaded && b.app.takeAppPrefsChanged() == 0);
}

// The launcher's Options > Display Options…: its own preferences, as
// Palm's launcher had, in the dialog every app's preferences use. Spacing,
// which was Preferences > Text's, puts a pixel between the labels'
// letters. The labels are always Compact (owner, 2026-12-04); the Font the
// dialog had until then is retired: kept in the record, never shown,
// never read.
void test_launcher_display_options() {
  Rig r;
  const int lp = r.app.appPrefs().find("launcher");
  CHECK(lp >= 0 && r.app.appPrefs().get(lp, kLauncherPrefSpacing) == 0);
  Screen plainScreen;
  Surface plain = plainScreen.surface(RenderMode::Mono);
  r.app.draw(plain, r.t);
  r.tap(kBarMenu, kBarY);
  CHECK(r.tap(150, 26) == Refresh::Fast);  // Options
  renderBoth(r.app, r.t, "launcher-menu-options");
  CHECK(tapMenu(r, 1) == Refresh::Fast);  // Display Options…
  CHECK(logged("ui: menu item=\"Display Options…\""));
  CHECK(logged("ui: dialog open name=app_prefs app=launcher"));
  CHECK(r.at("screen=launcher page=1/1 overlay=app_prefs"));
  renderBoth(r.app, r.t, "launcher-display-options");
  // One row, Spacing, where a one-row dialog has it: Wide, the next item
  // down.
  CHECK(tapRow(r, 0) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=app_pref control=1"));
  CHECK(r.tap(300, kDialogItem(kPrefsRowSort, 0, 1, 2)) == Refresh::Fast);
  CHECK(logged("ui: popup choose=\"Wide\""));
  CHECK(tapButton(r, 0) != Refresh::None);
  CHECK(logged("ui: app prefs app=launcher spacing=Wide why=ok"));
  CHECK(r.app.takeAppPrefsChanged() == 1u << lp);
  renderBoth(r.app, r.t, "launcher-wide");
  // In settings.txt as the launcher's line, with no Font; none among the
  // settings.
  const std::string file = r.app.settingsFileText();
  CHECK(file.find("\nlauncher-spacing: Wide\n") != std::string::npos);
  CHECK(file.find("launcher-font") == std::string::npos);
  CHECK(settingsText(r.app.settings()).find("spacing") == std::string::npos);
  // A settings.txt naming a Font changes nothing.
  {
    AppPrefs q = r.app.appPrefs();
    const std::string f = std::string(kSettingsFirstLine) + "\nlauncher-font: Classic\n";
    CHECK(applyAppPrefsText(f.data(), f.size(), q) && q == r.app.appPrefs());
  }
  // Back to Normal: as it began.
  AppPrefs p = r.app.appPrefs();
  p.set(lp, kLauncherPrefSpacing, 0);
  r.app.setAppPrefs(p);
  Screen backScreen;
  Surface back = backScreen.surface(RenderMode::Mono);
  r.app.draw(back, r.t);
  CHECK(plainScreen.px == backScreen.px);
  // A record saved with another Font, System or Classic, draws the same:
  // the labels are Compact, the rest in the default font.
  for (uint32_t font : {fonts::kAppFontSystem, static_cast<uint32_t>(FontFamily::Classic) + 1}) {
    p.set(lp, kLauncherPrefFont, font);
    r.app.setAppPrefs(p);
    Screen keptScreen;
    Surface kept = keptScreen.surface(RenderMode::Mono);
    r.app.draw(kept, r.t);
    CHECK(keptScreen.px == plainScreen.px);
  }

  // An older settings record with Wide spacing (Preferences > Text's until
  // 2026-12-01): the launcher's Spacing is Wide from the start, the
  // record's byte Normal and to be saved, and the launcher's preferences
  // saved when the firmware sets those it loaded.
  Settings old = testDefaults();
  old.labels.spacing = LabelSpacing::Wide;
  Rig o(old);
  const int olp = o.app.appPrefs().find("launcher");
  CHECK(o.app.appPrefs().get(olp, kLauncherPrefSpacing) == 1);
  CHECK(o.app.settings().labels == LabelStyle::defaults() && o.app.takeSettingsChanged());
  AppPrefs stored = organizerAppPrefs();
  stored.set(stored.find("launcher"), kLauncherPrefFont, 3);
  o.app.setAppPrefs(stored);
  CHECK(o.app.appPrefs().get(olp, kLauncherPrefSpacing) == 1 && o.app.appPrefs().get(olp, kLauncherPrefFont) == 3);
  CHECK(o.app.takeAppPrefsChanged() == 1u << olp);
  // Once moved, a later set of preferences is taken as it is.
  o.app.setAppPrefs(organizerAppPrefs());
  CHECK(o.app.appPrefs() == organizerAppPrefs() && o.app.takeAppPrefsChanged() == 0);
  // A record of today's, Normal, moves nothing.
  Rig n;
  CHECK(!n.app.takeSettingsChanged() && n.app.appPrefs() == organizerAppPrefs());
}

// The Options menus of the launcher, Memos and an app with no preferences
// of its own.
void test_options_menus() {
  // The launcher's Options > Preferences opens the Preferences app.
  Rig l;
  l.tap(kBarMenu, kBarY);
  l.tap(150, 26);
  CHECK(tapMenu(l, 0) == Refresh::Fast);
  CHECK(l.at("screen=prefs:index"));
  // A memo's Options has Preferences… too, over the memo.
  Rig m;
  m.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  m.after();
  m.tap(200, 94);
  openMemosPrefs(m);
  CHECK(m.at("screen=memo:1/9 page=1/1 overlay=app_prefs kb=off"));
  renderBoth(m.app, m.t, "memo-prefs");
  CHECK(tapButton(m, 1) == Refresh::Fast);
  // Timer has no preferences of its own: its Options holds About only.
  Rig p;
  p.tap(kAppX(AppId::Timer), kAppY(AppId::Timer));  // Timer
  p.after();
  CHECK(p.at("screen=timer"));
  p.tap(kBarMenu, kBarY);
  CHECK(logged("ui: menu open title=Options"));
  renderBoth(p.app, p.t, "app-menu-options");
  CHECK(tapMenu(p, 0) == Refresh::Fast);
  CHECK(logged("ui: menu item=\"About\"") && !logged("ui: menu item=\"Preferences"));
  CHECK(p.at("screen=timer page=1/1 overlay=alert"));
  // The second row, where Preferences was, is past the dropdown: a tap
  // there closes the menu.
  p.tap(110, 660);
  p.tap(kBarMenu, kBarY);
  CHECK(tapMenu(p, 1) == Refresh::Fast);
  CHECK(p.at("screen=timer page=1/1 overlay=none"));
}

// The lines a memo wraps to at a width, in its font.
int wrappedLines(const Font& f, const std::string& text, int width) {
  std::vector<TextLine> lines;
  wrapText(f, text, width, lines);
  return static_cast<int>(lines.size());
}

// Sets Memos' Font as the dialog's OK does: Default (0) or a font of the
// collection (fonts::kAppFontChoices).
void setMemoFont(Rig& r, uint32_t choice) {
  AppPrefs p = r.app.appPrefs();
  p.set(p.find("memos"), kMemosPrefFont, choice);
  r.app.setAppPrefs(p);
}

// The same memo in each font, side by side, as the device shows it: whole
// screens with each as the default font (ui-mono-memo-families.png), and
// with Classic the default and each as Memos' own, the title and device
// bars staying in Classic (ui-mono-memo-families-own.png). Written once,
// in the run in Classic.
void render_memo_families() {
  if (outDir.empty() || testFamily != FontFamily::Classic) return;
  constexpr int kGap = 16;
  const int w = kFontFamilyCount * kScreenW + (kFontFamilyCount - 1) * kGap;
  Sheet whole(w, kScreenH), own(w, kScreenH);
  whole.fill(0, 0, w, kScreenH, kLight);
  own.fill(0, 0, w, kScreenH, kLight);
  for (int k = 0; k < kFontFamilyCount; ++k) {
    for (bool asOwn : {false, true}) {
      Settings set = testDefaults();
      set.fontFamily = asOwn ? FontFamily::Classic : static_cast<FontFamily>(k);
      TestStore store;
      MemoRig r(set, &store, nullptr);
      CHECK(fonts::familyInUse() == set.fontFamily);
      setMemoFont(r, asOwn ? static_cast<uint32_t>(k + 1) : fonts::kAppFontSystem);
      r.openMemos();
      r.tap(200, listRowY(2, static_cast<FontFamily>(k)));
      CHECK(r.at("screen=memo:3/9"));
      Screen sc;
      Surface sf = sc.surface(RenderMode::Mono);
      r.app.draw(sf, r.t);
      (asOwn ? own : whole).blit(sf, 0, 0, kScreenW, kScreenH, k * (kScreenW + kGap), 0);
    }
  }
  fonts::useFamily(testFamily);
  CHECK(whole.writeTo("memo-families", RenderMode::Mono));
  CHECK(own.writeTo("memo-families-own", RenderMode::Mono));
}

void test_memo_fonts() {
  // Memos' Font: Default, then each font of the collection. Each lays out
  // for its line (line_layout.h): at Classic's, 52 px lines, 11 a page
  // upright, 6 turned or above the keyboard, 9 list rows of 62 px, 56 px
  // bands; at Compact's, 35 px lines, 17 a page upright, 10 turned, 9 above
  // the keyboard, 44 px rows and 40 px bands.
  struct Choice {
    uint32_t font;
    const char* name;
  };
  const Choice kChoices[] = {{0, "default"}, {1, "classic"}, {2, "thin"}, {3, "compact"}};
  // The fonts: glyphs in code order (findGlyph searches), the list's
  // numbers whole in each bold, and every printable ASCII character in
  // each reading font.
  for (int k = 0; k < kFontFamilyCount; ++k) {
    const fonts::Family& fam = fonts::family(static_cast<FontFamily>(k));
    for (const Font* f : {fam.standard, fam.bold})
      for (int i = 1; i < f->count; ++i) CHECK(f->glyphs[i - 1].codepoint < f->glyphs[i].codepoint);
    for (const char c : std::string(".0123456789")) CHECK(findGlyph(*fam.bold, static_cast<unsigned char>(c)));
    for (int c = 32; c < 127; ++c) CHECK(findGlyph(*fam.standard, c));
  }
  const std::string packing = seedMemoText(2);
  for (const Choice& z : kChoices) {
    const std::string tag = z.name;
    const FontFamily fam = fonts::appFont(z.font, testFamily);
    const Font& text = *fonts::family(fam).standard;
    const MemoSizes m = memoSizes(fam);
    const int kPitch = m.pitch, kBandH = m.bandH;
    // The text ends above the lower-left buttons, which are as tall as the
    // font's line makes a button.
    const LineLayout L = fonts::lineLayout(fam);
    const int above = 8 + L.buttonH() + 8 + 2, aboveKeyboard = 8 + L.buttonKeyboardH() + 8 + 2;
    const int kRows = (720 - above - m.textTop) / kPitch, kTurnedRows = (480 - above - m.textTop) / kPitch;
    const int kEditRows = (456 - aboveKeyboard - m.textTop) / kPitch;
    CHECK(fam == FontFamily::Compact ? kRows == 17 && kTurnedRows == 10 && kEditRows == 9 && kBandH == 40
                                     : kRows == 11 && kTurnedRows == 6 && kEditRows == 6 && kBandH == 56);
    // Upright: the list, and the long memo paged by its lines.
    {
      TestStore store;
      MemoRig r(&store);
      setMemoFont(r, z.font);
      r.openMemos();
      CHECK(r.at("screen=memos page=1/1"));
      renderBoth(r.app, r.t, ("memos-font-" + tag).c_str());
      CHECK(r.tap(200, listRowY(2, fam)) == Refresh::Fast);
      CHECK(r.at("screen=memo:3/9"));
      const int lines = wrappedLines(text, packing, 480 - 44);
      const int pages = lines <= kRows ? 1 : 1 + (lines - kRows + kRows - 2) / (kRows - 1);
      char want[48];
      std::snprintf(want, sizeof(want), "screen=memo:3/9 page=1/%d", pages);
      CHECK(r.at(want));
      renderBoth(r.app, r.t, ("memo-font-" + tag).c_str());
      // Details… in Memos' font, laid out for its line, and Cancel.
      CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
      CHECK(r.where().find("overlay=memo_details") != std::string::npos);
      renderBoth(r.app, r.t, ("memo-details-font-" + tag).c_str());
      CHECK(tapButton(r, 1) != Refresh::None);
      CHECK(r.where().find("overlay=none") != std::string::npos);
      // The keyboard at the end: the cursor's line in view, the band on
      // multiples of 8 holding it, and every keypress's line draw equal to
      // a whole draw (MemoRig::show), through a wrap.
      CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
      const Rect band = r.app.cursorLineBand();
      CHECK(band.h == kBandH && band.y % 8 == 0);
      CHECK(band.y >= m.lineTop - 8 && band.y + band.h <= m.lineTop + kEditRows * kPitch);
      // "Sun cream" grows into a word too wide for its line: it wraps.
      Refresh seen = Refresh::None;
      for (int i = 0; i < 30; ++i) seen = moreRefresh(seen, r.press(keyOf('m')));
      CHECK(seen == Refresh::Fast);  // a wrap redraws the screen
      // A key that does not wrap is a line refresh (a "z" that lands just
      // past the line's end wraps the word again; the next does not).
      Refresh key = r.press(keyOf('z'));
      if (key == Refresh::Fast) key = r.press(keyOf('z'));
      CHECK(key == Refresh::CursorLine);
      r.show();
      renderBoth(r.app, r.t, ("memo-font-" + tag + "-keyboard").c_str());
      // A tap on the text puts the cursor on that row.
      logLines.clear();
      CHECK(r.tap(17, m.textTop + kPitch / 2) != Refresh::None);
      CHECK(r.app.cursorLineBand().y == (m.lineTop - 4) / 8 * 8);
    }
    // Turned right edge up: the memo, then the strip beside it.
    {
      TestStore store;
      MemoRig r(heldAs(Orientation::RightEdgeUp), &store, nullptr);
      setMemoFont(r, z.font);
      tapSeen(r, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));
      r.after();
      renderBoth(r.app, r.t, ("turned-memos-font-" + tag).c_str());
      CHECK(tapSeen(r, 200, listRowY(2, fam)) == Refresh::Fast);
      CHECK(r.at("screen=memo:3/9"));
      const int lines = wrappedLines(text, packing, 720 - 44);
      const int pages = lines <= kTurnedRows ? 1 : 1 + (lines - kTurnedRows + kTurnedRows - 2) / (kTurnedRows - 1);
      char want[48];
      std::snprintf(want, sizeof(want), "screen=memo:3/9 page=1/%d", pages);
      CHECK(r.at(want));
      renderBoth(r.app, r.t, ("turned-memo-font-" + tag).c_str());
      CHECK(tapSeen(r, 760, 336) == Refresh::Fast);  // the Keyboard
      r.show();
      Refresh seen = Refresh::None;
      for (int i = 0; i < 30; ++i) {
        seen = moreRefresh(seen, tapSeen(r, 472 + 31, 4 * 48 + 24));  // m
        r.show();
      }
      CHECK(seen == Refresh::Fast);
      CHECK(tapSeen(r, 472 + 31, 72) == Refresh::CursorLine);  // a
      r.show();
      const Rect band = r.app.cursorLineBand();
      CHECK(band.h == kBandH && band.y + band.h <= m.lineTop + kTurnedRows * kPitch);
      renderBoth(r.app, r.t, ("turned-memo-font-" + tag + "-strip").c_str());
    }
  }

  // A change of font with a memo open re-lays it out and keeps the
  // cursor's line in view: the end of the long memo, typed at.
  TestStore store;
  MemoRig r(&store);
  r.openMemos();
  r.tap(200, listRowY(2));  // the long memo
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);  // the cursor at its end
  for (uint32_t f : {3u, 2u, 1u, 0u}) {  // Compact, Thin, Classic, Default
    openMemosPrefs(r);
    CHECK(r.at("screen=memo:3/9 page=1/1 overlay=app_prefs kb=letters"));
    tapRow(r, 0);  // Font, in the dialog above the keyboard
    const int sel = static_cast<int>(r.app.appPrefs().get(0, kMemosPrefFont));
    CHECK(r.tap(300, kDialogItem(216, sel, static_cast<int>(f), 5, 456)) == Refresh::Fast);
    if (f == 3) renderBoth(r.app, r.t, "memo-prefs-keyboard");
    CHECK(r.tap(110, 396) != Refresh::None);  // OK
    CHECK(r.at("screen=memo:3/9 page=1/1 overlay=none kb=letters"));
    // Typing at the cursor redraws only its line: it is on screen.
    r.show();
    CHECK(r.press(keyOf('x')) == Refresh::CursorLine);
    r.show();
    CHECK(r.press(kDel) == Refresh::CursorLine);
  }
}

// The list in each order, and a memo edited after it was made.
void test_memo_list_orders() {
  TestStore store;
  MemoRig r(&store);
  r.openMemos();
  // Edit Gift ideas (the fifth) after the others were made.
  r.tap(200, listRowY(4));
  r.tap(kBarKeyboard, kBarY);
  r.type("s");
  r.tap(80, 400 + 26);  // Done
  CHECK(logged("ui: memo saved id=00000005"));
  const char* kNames[] = {"created", "title", "last-edited"};
  const char* kFirst[] = {"00000001", "00000002", "00000005"};
  for (int sort = 0; sort < kMemoSortCount; ++sort) {
    AppPrefs p = r.app.appPrefs();
    p.set(0, kMemosPrefSortBy, static_cast<uint32_t>(sort));
    r.app.setAppPrefs(p);
    CHECK(r.at("screen=memos page=1/1"));
    renderBoth(r.app, r.t, (std::string("memos-sort-") + kNames[sort]).c_str());
    logLines.clear();
    r.tap(200, 64 + 30);
    CHECK(logged((std::string("ui: memo open id=") + kFirst[sort] + " index=1").c_str()));
    r.tap(80, 676);  // Done
  }
  // Last edited: a new memo is the first, and Done comes back to it there.
  r.tap(81, 676);  // New
  CHECK(r.at("screen=memo:1/10"));
  r.type("new");
  r.tap(80, 400 + 26);
  CHECK(r.at(memosAt(0, 10).c_str()));
  logLines.clear();
  r.tap(200, 64 + 30);
  CHECK(logged("ui: memo open id=0000000a index=1"));
}

// Memos' preferences in a snapshot, and back with Restore's settings.
void test_app_prefs_restore() {
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(&store, &st);
  settingsApp = &r.app;
  AppPrefs chosen = organizerAppPrefs();
  chosen.set(0, kMemosPrefFont, 2);  // Thin
  chosen.set(0, kMemosPrefSortBy, static_cast<uint32_t>(MemoSort::LastEdited));
  r.app.setAppPrefs(chosen);
  st.boot();  // snapshot 1
  bool found = false;
  for (const auto& f : st.fake.files) {
    if (f.first.size() < 12 || f.first.compare(f.first.size() - 12, 12, "settings.txt") != 0) continue;
    const std::string text(f.second.begin(), f.second.end());
    found = text.find("\nmemos-font: Thin\nmemos-sort-by: Last edited\n") != std::string::npos;
  }
  CHECK(found);
  // Back to the defaults; the snapshot taken first at Restore holds them.
  r.app.setAppPrefs(organizerAppPrefs());
  openStoragePanel(r);
  r.tap(kScrollDownX, kScrollDownY);
  tapCtl(r, 3);
  r.pump(st);
  CHECK(r.at("screen=restore"));
  // Snapshot 1, with its settings: the only one so far.
  CHECK(r.tap(200, 64 + 31) == Refresh::Fast);
  CHECK(logged("ui: alert open title=\"Restore\" number=1"));
  tapRow(r, 0);  // the settings checkbox
  logLines.clear();
  tapButton(r, 0);
  CHECK(r.pump(st) == Refresh::Fast);
  CHECK(logged("ui: restore settings changed=0 app_prefs_changed=1"));
  CHECK(logged("ui: app prefs app=memos font=Thin sort-by=\"Last edited\" why=restore"));
  CHECK(r.app.appPrefs() == chosen && r.app.takeAppPrefsChanged() == 1u);
  // Without the checkbox, they stay.
  r.app.setAppPrefs(organizerAppPrefs());
  r.tap(110, 660);
  tapCtl(r, 3);
  r.pump(st);
  logLines.clear();
  r.tap(200, listRowY(1));  // snapshot 1
  CHECK(logged("ui: alert open title=\"Restore\" number=1"));
  r.tap(107, 572);
  r.pump(st);
  CHECK(r.app.appPrefs() == organizerAppPrefs());
  settingsApp = nullptr;
}

// The dialog turned, and with the keyboard strip beside it.
void test_memos_preferences_turned() {
  // Turning with a picker's list open closes the list and keeps the
  // dialog, centered again, with its choice.
  Settings rot = testDefaults();
  rot.buttons[static_cast<int>(Control::BarSlot3)] = ButtonAction::Rotation;
  Rig t(rot);
  t.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  t.after();
  openMemosPrefs(t);
  tapRow(t, 0);
  t.tap(300, kDialogItem(kPrefsRowFont, 0, 1, 5));  // Classic, in the dialog's copy
  tapRow(t, 1);
  CHECK(t.at("screen=memos page=1/1 overlay=popup"));
  CHECK(t.tap(kBarTime, kBarY) == Refresh::Full);  // slot 3: Rotation
  CHECK(t.at("screen=memos page=1/2 overlay=app_prefs held=right_edge_up"));
  CHECK(tapButton(t, 0) != Refresh::None);  // OK, centered turned
  CHECK(t.app.appPrefs().get(0, kMemosPrefFont) == 1u);  // Classic

  Rig r(heldAs(Orientation::RightEdgeUp));
  tapSeen(r, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));  // Memos
  r.after();
  tapSeen(r, 760, 432);  // slot 1, Menu, at the bottom turned
  CHECK(r.at("screen=memos page=1/2 overlay=menu"));
  tapSeen(r, 200, 26);
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/2 overlay=app_prefs held=right_edge_up"));
  renderBoth(r.app, r.t, "turned-memos-prefs");
  // Centered in 720 x 480: x 128, y 76; rows at 172 and 244.
  CHECK(tapSeen(r, 128 + 260, 172 + 14) == Refresh::Fast);
  renderBoth(r.app, r.t, "turned-memos-prefs-font-popup");
  CHECK(tapSeen(r, 128 + 300, kDialogItem(172, 0, 1, 5, 480)) == Refresh::Fast);  // Classic
  // Modal: Down in the bar does nothing; Home closes it.
  CHECK(tapSeen(r, 760, 48) == Refresh::None);
  r.app.key(Key::BottomButton, r.t += 1000);
  CHECK(r.at("screen=launcher"));
  tapSeen(r, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));
  r.after();
  tapSeen(r, 760, 336);  // the Keyboard: the strip
  tapSeen(r, 760, 432);
  tapSeen(r, 200, 26);
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(r.at("screen=memos page=1/2 overlay=app_prefs kb=abc held=right_edge_up"));
  renderBoth(r.app, r.t, "strip-memos-prefs");
  // Beside the strip, the dialog is centered in the 468 px left: x 2.
  CHECK(tapButton(r, 0) != Refresh::None);  // OK
  CHECK(r.at("screen=memos page=1/2 overlay=none kb=abc"));
}

// Preferences' index with 18 names in four sections, as the design filled
// it to show 15 to 20 fit (page "Prefs index", rows R2-1 and R2-2), in no
// particular order, and a section with no panels, which is not shown. Each
// name opens one of the six panels there are.
const char* const kLongSections[] = {"Device", "Personal", "Unused", "Connection", "Apps"};
const PrefsEntry kLongEntries[] = {
    {"Storage", 0, 3}, {"Date & Time", 0, 0}, {"General", 0, 0}, {"Power", 0, 5},   {"Light", 0, 5},
    {"Text", 1, 2},    {"Owner", 1, 4},       {"Buttons", 1, 1}, {"Formats", 1, 2}, {"Keyboard", 1, 4},
    {"Wi-Fi", 3, 3},   {"Bluetooth", 3, 3},   {"Sync", 3, 3},    {"Reader", 4, 1},  {"Memos", 4, 1},
    {"Launcher", 4, 2}, {"Clock", 4, 0},      {"Calendar", 4, 0},
};
const PrefsCatalog kLongCatalog = {kLongSections, 5, kLongEntries, 18};
// The panels' names in describe(), by number.
const char* const kPrefsPanelNamesForTest[] = {"general", "buttons", "text", "storage", "keyboard", "light"};

// The names on each line of a layout, "|" between lines and "#" before a
// heading: "#Device|General Light|...".
std::string indexLines(const PrefsCatalog& c, const PrefsIndexLayout& l) {
  std::string out;
  for (const IndexLine& line : l.lines) {
    if (!out.empty()) out += "|";
    if (line.heading) {
      out += std::string("#") + c.sections[line.section];
      continue;
    }
    for (int k = 0; k < line.count; ++k) {
      if (k) out += " ";
      out += c.entries[l.order[static_cast<size_t>(line.first + k)]].name;
    }
  }
  return out;
}

// The black pixels in a rectangle of what `app` draws.
int blackIn(const App& app, uint32_t t, const Rect& r) {
  Screen sc;
  Surface f = sc.surface(RenderMode::Mono);
  app.draw(f, t);
  int n = 0;
  for (int y = r.y; y < r.bottom(); ++y)
    for (int x = r.x; x < r.right(); ++x) n += f.at(x, y) < 0x80;
  return n;
}

void test_prefs_index() {
  using O = Orientation;
  const PrefsCatalog& c = organizerPrefsCatalog();
  // Upright: two sections, names alphabetical in each, two to a line,
  // where the design puts them: a heading's text at y 64 and its rule at
  // 75, names at x 24 and 256; 56 px a line of names in every font (the
  // design's 40, made bigger to tap; kIndexNamesMinH), 32 px a heading.
  {
    const PrefsIndexLayout l = layoutPrefsIndex(c, 480, 2, 56, 720);
    CHECK(indexLines(c, l) == "#Device|Display General|Light Storage|Wi-Fi|#Personal|Buttons Keyboard|Text");
    CHECK(l.pages() == 1 && l.pitch == 232 && l.nameLeft == 24 && l.headingLeft == 16 && l.ruleRight == 464);
    CHECK(l.lineTop(0) == 59 && l.lineTop(1) == 91 && l.lineTop(2) == 147 && l.lineTop(3) == 203 &&
          l.lineTop(4) == 259 && l.lineTop(5) == 291 && l.lineTop(6) == 347);
    // Each name's target is its whole cell, the outer columns reaching the
    // area's edges.
    const Rect general = l.nameRect(1, 1), display = l.nameRect(1, 0);
    CHECK(general.x == 248 && general.y == 91 && general.w == 232 && general.h == 56);
    CHECK(display.x == 0 && display.w == 248 && display.h == 56);
    CHECK(l.entryAt(0, 0, 91) == 7 && l.entryAt(0, 479, 146) == 0 && l.entryAt(0, 479, 147) == 3);
    CHECK(l.entryAt(0, 100, 100) == 7 && l.entryAt(0, 300, 100) == 0 && l.entryAt(0, 300, 150) == 3);
    CHECK(l.entryAt(0, 300, 230) == -1);  // beside Wi-Fi, alone on its line
    CHECK(l.entryAt(0, 100, 270) == -1);  // the Personal heading
    CHECK(l.entryAt(0, 100, 70) == -1);  // a heading takes no tap
  }
  // Turned, three to a line, the same sections; beside the keyboard strip
  // (468 px) the columns close up to 152 px and every name keeps its line.
  {
    const PrefsIndexLayout l = layoutPrefsIndex(c, 720, 3, 56, 480);
    CHECK(indexLines(c, l) == "#Device|Display General Light|Storage Wi-Fi|#Personal|Buttons Keyboard Text");
    CHECK(l.pitch == 232 && l.ruleRight == 704 && l.lineTop(3) == 203);
    const PrefsIndexLayout k = layoutPrefsIndex(c, 468, 3, 56, 480);
    CHECK(indexLines(c, k) == indexLines(c, l));
    CHECK(k.pitch == 152 && k.nameLeft == 12 && k.headingLeft == 12 && k.ruleRight == 452);
  }
  // The panel picker lists them in the index's order.
  {
    const std::vector<int> order = prefsIndexOrder(c);
    const char* const want[] = {"Display", "General", "Light", "Storage", "Wi-Fi", "Buttons", "Keyboard", "Text"};
    CHECK(order.size() == 8);
    for (size_t i = 0; i < order.size() && i < 8; ++i) CHECK(std::strcmp(c.entries[order[i]].name, want[i]) == 0);
  }
  // 18 names: two pages upright, the second from Launcher and Memos;
  // above the keyboard (396 px) three, each page stopping at its last whole
  // line; its rules and its last column's targets ending clear of the
  // scroll bar.
  {
    const std::string all =
        "#Device|Date & Time General|Light Power|Storage|#Personal|Buttons Formats|Keyboard Owner|Text|"
        "#Connection|Bluetooth Sync|Wi-Fi|#Apps|Calendar Clock|Launcher Memos|Reader";
    const PrefsIndexLayout l = layoutPrefsIndex(kLongCatalog, 480, 2, 56, 720);
    CHECK(indexLines(kLongCatalog, l) == all);
    CHECK(l.pages() == 2 && l.pageStarts[1] == 13 && l.ruleRight == 448);
    const PrefsIndexLayout k = layoutPrefsIndex(kLongCatalog, 480, 2, 56, 452);
    CHECK(k.pages() == 3 && k.ruleRight == 448 && k.cellsRight == 452);
    CHECK(k.pageStarts[1] == 7 && k.pageStarts[2] == 14);
    CHECK(k.lineTop(6) + k.namesH() <= 452 && k.lineTop(7) == 59);
    CHECK(k.pageOfLine(6) == 0 && k.pageOfLine(7) == 1 && k.pageOfLine(14) == 2);
    // Turned, the 424 px hold the lines to Sync and Wi-Fi; the rest make
    // page 2; beside the strip the same.
    const PrefsIndexLayout t = layoutPrefsIndex(kLongCatalog, 720, 3, 56, 480);
    CHECK(t.pages() == 2 && t.lines.size() == 11 && t.pageStarts[1] == 8);
    CHECK(t.lineTop(7) + t.namesH() <= 480);
    const PrefsIndexLayout s = layoutPrefsIndex(kLongCatalog, 468, 3, 56, 480);
    CHECK(s.pages() == 2 && indexLines(kLongCatalog, s) == indexLines(kLongCatalog, t));
    // The organizer's panels' names fit the narrowest column, 12 px clear
    // of the next, with no ellipsis. (Of the longer list, Date & Time and
    // Bluetooth are cut there: Standard is wider than the Inter they were
    // sized for.)
    const PrefsCatalog& org = organizerPrefsCatalog();
    for (int i = 0; i < org.count; ++i) CHECK(Surface::textWidth(fonts::kStandard, org.entries[i].name) <= s.pitch - 12);
  }

  // The App: Preferences opens on its index, with no picker and no Done.
  Rig r;
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  CHECK(r.after() == Refresh::Fast);
  CHECK(r.at("screen=prefs:index page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "prefs-index");
  const Rect titleRight = {300, 4, 170, lay().titleBandH() - 6};
  CHECK(blackIn(r.app, r.t, titleRight) == 0);
  CHECK(r.tap(81, 676) == Refresh::None);  // where a panel's Done is
  CHECK(r.tap(420, 26) == Refresh::None);  // where the picker was
  // Each name opens its panel, with "Preferences" kept in the tab and the
  // panel's name at the right of the title row, a picker of panels; Done
  // goes back.
  for (int i = 0; i < c.count; ++i) {
    CHECK(r.panel(c.entries[i].name) == Refresh::Fast);
    char want[32];
    std::snprintf(want, sizeof(want), "screen=prefs:%s ", c.entries[i].name);
    for (char* p = want; *p; ++p) *p = static_cast<char>(std::tolower(*p));
    // "Wi-Fi" logs as "wifi".
    for (char* p = want; *p; ++p)
      if (*p == '-') std::memmove(p, p + 1, std::strlen(p));
    CHECK(r.at(want));
    CHECK(blackIn(r.app, r.t, titleRight) > 0);
    CHECK(r.tap(420, 26) == Refresh::Fast);  // the name opens the panels' list
    CHECK(r.where().find(" overlay=popup") != std::string::npos);
    CHECK(r.tap(4, 400) != Refresh::None);  // a tap outside it closes it
    CHECK(r.at(want));
    CHECK(r.where().find(" overlay=none") != std::string::npos);
    CHECK(r.tap(81, 676) == Refresh::Fast);  // Done
    CHECK(r.at("screen=prefs:index page=1/1 overlay=none"));
  }
  CHECK(logged("ui: prefs panel=light from=index"));
  CHECK(logged("ui: prefs done panel=light"));
  // The title tab is the same on the index and a panel.
  r.panel("General");
  renderBoth(r.app, r.t, "prefs-general");
  {
    Rig q;
    q.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    q.after();
    const Rect tab = {0, 0, 240, 56};
    Screen a, b;
    Surface fa = a.surface(RenderMode::Mono), fb = b.surface(RenderMode::Mono);
    q.app.draw(fa, r.t);
    r.app.draw(fb, r.t);
    bool same = true;
    for (int y = tab.y; y < tab.bottom(); ++y)
      for (int x = tab.x; x < tab.right(); ++x) same = same && fa.at(x, y) == fb.at(x, y);
    CHECK(same);
  }
  // The Menu slot and the title open Options, with About alone, on a panel
  // and on the index.
  for (const bool index : {false, true}) {
    if (index) CHECK(r.tap(81, 676) == Refresh::Fast);
    const std::string where = r.where();
    for (const Point at : {Point{kBarMenu, kBarY}, Point{60, 26}}) {
      logLines.clear();
      CHECK(r.tap(at.x, at.y) == Refresh::Fast);
      CHECK(logged("ui: menu open title=Options"));
      CHECK(tapMenu(r, 0) != Refresh::None);
      CHECK(logged("ui: menu item=\"About\"") && logged("ui: alert open title=\"About\""));
      tapButton(r, 0);
      CHECK(r.where() == where);
    }
    // Past About, a tap closes it.
    r.tap(kBarMenu, kBarY);
    CHECK(tapMenu(r, 1) != Refresh::None);
    CHECK(r.where() == where);
  }

  // The keyboard over the index: the seven fit above it, and nothing moves.
  {
    const Rect list = {0, 56, 480, 452 - 56};
    const int closed = blackIn(r.app, r.t, list);
    Screen a;
    Surface fa = a.surface(RenderMode::Mono);
    r.app.draw(fa, r.t);
    CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
    CHECK(r.at("screen=prefs:index page=1/1 overlay=none kb=letters"));
    Screen b;
    Surface fb = b.surface(RenderMode::Mono);
    r.app.draw(fb, r.t);
    bool same = true;
    for (int y = 0; y < 452; ++y)
      for (int x = 0; x < 480; ++x) same = same && fa.at(x, y) == fb.at(x, y);
    CHECK(same && closed > 0);
    // A name opens its panel above the keyboard, Done above the keyboard.
    CHECK(r.panel("Keyboard") == Refresh::Fast);
    CHECK(r.at("screen=prefs:keyboard page=1/1 overlay=none kb=letters"));
    renderBoth(r.app, r.t, "prefs-keyboard-panel-keyboard");
    CHECK(r.tap(81, 396 + 26) == Refresh::Fast);  // Done, 56 px above the rule
    CHECK(r.at("screen=prefs:index"));
    r.tap(kBarKeyboard, kBarY);
  }

  // The sleep record keeps the index, and the panel last open.
  {
    ResumeState rs = r.app.resumeState(r.t);
    CHECK(rs.screen == 3 && rs.prefsIndex && rs.prefsPanel == 4);  // Keyboard, last open
    Rig n;
    n.app.restore(rs, n.t, rs.clockMs);
    CHECK(n.at("screen=prefs:index page=1/1"));
    rs.prefsIndex = false;  // a record from before the index
    Rig o;
    o.app.restore(rs, o.t, rs.clockMs);
    CHECK(o.at("screen=prefs:keyboard"));
    // Leaving the panel for the launcher records no index.
    o.key(Key::BottomButton);
    CHECK(!o.app.resumeState(o.t).prefsIndex);
  }

  // 18 names: their pages at full height and above the keyboard.
  {
    Rig l;
    l.app.setPrefsCatalog(kLongCatalog);
    l.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    l.after();
    const PrefsIndexLayout full = layoutPrefsIndex(kLongCatalog, 480, 2, lay().titleH(), 720, lay());
    const PrefsIndexLayout k = layoutPrefsIndex(kLongCatalog, 480, 2, lay().titleH(), 452, lay());
    const std::string fullPages = std::to_string(full.pages()), kbPages = std::to_string(k.pages());
    CHECK(l.at(("screen=prefs:index page=1/" + fullPages).c_str()));
    renderBoth(l.app, l.t, "prefs-index-18");
    // Every name opens its entry's panel, under that panel's name, from
    // the index's page that shows it.
    for (const PrefsEntry& e : kLongEntries) {
      const Point p = indexName(e.name, 480, 2, 720, kLongCatalog);
      for (int i = 0; i < static_cast<int>(full.lines.size()); ++i)
        for (int n = 0; n < full.lines[static_cast<size_t>(i)].count; ++n)
          if (std::strcmp(kLongCatalog.entries[full.order[static_cast<size_t>(full.lines[static_cast<size_t>(i)].first + n)]].name,
                          e.name) == 0)
            for (int pg = 0; pg < full.pageOfLine(i); ++pg) l.tap(kBarDown, kBarY);
      CHECK(l.tap(p.x, p.y) == Refresh::Fast);
      char want[32];
      std::snprintf(want, sizeof(want), "screen=prefs:%s ", kPrefsPanelNamesForTest[e.panel]);
      CHECK(l.at(want));
      CHECK(l.tap(81, 676) == Refresh::Fast);
    }
    CHECK(l.tap(kBarKeyboard, kBarY) == Refresh::Fast);
    CHECK(l.at(("screen=prefs:index page=1/" + kbPages + " overlay=none kb=letters").c_str()));
    renderBoth(l.app, l.t, "prefs-index-18-keyboard");
    CHECK(l.tap(kBarDown, kBarY) == Refresh::Fast);
    CHECK(l.at(("screen=prefs:index page=2/" + kbPages).c_str()));
    renderBoth(l.app, l.t, "prefs-index-18-keyboard-page2");
    // Wi-Fi is on page 2.
    CHECK(k.pageOfLine(10) == 1);
    const Rect wifi = k.nameRect(10, 0);
    CHECK(l.tap(wifi.x + 40, wifi.y + 20) == Refresh::Fast);
    CHECK(l.at("screen=prefs:storage"));
    CHECK(l.tap(81, 396 + 26) == Refresh::Fast);
    // Done goes to the index's first page.
    CHECK(l.at(("screen=prefs:index page=1/" + kbPages).c_str()));
    l.tap(kBarDown, kBarY);
    // Closing the keyboard keeps the first line shown in view.
    CHECK(l.tap(kBarKeyboard, kBarY) == Refresh::Fast);
    const int shown = full.pageOfLine(k.pageStarts[1]) + 1;
    CHECK(l.at(("screen=prefs:index page=" + std::to_string(shown) + "/" + fullPages + " overlay=none").c_str()));
  }

  // Turned: three to a line, and beside the keyboard strip.
  for (const PrefsCatalog* cat : {&c, &kLongCatalog}) {
    const bool six = cat == &c;
    Rig t(heldAs(O::RightEdgeUp));
    t.app.setPrefsCatalog(*cat);
    tapSeen(t, kTurnedAppX(AppId::Prefs), kTurnedAppY(AppId::Prefs));
    t.after();
    const int pages = layoutPrefsIndex(*cat, 720, 3, lay().titleH(), 480, lay()).pages();
    const int stripPages = layoutPrefsIndex(*cat, 468, 3, lay().titleH(), 480, lay()).pages();
    CHECK(pages == 1 || !six);
    CHECK(t.at(("screen=prefs:index page=1/" + std::to_string(pages) + " overlay=none held=right_edge_up").c_str()));
    renderBoth(t.app, t.t, six ? "turned-prefs-index" : "turned-prefs-index-18");
    const Point general = indexName("General", 720, 3, 480, *cat);
    CHECK(tapSeen(t, general.x, general.y) == Refresh::Fast);
    CHECK(t.at("screen=prefs:general"));
    if (six) renderBoth(t.app, t.t, "turned-prefs-general-from-index");
    // Done, in the area's lower left, 72 px above the bottom.
    CHECK(tapSeen(t, 81, 480 - 72 + 28) == Refresh::Fast);
    CHECK(t.at("screen=prefs:index"));
    CHECK(tapSeen(t, 760, 336) == Refresh::Fast);  // the Keyboard: the strip
    CHECK(t.at(("screen=prefs:index page=1/" + std::to_string(stripPages) + " overlay=none kb=abc").c_str()));
    renderBoth(t.app, t.t, six ? "strip-prefs-index" : "strip-prefs-index-18");
    const Point light = indexName("Light", 468, 3, 480, *cat);
    CHECK(tapSeen(t, light.x, light.y) == Refresh::Fast);
    CHECK(t.at("screen=prefs:light"));
  }
  // Turning keeps the index, on the page that shows its first line.
  {
    Rig u;
    u.app.setPrefsCatalog(kLongCatalog);
    u.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    u.after();
    u.tap(kBarKeyboard, kBarY);
    u.tap(kBarDown, kBarY);
    const std::string kbPages =
        std::to_string(layoutPrefsIndex(kLongCatalog, 480, 2, lay().titleH(), 452, lay()).pages());
    CHECK(u.at(("screen=prefs:index page=2/" + kbPages).c_str()));
    u.app.setPrefsCatalog(kLongCatalog);  // a new catalog starts at the top
    CHECK(u.at(("screen=prefs:index page=1/" + kbPages).c_str()));
  }

  // Home: the design's "Proposed A" (row R2-3), its Mono drawing pixel for
  // pixel in the 80 x 80 slot (x 18 to 61, y 20 to 61 shown): a 2 px roof
  // over three 10 x 10 tiles by two.
  {
    static const char* const kHomeMono[] = {
      "............................................",
      ".....................##.....................",
      "...................######...................",
      ".................####..####.................",
      "...............####......####...............",
      ".............####..........####.............",
      "...........####..............####...........",
      ".........####..................####.........",
      ".......####......................####.......",
      ".....####..........................####.....",
      "...####..............................####...",
      ".####..................................####.",
      ".##......................................##.",
      "............................................",
      "............................................",
      "............................................",
      ".....########.....########.....########.....",
      "....##########...##########...##########....",
      "....##########...##########...##########....",
      "....###....###...###....###...###....###....",
      "....###....###...###....###...###....###....",
      "....###....###...###....###...###....###....",
      "....###....###...###....###...###....###....",
      "....##########...##########...##########....",
      "....##########...##########...##########....",
      ".....########.....########.....########.....",
      "............................................",
      "............................................",
      "............................................",
      ".....########.....########.....########.....",
      "....##########...##########...##########....",
      "....##########...##########...##########....",
      "....###....###...###....###...###....###....",
      "....###....###...###....###...###....###....",
      "....###....###...###....###...###....###....",
      "....###....###...###....###...###....###....",
      "....##########...##########...##########....",
      "....##########...##########...##########....",
      ".....########.....########.....########.....",
      "............................................",
      "............................................",
      "............................................"};
    std::vector<uint8_t> px(static_cast<size_t>(kScreenW) * kScreenH);
    Surface f(px.data(), RenderMode::Mono);
    f.clear(kBlack);
    drawHomeIcon(f, 40, 40);
    bool same = true;
    for (int y = 0; y < 80; ++y)
      for (int x = 0; x < 80; ++x) {
        const bool inShown = x >= 18 && x < 62 && y >= 20 && y < 62;
        const bool want = inShown && kHomeMono[y - 20][x - 18] == '#';
        same = same && (f.at(x, y) >= 0x80) == want;
      }
    CHECK(same);
  }
  // In the bar's first slot, the same shape held any way.
  int homeW[2], homeH[2];
  for (O o : {O::Upright, O::RightEdgeUp}) {
    Settings s = heldAs(o);
    CHECK(setControlAction(s.buttons, s.barSlots, Control::BarSlot1, ButtonAction::Home) == SetResult::Changed);
    Rig h(s);
    renderBoth(h.app, h.t, o == O::Upright ? "bar-home" : "turned-bar-home");
    const Rect slot = chrome::deviceBarSlot(0, s.barSlots, o);
    Screen sc;
    Surface f = sc.surface(RenderMode::Mono);
    h.app.draw(f, h.t);
    int x0 = 9999, x1 = -1, y0 = 9999, y1 = -1;
    for (int y = slot.y; y < slot.bottom(); ++y)
      for (int x = slot.x; x < slot.right(); ++x)
        if (f.at(x, y) >= 0x80) {
          x0 = std::min(x0, x), x1 = std::max(x1, x);
          y0 = std::min(y0, y), y1 = std::max(y1, y);
        }
    homeW[o == O::Upright ? 0 : 1] = x1 - x0 + 1;
    homeH[o == O::Upright ? 0 : 1] = y1 - y0 + 1;
  }
  CHECK(homeW[0] == homeW[1] && homeH[0] == homeH[1] && homeW[0] == 42 && homeH[0] == 38);
}

// Every app reopens where it was left (app_prefs.h, kind Unsaved): written
// as the person leaves it, and only when it changed.
int stateWrites = 0;  // NVS writes the firmware would make: one per app whose state changed
uint32_t takeStateWrites(Rig& r) {
  const uint32_t c = r.app.takeAppPrefsChanged();
  for (int a = 0; a < 32; ++a) stateWrites += (c >> a) & 1;
  return c;
}

// Preferences > Storage: Preferences opens where it was left, the index at
// first.
void openStorageWhereLeft(Rig& r) {
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  if (r.at("screen=prefs:index")) r.panel("Storage");
}

void test_apps_reopen() {
  TestStore store;
  MemoRig r(&store);
  const int memosState = r.app.appPrefs().find("memos", AppPrefsKind::Unsaved);
  const int prefsState = r.app.appPrefs().find("prefs", AppPrefsKind::Unsaved);
  CHECK(memosState == 1 && prefsState == 2);
  const uint32_t memosBit = 1u << memosState, prefsBit = 1u << prefsState;
  stateWrites = 0;

  // Nothing stored: Memos opens on its list's first page.
  r.openMemos();
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(logged("ui: app state load app=memos memo=00000000 offset=0 typing=0 list_page=1 result=list"));
  // The long memo (3, three pages), on page 2, then Home: one write.
  CHECK(r.tap(200, listRowY(2)) == Refresh::Fast);
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at(longAt(2).c_str()));
  CHECK(takeStateWrites(r) == 0);  // nothing while in the app
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(logged("ui: app state save app=memos memo=00000003 "));
  CHECK(logged(" changed=1 why=home"));
  CHECK(takeStateWrites(r) == memosBit && stateWrites == 1);
  CHECK(r.app.appPrefs().get(memosState, 0) == 3 && r.app.appPrefs().get(memosState, 2) == 0);
  // Back on that page; left as it was, nothing to write.
  r.openMemos();
  CHECK(r.at(longAt(2, " overlay=none").c_str()));
  CHECK(logged(" result=memo"));
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == 0 && stateWrites == 1);

  // Typing: the cursor's place, written on leaving and not before.
  r.openMemos();
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);  // at the end
  r.type(" ok");
  CHECK(takeStateWrites(r) == 0);
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == memosBit && stateWrites == 2);
  CHECK(r.app.appPrefs().get(memosState, 2) == 1);
  std::string body;
  store.stored(3, &body);
  CHECK(r.app.appPrefs().get(memosState, 1) == body.size());
  // With the keyboard still open it opens to be typed in, where it was.
  r.openMemos();
  CHECK(r.where() == "screen=memo:3/9 page=1/1 overlay=none kb=letters");
  CHECK(logged("typing=1 list_page=1 result=memo"));
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == 0);
  // With it closed, reading, on the page with the cursor's line: the last.
  r.tap(kBarKeyboard, kBarY);
  r.openMemos();
  CHECK(r.at(longAt(longMemoPages(), " overlay=none kb=off").c_str()));
  // Done goes to the list; another app from its menu leaves Memos too.
  r.tap(80, 676);
  CHECK(r.at("screen=memos page=1/1"));
  r.tap(kBarMenu, kBarY);
  r.tap(200, 26);  // Options
  r.key(Key::BottomButton);  // closes the menu and leaves
  CHECK(takeStateWrites(r) == memosBit && r.app.appPrefs().get(memosState, 0) == 0);
  CHECK(logged("ui: app state save app=memos memo=00000000 offset=0 typing=0 list_page=1 changed=1 why=home"));

  // The list's page, above the keyboard: five rows, two pages.
  r.tap(kBarKeyboard, kBarY);
  r.openMemos();
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=memos page=2/2"));
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == memosBit && r.app.appPrefs().get(memosState, 3) == 1);
  r.openMemos();
  CHECK(r.at("screen=memos page=2/2 overlay=none kb=letters"));
  r.tap(kBarKeyboard, kBarY);
  CHECK(r.at("screen=memos page=1/1"));  // the first memo shown, 6, is on page 1 at full height
  r.key(Key::BottomButton);
  takeStateWrites(r);

  // Preferences: the index at first, then the panel last open; Done's index.
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  CHECK(r.at("screen=prefs:index"));
  CHECK(logged("ui: app state load app=prefs panel=general index=1"));
  r.panel("Light");
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == prefsBit);
  CHECK(logged("ui: app state save app=prefs panel=light index=0 changed=1 why=home"));
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  CHECK(r.at("screen=prefs:light page=1/1 overlay=none"));
  CHECK(r.tap(81, 676) == Refresh::Fast);  // Done
  CHECK(r.at("screen=prefs:index"));
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == prefsBit);
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  CHECK(r.at("screen=prefs:index"));
  CHECK(r.app.appPrefs().get(prefsState, 0) == 5);  // Light, still the last panel
  // Sleep on a panel writes it too, and the sleep record agrees.
  r.panel("Keyboard");
  r.app.sleep(r.t, 80);
  CHECK(takeStateWrites(r) == prefsBit);
  CHECK(logged("ui: app state save app=prefs panel=keyboard index=0 changed=1 why=sleep"));
  const ResumeState rs = r.app.resumeState(r.t);
  CHECK(rs.screen == 3 && rs.prefsPanel == 4 && !rs.prefsIndex);
  r.app.wake(r.t + 1000, r.app.clockMs(r.t));
  // Clock keeps nothing.
  r.key(Key::BottomButton);
  takeStateWrites(r);
  r.tap(kCell(1), kRow(0));  // Clock
  r.after();
  r.key(Key::BottomButton);
  CHECK(takeStateWrites(r) == 0);

  // Across a restart: the records as NVS holds them load into a new App.
  {
    r.openMemos();
    r.tap(200, listRowY(2));
    r.tap(kBarDown, kBarY);
    r.key(Key::BottomButton);
    takeStateWrites(r);
    AppPrefs nvs = organizerAppPrefs();
    std::vector<uint8_t> bytes;
    for (int a = 0; a < nvs.apps(); ++a) {
      r.app.appPrefs().encode(a, bytes);
      CHECK(nvs.decode(a, bytes.data(), bytes.size()) == AppPrefsLoad::Loaded);
    }
    CHECK(nvs == r.app.appPrefs());
    MemoRig q(&store);
    q.app.setAppPrefs(nvs);
    CHECK(q.app.takeAppPrefsChanged() == 0);  // as loaded: nothing to save
    q.openMemos();
    CHECK(q.at(longAt(2).c_str()));
    q.key(Key::BottomButton);
    q.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
    q.after();
    CHECK(q.at("screen=prefs:keyboard"));
    // A memo deleted since: the list, on the page it was on.
    AppPrefs gone = nvs;
    gone.set(memosState, 0, 77);
    MemoRig g(&store);
    g.app.setAppPrefs(gone);
    g.openMemos();
    CHECK(g.at("screen=memos page=1/1 overlay=none"));
    CHECK(logged("ui: app state load app=memos memo=0000004d offset="));
    CHECK(logged(" result=missing"));
  }
}

// Import and Restore change the memos under a state that names one: the
// memo opens with its new text, or the list when it is gone.
void test_apps_reopen_after_import_and_restore() {
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  MemoRig r(&store, &st);
  settingsApp = &r.app;
  st.boot();  // snapshot 1: the nine memos
  // The first memo, typed in at its end, then left.
  r.openMemos();
  r.tap(200, 64 + 30);
  CHECK(r.at("screen=memo:1/9"));
  r.tap(kBarKeyboard, kBarY);
  r.key(Key::BottomButton);
  r.tap(kBarKeyboard, kBarY);
  const uint32_t offset = r.app.appPrefs().get(1, 1);
  CHECK(r.app.appPrefs().get(1, 0) == 1 && offset > 10);
  // On a computer, its file cut to one short line; Import.
  const std::string first = "/pxos/memos/00000001.txt";
  std::string file(st.fake.files[first].begin(), st.fake.files[first].end());
  file = file.substr(0, file.find("\n\n") + 2) + "Milk";
  st.fake.files[first].assign(file.begin(), file.end());
  openStorageWhereLeft(r);
  r.tap(kScrollDownX, kScrollDownY);
  tapCtl(r, 2);
  r.pump(st);
  CHECK(storageOverlay(r, "confirm_import"));
  r.tap(107, 572);
  r.pump(st);
  CHECK(store.memos.at(0).body == "Milk");
  r.tap(110, 660);
  r.key(Key::BottomButton);
  // The memo opens with its new text, on the page with the place it was
  // left at, which is past its end now: its end.
  r.openMemos();
  CHECK(r.at("screen=memo:1/9 page=1/1 overlay=none kb=off"));
  CHECK(logged(" result=memo"));
  // A new memo, left; then Restore of the boot's snapshot removes it.
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);  // Record > New Memo
  r.type("Temp");
  r.key(Key::BottomButton);
  const uint32_t temp = r.app.appPrefs().get(1, 0);
  CHECK(temp != 0 && store.memos.indexOf(temp) >= 0);
  r.tap(kBarKeyboard, kBarY);
  openStorageWhereLeft(r);
  CHECK(r.at(storageAt(1, uprightStoragePages(), "").c_str()));  // the panel it was left on
  r.tap(kScrollDownX, kScrollDownY);
  tapCtl(r, 3);
  r.pump(st);
  CHECK(r.at("screen=restore"));
  // The boot's, the only one: Import found the store as the boot left it
  // and took none.
  CHECK(r.tap(200, 64 + 31) == Refresh::Fast);
  CHECK(logged("ui: alert open title=\"Restore\" number=1"));
  r.tap(107, 572);
  r.pump(st);
  CHECK(store.memos.indexOf(temp) < 0);
  r.tap(110, 660);
  r.key(Key::BottomButton);
  r.openMemos();
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(logged(" result=missing"));
  settingsApp = nullptr;
}

// The scroll bar wherever it shows, upright and turned, in both modes, for
// the restyle (2026-12-01): the launcher (a list of 23, since the six fit
// one page), the Memos list above the keyboard, App > Category… with a
// long list; and the bar four times its size beside each.
void test_scroll_bar_style() {
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    const bool up = o == Orientation::Upright;
    const std::string held = up ? "" : "turned-";
    {
      Rig l(heldAs(o));
      l.app.setLauncherApps(longLauncher());
      CHECK(l.at("screen=launcher page=1/2"));
      renderBoth(l.app, l.t, (std::string("scroll-bar-") + held + "launcher").c_str());
      // A 4x crop of the whole bar, both modes: the thumb on page 1 of 2
      // over the track.
      for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
        Screen sc;
        Surface f = sc.surface(mode);
        l.app.draw(f, l.t);
        const int w = up ? 480 : 720, h = (up ? 720 : 480) - 56;
        Sheet sheet(24 * 4, h * 4);
        sheet.blitZoom(f, w - 24, 56, 24, h, 0, 0, 4);
        CHECK(sheet.writeTo(std::string("scroll-bar-") + held + "zoom", mode));
      }
    }
    {
      TestStore store;
      MemoRig m(heldAs(o), &store, nullptr);
      if (up) {
        m.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
      } else {
        tapSeen(m, kTurnedAppX(AppId::Memos), kTurnedAppY(AppId::Memos));
      }
      m.after();
      if (up) {
        m.tap(kBarKeyboard, kBarY);
      }
      CHECK(m.at("screen=memos page=1/2"));
      renderBoth(m.app, m.t, (std::string("scroll-bar-") + held + "memos").c_str());
    }
    {
      Rig a(heldAs(o));
      a.app.setLauncherApps(longLauncher());
      if (up) {
        a.tap(30, 20);
        tapMenu(a, 0);
      } else {
        tapSeen(a, 30, 20);
        tapMenu(a, 0);
      }
      CHECK(a.where().find("overlay=app_category") != std::string::npos);
      renderBoth(a.app, a.t, (std::string("scroll-bar-") + held + "app-category").c_str());
    }
  }
}

}  // namespace

#include "test_ui_tasks.h"
#include "test_ui_categories.h"
#include "test_ui_calc.h"
#include "test_ui_clock.h"
#include "test_ui_timer.h"
#include "test_ui_fonts.h"
#include "test_ui_launcher.h"
#include "test_ui_border.h"
#include "test_ui_reader.h"
#include "test_ui_datebook.h"
#include "test_ui_clock_format.h"
#include "test_ui_navigator.h"
#include "test_ui_reader_book.h"
#include "test_ui_drive.h"
#include "test_ui_icon_stipple.h"
#include "test_ui_splash.h"
#include "test_ui_cards.h"
#include "test_ui_records.h"
#include "test_ui_files.h"
#include "test_ui_empty.h"
#include "test_ui_scroll.h"
#include "test_ui_not_saved.h"
#include "test_ui_toggle.h"
#include "test_ui_list_shadow.h"
#include "test_ui_prefs_survey.h"
#include "test_ui_dark.h"

int main(int argc, char** argv) {
  // [--family NAME] [out-dir]: the system font the tests run in, Classic
  // unless named.
  int a = 1;
  if (a + 1 < argc && std::strcmp(argv[a], "--family") == 0) {
    bool known = false;
    for (int k = 0; k < kFontFamilyCount; ++k) {
      std::string name = fontFamilyName(static_cast<FontFamily>(k));
      for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (name == argv[a + 1]) {
        testFamily = static_cast<FontFamily>(k);
        known = true;
      }
    }
    if (!known) {
      std::fprintf(stderr, "unknown family %s\n", argv[a + 1]);
      return 2;
    }
    a += 2;
  }
  if (a < argc) outDir = argv[a];
  fonts::useFamily(testFamily);
  std::printf("system font: %s\n", fontFamilyName(testFamily));
  // PXOS_UI_SURVEY=1: only the Preferences survey's renders
  // (test_ui_prefs_survey.h), whatever else would fail.
  if (const char* only = std::getenv("PXOS_UI_SURVEY"); only && *only == '1') {
    test_prefs_survey();
    return 0;
  }
  // PXOS_UI_RECORDS=1: only card apps' records (test_ui_records.h).
  if (const char* only = std::getenv("PXOS_UI_RECORDS"); only && *only == '1') {
    test_records();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
  }
  // PXOS_UI_SCROLL=1: only dragging near the right edge (test_ui_scroll.h).
  if (const char* only = std::getenv("PXOS_UI_SCROLL"); only && *only == '1') {
    test_scroll_drag();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
  }
  // PXOS_UI_READER=1: only the Reader (test_ui_reader.h, test_ui_reader_book.h).
  if (const char* only = std::getenv("PXOS_UI_READER"); only && *only == '1') {
    test_reader_library_and_pages();
    test_reader_names_stay();
    test_reader_font_turned_and_sleep();
    test_reader_library_covers();
    test_reader_empty_and_broken();
    test_reader_black_border();
    test_reader_full_screen();
  test_reader_block_quote();
    test_reader_book();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
  }
  // PXOS_UI_FILES=1: only Files (test_ui_files.h).
  if (const char* only = std::getenv("PXOS_UI_FILES"); only && *only == '1') {
    test_files();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
  }
  test_clock();
  test_popup_corner_gap();
  test_settings_format();
  test_home_rule();
  test_bar_slots_rule();
  test_present();
  test_text_and_fonts();
  test_line_layout();
  test_text_utf8();
  test_text_cut();
  test_launcher_paging_and_open();
  test_launcher_categories();
  test_app_category_dialog();
  test_menu_items_all_work();
  test_memos_list_and_menu();
  test_prefs_general();
  test_prefs_buttons();
  test_prefs_index();
  test_device_bar_up_centered();
  test_device_bar_nothing();
  test_bar_clock_keeps_still();
  test_refresh_policy();
  test_prefs_text();
  test_prefs_storage();
  test_prefs_restart();
  test_storage_unreadable();
  test_storage_eject_and_pages();
  test_storage_import();
  test_storage_restore();
  test_turned_storage();
  test_prefs_panel_picker();
  render_font_specimen();
  test_keys_and_remapped_controls();
  test_text_wrap();
  test_memo_records();
  test_memo_migration();
  test_keyboard_layout();
  test_keyboard_hide_key();
  test_keyboard_drawing();
  test_memo_reading_and_paging();
  test_memo_typing();
  test_sync_guard();
  test_prefs_keyboard();
  test_memo_new_and_delete();
  test_sleep();
  test_queued_keypresses();
  test_line_redraw();
  test_render_modes();
  test_command_buttons();
  test_scroll_bar_style();
  test_keyboard_anywhere();
  test_keyboard_alphabetical();
  test_bar_slots_panel();
  test_flick();
  test_flick_tap_halves();
  test_full_refresh();
  test_orientation_transform();
  test_turned_bar_and_launcher();
  test_rotation();
  test_bar_slots_stay_put();
  test_bar_icon_states();
  render_bar_states();
  test_turned_prefs();
  test_keyboard_strip();
  test_clock_from_chip();
  test_clock_not_set();
  test_sleep_screens();
  test_battery_icon();
  test_low_battery();
  test_light();
  test_wifi_panel();
  test_prefs_survey();
  test_sync_app();
  test_drive();
  test_app_prefs();
  test_memo_sort();
  test_memos_preferences();
  test_options_menus();
  test_launcher_display_options();
  test_memo_fonts();
  render_memo_families();
  test_memo_list_orders();
  test_app_prefs_restore();
  test_memos_preferences_turned();
  test_apps_reopen();
  test_apps_reopen_after_import_and_restore();
  test_task_records();
  test_task_list_order();
  test_tasks_list_screens();
  test_tasks_tick_priority_due();
  test_tasks_typing_in_place();
  test_tasks_details_and_note();
  test_tasks_preferences();
  test_tasks_purge();
  test_tasks_import_restore();
  test_tasks_reopen();
  test_datebook_views();
  test_datebook_typing();
  test_datebook_details();
  test_datebook_go_to_and_prefs();
  test_datebook_turned_and_state();
  test_datebook_backup_without_opening();
  test_datebook_week_busy();
  test_datebook_week_titles_and_lanes();
  test_datebook_week_layout();
  test_datebook_day_short_times();
  test_datebook_day_month_foot();
  test_datebook_month_active_stipple();
  test_datebook_outside();
  test_datebook_pictures_and_title_rows();
  test_clock_format();
  test_categories_memos_picker();
  test_categories_edit();
  test_categories_memo_own();
  test_categories_tasks();
  test_categories_turned();
  test_categories_turned_memos();
  test_categories_reopen();
  test_categories_import_summary();
  test_calc_arithmetic();
  test_calc_screen();
  test_clock_app();
  test_card_app_text();
  test_card_app_icons();
  test_card_apps_launcher();
  test_card_app_counter();
  test_card_app_state();
  test_card_app_parts();
  test_card_apps_gone_wrong();
  test_card_apps_over_serial();
  test_records();
  test_files();
  test_empty_screens();
  test_scroll_drag();
  test_not_saved();
  test_nav_classify();
  test_focus_step();
  test_nav_setting();
  test_nav_layout_never_blocks();
  test_nav_launcher();
  test_nav_turned();
  test_stipple_phase();
  test_icon_stipple();
  test_splash();
  test_toggles();
  test_list_shadow();
  test_clock_fill_variants();
  test_icon_picks();
  test_nav_lists();
  test_timer_model();
  test_timer_screen();
  test_fonts_metrics();
  test_fonts_state_from_large();
  test_fonts_app();
  test_reader_library_and_pages();
  test_reader_names_stay();
  test_reader_font_turned_and_sleep();
  test_reader_library_covers();
  test_reader_empty_and_broken();
  test_reader_black_border();
  test_reader_full_screen();
  test_reader_block_quote();
  test_reader_book();
  test_kerning();
  test_substitute_letters();
  test_fonts_drafts();
  test_black_border();
  test_dark_appearance();
  test_dark_reader();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
