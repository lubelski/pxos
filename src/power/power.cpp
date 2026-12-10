#include "power.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "../ui/clock.h"
#include "../ui/settings.h"

namespace power {

namespace {

constexpr uint8_t kMagic[4] = {'X', '4', 'S', 'L'};
constexpr uint8_t kVersion = 2;
// App screens (ui::ResumeState, 0 to 16; 4 retired, read as the launcher)
// and Preferences panels (ui::App's enums: General, Buttons, Text,
// Storage, Keyboard, Light, Wi-Fi), and the numbers ui::AppId had used when the
// placeholder byte was retired (0 to 22): that byte holds one of them in a
// record from before 2026-12-01, and 0 since.
#if X4_UI_SCRIPT_APPS
constexpr uint8_t kScreenCount = 18;  // and the script apps'
#else
constexpr uint8_t kScreenCount = 17;
#endif
constexpr uint8_t kPanelCount = 7;
// The panel byte's top bit: Preferences showed its index (ui::ResumeState).
constexpr uint8_t kPrefsIndexBit = 0x80;
constexpr uint8_t kAppNumbersUsed = 23;

uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  return c ^ 0xFFFFFFFFu;
}

void put(uint8_t* out, size_t& i, uint64_t v, int bytes) {
  for (int b = 0; b < bytes; ++b) out[i++] = static_cast<uint8_t>(v >> (8 * b));
}
uint64_t get(const uint8_t* in, size_t& i, int bytes) {
  uint64_t v = 0;
  for (int b = 0; b < bytes; ++b) v |= static_cast<uint64_t>(in[i++]) << (8 * b);
  return v;
}

bool bcd(uint8_t v, int& out) {
  const int hi = v >> 4, lo = v & 0x0F;
  if (hi > 9 || lo > 9) return false;
  out = hi * 10 + lo;
  return true;
}
uint8_t toBcd(int v) { return static_cast<uint8_t>((v / 10) << 4 | (v % 10)); }

}  // namespace

const char* causeName(Cause c) {
  switch (c) {
    case Cause::Button:
      return "button";
    case Cause::Auto:
      return "auto";
    case Cause::Battery:
      return "battery";
  }
  return "?";
}
const char* stageName(Stage s) { return s == Stage::Deep ? "deep" : "light"; }
const char* pressName(Press p) {
  switch (p) {
    case Press::None:
      return "none";
    case Press::Short:
      return "short";
    case Press::Long:
      return "long";
  }
  return "?";
}

Press PowerButton::update(bool raw, uint32_t nowMs, uint32_t& heldMs) {
  heldMs = 0;
  if (raw != raw_) {
    raw_ = raw;
    rawSince_ = nowMs;
  }
  if (nowMs - rawSince_ < kPowerDebounceMs) return Press::None;
  const bool down = raw_;
  if (ignoring_) {
    if (!down) ignoring_ = false;
    down_ = down;
    return Press::None;
  }
  if (down == down_) {
    // Held long enough: a long press, now, once.
    if (down && !longDone_ && nowMs - since_ >= kLongPressMs) {
      longDone_ = true;
      heldMs = nowMs - since_;
      return Press::Long;
    }
    return Press::None;
  }
  down_ = down;
  if (down) {
    // When it went down, not when the debounce ended.
    since_ = rawSince_;
    longDone_ = false;
    return Press::None;
  }
  // Released: a short press, unless it was taken as long already.
  if (longDone_) return Press::None;
  heldMs = rawSince_ - since_;
  return Press::Short;
}

