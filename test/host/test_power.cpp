// Host tests for src/power/power.h: the power button, the auto-sleep timer,
// the clock chip's registers, the time asleep, the sleep record's round
// trip, the last sleep and wake lines, and the crash summary's log line
// (crash_report.h). The App's side of sleep (the sleep screen, wake and restore) is in
// test_ui.cpp.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "../../src/power/crash_report.h"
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
    // Under 2 s is a short press, on release. Held 2 s it is a long press
    // at once, while still down, and its release is nothing.
    CHECK(kLongPressMs == 2000);
    PowerButton b;
    hold(b, false, 0, 100, held);
    CHECK(hold(b, true, 100, 100 + kLongPressMs - 5, held) == Press::None);
    CHECK(hold(b, false, 100 + kLongPressMs - 5, 4000, held) == Press::Short);
    CHECK(held == kLongPressMs - 5);
    CHECK(hold(b, true, 4000, 4000 + kLongPressMs, held) == Press::None);
    CHECK(hold(b, true, 4000 + kLongPressMs, 4000 + kLongPressMs + 5, held) == Press::Long);
    CHECK(held == kLongPressMs);
    CHECK(b.down());
    // Held on for seconds more: still the one long press.
    CHECK(hold(b, true, 4000 + kLongPressMs + 5, 9000, held) == Press::None);
    CHECK(hold(b, false, 9000, 9500, held) == Press::None);
    CHECK(!b.down());
    // The next press is new.
    hold(b, true, 9500, 9600, held);
    CHECK(hold(b, false, 9600, 9700, held) == Press::Short);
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
  // Activity later than `now`, as when something in a pass of the main loop
  // records it with a fresh millis(): no idle time, not 49.7 days.
  a.activity(9825);
  CHECK(a.idleMs(9800) == 0);
  CHECK(!a.due(9800, 1, false));
  CHECK(!a.due(9800, 10, false));
  // The wait runs from that activity, and still ends.
  CHECK(!a.due(9825 + 60000 - 1, 1, false));
  CHECK(a.due(9825 + 60000, 1, false));
  CHECK(a.due(9825 + 60u * 60000u, 10, false));
  // The same with the wrap between the two.
  a.activity(0x00000010u);
  CHECK(a.idleMs(0xFFFFFFF0u) == 0);
  CHECK(!a.due(0xFFFFFFF0u, 1, false));
  CHECK(a.due(0x00000010u + 60000u, 1, false));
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

void test_clock_chip_write() {
  // The time registers for 2026-11-29 15:04:05, a Sunday: what the chip
  // reads back as that time, with VL and the century bit clear.
  uint8_t t[kClockChipTimeRegisters];
  encodeClockChip(ui::toSeconds({2026, 11, 29, 15, 4, 5}), t);
  const uint8_t want[kClockChipTimeRegisters] = {0x05, 0x04, 0x15, 0x29, 0x00, 0x11, 0x26};
  CHECK(std::memcmp(t, want, sizeof(t)) == 0);
  // Every minute of a leap year and the ends of the range read back as
  // written, the weekday counted from 2000-01-01, a Saturday.
  uint8_t regs[kClockChipRegisters] = {};
  for (int64_t s : {ui::toSeconds({2000, 1, 1, 0, 0, 0}), ui::toSeconds({2099, 12, 31, 23, 59, 59}),
                    ui::toSeconds({2028, 2, 29, 12, 0, 0})}) {
    encodeClockChip(s, regs + 2);
    int64_t back = -1;
    CHECK(decodeClockChipTime(regs, back) == ui::ChipTime::Good && back == s);
  }
  encodeClockChip(ui::toSeconds({2000, 1, 1, 0, 0, 0}), regs + 2);
  CHECK(regs[6] == 6);
  for (int64_t s = ui::toSeconds({2028, 1, 1, 0, 0, 0}); s < ui::toSeconds({2029, 1, 1, 0, 0, 0}); s += 60) {
    encodeClockChip(s, regs + 2);
    int64_t back = -1;
    CHECK(decodeClockChipTime(regs, back) == ui::ChipTime::Good && back == s);
  }
  // What a read says: STOP and VL are "not set", and so is a time that
  // is not a date; a good one is good.
  encodeClockChip(ui::toSeconds({2026, 11, 29, 15, 4, 5}), regs + 2);
  int64_t s = 0;
  CHECK(decodeClockChipTime(regs, s) == ui::ChipTime::Good);
  regs[0x02] |= 0x80;
  CHECK(decodeClockChipTime(regs, s) == ui::ChipTime::NotSet);
  CHECK(!decodeClockChip(regs, s));
  regs[0x02] &= 0x7F;
  regs[0x00] = 0x20;
  CHECK(decodeClockChipTime(regs, s) == ui::ChipTime::NotSet);
  regs[0x00] = 0x00;
  regs[0x07] = 0x13;
  CHECK(decodeClockChipTime(regs, s) == ui::ChipTime::NotSet);
  CHECK(std::strcmp(ui::chipTimeName(ui::ChipTime::NoAnswer), "no_answer") == 0);
}

