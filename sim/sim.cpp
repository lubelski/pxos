// Headless host simulator for the X4 Pro firmware. Runs the firmware's own
// setup() and loop() (src/main.cpp, or src/probe/probe_main.cpp for the probe
// build, unchanged) against the stand-ins in sim/include/, drives touch, the
// bottom button (FreeInk's Home key) and the side keys from a script, and
// saves what the simulated glass shows as PNG. No window, no SDL, no device.
//
// Usage: x4sim [--script STEPS | --script-file FILE] [--touch-truth CODE]
//              [--wait-timeout-ms N] [--max-ms N] [--flash-dir DIR]
//              [--flash-unreadable] [--sd-card MODE] [--card-dir DIR]
//              [--battery N|none] [--charging] [--usb] [--gauge-profile none]
//              [--clock-chip none|unset] [--slept-ms N] [--keep-nvs] [--wifi joins|no-network]
//              [--mac NAME=HOST:PORT]... [--pair-code NNNNNN] [--splash]
//
// --flash-dir keeps the simulated littlefs partition in DIR, so a second
// run with the same DIR starts with what the first wrote (a restart). The
// default keeps it in memory: every run is a first run, on erased flash.
// It also keeps the chip's RTC memory across a deep sleep: a run that
// ends in deep sleep writes DIR/rtc-memory.bin, and the next run with the
// same DIR boots as a wake from deep sleep, --slept-ms (default 0) later.
// With --keep-nvs, NVS (settings, app preferences, each app's place) is
// kept beside it too, as DIR.nvs; without it every run's NVS starts empty.
//
// The power side (sim/power_board.cpp): --battery sets what the gauge
// reads (87 by default, "none" for no answer), --charging holds the
// charger's STAT line high from the start, --usb puts a computer on the
// USB cable from the start (power::board::usbHost()), --gauge-profile none makes a
// gauge that holds no battery profile (the firmware then goes by the
// cell's voltage), --clock-chip none takes the clock chip off the bus and
// --clock-chip unset makes it answer without a good time until it is set.
// The clock chip keeps its own time, from 2026-11-29 09:41:00 at the
// first run's start, and runs through every sleep. With --flash-dir, a
// time the firmware sets it to is kept for the next run, in
// DIR.clock-chip, as the chip keeps its own.
//
// --flash-unreadable makes the data partition hold bytes that are not a
// filesystem, as after the partition table changes without the erase: it
// does not mount and is not blank, so the firmware must leave it alone.
//
// --splash shows the splash screen at boot (src/ui/splash.h), as the device
// does. Without it a run starts with the first screen, as a wake from deep
// sleep does, so a scenario's refreshes and times are its own.
//
// --sd-card picks the model microSD card (test/host/fake_card.h): fat32
// (the default), exfat, none, read-fail, write-fail or blank. --card-dir
// keeps the model card's files in DIR as well (DIR/pxos/...),
// so a later run, or the test script, sees what the firmware wrote.
//
// Script steps follow crosspoint-simulator's CROSSPOINT_SIM_INPUT_SCRIPT
// grammar, `<ms>:<action>` separated by `;` or newlines (`#` starts a
// comment line):
//   TAP:x,y[,hold]   finger down at portrait pixel (x, y) for hold ms (80)
//   DOWN:x,y              finger down at (x, y) until UP
//   MOVE:x,y[,ms]         that finger moved to (x, y), at once or over ms
//   UP                    that finger lifted
//   FLICK:x,y,x2,y2[,ms]  finger down at (x, y), moving at an even speed to
//                    (x2, y2), where it lifts after ms (120). Each poll
//                    reads where the finger is then, as the GT911's
//                    reports do; the last one read is a little short of
//                    (x2, y2)
//   HOME[:hold]      the bottom button (FreeInk's Home key) down for hold ms (80)
//   KEY:name[,hold]  side key LEFT or RIGHT down for hold ms (80)
//   POWER[:hold]     the power button down for hold ms (80)
//   CARD:out|in      the model card taken out of the slot, or put back
//   SERIAL:text      text typed at the serial console, then a newline
//   BATTERY:n|none   the gauge reads n percent from now on, or stops answering
//   CHARGING:on|off  the charger's STAT line from now on
//   USB:on|off       a computer on the USB cable from now on, or not
//   WAIT:regex       wait until a firmware log line matches (ECMAScript)
//   SHOT:path        save the glass as a PNG, as the reader holds it
//   QUIT             exit 0
// <ms> counts from the start of the run or from the last matched WAIT. Time
// is virtual, so a run is deterministic and takes no wall-clock time beyond
// the computation.
//
// Numbers are decimal digits only and must fit in 32 bits. --max-ms is at
// most 2147483647 so the virtual clock cannot wrap, and a step whose due or
// release time would pass 2^32 - 1 ms is rejected when it is reached.
//
// Exit status: 0 after QUIT, 1 when a WAIT times out (default 30000 virtual
// ms), 2 for a bad script or option, 3 when --max-ms passes without QUIT,
// 4 at QUIT when the firmware asked the model card for a folder, a write or
// a delete outside the project's folder on the card, 5 when it formatted a
// data partition that was not blank (--flash-unreadable), 6 at QUIT when the
// radio was left on (net/wifi.h). A restart the
// firmware asks for (esp_restart) ends the run like QUIT, with exit 0 (or
// 4), after a "sim: ... restart" line on stderr; so does deep sleep, with
// "sim: ... deep_sleep". While the firmware is in light sleep the script
// runs on: the model sleeps in 10 ms steps until the script holds the
// power button down or the sleep's time is up.