LightDuty lightDuty(bool on, int brightness, int warmth, int resolutionBits) {
  LightDuty d;
  d.full = (1u << resolutionBits) - 1u;
  if (!on || brightness < 0 || brightness >= ui::kLightSteps || warmth < 0 || warmth >= ui::kLightSteps) return d;
  const uint32_t step = static_cast<uint32_t>(brightness + 1);
  const uint32_t steps = ui::kLightSteps;
  // Rounded, and never 0 when on.
  const uint32_t total = std::max<uint32_t>(1, (d.full * step * step + steps * steps / 2) / (steps * steps));
  const uint32_t share = static_cast<uint32_t>(warmth), shares = steps - 1;
  d.warm = (total * share + shares / 2) / shares;
  d.cool = total - d.warm;
  return d;
}

uint32_t lightPermille(const LightDuty& d) {
  return d.full ? ((d.cool + d.warm) * 1000u + d.full / 2) / d.full : 0;
}

bool AutoSleep::due(uint32_t nowMs, int minutes, bool held) const {
  if (minutes <= 0 || held) return false;
  return idleMs(nowMs) >= static_cast<uint32_t>(minutes) * 60000u;
}

DevSleepHold::Change DevSleepHold::update(bool developerMode, bool usbHost, const char*& why) {
  const bool first = !started_;
  const bool modeChanged = developerMode != mode_;
  started_ = true;
  mode_ = developerMode;
  const bool held = developerMode && usbHost;
  why = "";
  if (held == held_) return Change::None;
  held_ = held;
  why = first ? "boot" : modeChanged ? "switch" : usbHost ? "usb" : "battery";
  return held ? Change::On : Change::Off;
}

bool decodeClockChip(const uint8_t regs[kClockChipRegisters], int64_t& seconds) {
  return decodeClockChipTime(regs, seconds) == ui::ChipTime::Good;
}

ui::ChipTime decodeClockChipTime(const uint8_t regs[kClockChipRegisters], int64_t& seconds) {
  if (regs[0x00] & 0x20) return ui::ChipTime::NotSet;  // STOP: the clock is stopped
  if (regs[0x02] & 0x80) return ui::ChipTime::NotSet;  // VL: the supply dropped, the time may be wrong
  ui::DateTime t{};
  int yy = 0;
  const bool ok = bcd(regs[0x02] & 0x7F, t.second) && bcd(regs[0x03] & 0x7F, t.minute) &&
                  bcd(regs[0x04] & 0x3F, t.hour) && bcd(regs[0x05] & 0x3F, t.day) &&
                  bcd(regs[0x07] & 0x1F, t.month) && bcd(regs[0x08], yy);
  if (!ok) return ui::ChipTime::NotSet;
  t.year = 2000 + yy;
  if (t.month < 1 || t.month > 12 || t.day < 1 || t.day > ui::daysInMonth(t.year, t.month) || t.hour > 23 ||
      t.minute > 59 || t.second > 59)
    return ui::ChipTime::NotSet;
  seconds = ui::toSeconds(t);
  return ui::ChipTime::Good;
}

void encodeClockChip(int64_t seconds, uint8_t out[kClockChipTimeRegisters]) {
  const ui::DateTime t = ui::fromSeconds(seconds);
  out[0] = toBcd(t.second);  // VL clear
  out[1] = toBcd(t.minute);
  out[2] = toBcd(t.hour);
  out[3] = toBcd(t.day);
  // 2000-01-01 was a Saturday (6).
  out[4] = static_cast<uint8_t>((ui::daysFromCivil(t.year, t.month, t.day) % 7 + 13) % 7);
  out[5] = toBcd(t.month);  // century bit clear: 20xx
  out[6] = toBcd(t.year % 100);
}

int gaugeMillivolts(const GaugeRegisters& g) {
  const int raw = ((g.vcellHigh & 0x3F) << 8) | g.vcellLow;
  return (raw * 5 + 8) >> 4;
}

bool gaugeHasProfile(const GaugeRegisters& g) {
  return (g.config & 0x80) != 0 && g.mode == 0x00 && (g.version & 0xFD) == 0x0D && g.soc <= 100;
}