void test_battery() {
  // VCELL: 14 bits, 312.5 uV a count, the top two bits of 0x02 ignored.
  GaugeRegisters g;
  g.vcellHigh = 0x31;
  g.vcellLow = 0x80;  // 12672 counts: 3960 mV
  CHECK(gaugeMillivolts(g) == 3960);
  g.vcellHigh = 0xF1;
  CHECK(gaugeMillivolts(g) == 3960);
  g.vcellHigh = 0x00;
  g.vcellLow = 0x03;  // 0.9375 mV rounds to 1
  CHECK(gaugeMillivolts(g) == 1);

  // The curve: its ends, its points, between them, and no cell.
  CHECK(percentFromMillivolts(4200) == 100 && percentFromMillivolts(4180) == 100);
  CHECK(percentFromMillivolts(3300) == 0 && percentFromMillivolts(3100) == 0);
  CHECK(percentFromMillivolts(3800) == 50 && percentFromMillivolts(3600) == 10);
  CHECK(percentFromMillivolts(3825) == 55);
  CHECK(percentFromMillivolts(2499) == -1 && percentFromMillivolts(4501) == -1);
  int last = 0;
  for (int mv = 2500; mv <= 4500; ++mv) {
    const int p = percentFromMillivolts(mv);
    CHECK(p >= last && p <= 100);
    last = p;
  }

  // A gauge with a profile, running: its SOC.
  GaugeRegisters run;
  run.version = 0x0D;
  run.mode = 0x00;
  run.config = 0x80;
  run.soc = 64;
  run.vcellHigh = 0x31;
  run.vcellLow = 0x80;
  Battery b = judgeBattery(true, run);
  CHECK(b.percent == 64 && b.source == BatterySource::Gauge && b.millivolts == 3960 && b.voltagePercent == 78);
  run.version = 0x0F;
  CHECK(judgeBattery(true, run).source == BatterySource::Gauge);
  // No profile flag, a gauge asleep or starting, or a SOC past 100: the
  // voltage.
  for (int k = 0; k < 4; ++k) {
    GaugeRegisters x = run;
    if (k == 0) x.config = 0x00;
    if (k == 1) x.mode = 0xF0;
    if (k == 2) x.version = 0xA0;
    if (k == 3) x.soc = 101;
    b = judgeBattery(true, x);
    CHECK(b.percent == 78 && b.source == BatterySource::Voltage);
  }
  // No profile and a voltage that is no cell: not known. No answer: not
  // known.
  GaugeRegisters dead;
  b = judgeBattery(true, dead);
  CHECK(b.percent == -1 && b.source == BatterySource::None && b.millivolts == 0);
  b = judgeBattery(false, run);
  CHECK(b.percent == -1 && b.source == BatterySource::None && b.millivolts == -1);
  CHECK(std::strcmp(batterySourceName(BatterySource::Voltage), "voltage") == 0);

  using E = BatteryWatch::Event;
  {
    // Down through 10%: one alert, not again at 9% or 8%.
    BatteryWatch w;
    CHECK(w.update(50, false) == E::None && w.nextReadMs() == kBatteryReadMs);
    CHECK(w.update(11, false) == E::None);
    CHECK(w.update(10, false) == E::Low && w.lowShown());
    CHECK(w.update(9, false) == E::None);
    CHECK(w.update(12, false) == E::None);  // a reading back up, short of 15%
    CHECK(w.update(8, false) == E::None);
    // Charging starts a new discharge: the alert again at 10%.
    CHECK(w.update(9, true) == E::None && !w.lowShown());
    CHECK(w.update(10, false) == E::Low);
    // 15% or more does too.
    CHECK(w.update(15, false) == E::None && !w.lowShown());
    CHECK(w.update(7, false) == E::Low);
  }
  {
    // 3%: confirmed by a second reading, read sooner. One reading above
    // it, or charging, starts the count again.
    BatteryWatch w;
    w.setLowShown(true);
    CHECK(w.update(3, false) == E::None && w.nextReadMs() == kBatteryConfirmMs);
    CHECK(w.update(4, false) == E::None && w.nextReadMs() == kBatteryReadMs);
    CHECK(w.update(2, false) == E::None);
    CHECK(w.update(2, true) == E::None && w.nextReadMs() == kBatteryReadMs);
    // Charging started a new discharge: the alert comes first.
    CHECK(w.update(3, false) == E::Low);
    CHECK(w.update(1, false) == E::Critical);
    CHECK(w.update(1, false) == E::Critical);
  }
  {
    // A first reading at 2%, at boot: the alert, then the sleep.
    BatteryWatch w;
    CHECK(w.update(2, false) == E::Low);
    CHECK(w.update(2, false) == E::Critical);
    // Not known: neither, and no count.
    BatteryWatch u;
    CHECK(u.update(-1, false) == E::None && !u.lowShown() && u.nextReadMs() == kBatteryReadMs);
  }
  CHECK(std::strcmp(batteryEventName(E::Critical), "critical") == 0);
  CHECK(std::strcmp(causeName(Cause::Battery), "battery") == 0);
}

