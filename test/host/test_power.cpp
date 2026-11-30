// Host tests for src/power/power.h: the power button, the auto-sleep timer,
// the clock chip's registers, the time asleep, the sleep record's round
// trip, and the last sleep and wake lines. The App's side of sleep (the sleep screen, wake and restore) is in
// test_ui.cpp.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../../src/power/power.h"
#include "../../src/ui/clock.h"

using namespace power;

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

// Polls the button every 5 ms, as the firmware does, from `from` to `to`
// with the level `down`. Returns the last press it finished, and its time.
Press hold(PowerButton& b, bool down, uint32_t from, uint32_t to, uint32_t& heldMs) {
  Press got = Press::None;
  heldMs = 0;
  for (uint32_t t = from; t < to; t += 5) {
    uint32_t h;
    const Press p = b.update(down, t, h);
    if (p != Press::None) {
      got = p;
      heldMs = h;
    }
  }
  return got;
}

void test_power_button() {
  uint32_t held;
  {
    // A short press counts once, when the button comes up, with the time
    // it was down.
    PowerButton b;
    CHECK(hold(b, false, 0, 100, held) == Press::None);
    CHECK(hold(b, true, 100, 180, held) == Press::None);
    CHECK(b.down());
    CHECK(hold(b, false, 180, 400, held) == Press::Short);
    CHECK(held == 80);
    CHECK(!b.down());
    CHECK(hold(b, false, 400, 800, held) == Press::None);
  }
  {
    // 3 s or more is a long press.
    PowerButton b;
    hold(b, false, 0, 100, held);
    hold(b, true, 100, 100 + kLongPressMs - 5, held);
    CHECK(hold(b, false, 100 + kLongPressMs - 5, 4000, held) == Press::Short);
    CHECK(held == kLongPressMs - 5);
    hold(b, true, 4000, 4000 + kLongPressMs, held);
    CHECK(hold(b, false, 4000 + kLongPressMs, 8000, held) == Press::Long);
    CHECK(held == kLongPressMs);
  }
  {
    // A blip shorter than the debounce is not a press.
    PowerButton b;
    hold(b, false, 0, 100, held);
    hold(b, true, 100, 100 + kPowerDebounceMs - 10, held);
    CHECK(!b.down());
    CHECK(hold(b, false, 100 + kPowerDebounceMs - 10, 400, held) == Press::None);
  }
  {
    // The press that woke the device, still down at the wake, is not a
    // press. The next one is.
    PowerButton b;
    b.ignoreUntilUp();
    CHECK(hold(b, true, 0, 500, held) == Press::None);
    CHECK(b.ignoring() && b.down());
    CHECK(hold(b, false, 500, 700, held) == Press::None);
    CHECK(!b.ignoring());
    hold(b, true, 700, 800, held);
    CHECK(hold(b, false, 800, 900, held) == Press::Short);
  }
  {
    // A wake press already up by the first poll: the next press counts.
    PowerButton b;
    b.ignoreUntilUp();
    CHECK(hold(b, false, 0, 100, held) == Press::None);
    CHECK(!b.ignoring());
    hold(b, true, 100, 200, held);
    CHECK(hold(b, false, 200, 300, held) == Press::Short);
  }
  CHECK(std::strcmp(pressName(Press::Long), "long") == 0);
  CHECK(std::strcmp(causeName(Cause::Auto), "auto") == 0);
  CHECK(std::strcmp(stageName(Stage::Deep), "deep") == 0);
}

void test_auto_sleep() {
  AutoSleep a;
  a.activity(1000);
  CHECK(!a.due(1000 + 2 * 60000 - 1, 2, false));
  CHECK(a.due(1000 + 2 * 60000, 2, false));
  // Held off while a refresh or a write is under way.
  CHECK(!a.due(1000 + 2 * 60000, 2, true));
  // Never.
  CHECK(!a.due(1000 + 600 * 60000u, 0, false));
  // A touch starts the wait again.
  a.activity(100000);
  CHECK(!a.due(1000 + 2 * 60000, 2, false));
  CHECK(a.idleMs(100000 + 5) == 5);
  CHECK(a.due(100000 + 2 * 60000, 2, false));
  // Every choice.
  for (int m : {1, 2, 5, 10}) {
    a.activity(0);
    CHECK(!a.due(static_cast<uint32_t>(m) * 60000 - 1, m, false));
    CHECK(a.due(static_cast<uint32_t>(m) * 60000, m, false));
  }
  // Across the 32-bit wrap of millis(), about every 49.7 days.
  a.activity(0xFFFFF000u);
  CHECK(!a.due(0x00001000u, 1, false));
  CHECK(a.due(0xFFFFF000u + 60000u, 1, false));
}

