// The simulator's board for sleep (src/power/board.h): a model, chosen with
// x4sim's --battery, --charging, --clock-chip and --slept-ms options.
//
//   - The power button is the script's POWER steps.
//   - Light sleep runs the virtual clock in 10 ms steps, and the script
//     with it, until the power button is down or the time is up.
//   - Deep sleep writes the RTC memory (the sleep record, the last sleep
//     and wake lines, and where the model's own time stood) next to
//     --flash-dir, as FLASH_DIR.rtc-memory,
//     and ends the run. The next run with that --flash-dir boots as a wake
//     from deep sleep, --slept-ms later. Without --flash-dir nothing is
//     kept, as a power cut would leave it.
//   - The clock chip and the RTC timer count "world" time, which runs on
//     through every sleep: the virtual clock, plus where the last deep
//     sleep left the world, plus --slept-ms. The clock chip starts at
//     2026-11-29 15:04:05, not the organizer's 9:41, so the two are told
//     apart in the log.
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
#include "../src/power/power.h"
#include "../src/ui/clock.h"
#include "InputManager.h"
#include "sim_host.h"

namespace power::board {

namespace {

constexpr int64_t kChipStart = ui::toSeconds({2026, 11, 29, 15, 4, 5});
constexpr uint32_t kLightSleepStepMs = 10;

struct Retained {
  bool loaded = false;
  bool woke = false;            // this run is a wake from deep sleep
  uint64_t worldAtStartMs = 0;  // world time when this run's clock was 0
  LastLines lines = {};
  std::vector<uint8_t> record;
};

std::string rtcFile() { return sim::flashDir().empty() ? "" : sim::flashDir() + ".rtc-memory"; }

// The file holds the world time at the deep sleep (8 bytes), the last
// lines (LastLines, as its bytes), then the record.
Retained& retained() {
  static Retained r;
  if (r.loaded) return r;
  r.loaded = true;
  const std::string path = rtcFile();
  if (path.empty() || !std::filesystem::exists(path)) return r;
  std::ifstream in(path, std::ios::binary);
  std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
  constexpr size_t kHead = 8 + sizeof(LastLines);
  if (bytes.size() < kHead) return r;
  uint64_t world = 0;
  for (int b = 0; b < 8; ++b) world |= static_cast<uint64_t>(bytes[b]) << (8 * b);
  r.woke = true;
  r.worldAtStartMs = world + sim::sleptMs();
  std::memcpy(&r.lines, bytes.data() + 8, sizeof(LastLines));
  r.lines.sleep[kLastLineBytes - 1] = '\0';
  r.lines.wake[kLastLineBytes - 1] = '\0';
  r.record.assign(bytes.begin() + kHead, bytes.end());
  return r;
}

uint64_t worldMs() { return retained().worldAtStartMs + sim::now(); }

}  // namespace

const char* resetReason() { return retained().woke ? "deepsleep" : "poweron"; }
bool wokeFromDeepSleep() { return retained().woke; }
void releaseSleepPins() {}

bool powerButtonDown() { return (sim::buttonsAt(sim::now()) & (1u << InputManager::BTN_POWER)) != 0; }
bool charging() { return sim::charging(); }
int batteryPercent() { return sim::battery(); }

bool readClockChip(int64_t& seconds) {
  if (!sim::clockChip()) return false;
  seconds = kChipStart + static_cast<int64_t>(worldMs() / 1000);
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

void flushLog() {}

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

void deepSleep() {
  const std::string path = rtcFile();
  if (!path.empty()) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    const uint64_t world = worldMs();
    for (int b = 0; b < 8; ++b) out.put(static_cast<char>(world >> (8 * b)));
    out.write(reinterpret_cast<const char*>(&retained().lines), sizeof(LastLines));
    const std::vector<uint8_t>& rec = retained().record;
    out.write(reinterpret_cast<const char*>(rec.data()), static_cast<std::streamsize>(rec.size()));
  }
  sim::endRun("deep_sleep");
}

}  // namespace power::board
