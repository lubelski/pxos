// Host tests for src/dev/dev_command.h: developer mode's serial commands
// are read as documented (docs/developer-mode.md), refused when malformed
// or off, and the screenshot is packed, checksummed and encoded as the Mac
// script (scripts/device.py) reads it.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/dev/dev_command.h"

using namespace dev;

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

bool ok(const char* text, Command& c) {
  const char* why = nullptr;
  const bool r = parse(text, c, why);
  if (r) CHECK(why != nullptr && why[0] == '\0');
  return r;
}

// Refused, with `want` as the reason.
bool refused(const char* text, const char* want) {
  Command c;
  c.name = "untouched";
  const char* why = nullptr;
  const bool r = parse(text, c, why);
  return !r && why != nullptr && std::strcmp(why, want) == 0 && c.name == "untouched";
}

void test_simple_commands() {
  Command c;
  CHECK(ok("status", c) && c.kind == Kind::Status);
  CHECK(ok("screen", c) && c.kind == Kind::Screen);
  CHECK(ok("home", c) && c.kind == Kind::Home);
  CHECK(ok("  home  ", c) && c.kind == Kind::Home);
  CHECK(refused("", "unknown"));
  CHECK(refused("status now", "unknown"));
  CHECK(refused("reboot", "unknown"));
  CHECK(refused("Home", "unknown"));
  CHECK(std::strcmp(kindName(Kind::Settle), "settle") == 0);
  CHECK(std::strcmp(kindName(Kind::Shot), "shot") == 0);
}

void test_tap_and_hold() {
  Command c;
  CHECK(ok("tap 240 128", c) && c.kind == Kind::Tap && c.x == 240 && c.y == 128 && c.ms == kTapMs);
  CHECK(ok("tap 0 0", c) && c.x == 0 && c.y == 0);
  CHECK(ok("hold 10 20 2500", c) && c.kind == Kind::Hold && c.x == 10 && c.y == 20 && c.ms == 2500);
  CHECK(ok("hold 10 20 10000", c) && c.ms == kMaxHoldMs);
  CHECK(refused("hold 10 20 10001", "too_long"));
  CHECK(refused("hold 10 20 0", "bad_number"));
  // A flick: down at one point, lifted at another (the 5-way navigator).
  CHECK(ok("flick 240 752 240 712", c) && c.kind == Kind::Flick && c.x == 240 && c.y == 752 && c.x2 == 240 &&
        c.y2 == 712 && c.ms == kFlickMs);
  CHECK(ok("flick 240 752 280 752 90", c) && c.x2 == 280 && c.ms == 90);
  CHECK(refused("flick 240 752 240", "unknown"));
  CHECK(refused("flick 240 752 240 x", "bad_number"));
  CHECK(refused("flick 1 2 3 4 10001", "too_long"));
  CHECK(std::strcmp(kindName(Kind::Flick), "flick") == 0);
  // A touch that stays down, moved, and lifted.
  CHECK(ok("down 462 150", c) && c.kind == Kind::Down && c.x == 462 && c.y == 150);
  CHECK(ok("move 462 400", c) && c.kind == Kind::Move && c.x == 462 && c.y == 400 && c.ms == 0);
  CHECK(ok("move 462 400 600", c) && c.ms == 600);
  CHECK(ok("up", c) && c.kind == Kind::Up);
  CHECK(refused("down 462", "unknown") && refused("down 462 150 80", "unknown") && refused("up 1", "unknown"));
  CHECK(refused("down 462 x", "bad_number") && refused("move 462 400 x", "bad_number"));
  CHECK(refused("move 462 400 10001", "too_long"));
  for (const Kind k : {Kind::Down, Kind::Move, Kind::Up}) CHECK(!allowedWhenOff(k));
  CHECK(std::strcmp(kindName(Kind::Down), "down") == 0 && std::strcmp(kindName(Kind::Move), "move") == 0 &&
        std::strcmp(kindName(Kind::Up), "up") == 0);
  // The watchdog's and the core dump's tests: a hang and a crash, each a
  // word alone, and never with developer mode off.
  CHECK(ok("hang", c) && c.kind == Kind::Hang && ok("crash", c) && c.kind == Kind::Crash);
  CHECK(refused("hang 5", "unknown") && refused("crash now", "unknown"));
  CHECK(!allowedWhenOff(Kind::Hang) && !allowedWhenOff(Kind::Crash));
  CHECK(std::strcmp(kindName(Kind::Hang), "hang") == 0 && std::strcmp(kindName(Kind::Crash), "crash") == 0);
  CHECK(refused("tap 240", "unknown"));
  CHECK(refused("tap 240 128 5", "unknown"));
  CHECK(refused("tap -1 5", "bad_number"));
  CHECK(refused("tap 1.5 5", "bad_number"));
  CHECK(refused("tap 240 x", "bad_number"));
  CHECK(refused("tap 10001 5", "bad_number"));
  CHECK(refused("hold 1 2", "unknown"));
}