#include <Arduino.h>

#include "net/wifi.h"
#include <BoardConfig.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

#include "../src/probe/render.h"
#include "../test/host/fake_card.h"
#include "../test/host/portrait_png.h"
#include "EInkDisplay.h"
#include "InputManager.h"
#include "esp_system.h"

void setup();
void loop();

HostSerial Serial;

namespace sim {
fake_card::FakeCard& sdCard();  // sim/sdmmc_card.cpp

namespace {

uint32_t clockMs = 0;

// The simulated unit's touch mounting: which swap/flip, over the FreeInk
// profile's panel ranges, turns its raw GT911 values into the panel frame.
// Hardware shows raw equal to the upright portrait pixel (two 5/5 passes on
// 2026-11-29, sdk_fits=1, only S-Y fitting), which is S-Y. Other codes
// simulate a unit whose touch is mounted differently.
bool truthSwap = true, truthFlipX = false, truthFlipY = true;

enum class ContactKind : uint8_t { Touch, Home, Button };
struct Contact {
  uint32_t start, end;
  ContactKind kind;
  uint16_t rawX, rawY;
  uint8_t button;  // InputManager::BTN_* for ContactKind::Button
  // Where a moving touch (FLICK) is at `end`; at (rawX, rawY) at `start`.
  uint16_t rawX2, rawY2;
  // When it moves: a FLICK all the while it is down, a DOWN at each MOVE.
  uint32_t moveStart, moveEnd;
};
constexpr uint32_t kNoEnd = UINT32_MAX;  // a DOWN's end, until its UP
std::vector<Contact> contacts;

std::vector<uint8_t> framebuffer;
std::vector<uint8_t> glass;  // what the panel shows after the last 1-bit refresh
// After a 4-level pass the glass is these planes instead (glassGray).
bool glassGray = false;
std::vector<uint8_t> glassLsb, glassMsb, pendingLsb, pendingMsb;
uint32_t fullRefreshes = 0, fastRefreshes = 0, grayPasses = 0, windowRefreshes = 0, asyncRefreshes = 0;
uint32_t busyUntil = 0;  // an async refresh runs until this time
std::string flashFolder;
bool flashIsUnreadable = false;
// The power side's options (sim/power_board.cpp).
int batteryLevel = 87;
bool chargingNow = false;
bool usbHostNow = false;
bool flashFullNow = false;  // FLASH:full, FLASH:room
bool gaugeHasProfile = true;
ClockChipModel clockChipKind = ClockChipModel::Set;
uint32_t sleptMsOption = 0;
bool keepNvsOption = false;
WifiModel wifiModel = WifiModel::Joins;
std::vector<ModelMac> modelMacs;
std::string pairCodeOption;
bool splashOption = false;
bool inSetup = false;  // the firmware's setup() is running
// What the script has typed at the serial console, not yet read.
std::string serialIn;
// esp_random()'s count.
uint32_t randomCount = 0;

struct LogLine {
  uint32_t t;
  std::string text;
};
std::vector<LogLine> logLines;
// How the reader holds the device, from the firmware's last
// "ui: orientation=..." line: SHOT saves the screen as they see it.
ui::Orientation held = ui::Orientation::Upright;
std::string partialLine;

// Raw GT911 coordinates for a finger at portrait pixel (px, py) on the
// simulated unit. Inverts portrait = rotate(flip(swap(raw))), with the
// rotation of the device held upright: portrait (px, py) is panel
// (py, 479 - px). Written out here, not taken from src/probe, so the
// firmware's own transforms are checked against an independent model.
void portraitToRaw(int px, int py, uint16_t& rawX, uint16_t& rawY) {
  const int panelW = BoardConfig::ACTIVE.displayWidth, panelH = BoardConfig::ACTIVE.displayHeight;
  int x = py, y = panelH - 1 - px;
  if (truthFlipX) x = panelW - 1 - x;
  if (truthFlipY) y = panelH - 1 - y;
  rawX = static_cast<uint16_t>(truthSwap ? y : x);
  rawY = static_cast<uint16_t>(truthSwap ? x : y);
}

}  // namespace

uint32_t now() { return clockMs; }
const std::string& flashDir() { return flashFolder; }
bool flashFull() { return flashFullNow; }
bool flashUnreadable() { return flashIsUnreadable; }
int battery() { return batteryLevel; }
bool charging() { return chargingNow; }
bool usbHost() { return usbHostNow; }
bool gaugeProfile() { return gaugeHasProfile; }
ClockChipModel clockChip() { return clockChipKind; }
uint32_t sleptMs() { return sleptMsOption; }
bool keepNvs() { return keepNvsOption; }
WifiModel wifi() { return wifiModel; }
const std::vector<ModelMac>& macs() { return modelMacs; }
const std::string& pairCode() { return pairCodeOption; }
bool splash() { return splashOption; }
void advance(uint32_t ms) { clockMs += ms; }

bool touchAt(uint32_t t, uint16_t& rawX, uint16_t& rawY) {
  for (auto it = contacts.rbegin(); it != contacts.rend(); ++it) {
    if (it->kind == ContactKind::Touch && t >= it->start && t < it->end) {
      const double f = t >= it->moveEnd    ? 1
                       : t < it->moveStart ? 0
                                           : static_cast<double>(t - it->moveStart) / (it->moveEnd - it->moveStart);
      rawX = static_cast<uint16_t>(it->rawX + (static_cast<int>(it->rawX2) - it->rawX) * f + 0.5);
      rawY = static_cast<uint16_t>(it->rawY + (static_cast<int>(it->rawY2) - it->rawY) * f + 0.5);
      return true;
    }
  }
  return false;
}

bool homeAt(uint32_t t) {
  for (const Contact& c : contacts)
    if (c.kind == ContactKind::Home && t >= c.start && t < c.end) return true;
  return false;
}

uint8_t buttonsAt(uint32_t t) {
  uint8_t mask = 0;
  for (const Contact& c : contacts)
    if (c.kind == ContactKind::Button && t >= c.start && t < c.end) mask |= static_cast<uint8_t>(1u << c.button);
  return mask;
}

uint8_t* frameBuffer() { return framebuffer.data(); }

// How long displayBuffer() blocked on the one hardware unit (UC8279), from
// the 2026-11-29 touch probe log: 1612 ms for the boot full refresh, 596 ms
// for each fast refresh. Half refresh was not measured; it is not used.
// Not measured on hardware: the windowed refresh of a 480 x 56 band is
// modeled as long as a fast refresh until the refresh probe reports.
constexpr uint32_t kWindowRefreshMs = 596;

uint32_t refreshMs(int mode) { return mode == EInkDisplay::FULL_REFRESH ? 1612 : 596; }

void waitRefresh() {
  if (clockMs < busyUntil) advance(busyUntil - clockMs);
}

bool refreshBusy() { return clockMs < busyUntil; }

void onRefreshAsync(int mode) {
  waitRefresh();
  glass = framebuffer;
  glassGray = false;
  ++asyncRefreshes;
  if (mode == EInkDisplay::FULL_REFRESH) {
    ++fullRefreshes;
  } else {
    ++fastRefreshes;
  }
  busyUntil = clockMs + refreshMs(mode);
}

void onWindowRefresh(int x, int y, int w, int h) {
  waitRefresh();
  const int wb = (BoardConfig::ACTIVE.displayWidth + 7) / 8;
  for (int row = y; row < y + h; ++row)
    for (int b = x / 8; b < (x + w) / 8; ++b) glass[static_cast<size_t>(row) * wb + b] = framebuffer[static_cast<size_t>(row) * wb + b];
  ++windowRefreshes;
  advance(kWindowRefreshMs);
}

void onRefresh(int mode) {
  waitRefresh();
  glass = framebuffer;
  glassGray = false;
  if (mode == EInkDisplay::FULL_REFRESH) {
    ++fullRefreshes;
    advance(1612);
  } else {
    ++fastRefreshes;
    advance(596);
  }
}

void onGrayPlanes(const uint8_t* lsb, const uint8_t* msb) {
  const size_t n = framebuffer.size();
  pendingLsb.assign(lsb, lsb + n);
  pendingMsb.assign(msb, msb + n);
}

// The gray waveform's duration on this panel has not been measured. It is
// modeled as long as the measured full refresh, on top of the base refresh.
void onGrayRefresh() {
  glassLsb = pendingLsb;
  glassMsb = pendingMsb;
  glassGray = true;
  ++grayPasses;
  advance(1612);
}

}  // namespace sim