int percentFromMillivolts(int mv) {
  if (mv < 2500 || mv > 4500) return -1;
  // A resting Li-ion (LiCoO2) cell's voltage at each 10% of charge: the
  // usual published curve, not measured on this cell.
  static const int kCurve[11][2] = {{3300, 0},  {3600, 10}, {3690, 20}, {3730, 30}, {3770, 40}, {3800, 50},
                                    {3850, 60}, {3900, 70}, {3980, 80}, {4080, 90}, {4180, 100}};
  if (mv <= kCurve[0][0]) return 0;
  for (int i = 1; i < 11; ++i) {
    if (mv > kCurve[i][0]) continue;
    const int v0 = kCurve[i - 1][0], p0 = kCurve[i - 1][1], v1 = kCurve[i][0], p1 = kCurve[i][1];
    return p0 + ((mv - v0) * (p1 - p0) + (v1 - v0) / 2) / (v1 - v0);
  }
  return 100;
}

const char* batterySourceName(BatterySource s) {
  switch (s) {
    case BatterySource::None:
      return "none";
    case BatterySource::Gauge:
      return "gauge";
    case BatterySource::Voltage:
      return "voltage";
  }
  return "?";
}

Battery judgeBattery(bool answered, const GaugeRegisters& g) {
  Battery b;
  if (!answered) return b;
  b.millivolts = gaugeMillivolts(g);
  b.voltagePercent = percentFromMillivolts(b.millivolts);
  if (gaugeHasProfile(g)) {
    b.percent = g.soc;
    b.source = BatterySource::Gauge;
  } else if (b.voltagePercent >= 0) {
    b.percent = b.voltagePercent;
    b.source = BatterySource::Voltage;
  }
  return b;
}

BatteryWatch::Event BatteryWatch::update(int percent, bool charging) {
  if (charging || percent >= kLowBatteryRearmPercent) lowShown_ = false;
  if (percent < 0 || charging) {
    criticalReads_ = 0;
    return Event::None;
  }
  if (percent <= kCriticalBatteryPercent) {
    if (++criticalReads_ >= 2) {
      criticalReads_ = 2;
      return Event::Critical;
    }
  } else {
    criticalReads_ = 0;
  }
  if (percent <= kLowBatteryPercent && !lowShown_) {
    lowShown_ = true;
    return Event::Low;
  }
  return Event::None;
}

const char* batteryEventName(BatteryWatch::Event e) {
  switch (e) {
    case BatteryWatch::Event::None:
      return "none";
    case BatteryWatch::Event::Low:
      return "low";
    case BatteryWatch::Event::Critical:
      return "critical";
  }
  return "?";
}