void test_light_duty() {
  // Off, or a step out of range: both channels off.
  LightDuty d = lightDuty(false, 4, 2, 10);
  CHECK(d.cool == 0 && d.warm == 0 && d.full == 1023);
  CHECK(lightDuty(true, 5, 2, 10).cool == 0 && lightDuty(true, 2, -1, 10).warm == 0);
  // Brightness: the total grows as the square of the step, 4% to 100%.
  const uint32_t want[5] = {41, 164, 368, 655, 1023};
  for (int b = 0; b < 5; ++b) {
    d = lightDuty(true, b, 0, 10);
    CHECK(d.cool + d.warm == want[b] && d.warm == 0);
    d = lightDuty(true, b, 4, 10);
    CHECK(d.cool + d.warm == want[b] && d.cool == 0);
    // Every warmth keeps the same total.
    for (int w = 0; w < 5; ++w) CHECK(lightDuty(true, b, w, 10).cool + lightDuty(true, b, w, 10).warm == want[b]);
  }
  // Warmth: the warm string's share in quarters.
  d = lightDuty(true, 4, 2, 10);
  CHECK(d.warm == 512 && d.cool == 511);
  d = lightDuty(true, 4, 1, 10);
  CHECK(d.warm == 256 && d.cool == 767);
  CHECK(lightPermille(lightDuty(true, 4, 3, 10)) == 1000 && lightPermille(lightDuty(true, 0, 2, 10)) == 40);
  CHECK(lightPermille(lightDuty(false, 0, 0, 10)) == 0);
  // The dimmest step at a coarse resolution is still on.
  d = lightDuty(true, 0, 2, 4);
  CHECK(d.full == 15 && d.cool + d.warm == 1);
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

  // A record from before the placeholder apps went (2026-12-01): a
  // placeholder's screen (4) with its app number (Weather, 21) still
  // decodes, and the App restores it as the launcher (test_ui's
  // test_sleep). A number past the 23 AppId has used is damage.
  SleepRecord old = r;
  old.app.screen = 4;
  old.app.placeholder = 21;
  encodeSleepRecord(old, bytes);
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == old);
  old.app.placeholder = 23;
  encodeSleepRecord(old, bytes);
  CHECK(!decodeSleepRecord(bytes, sizeof(bytes), back));

  // Every Preferences panel comes back: the nine numbers from before the
  // eight panels, General (0) to Floating Bar (8), and each panel and page
  // since as its number plus 9, Wi-Fi (9) to Black Border (19); and every
  // screen the App has, the launcher (0) to Drive (16).
  for (uint8_t p = 0; p <= 19; ++p) {
    SleepRecord panel = r;
    panel.app.screen = 3;
    panel.app.prefsPanel = p;
    encodeSleepRecord(panel, bytes);
    CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == panel);
  }
  for (uint8_t s = 0; s <= 16; ++s) {
    SleepRecord screen = r;
    screen.app.screen = s;
    encodeSleepRecord(screen, bytes);
    CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == screen);
  }
  // And the battery's own cause.
  SleepRecord kb = r;
  kb.app.prefsPanel = 4;
  kb.cause = Cause::Battery;
  encodeSleepRecord(kb, bytes);
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == kb);
  kb.app.prefsPanel = 6;
  encodeSleepRecord(kb, bytes);
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == kb);
  {
    SleepRecord sync = r;
    sync.app.screen = 12;
    encodeSleepRecord(sync, bytes);
    CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == sync);
  }
  kb.app.prefsPanel = 5;
  encodeSleepRecord(kb, bytes);
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == kb);
  // Preferences' first screen, with the panel last open: the panel byte's top
  // bit (byte 8). A record from before the index has it clear and
  // restores the panel, as it did.
  kb.app.screen = 3;
  kb.app.prefsIndex = true;
  encodeSleepRecord(kb, bytes);
  CHECK(bytes[8] == (0x80 | 5));
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && back == kb && back.app.prefsIndex && back.app.prefsPanel == 5);
  bytes[8] = 5;
  reseal(bytes);
  CHECK(decodeSleepRecord(bytes, sizeof(bytes), back) && !back.app.prefsIndex && back.app.prefsPanel == 5);
  // The bit does not make a panel out of range acceptable.
  bytes[8] = 0x80 | 20;
  reseal(bytes);
  CHECK(!decodeSleepRecord(bytes, sizeof(bytes), back));
  encodeSleepRecord(r, bytes);

  // Values out of range, under a good CRC: screen (24: the App has
  // twenty-four, the Browser the last), panel (20: Black Border, the
  // last, is 19), app, cause,
  // the chip flag, the battery, the low-battery flag, and a clock before
  // 2000. A record of the first version is not read.
  const struct {
    size_t at;
    uint8_t value;
  } kBad[] = {{4, 1}, {5, 24}, {8, 20}, {9, 23}, {24, 3}, {25, 2}, {42, 101}, {42, 0xFE}, {43, 2}};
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