int HostSerial::printf(const char* fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  const int n = std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  std::fputs(buf, stdout);
  sim::partialLine += buf;
  size_t nl;
  while ((nl = sim::partialLine.find('\n')) != std::string::npos) {
    sim::logLines.push_back({sim::clockMs, sim::partialLine.substr(0, nl)});
    const std::string& line = sim::logLines.back().text;
    if (line.rfind("ui: orientation=", 0) == 0) {
      for (int o = 0; o < ui::kOrientationCount; ++o) {
        const char* name = ui::orientationLogName(static_cast<ui::Orientation>(o));
        if (line.compare(16, std::strlen(name), name) == 0 && (line.size() == 16 + std::strlen(name) || line[16 + std::strlen(name)] == ' '))
          sim::held = static_cast<ui::Orientation>(o);
      }
    }
    sim::partialLine.erase(0, nl + 1);
  }
  return n;
}

// --- Stand-in members that need the simulator's state ---------------------

void EInkDisplay::begin() {
  sim::framebuffer.assign(static_cast<size_t>(getDisplayWidthBytes()) * getDisplayHeight(), 0xFF);
  sim::glass = sim::framebuffer;
}
uint8_t* EInkDisplay::getFrameBuffer() const { return sim::frameBuffer(); }
void EInkDisplay::displayBuffer(RefreshMode mode, bool) { sim::onRefresh(mode); }
void EInkDisplay::displayBufferAsync(RefreshMode mode) { sim::onRefreshAsync(mode); }
bool EInkDisplay::refreshBusy() { return sim::refreshBusy(); }
void EInkDisplay::waitRefreshComplete() {
  const bool waits = sim::refreshBusy();
  sim::waitRefresh();
  // A wait inside setup() is for the splash, still on the glass: the
  // script's due steps run here, so a scenario can take its screenshot.
  if (waits && sim::inSetup) sim::pumpScript();
}
void EInkDisplay::displayWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h, bool) {
  sim::onWindowRefresh(x, y, w, h);
}
bool EInkDisplay::displayGrayscaleBase(freeink::GrayscaleMode mode, RefreshMode fallback, bool) {
  if (mode != freeink::GrayscaleMode::Absolute) return false;
  sim::onRefresh(fallback);  // the 1-bit base
  return true;
}
void EInkDisplay::copyGrayscaleBuffers(const uint8_t* lsb, const uint8_t* msb) { sim::onGrayPlanes(lsb, msb); }
void EInkDisplay::displayGrayBuffer(bool, const unsigned char*, bool) { sim::onGrayRefresh(); }
void EInkDisplay::cleanupGrayscaleBuffers(const uint8_t*) {}

