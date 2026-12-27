// The simulator's board for sleep (src/power/board.h): a model, chosen with
// x4sim's --battery, --charging, --gauge-profile, --clock-chip and
// --slept-ms options and its BATTERY and CHARGING steps.
//
//   - The power button is the script's POWER steps.
//   - Light sleep runs the virtual clock in 10 ms steps, and the script
//     with it, until the power button is down or the time is up.
//   - Deep sleep writes the RTC memory (the sleep record, the last sleep
//     and wake lines, where the model's own time stood, and the timer wake
//     armed, if any) next to
//     --flash-dir, as FLASH_DIR.rtc-memory,
//     and ends the run, its "sim: ... deep_sleep" line saying the timer
//     wake armed, if any ("deep_sleep timer_wake_ms=N"). The next run with that
//     --flash-dir boots as a wake from deep sleep, --slept-ms later, woken
//     by the timer when one was armed and --slept-ms is at least its time.
//     Without --flash-dir nothing is kept, as a power cut would leave it.
//   - The clock chip and the RTC timer count "world" time, which runs on
//     through every sleep: the virtual clock, plus where the last deep
//     sleep left the world, plus --slept-ms. The clock chip starts at
//     2026-11-29 09:41:00, the design's time, so the organizer's screens
//     match the host tests'. Setting it moves it by an offset, kept next
//     to --flash-dir as FLASH_DIR.clock-chip for the next run, as the chip
//     keeps its time through a restart. --clock-chip unset makes it answer
//     without a good time until it is set.
//   - The frontlight is two numbers, the channels' duties out of 1023, as
//     the profile's 10 bits give. Each change prints a line on stderr,
//     "sim: t=... light cool=N warm=N held=0|1", for sim_test.sh to count.
//   - The gauge answers with registers made from --battery: with a
//     profile (the default), SOC is the level and the profile flag is set;
//     with --gauge-profile none, SOC reads 0 and the flag is clear. VCELL
//     is the voltage the firmware's curve maps to the level either way.
//
// Nothing here is measured: the gauge's level, the chip's time and the
// times to sleep and wake are made up.

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <vector>

#include "../src/power/board.h"
#include "Arduino.h"
#include "../src/power/power.h"
#include "../src/ui/clock.h"
#include "InputManager.h"
#include "sim_host.h"