// A running timer's wake (docs/timer.md): a little early, 1/32 of what is
// left and at most 30 s, and light sleep ends at it when it comes before
// the hour.
void test_timer_wake() {
  CHECK(timerWakeInMs(-5) == 0 && timerWakeInMs(0) == 0);
  CHECK(timerWakeInMs(1000) == 1000 - 31);
  CHECK(timerWakeInMs(32000) == 31000);
  CHECK(timerWakeInMs(25 * 60000) == 25 * 60000 - 30000);  // 1/32 would be 46.9 s
  CHECK(timerWakeInMs(int64_t(5) * 3600000) == uint64_t(5) * 3600000 - 30000);
  // No timer: the hour.
  LightSleepPlan p = planLightSleep(-1);
  CHECK(p.ms == kLightSleepMs && !p.forTimer);
  // Ten minutes left: light sleep ends at the timer's wake.
  p = planLightSleep(600000);
  CHECK(p.forTimer && p.ms == 600000 - 18750);
  // Due already: at once.
  p = planLightSleep(0);
  CHECK(p.forTimer && p.ms == 0);
  // Two hours left: the hour, then deep sleep with the timer armed.
  p = planLightSleep(int64_t(2) * 3600000);
  CHECK(!p.forTimer && p.ms == kLightSleepMs);
  // Just past the hour, early enough to come before it: the timer's.
  p = planLightSleep(int64_t(kLightSleepMs) + 20000);
  CHECK(p.forTimer && p.ms == kLightSleepMs - 10000);
}