namespace {
uint16_t mapTouchAxis(uint16_t raw, uint16_t rawMin, uint16_t rawMax, uint16_t outMax) {
  if (raw <= rawMin) return 0;
  if (raw >= rawMax) return outMax;
  return static_cast<uint32_t>(raw - rawMin) * outMax / (rawMax - rawMin);
}
}  // namespace

void InputManager::update() {
  // The script's due steps run here too, not only between two loop()
  // calls: the Sync app's session reads input while it runs, inside one
  // loop(), and a scenario taps Stop, waits on its steps and takes
  // screenshots meanwhile. At the top of loop() nothing new is due.
  static bool pumping = false;
  if (!pumping) {
    pumping = true;
    sim::pumpScript();
    pumping = false;
  }
  const unsigned long now = millis();
  pressedEvent_ = releasedEvent_ = homeTapEvent_ = homeLongEvent_ = false;

  const bool home = sim::homeAt(now);
  if (home && !homeDown_) {
    homeDownAt_ = now;
    homeLongFired_ = false;
  } else if (!home && homeDown_ && !homeLongFired_) {
    homeTapEvent_ = true;
  }
  if (home && !homeLongFired_ && now - homeDownAt_ >= HOME_KEY_LONG_PRESS_MS) {
    homeLongFired_ = true;
    homeLongEvent_ = true;
  }
  homeDown_ = home;

  const uint8_t buttons = sim::buttonsAt(now);
  buttonPressEvents_ = static_cast<uint8_t>(buttons & ~buttonsDown_);
  buttonsDown_ = buttons;

  uint16_t rawX, rawY;
  if (sim::touchAt(now, rawX, rawY)) {
    const auto& t = BoardConfig::ACTIVE.touch;
    const uint16_t sx = t.swapXY ? rawY : rawX;
    const uint16_t sy = t.swapXY ? rawX : rawY;
    TouchPoint p;
    p.valid = true;
    p.x = mapTouchAxis(sx, t.rawMinX, t.rawMaxX, t.rawMaxX - t.rawMinX);
    p.y = mapTouchAxis(sy, t.rawMinY, t.rawMaxY, t.rawMaxY - t.rawMinY);
    if (t.flipX) p.x = static_cast<uint16_t>((t.rawMaxX - t.rawMinX) - p.x);
    if (t.flipY) p.y = static_cast<uint16_t>((t.rawMaxY - t.rawMinY) - p.y);
    p.timestamp = now;
    snapshot_ = {1, 1, true, {{0, p}}};
    point_ = p;
    if (!pressed_) {
      pressedEvent_ = true;
      downAt_ = now;
    }
    pressed_ = true;
  } else {
    snapshot_.count = snapshot_.reportedCount = 0;
    if (pressed_) {
      releasedEvent_ = true;
      heldMs_ = now - downAt_;
    }
    pressed_ = false;
    point_.valid = false;
  }
}

// --- Script ----------------------------------------------------------------

