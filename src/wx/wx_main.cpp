// WxOS's firmware glue (docs/wxos.md): the device, or the simulator's
// stand-ins for it, around wx::Shell. A first build, kept small: it reads
// touch and the pad below the screen, mounts the data partition and opens
// the same record store PxOS keeps (store/littlefs_files.h), reads the
// clock chip and the battery gauge, and draws every change with a blocking
// fast refresh, in Mono. It does not sleep, copy to the card, sync, or keep
// settings; PxOS's src/main.cpp does all of that for PxOS.
//
// Log lines start with "wx: " (the shell's) or "ui: " (the shared parts').
// The simulator's x4sim-wx runner builds this file in place of src/main.cpp.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <XteinkDetect.h>

#include <x4_build_id.h>

#include "esp_system.h"

#include "log/serial_log.h"
#include "power/board.h"
#include "power/power.h"
#include "probe/geometry.h"
#include "storage/data_mount.h"
#include "store/collection.h"
#include "store/littlefs_files.h"
#include "ui/gfx.h"
#include "wx/shell.h"

namespace {

EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;

constexpr uint32_t kPollMs = 5;
constexpr uint32_t kClockSyncMs = 60000;
constexpr uint32_t kBatteryReadMs = 60000;

void logLine(const char* line) { serial_log::print("%s\n", line); }
uint32_t msNow() { return millis(); }

store::Env storeEnv() {
  store::Env e;
  e.clock = power::board::readClockChip;
  e.random = esp_random;
  e.nowMs = msNow;
  e.log = logLine;
  return e;
}
store::Env categoriesEnv() {
  store::Env e = storeEnv();
  e.random = nullptr;
  return e;
}

store::LittleFsStoreFiles storeFiles;
store::FlashDataPartition dataPartition;
store::Collection memos("memos", &storeFiles, storeEnv());
store::Collection tasks("tasks", &storeFiles, storeEnv());
store::Collection categories("categories", &storeFiles, categoriesEnv());

uint8_t* tones = nullptr;
wx::Shell* shell = nullptr;
uint32_t refreshes = 0;
uint32_t lastClockMs = 0, lastBatteryMs = 0;
bool contact = false;

void mountStorage() {
  const storage::DataMountResult m = storage::mountData(dataPartition, logLine);
  bool dir = m.mounted && LittleFS.exists(store::kStoreDir);
  if (m.mounted && !dir) dir = LittleFS.mkdir(store::kStoreDir);
  storeFiles.mounted = m.mounted && dir;
  serial_log::print("wx: storage mount=%s store_dir=%d reason=%s\n", m.mounted ? "ok" : "failed", dir ? 1 : 0, m.reason);
}

int readBattery() {
  power::GaugeRegisters g;
  const bool answered = power::board::readGauge(g);
  return power::judgeBattery(answered, g).percent;
}

void show(bool full) {
  ui::Surface s(tones, ui::RenderMode::Mono);
  shell->draw(s, millis());
  ui::presentMono(s, display.getFrameBuffer(), display.getDisplayWidthBytes());
  const uint32_t t0 = millis();
  display.displayBuffer(full ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH);
  ++refreshes;
  serial_log::print("wx: refresh n=%lu mode=%s ms=%lu\n", static_cast<unsigned long>(refreshes), full ? "full" : "fast",
                    static_cast<unsigned long>(millis() - t0));
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  serial_log::Carried& logRecord = power::board::logRecord();
  serial_log::resumeCarried(logRecord, serial_log::buildHash(X4_BUILD_ID), power::board::poweredOn());
  power::board::setSerialBlocking(logRecord.blocking != 0);
  serial_log::install(power::board::serialWrite, power::board::microsNow, &logRecord);

  freeink::applyXteinkDisplayController();
  display.begin();
  input.begin();
  mountStorage();
  tones = static_cast<uint8_t*>(malloc(static_cast<size_t>(ui::kScreenW) * ui::kScreenH));

  int64_t seconds = 0;
  const bool clockOk = power::board::readClockChip(seconds);
  static wx::Shell theShell(millis(), clockOk ? seconds : 0, logLine, &memos, &tasks, &categories);
  shell = &theShell;
  shell->setBattery(readBattery());
  lastClockMs = lastBatteryMs = millis();
  // The simulator saves its screens as the reader holds the device, from
  // this line (docs/simulator.md). WxOS is upright only, for now.
  serial_log::print("ui: orientation=upright why=boot\n");
  serial_log::print("wx: boot board=%s build=\"%s\" clock=%d\n", BoardConfig::ACTIVE.name, X4_BUILD_ID,
                    clockOk ? 1 : 0);
  show(true);
}

void loop() {
  input.update();
  const uint32_t now = millis();
  bool changed = false;

  // FreeInk calls the pad below the screen the Home key.
  if (input.wasHomeKeyTapped()) changed |= shell->bottom(now);
  if (input.wasTouchPressed()) {
    const InputManager::TouchPoint p = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({p.x, p.y});
    contact = true;
    changed |= shell->press(at.x, at.y, now);
  }
  if (input.wasTouchReleased() && contact) {
    contact = false;
    const InputManager::TouchPoint p = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({p.x, p.y});
    changed |= shell->release(at.x, at.y, static_cast<uint32_t>(input.lastTouchHeldMs()), now);
  }
  if (now - lastClockMs >= kClockSyncMs) {
    lastClockMs = now;
    int64_t seconds = 0;
    changed |= power::board::readClockChip(seconds) ? shell->setClock(seconds, now) : shell->tick(now);
  } else {
    changed |= shell->tick(now);
  }
  if (now - lastBatteryMs >= kBatteryReadMs) {
    lastBatteryMs = now;
    changed |= shell->setBattery(readBattery());
  }
  if (changed) show(false);
  delay(kPollMs);
}