void test_clock_chip() {
  // 2026-11-29 15:04:05, BCD, as a PCF8563 holds it, weekday Sunday.
  uint8_t r[kClockChipRegisters] = {0x00, 0x00, 0x05, 0x04, 0x15, 0x29, 0x00, 0x11, 0x26};
  int64_t s = 0;
  CHECK(decodeClockChip(r, s));
  CHECK(s == ui::toSeconds({2026, 11, 29, 15, 4, 5}));
  char buf[24];
  formatClockChip(true, s, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "2026-11-29T15:04:05") == 0);
  formatClockChip(false, s, buf, sizeof(buf));
  CHECK(std::strcmp(buf, "none") == 0);
  // The century bit and the unused bits are ignored.
  uint8_t c[kClockChipRegisters];
  std::memcpy(c, r, sizeof(c));
  c[0x07] |= 0x80;
  c[0x03] |= 0x80;
  CHECK(decodeClockChip(c, s) && s == ui::toSeconds({2026, 11, 29, 15, 4, 5}));
  // STOP, VL, a digit that is not BCD, and dates that do not exist.
  std::memcpy(c, r, sizeof(c));
  c[0x00] = 0x20;
  CHECK(!decodeClockChip(c, s));
  std::memcpy(c, r, sizeof(c));
  c[0x02] |= 0x80;
  CHECK(!decodeClockChip(c, s));
  std::memcpy(c, r, sizeof(c));
  c[0x03] = 0x5A;
  CHECK(!decodeClockChip(c, s));
  std::memcpy(c, r, sizeof(c));
  c[0x05] = 0x30, c[0x07] = 0x02;  // 30 February
  CHECK(!decodeClockChip(c, s));
  std::memcpy(c, r, sizeof(c));
  c[0x07] = 0x13;
  CHECK(!decodeClockChip(c, s));
  std::memcpy(c, r, sizeof(c));
  c[0x04] = 0x24;
  CHECK(!decodeClockChip(c, s));
}

void test_slept_for() {
  // Both chip readings good: the chip's difference, in ms.
  Slept s = sleptFor(true, 1000, true, 1000 + 3600, 0, 3600ull * 1000000);
  CHECK(s.ms == 3600000 && std::strcmp(s.source, "chip") == 0);
  // The timer drifted 5% fast: the chip still decides.
  s = sleptFor(true, 1000, true, 1000 + 3600, 0, 3780ull * 1000000);
  CHECK(s.ms == 3600000 && std::strcmp(s.source, "chip") == 0);
  // A chip that went backwards, or far past the timer: the timer.
  s = sleptFor(true, 1000, true, 999, 0, 5000000);
  CHECK(s.ms == 5000 && std::strcmp(s.source, "timer") == 0);
  s = sleptFor(true, 1000, true, 1000 + 2 * 5 + 121, 0, 5000000);
  CHECK(s.ms == 5000 && std::strcmp(s.source, "timer") == 0);
  CHECK(std::strcmp(sleptFor(true, 1000, true, 1000 + 2 * 5 + 120, 0, 5000000).source, "chip") == 0);
  // Either reading missing: the timer.
  s = sleptFor(false, 0, true, 1000, 1000000, 8000000);
  CHECK(s.ms == 7000 && std::strcmp(s.source, "timer") == 0);
  s = sleptFor(true, 1000, false, 0, 1000000, 8000500);
  CHECK(s.ms == 7000 && std::strcmp(s.source, "timer") == 0);
  // A timer that went backwards (believed not to happen): nothing.
  s = sleptFor(false, 0, false, 0, 9000000, 1000000);
  CHECK(s.ms == 0);
}