void formatClockChip(bool valid, int64_t seconds, char* out, size_t len) {
  if (!valid) {
    std::snprintf(out, len, "none");
    return;
  }
  const ui::DateTime t = ui::fromSeconds(seconds);
  std::snprintf(out, len, "%04d-%02d-%02dT%02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

Slept sleptFor(bool chipAtSleepOk, int64_t chipAtSleep, bool chipNowOk, int64_t chipNow, uint64_t timerAtSleepUs,
               uint64_t timerNowUs) {
  const int64_t timer = timerNowUs >= timerAtSleepUs ? static_cast<int64_t>((timerNowUs - timerAtSleepUs) / 1000u) : 0;
  if (chipAtSleepOk && chipNowOk) {
    const int64_t chip = (chipNow - chipAtSleep) * 1000;
    if (chip >= 0 && chip <= 2 * timer + 120000) return {chip, "chip"};
  }
  return {timer, "timer"};
}

uint64_t timerWakeInMs(int64_t leftMs) {
  if (leftMs <= 0) return 0;
  const int64_t early = std::min<int64_t>(leftMs / 32, kTimerWakeEarlyMaxMs);
  return static_cast<uint64_t>(leftMs - early);
}

LightSleepPlan planLightSleep(int64_t timerLeftMs) {
  if (timerLeftMs < 0) return {kLightSleepMs, false};
  const uint64_t wake = timerWakeInMs(timerLeftMs);
  if (wake < kLightSleepMs) return {static_cast<uint32_t>(wake), true};
  return {kLightSleepMs, false};
}

void encodeSleepRecord(const SleepRecord& r, uint8_t out[kSleepRecordBytes]) {
  size_t i = 0;
  std::memcpy(out, kMagic, 4);
  i += 4;
  out[i++] = kVersion;
  out[i++] = r.app.screen;
  out[i++] = r.app.launcherPage;
  out[i++] = r.app.memosPage;
  // The index, as the panel byte's top bit: older records never set it.
  out[i++] = static_cast<uint8_t>(r.app.prefsPanel | (r.app.prefsIndex ? kPrefsIndexBit : 0));
  out[i++] = r.app.placeholder;
  put(out, i, r.app.memoId, 4);
  put(out, i, r.app.memoPage, 2);
  put(out, i, static_cast<uint64_t>(r.app.clockMs), 8);
  out[i++] = static_cast<uint8_t>(r.cause);
  out[i++] = r.chipOk ? 1 : 0;
  put(out, i, static_cast<uint64_t>(r.chipSeconds), 8);
  put(out, i, r.timerUs, 8);
  out[i++] = static_cast<uint8_t>(r.battery);
  out[i++] = r.lowBatteryShown ? 1 : 0;
  put(out, i, crc32(out, i), 4);
}

bool decodeSleepRecord(const uint8_t* in, size_t len, SleepRecord& out) {
  if (!in || len != kSleepRecordBytes || std::memcmp(in, kMagic, 4) != 0 || in[4] != kVersion) return false;
  size_t c = kSleepRecordBytes - 4;
  if (get(in, c, 4) != crc32(in, kSleepRecordBytes - 4)) return false;
  SleepRecord r;
  size_t i = 5;
  r.app.screen = in[i++];
  r.app.launcherPage = in[i++];
  r.app.memosPage = in[i++];
  r.app.prefsPanel = in[i++];
  r.app.prefsIndex = (r.app.prefsPanel & kPrefsIndexBit) != 0;
  r.app.prefsPanel &= static_cast<uint8_t>(~kPrefsIndexBit);
  r.app.placeholder = in[i++];
  r.app.memoId = static_cast<uint32_t>(get(in, i, 4));
  r.app.memoPage = static_cast<uint16_t>(get(in, i, 2));
  r.app.clockMs = static_cast<int64_t>(get(in, i, 8));
  const uint8_t cause = in[i++];
  const uint8_t chipOk = in[i++];
  r.chipSeconds = static_cast<int64_t>(get(in, i, 8));
  r.timerUs = get(in, i, 8);
  r.battery = static_cast<int8_t>(in[i++]);
  const uint8_t low = in[i++];
  if (r.app.screen >= kScreenCount || r.app.prefsPanel >= kPanelCount || r.app.placeholder >= kAppNumbersUsed ||
      cause > static_cast<uint8_t>(Cause::Battery) || chipOk > 1 || r.battery < -1 || r.battery > 100 || low > 1)
    return false;
  r.lowBatteryShown = low == 1;
  if (r.app.clockMs < 0) return false;
  const ui::DateTime t = ui::fromSeconds(r.app.clockMs / 1000);
  if (t.year < ui::kMinYear || t.year > ui::kMaxYear) return false;
  r.cause = static_cast<Cause>(cause);
  r.chipOk = chipOk == 1;
  out = r;
  return true;
}

namespace {
void keep(char (&slot)[kLastLineBytes], const char* fields) {
  std::snprintf(slot, sizeof(slot), "%s", fields ? fields : "");
}
}  // namespace

void LastLines::slept(const char* fields) {
  keep(sleep, fields);
  wake[0] = '\0';
}

void LastLines::woke(const char* fields) { keep(wake, fields); }

}  // namespace power