namespace {

enum class Action { Tap, Flick, Down, Move, Up, Home, Key, Power, Wait, Shot, Quit, Card, Serial, Battery, Charging, Usb, Flash };

struct Step {
  uint32_t atMs;
  Action action;
  int x = 0, y = 0;
  int x2 = -1, y2 = -1;  // FLICK's end
  uint32_t holdMs = 80;
  uint8_t button = 0;
  std::string text;
  std::regex pattern;
};

[[noreturn]] void fail(int code, const std::string& msg) {
  std::fflush(stdout);
  std::fprintf(stderr, "sim: %s\n", msg.c_str());
  std::exit(code);
}

// QUIT, or a restart the firmware asked for: checks the card was never asked
// for a change outside its folder, prints the refresh counts, and exits 0.
[[noreturn]] void finishRun(const char* why) {
  std::fflush(stdout);
  if (sim::sdCard().outsideCalls)
    fail(4, "the firmware asked the card for " + std::to_string(sim::sdCard().outsideCalls) +
                " change(s) outside its folder");
  if (net::radioIsOn()) fail(6, "the radio was left on");
  std::string extra;
  if (sim::grayPasses) extra += " gray_passes=" + std::to_string(sim::grayPasses);
  if (sim::windowRefreshes) extra += " window_refreshes=" + std::to_string(sim::windowRefreshes);
  if (sim::asyncRefreshes) extra += " async_refreshes=" + std::to_string(sim::asyncRefreshes);
  std::fprintf(stderr, "sim: t=%u %s full_refreshes=%u fast_refreshes=%u%s\n", sim::clockMs, why,
               sim::fullRefreshes, sim::fastRefreshes, extra.c_str());
  std::exit(0);
}

// Decimal digits only, at most 2^32 - 1. Anything else, including a value
// that would overflow, returns false so the caller exits 2.
bool parseUint(const std::string& s, uint32_t& out) {
  if (s.empty()) return false;
  uint64_t v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + static_cast<uint64_t>(c - '0');
    if (v > UINT32_MAX) return false;
  }
  out = static_cast<uint32_t>(v);
  return true;
}

// The virtual clock is 32-bit. A sum past 2^32 - 1 ms is a script error.
uint32_t addMs(uint32_t a, uint32_t b, size_t stepIndex, const char* what) {
  const uint64_t sum = static_cast<uint64_t>(a) + b;
  if (sum > UINT32_MAX)
    fail(2, "step " + std::to_string(stepIndex + 1) + " " + what + " passes the 32-bit virtual clock");
  return static_cast<uint32_t>(sum);
}