// Writes a valid CRC over a changed record.
void reseal(uint8_t r[kSleepRecordBytes]) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < kSleepRecordBytes - 4; ++i) {
    c ^= r[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  c ^= 0xFFFFFFFFu;
  for (int b = 0; b < 4; ++b) r[kSleepRecordBytes - 4 + b] = static_cast<uint8_t>(c >> (8 * b));
}

void test_sleep_record() {
  CHECK(kSleepRecordBytes == 48);
  SleepRecord r;
  r.app.screen = 2;
  r.app.launcherPage = 1;
  r.app.memosPage = 1;
  r.app.prefsPanel = 3;
  r.app.placeholder = 22;
  r.app.memoId = 0x01020304;
  r.app.memoPage = 7;
  r.app.clockMs = ui::toSeconds({2026, 11, 29, 9, 41, 2}) * 1000 + 437;
  r.cause = Cause::Auto;
  r.chipOk = true;
  r.chipSeconds = ui::toSeconds({2026, 11, 29, 15, 4, 7});
  r.timerUs = 0x0123456789ABCDEFull;
  r.battery = 87;
  r.lowBatteryShown = true;
  uint8_t bytes[kSleepRecordBytes];
  encodeSleepRecord(r, bytes);
  SleepRecord back;
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back));
  CHECK(back == r);

  // No battery reading and no clock chip.
  SleepRecord n;
  n.app.clockMs = 1000;
  n.battery = -1;
  encodeSleepRecord(n, bytes);
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == n && back.battery == -1 && !back.chipOk);

  // Any single flipped bit is rejected, and the output is left alone.
  encodeSleepRecord(r, bytes);
  for (size_t i = 0; i < kSleepRecordBytes; ++i)
    for (int b = 0; b < 8; ++b) {
      uint8_t bad[kSleepRecordBytes];
      std::memcpy(bad, bytes, sizeof(bad));
      bad[i] ^= static_cast<uint8_t>(1u << b);
      SleepRecord out = n;
      CHECK(!decodeSleepRecord(bad, sizeof(bad), out));
      CHECK(out == n);
    }
  SleepRecord out = n;
  CHECK(!decodeSleepRecord(bytes, sizeof(bytes) - 1, out));
  CHECK(!decodeSleepRecord(nullptr, 0, out));
  // RTC memory as a power-on leaves it here: zeros.
  uint8_t zeros[kSleepRecordBytes] = {};
  CHECK(!decodeSleepRecord(zeros, sizeof(zeros), out));

  // Every Preferences panel comes back, the Keyboard panel (4) too, and
  // the battery's own cause.
  SleepRecord kb = r;
  kb.app.prefsPanel = 4;
  kb.cause = Cause::Battery;
  encodeSleepRecord(kb, bytes);
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == kb);
  encodeSleepRecord(r, bytes);

  // Values out of range, under a good CRC: screen, panel, app, cause,
  // the chip flag, the battery, the low-battery flag, and a clock before
  // 2000. A record of the first version is not read.
  const struct {
    size_t at;
    uint8_t value;
  } kBad[] = {{4, 1}, {5, 5}, {8, 5}, {9, 23}, {24, 3}, {25, 2}, {42, 101}, {42, 0xFE}, {43, 2}};
  for (const auto& k : kBad) {
    uint8_t bad[kSleepRecordBytes];
    std::memcpy(bad, bytes, sizeof(bad));
    bad[k.at] = k.value;
    reseal(bad);
    CHECK(!decodeSleepRecord(bad, sizeof(bad), out));
  }
  SleepRecord early = r;
  early.app.clockMs = -1;
  encodeSleepRecord(early, bytes);
  CHECK(!decodeSleepRecord(bytes, sizeof(bytes), out));
  CHECK(out == n);
}

void test_last_lines() {
  // RTC memory as a power-on leaves it: zeros, two empty lines.
  LastLines l;
  std::memset(&l, 0, sizeof(l));
  CHECK(l.sleep[0] == '\0' && l.wake[0] == '\0');

  l.slept("cause=button press=short t=2430");
  CHECK(std::strcmp(l.sleep, "cause=button press=short t=2430") == 0);
  CHECK(l.wake[0] == '\0');
  l.woke("stage=light cause=button ms_to_screen=1615 t=10657");
  CHECK(std::strcmp(l.wake, "stage=light cause=button ms_to_screen=1615 t=10657") == 0);
  CHECK(std::strcmp(l.sleep, "cause=button press=short t=2430") == 0);

  // The next sleep replaces the sleep line and drops the last wake's, so a
  // wake line never sits beside a later sleep's.
  l.slept("cause=auto press=none t=99000");
  CHECK(std::strcmp(l.sleep, "cause=auto press=none t=99000") == 0);
  CHECK(l.wake[0] == '\0');

  // Too long: cut to fit, ended.
  char longer[kLastLineBytes + 40];
  std::memset(longer, 'x', sizeof(longer) - 1);
  longer[sizeof(longer) - 1] = '\0';
  l.woke(longer);
  CHECK(std::strlen(l.wake) == kLastLineBytes - 1);
  l.woke(nullptr);
  CHECK(l.wake[0] == '\0');

  // The longest lines the firmware writes fit: every number at its widest,
  // and `from` at the most App::describe() is given (95 characters).
  char from[96];
  std::memset(from, 's', sizeof(from) - 1);
  from[sizeof(from) - 1] = '\0';
  char sleepLine[512];
  const int sleepLen = std::snprintf(
      sleepLine, sizeof(sleepLine),
      "cause=%s press=%s held_ms=%lu stage=%s idle_ms=%lu from=\"%s\" battery=%d charging=%d clock_chip=%s "
      "clock=%s t=%lu",
      "button", "short", 4294967295ul, "light", 4294967295ul, from, -1, 1, "2026-11-29T15:04:07",
      "2026-11-29T09:41:02", 4294967295ul);
  CHECK(sleepLen < static_cast<int>(kLastLineBytes));
  char wakeLine[512];
  const int wakeLen = std::snprintf(
      wakeLine, sizeof(wakeLine),
      "stage=light cause=button reset=deepsleep slept_ms=%lld slept_from=%s light_ms=%lu touch_ms=%lu "
      "battery=%d clock_chip=%s clock=%s ms_to_screen=%lu t=%lu",
      -9223372036854775807ll, "timer", 4294967295ul, 4294967295ul, -1, "2026-11-29T15:04:07",
      "2026-11-29T09:41:02", 4294967295ul, 4294967295ul);
  CHECK(wakeLen < static_cast<int>(kLastLineBytes));
}

}  // namespace

int main() {
  test_power_button();
  test_auto_sleep();
  test_clock_chip();
  test_slept_for();
  test_sleep_record();
  test_last_lines();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