// Developer mode holds auto-sleep off while a computer is on the cable,
// and says once when the hold starts or ends, and why.
void test_dev_sleep_hold() {
  using C = DevSleepHold::Change;
  const char* why = "x";
  {
    DevSleepHold h;
    CHECK(h.update(false, true, why) == C::None && !h.held());
    CHECK(h.update(false, true, why) == C::None);
    // The switch turned on with the cable in.
    CHECK(h.update(true, true, why) == C::On && h.held() && std::strcmp(why, "switch") == 0);
    CHECK(h.update(true, true, why) == C::None && h.held() && why[0] == '\0');
    // Unplugged: back to battery.
    CHECK(h.update(true, false, why) == C::Off && !h.held() && std::strcmp(why, "battery") == 0);
    CHECK(h.update(true, false, why) == C::None && !h.held());
    // Plugged in again.
    CHECK(h.update(true, true, why) == C::On && std::strcmp(why, "usb") == 0);
    // The switch turned off.
    CHECK(h.update(false, true, why) == C::Off && std::strcmp(why, "switch") == 0);
    // On battery the switch alone holds nothing.
    CHECK(h.update(false, false, why) == C::None);
    CHECK(h.update(true, false, why) == C::None && !h.held());
    // Both at once: the switch is the reason.
    DevSleepHold k;
    k.update(false, false, why);
    CHECK(k.update(true, true, why) == C::On && std::strcmp(why, "switch") == 0);
  }
  {
    // On at the first call: the boot.
    DevSleepHold h;
    CHECK(h.update(true, true, why) == C::On && h.held() && std::strcmp(why, "boot") == 0);
  }
  {
    DevSleepHold h;
    CHECK(h.update(true, false, why) == C::None && !h.held());
  }
}

// The core dump's summary as one line: names and addresses only, the
// reason quoted with anything that could break the line or the quoting
// made a `?`, the backtrace cut at its depth, and only the resets that
// write a dump print one at the boot.
void test_crash_report() {
  CHECK(crashReset("panic") && crashReset("task_wdt") && crashReset("int_wdt"));
  CHECK(!crashReset("wdt") && !crashReset("poweron") && !crashReset("deepsleep") && !crashReset("sw") &&
        !crashReset(nullptr));
  Crash c;
  std::strcpy(c.task, "loopTask");
  c.pc = 0x42012345;
  c.cause = 29;
  c.vaddr = 0x10;
  c.depth = 3;
  c.backtrace[0] = 0x42012345;
  c.backtrace[1] = 0x42000abc;
  c.backtrace[2] = 0x40380001;
  c.backtrace[3] = 0xdeadbeef;  // past the depth: not printed
  std::strcpy(c.elf, "3f2a9c01b");
  c.sameBuild = true;
  std::strcpy(c.reason, "abort() was called at PC 0x42012345 on core 1");
  char line[512];
  CHECK(formatCrash(c, line, sizeof(line)) > 0);
  CHECK(std::strcmp(line,
                    "task=loopTask pc=0x42012345 cause=29 vaddr=0x00000010 backtrace=\"0x42012345 0x42000abc "
                    "0x40380001\" depth=3 corrupted=0 elf=3f2a9c01b same_build=1 reason=\"abort() was called at PC "
                    "0x42012345 on core 1\"") == 0);
  // A reason with a quote, a newline and a byte past ASCII; a task name with
  // a space; a depth past 16; nothing known.
  std::strcpy(c.reason, "a \"b\"\nc\xc3\xa9");
  std::strcpy(c.task, "my task");
  c.depth = 40;
  c.corrupted = true;
  CHECK(formatCrash(c, line, sizeof(line)) > 0);
  CHECK(std::strstr(line, "reason=\"a ?b??c??\"") != nullptr && std::strstr(line, "task=my?task ") == line);
  CHECK(std::strstr(line, "depth=16 corrupted=1") != nullptr && std::strchr(line, '\n') == nullptr);
  Crash none;
  CHECK(formatCrash(none, line, sizeof(line)) > 0);
  CHECK(std::strcmp(line,
                    "task=? pc=0x00000000 cause=0 vaddr=0x00000000 backtrace=\"\" depth=0 corrupted=0 elf=? "
                    "same_build=0 reason=\"\"") == 0);
}

int main() {
  test_crash_report();
  test_timer_wake();
  test_power_button();
  test_auto_sleep();
  test_clock_chip();
  test_clock_chip_write();
  test_battery();
  test_light_duty();
  test_slept_for();
  test_sleep_record();
  test_last_lines();
  test_dev_sleep_hold();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