std::vector<Step> parseScript(const std::string& text) {
  std::vector<Step> steps;
  std::string normalized = text;
  for (char& c : normalized)
    if (c == '\n') c = ';';
  std::stringstream ss(normalized);
  std::string item;
  while (std::getline(ss, item, ';')) {
    const size_t first = item.find_first_not_of(" \t\r");
    if (first == std::string::npos || item[first] == '#') continue;
    item = item.substr(first, item.find_last_not_of(" \t\r") - first + 1);
    const size_t c1 = item.find(':');
    Step st;
    if (c1 == std::string::npos || !parseUint(item.substr(0, c1), st.atMs)) fail(2, "bad step: " + item);
    std::string rest = item.substr(c1 + 1);
    const size_t c2 = rest.find(':');
    const std::string key = rest.substr(0, c2);
    const std::string arg = c2 == std::string::npos ? "" : rest.substr(c2 + 1);
    if (key == "TAP") {
      st.action = Action::Tap;
      std::vector<uint32_t> v;
      std::stringstream as(arg);
      std::string n;
      while (std::getline(as, n, ',')) {
        uint32_t u;
        if (!parseUint(n, u)) fail(2, "bad TAP: " + item);
        v.push_back(u);
      }
      if (v.size() < 2 || v.size() > 3) fail(2, "bad TAP: " + item);
      if (v[0] >= static_cast<uint32_t>(probe::kPortraitW) || v[1] >= static_cast<uint32_t>(probe::kPortraitH))
        fail(2, "TAP off the screen: " + item);
      st.x = static_cast<int>(v[0]);
      st.y = static_cast<int>(v[1]);
      if (v.size() == 3) st.holdMs = v[2];
    } else if (key == "FLICK") {
      st.action = Action::Flick;
      st.holdMs = 120;
      std::vector<uint32_t> v;
      std::stringstream as(arg);
      std::string n;
      while (std::getline(as, n, ',')) {
        uint32_t u;
        if (!parseUint(n, u)) fail(2, "bad FLICK: " + item);
        v.push_back(u);
      }
      if (v.size() < 4 || v.size() > 5) fail(2, "bad FLICK: " + item);
      for (int k = 0; k < 4; ++k)
        if (v[k] >= static_cast<uint32_t>(k % 2 ? probe::kPortraitH : probe::kPortraitW))
          fail(2, "FLICK off the screen: " + item);
      st.x = static_cast<int>(v[0]);
      st.y = static_cast<int>(v[1]);
      st.x2 = static_cast<int>(v[2]);
      st.y2 = static_cast<int>(v[3]);
      if (v.size() == 5) st.holdMs = v[4];
      if (st.holdMs == 0) fail(2, "bad FLICK: " + item);
    } else if (key == "DOWN" || key == "MOVE") {
      st.action = key == "DOWN" ? Action::Down : Action::Move;
      std::vector<uint32_t> v;
      std::stringstream as(arg);
      std::string n;
      while (std::getline(as, n, ',')) {
        uint32_t u;
        if (!parseUint(n, u)) fail(2, "bad " + key + ": " + item);
        v.push_back(u);
      }
      if (v.size() < 2 || v.size() > (key == "MOVE" ? 3u : 2u)) fail(2, "bad " + key + ": " + item);
      if (v[0] >= static_cast<uint32_t>(probe::kPortraitW) || v[1] >= static_cast<uint32_t>(probe::kPortraitH))
        fail(2, key + " off the screen: " + item);
      st.x = static_cast<int>(v[0]);
      st.y = static_cast<int>(v[1]);
      st.holdMs = v.size() == 3 ? v[2] : 0;
    } else if (key == "UP") {
      st.action = Action::Up;
    } else if (key == "HOME") {
      st.action = Action::Home;
      if (!arg.empty() && !parseUint(arg, st.holdMs)) fail(2, "bad HOME: " + item);
    } else if (key == "POWER") {
      st.action = Action::Power;
      st.button = InputManager::BTN_POWER;
      if (!arg.empty() && !parseUint(arg, st.holdMs)) fail(2, "bad POWER: " + item);
    } else if (key == "KEY") {
      st.action = Action::Key;
      const size_t comma = arg.find(',');
      const std::string name = arg.substr(0, comma);
      if (name == "LEFT") {
        st.button = InputManager::BTN_UP;  // FreeInk maps the X4 Pro's Left key to BTN_UP
      } else if (name == "RIGHT") {
        st.button = InputManager::BTN_DOWN;
      } else {
        fail(2, "bad KEY: " + item);
      }
      if (comma != std::string::npos && !parseUint(arg.substr(comma + 1), st.holdMs)) fail(2, "bad KEY: " + item);
    } else if (key == "WAIT") {
      st.action = Action::Wait;
      st.text = arg;
      try {
        st.pattern = std::regex(arg, std::regex::ECMAScript);
      } catch (const std::regex_error& e) {
        fail(2, "bad WAIT pattern \"" + arg + "\": " + e.what());
      }
    } else if (key == "SHOT") {
      st.action = Action::Shot;
      st.text = arg;
      if (arg.empty()) fail(2, "SHOT needs a path: " + item);
    } else if (key == "QUIT") {
      st.action = Action::Quit;
    } else if (key == "CARD") {
      st.action = Action::Card;
      if (arg != "out" && arg != "in") fail(2, "bad CARD: " + item);
      st.text = arg;
    } else if (key == "SERIAL") {
      st.action = Action::Serial;
      st.text = arg;
    } else if (key == "BATTERY") {
      st.action = Action::Battery;
      uint32_t level = 0;
      if (arg == "none") {
        st.x = -1;
      } else if (parseUint(arg, level) && level <= 100) {
        st.x = static_cast<int>(level);
      } else {
        fail(2, "bad BATTERY: " + item);
      }
    } else if (key == "CHARGING") {
      st.action = Action::Charging;
      if (arg != "on" && arg != "off") fail(2, "bad CHARGING: " + item);
      st.x = arg == "on" ? 1 : 0;
    } else if (key == "USB") {
      st.action = Action::Usb;
      if (arg != "on" && arg != "off") fail(2, "bad USB: " + item);
      st.x = arg == "on" ? 1 : 0;
    } else if (key == "FLASH") {
      st.action = Action::Flash;
      if (arg != "full" && arg != "room") fail(2, "bad FLASH: " + item);
      st.x = arg == "full" ? 1 : 0;
    } else {
      fail(2, "unknown action: " + item);
    }
    steps.push_back(std::move(st));
  }
  return steps;
}

bool parseTruth(const std::string& code) {
  if (code.size() != 3) return false;
  const char s = code[0], x = code[1], y = code[2];
  if ((s != 'S' && s != '-') || (x != 'X' && x != '-') || (y != 'Y' && y != '-')) return false;
  sim::truthSwap = s == 'S';
  sim::truthFlipX = x == 'X';
  sim::truthFlipY = y == 'Y';
  return true;
}

void saveShot(const std::string& path) {
  const int widthBytes = (BoardConfig::ACTIVE.displayWidth + 7) / 8;
  bool ok;
  if (sim::glassGray) {
    ok = probe_png::writeHeldGrayPng(path, sim::glassLsb.data(), sim::glassMsb.data(), widthBytes, sim::held);
  } else {
    ok = probe_png::writeHeldPng(path, sim::glass.data(), widthBytes, sim::held);
  }
  if (!ok) fail(2, "cannot write " + path);
  std::fflush(stdout);
  std::fprintf(stderr, "sim: t=%u shot %s\n", sim::clockMs, path.c_str());
}