void test_press() {
  Command c;
  CHECK(ok("press left", c) && c.kind == Kind::Press && c.button == Button::Left);
  CHECK(ok("press right", c) && c.button == Button::Right);
  CHECK(ok("press bottom", c) && c.button == Button::Bottom);
  CHECK(ok("press power", c) && c.button == Button::Power);
  CHECK(ok("press power-long", c) && c.button == Button::PowerLong);
  CHECK(ok("press bottom-long", c) && c.button == Button::BottomLong);
  CHECK(std::strcmp(buttonName(Button::BottomLong), "bottom-long") == 0);
  // The device bar's slots went with it.
  CHECK(refused("press slot 1", "bad_button"));
  CHECK(refused("press bottom-long now", "bad_button"));
  CHECK(refused("press up", "bad_button"));
  CHECK(refused("press left now", "bad_button"));
  CHECK(refused("press", "unknown"));
  CHECK(std::strcmp(buttonName(Button::PowerLong), "power-long") == 0);
}

void test_open() {
  Command c;
  CHECK(ok("open Sync", c) && c.kind == Kind::Open && c.name == "Sync");
  CHECK(ok("open  Two Words ", c) && c.name == "Two Words");
  CHECK(refused("open", "no_name"));
  CHECK(refused("open   ", "no_name"));
  CHECK(ok("apps", c) && c.kind == Kind::Apps && c.name.empty());
  CHECK(ok("apps put counter main.lua 2d2d", c) && c.kind == Kind::Apps && c.name == "put counter main.lua 2d2d");
}

void test_settle_and_shot() {
  Command c;
  CHECK(ok("settle", c) && c.kind == Kind::Settle && c.ms == kDefaultSettleMs);
  CHECK(ok("settle 500", c) && c.ms == 500);
  CHECK(ok("shot", c) && c.kind == Kind::Shot && c.ms == kDefaultSettleMs);
  CHECK(ok("shot 120000", c) && c.ms == kMaxSettleMs);
  CHECK(refused("shot 120001", "too_long"));
  CHECK(refused("settle 0", "bad_number"));
  CHECK(refused("settle 1 2", "unknown"));
}

void test_gating() {
  // Off: only status answers; every command that acts or reads the screen
  // is refused.
  CHECK(allowedWhenOff(Kind::Status));
  for (const Kind k : {Kind::Screen, Kind::Tap, Kind::Hold, Kind::Press, Kind::Open, Kind::Home, Kind::Settle,
                       Kind::Shot, Kind::Flick})
    CHECK(!allowedWhenOff(k));
}

void test_pack() {
  // Mono: a tone's top bit, MSB first, 1 for white.
  const uint8_t row[16] = {0xFF, 0x00, 0xFF, 0x00, 0xFF, 0xFF, 0xFF, 0xFF,
                           0x00, 0x00, 0x00, 0x00, 0x80, 0x7F, 0xAA, 0x55};
  std::vector<uint8_t> m = packShot(row, 8, 2, 1);
  CHECK(m.size() == 2 && m[0] == 0xAF && m[1] == 0x0A);
  // Gray: a tone's level, 0 black to 3 white.
  std::vector<uint8_t> g = packShot(row, 8, 2, 2);
  CHECK(g.size() == 4);
  CHECK(g[0] == 0xCC && g[1] == 0xFF && g[2] == 0x00 && g[3] == 0x99);  // 3030 3333 0000 2121
  // Gray levels by the panel's thresholds (ui::quantize4), not the top bits.
  const uint8_t edges[8] = {0x2A, 0x2B, 0x7F, 0x80, 0xD4, 0xD5, 0x00, 0xFF};
  std::vector<uint8_t> e = packShot(edges, 8, 1, 2);
  CHECK(e.size() == 2 && e[0] == 0x16 && e[1] == 0xB3);  // 0 1 1 2, 2 3 0 3
  // A whole upright screen: 480 x 800 at 1 bit is 48000 bytes, 334 lines.
  std::vector<uint8_t> white(480 * 800, 0xFF);
  std::vector<uint8_t> w = packShot(white.data(), 480, 800, 1);
  CHECK(w.size() == 48000 && shotLines(w.size()) == 334);
  CHECK(packShot(white.data(), 800, 480, 2).size() == 96000);
  CHECK(shotLines(kShotLineBytes) == 1 && shotLines(kShotLineBytes + 1) == 2);
}

void test_base64_and_crc() {
  // RFC 4648's test vectors.
  const auto b64 = [](const char* s) { return base64(reinterpret_cast<const uint8_t*>(s), std::strlen(s)); };
  CHECK(b64("") == "");
  CHECK(b64("f") == "Zg==");
  CHECK(b64("fo") == "Zm8=");
  CHECK(b64("foo") == "Zm9v");
  CHECK(b64("foob") == "Zm9vYg==");
  CHECK(b64("fooba") == "Zm9vYmE=");
  CHECK(b64("foobar") == "Zm9vYmFy");
  const uint8_t all[3] = {0xFB, 0xFF, 0xBF};
  CHECK(base64(all, 3) == "+/+/");
  // A full line's worth is 192 characters.
  std::vector<uint8_t> line(kShotLineBytes, 0x5A);
  CHECK(base64(line.data(), line.size()).size() == 192);
  // zlib's CRC-32 of "123456789" is cbf43926.
  CHECK(crc32(reinterpret_cast<const uint8_t*>("123456789"), 9) == 0xCBF43926u);
  CHECK(crc32(nullptr, 0) == 0);
}

}  // namespace

int main() {
  test_simple_commands();
  test_tap_and_hold();
  test_press();
  test_open();
  test_settle_and_shot();
  test_gating();
  test_pack();
  test_base64_and_crc();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