namespace power::board {

namespace {

constexpr int64_t kChipStart = ui::toSeconds({2026, 11, 29, 9, 41, 0});
constexpr uint32_t kLightSleepStepMs = 10;

struct Retained {
  bool loaded = false;
  bool woke = false;            // this run is a wake from deep sleep
  bool byTimer = false;         // and the timer woke it
  uint64_t worldAtStartMs = 0;  // world time when this run's clock was 0
  LastLines lines = {};
  std::vector<uint8_t> record;
};

std::string rtcFile() { return sim::flashDir().empty() ? "" : sim::flashDir() + ".rtc-memory"; }

// The file holds the world time at the deep sleep (8 bytes), the timer
// wake armed (8 bytes, ms, 0 for none), the last lines (LastLines, as its
// bytes), then the record.
Retained& retained() {
  static Retained r;
  if (r.loaded) return r;
  r.loaded = true;
  const std::string path = rtcFile();
  if (path.empty() || !std::filesystem::exists(path)) return r;
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
  constexpr size_t kHead = 16 + sizeof(LastLines);
  if (bytes.size() < kHead) return r;
  uint64_t world = 0, timer = 0;
  for (int b = 0; b < 8; ++b) world |= static_cast<uint64_t>(bytes[b]) << (8 * b);
  for (int b = 0; b < 8; ++b) timer |= static_cast<uint64_t>(bytes[8 + b]) << (8 * b);
  r.woke = true;
  r.byTimer = timer > 0 && sim::sleptMs() >= timer;
  r.worldAtStartMs = world + sim::sleptMs();
  std::memcpy(&r.lines, bytes.data() + 16, sizeof(LastLines));
  r.lines.sleep[kLastLineBytes - 1] = '\0';
  r.lines.wake[kLastLineBytes - 1] = '\0';
  r.record.assign(bytes.begin() + kHead, bytes.end());
  return r;
}

uint64_t worldMs() { return retained().worldAtStartMs + sim::now(); }

// The clock chip: an offset from its own start, and whether its time is
// good. The file holds "<offset> <set>".
struct Chip {
  bool loaded = false;
  int64_t offset = 0;
  bool set = true;
};
std::string chipFile() { return sim::flashDir().empty() ? "" : sim::flashDir() + ".clock-chip"; }
Chip& chip() {
  static Chip c;
  if (c.loaded) return c;
  c.loaded = true;
  c.set = sim::clockChip() != sim::ClockChipModel::Unset;
  const std::string path = chipFile();
  if (path.empty() || !std::filesystem::exists(path)) return c;
  std::ifstream in(path);
  long long offset = 0;
  int set = 0;
  if (in >> offset >> set) {
    c.offset = offset;
    c.set = set != 0;
  }
  return c;
}
int64_t chipSeconds() { return kChipStart + chip().offset + static_cast<int64_t>(worldMs() / 1000); }

// The gauge's VCELL for a level: the lowest voltage the firmware's curve
// maps to it.
int millivoltsFor(int percent) {
  for (int mv = 3300; mv <= 4200; ++mv)
    if (percentFromMillivolts(mv) >= percent) return mv;
  return 4200;
}

}  // namespace

const char* resetReason() { return retained().woke ? "deepsleep" : "poweron"; }
bool wokeFromDeepSleep() { return retained().woke; }
// No watchdog and no core dump here: a hang in the simulator is the
// scenario's timeout.
bool watchLoop(uint32_t) { return false; }
void pauseLoopWatch() {}
void resumeLoopWatch() {}
bool readCrash(Crash&) { return false; }
bool eraseCrash() { return false; }
void releaseSleepPins() {}

bool powerButtonDown() { return (sim::buttonsAt(sim::now()) & (1u << InputManager::BTN_POWER)) != 0; }
bool charging() { return sim::charging(); }
bool usbHost() { return sim::usbHost(); }
bool readGauge(GaugeRegisters& out) {
  const int level = sim::battery();
  if (level < 0) return false;
  GaugeRegisters g;
  g.version = 0x0D;
  g.mode = 0x00;
  g.config = sim::gaugeProfile() ? 0x80 : 0x00;
  g.soc = static_cast<uint8_t>(sim::gaugeProfile() ? level : 0);
  const int raw = millivoltsFor(level) * 16 / 5;
  g.vcellHigh = static_cast<uint8_t>(raw >> 8);
  g.vcellLow = static_cast<uint8_t>(raw & 0xFF);
  out = g;
  return true;
}

bool readGaugeProfileSummary(uint32_t& crc, int& nonZero) {
  if (sim::battery() < 0) return false;
  // Made-up bytes for a profile, zeros for none.
  uint32_t c = 0xFFFFFFFFu;
  int n = 0;
  for (int i = 0; i < 80; ++i) {
    const uint8_t b = sim::gaugeProfile() ? static_cast<uint8_t>(i + 1) : 0;
    if (b) ++n;
    c ^= b;
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  crc = c ^ 0xFFFFFFFFu;
  nonZero = n;
  return true;
}

bool readClockChip(int64_t& seconds) { return clockChipTime(seconds) == ui::ChipTime::Good; }

ui::ChipTime clockChipTime(int64_t& seconds) {
  if (sim::clockChip() == sim::ClockChipModel::None) return ui::ChipTime::NoAnswer;
  if (!chip().set) return ui::ChipTime::NotSet;
  seconds = chipSeconds();
  return ui::ChipTime::Good;
}

bool setClockChip(int64_t seconds) {
  if (sim::clockChip() == sim::ClockChipModel::None) return false;
  Chip& c = chip();
  c.offset = seconds - kChipStart - static_cast<int64_t>(worldMs() / 1000);
  c.set = true;
  const std::string path = chipFile();
  if (!path.empty()) {
    std::ofstream out(path, std::ios::trunc);
    out << static_cast<long long>(c.offset) << " " << (c.set ? 1 : 0) << "\n";
  }
  return true;
}

uint64_t timerUs() { return worldMs() * 1000; }

void saveRecord(const uint8_t* bytes, size_t len) { retained().record.assign(bytes, bytes + len); }

bool loadRecord(uint8_t* bytes, size_t len) {
  const Retained& r = retained();
  if (r.record.size() != len) return false;
  std::copy(r.record.begin(), r.record.end(), bytes);
  return true;
}

void clearRecord() {
  retained().record.clear();
  const std::string path = rtcFile();
  if (!path.empty()) std::filesystem::remove(path);
}

LastLines& lastLines() { return retained().lines; }

// The simulator's port always takes every byte: each line goes to stdout
// and the script's log (HostSerial). Blocking is only remembered.
size_t serialWrite(const char* text, size_t len) {
  Serial.printf("%.*s", static_cast<int>(len), text);
  return len;
}

uint32_t microsNow() { return static_cast<uint32_t>(sim::now() * 1000u); }

namespace {
bool logBlocking = false;
}

void setSerialBlocking(bool blocking) { logBlocking = blocking; }
bool serialBlocking() { return logBlocking; }

serial_log::Carried& logRecord() {
  static serial_log::Carried record;
  return record;
}

bool poweredOn() { return true; }

void flushLog() {}

int frontlightBits() { return 10; }

namespace {
uint32_t lightCool = 0, lightWarm = 0;
bool lightHeld = false;
void lightLine() {
  std::fflush(stdout);
  std::fprintf(stderr, "sim: t=%u light cool=%u warm=%u held=%d\n", sim::now(), static_cast<unsigned>(lightCool),
               static_cast<unsigned>(lightWarm), lightHeld ? 1 : 0);
}
}  // namespace

bool setFrontlight(uint32_t coolDuty, uint32_t warmDuty) {
  lightCool = coolDuty;
  lightWarm = warmDuty;
  lightHeld = false;
  lightLine();
  return true;
}

void frontlightOff(bool holdForSleep) {
  lightCool = lightWarm = 0;
  lightHeld = holdForSleep;
  lightLine();
}

void railsOff() {}

const char* wakeName(Wake w) {
  switch (w) {
    case Wake::Button:
      return "button";
    case Wake::Timer:
      return "timer";
    case Wake::Other:
      return "other";
  }
  return "?";
}

Wake lightSleep(uint32_t ms) {
  const uint32_t start = sim::now();
  for (;;) {
    sim::pumpScript();
    if (powerButtonDown()) return Wake::Button;
    if (sim::now() - start >= ms) return Wake::Timer;
    sim::advance(kLightSleepStepMs);
  }
}

bool wokeByTimer() { return retained().byTimer; }

void deepSleep(uint64_t timerWakeMs) {
  const std::string path = rtcFile();
  if (!path.empty()) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const uint64_t world = worldMs();
    for (int b = 0; b < 8; ++b) out.put(static_cast<char>(world >> (8 * b)));
    for (int b = 0; b < 8; ++b) out.put(static_cast<char>(timerWakeMs >> (8 * b)));
    out.write(reinterpret_cast<const char*>(&retained().lines), sizeof(LastLines));
    const std::vector<uint8_t>& rec = retained().record;
    out.write(reinterpret_cast<const char*>(rec.data()), static_cast<std::streamsize>(rec.size()));
  }
  char why[48] = "deep_sleep";
  if (timerWakeMs > 0)
    std::snprintf(why, sizeof(why), "deep_sleep timer_wake_ms=%llu", static_cast<unsigned long long>(timerWakeMs));
  sim::endRun(why);
}

}  // namespace power::board