// The script's state, run by pumpScript() before each loop() and while
// the firmware is in light sleep.
std::vector<Step> steps;
uint32_t waitTimeoutMs = 30000;
size_t stepIndex = 0;
uint32_t segmentStart = 0;
size_t logCursor = 0;    // WAIT searches lines from here
uint32_t waitSince = 0;  // when the current WAIT started waiting
bool waiting = false;

// Runs every step that is due now, in order, up to a WAIT that has not
// matched yet or a step that is not due.
void runDueSteps() {
  while (stepIndex < steps.size()) {
    const Step& st = steps[stepIndex];
    const uint32_t due = addMs(segmentStart, st.atMs, stepIndex, "due time");
    if (st.action == Action::Wait) {
      if (sim::clockMs < due) break;
      if (!waiting) {
        waiting = true;
        waitSince = sim::clockMs;
      }
      size_t hit = sim::logLines.size();
      for (size_t i = logCursor; i < sim::logLines.size(); ++i)
        if (std::regex_search(sim::logLines[i].text, st.pattern)) {
          hit = i;
          break;
        }
      if (hit == sim::logLines.size()) {
        if (sim::clockMs - waitSince > waitTimeoutMs)
          fail(1, "t=" + std::to_string(sim::clockMs) + " WAIT timed out: " + st.text);
        break;
      }
      waiting = false;
      logCursor = hit + 1;
      segmentStart = sim::clockMs;
      ++stepIndex;
      continue;
    }
    if (sim::clockMs < due) break;
    switch (st.action) {
      case Action::Move:
      case Action::Up: {
        // Of the touch the last DOWN put down.
        sim::Contact* c = nullptr;
        for (sim::Contact& k : sim::contacts)
          if (k.kind == sim::ContactKind::Touch && k.end == sim::kNoEnd) c = &k;
        if (!c || due <= c->start) fail(2, "MOVE or UP with no DOWN before it");
        logCursor = sim::logLines.size();
        if (st.action == Action::Up) {
          c->end = due;
          break;
        }
        uint16_t x = 0, y = 0;
        sim::touchAt(due, x, y);
        c->rawX = x;
        c->rawY = y;
        sim::portraitToRaw(st.x, st.y, c->rawX2, c->rawY2);
        c->moveStart = due;
        c->moveEnd = addMs(due, st.holdMs, stepIndex, "move's end");
        break;
      }
      case Action::Down:
      case Action::Tap:
      case Action::Flick:
      case Action::Home:
      case Action::Key:
      case Action::Power: {
        // The contact starts when it was due, even if the firmware was
        // blocked in a refresh then: the finger does not wait for it.
        const uint32_t end =
            st.action == Action::Down ? sim::kNoEnd : addMs(due, st.holdMs, stepIndex, "release time");
        const bool touch = st.action == Action::Tap || st.action == Action::Flick || st.action == Action::Down;
        const sim::ContactKind kind = touch                       ? sim::ContactKind::Touch
                                      : st.action == Action::Home ? sim::ContactKind::Home
                                                                  : sim::ContactKind::Button;
        sim::Contact c{due, end, kind, 0, 0, st.button, 0, 0, due, end};
        if (touch) {
          sim::portraitToRaw(st.x, st.y, c.rawX, c.rawY);
          c.rawX2 = c.rawX;
          c.rawY2 = c.rawY;
        }
        if (st.action == Action::Flick) sim::portraitToRaw(st.x2, st.y2, c.rawX2, c.rawY2);
        sim::contacts.push_back(c);
        logCursor = sim::logLines.size();
        break;
      }
      case Action::Shot:
        saveShot(st.text);
        break;
      case Action::Card:
        if (st.text == "out") {
          sim::sdCard().pullOut();
        } else {
          sim::sdCard().putBack();
        }
        std::fflush(stdout);
        std::fprintf(stderr, "sim: t=%u card %s\n", sim::clockMs, st.text.c_str());
        break;
      case Action::Serial:
        sim::serialIn += st.text + "\n";
        break;
      case Action::Battery:
        sim::batteryLevel = st.x;
        std::fflush(stdout);
        std::fprintf(stderr, "sim: t=%u battery %d\n", sim::clockMs, st.x);
        break;
      case Action::Charging:
        sim::chargingNow = st.x == 1;
        std::fflush(stdout);
        std::fprintf(stderr, "sim: t=%u charging %d\n", sim::clockMs, st.x);
        break;
      case Action::Usb:
        sim::usbHostNow = st.x == 1;
        std::fflush(stdout);
        std::fprintf(stderr, "sim: t=%u usb %d\n", sim::clockMs, st.x);
        break;
      case Action::Flash:
        sim::flashFullNow = st.x == 1;
        std::fflush(stdout);
        std::fprintf(stderr, "sim: t=%u flash %s\n", sim::clockMs, st.x == 1 ? "full" : "room");
        break;
      case Action::Quit:
        finishRun("quit");
      case Action::Wait:
        break;
    }
    ++stepIndex;
  }
}

}  // namespace

namespace sim {
void pumpScript() { runDueSteps(); }
[[noreturn]] void endRun(const char* why) { finishRun(why); }
}  // namespace sim

int main(int argc, char** argv) {
  std::string script;
  uint32_t maxMs = 600000;
  for (int i = 1; i < argc; ++i) {
    const std::string a = argv[i];
    auto next = [&]() -> std::string {
      if (i + 1 >= argc) fail(2, "missing value for " + a);
      return argv[++i];
    };
    if (a == "--script") {
      script = next();
    } else if (a == "--script-file") {
      const std::string path = next();
      std::ifstream f(path);
      if (!f) fail(2, "cannot read " + path);
      std::stringstream b;
      b << f.rdbuf();
      script = b.str();
    } else if (a == "--flash-dir") {
      sim::flashFolder = next();
    } else if (a == "--flash-unreadable") {
      sim::flashIsUnreadable = true;
    } else if (a == "--sd-card") {
      const std::string mode = next();
      if (!fake_card::parseMode(mode, sim::sdCard().mode)) fail(2, "unknown --sd-card mode " + mode);
    } else if (a == "--card-dir") {
      sim::sdCard().hostDir = next();
      sim::sdCard().loadHost();
    } else if (a == "--battery") {
      const std::string v = next();
      uint32_t level;
      if (v == "none") {
        sim::batteryLevel = -1;
      } else if (parseUint(v, level) && level <= 100) {
        sim::batteryLevel = static_cast<int>(level);
      } else {
        fail(2, "bad --battery " + v);
      }
    } else if (a == "--charging") {
      sim::chargingNow = true;
    } else if (a == "--usb") {
      sim::usbHostNow = true;
    } else if (a == "--gauge-profile") {
      if (next() != "none") fail(2, "--gauge-profile takes only none");
      sim::gaugeHasProfile = false;
    } else if (a == "--clock-chip") {
      const std::string v = next();
      if (v == "none") {
        sim::clockChipKind = sim::ClockChipModel::None;
      } else if (v == "unset") {
        sim::clockChipKind = sim::ClockChipModel::Unset;
      } else {
        fail(2, "--clock-chip takes none or unset");
      }
    } else if (a == "--wifi") {
      const std::string v = next();
      if (v == "joins") {
        sim::wifiModel = sim::WifiModel::Joins;
      } else if (v == "no-network") {
        sim::wifiModel = sim::WifiModel::NoNetwork;
      } else {
        fail(2, "--wifi takes joins or no-network");
      }
    } else if (a == "--mac") {
      // A Mac the lookup finds: "Placeholder Mac=127.0.0.1:7820".
      const std::string v = next();
      const size_t eq = v.rfind('='), colon = v.rfind(':');
      if (eq == std::string::npos || colon == std::string::npos || colon < eq) fail(2, "--mac takes NAME=HOST:PORT");
      sim::modelMacs.push_back({v.substr(0, eq), v.substr(eq + 1, colon - eq - 1),
                                static_cast<uint16_t>(std::atoi(v.c_str() + colon + 1))});
    } else if (a == "--pair-code") {
      sim::pairCodeOption = next();
      if (sim::pairCodeOption.size() != 6 || sim::pairCodeOption.find_first_not_of("0123456789") != std::string::npos)
        fail(2, "--pair-code takes six digits");
    } else if (a == "--splash") {
      sim::splashOption = true;
    } else if (a == "--keep-nvs") {
      sim::keepNvsOption = true;
    } else if (a == "--slept-ms") {
      if (!parseUint(next(), sim::sleptMsOption)) fail(2, "bad --slept-ms");
    } else if (a == "--touch-truth") {
      const std::string code = next();
      if (!parseTruth(code)) fail(2, "touch truth must be like S-Y: " + code);
    } else if (a == "--wait-timeout-ms") {
      if (!parseUint(next(), waitTimeoutMs)) fail(2, "bad --wait-timeout-ms");
    } else if (a == "--max-ms") {
      if (!parseUint(next(), maxMs) || maxMs > INT32_MAX) fail(2, "bad --max-ms");
    } else {
      fail(2, "unknown option " + a);
    }
  }
  steps = parseScript(script);
  std::setvbuf(stdout, nullptr, _IOLBF, 0);

  sim::inSetup = true;
  setup();
  sim::inSetup = false;

  for (;;) {
    runDueSteps();
    if (sim::clockMs > maxMs) fail(3, "t=" + std::to_string(sim::clockMs) + " no QUIT before --max-ms");
    loop();
  }
}

void esp_restart() { finishRun("restart"); }

uint32_t esp_random() { return ++sim::randomCount; }

int HostSerial::available() { return static_cast<int>(sim::serialIn.size()); }

int HostSerial::read() {
  if (sim::serialIn.empty()) return -1;
  const int c = static_cast<unsigned char>(sim::serialIn[0]);
  sim::serialIn.erase(0, 1);
  return c;
}
