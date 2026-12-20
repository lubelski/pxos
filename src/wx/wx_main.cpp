// WxOS's firmware glue (docs/wxos.md): the device, or the simulator's
// stand-ins for it, around wx::Shell. A first build, kept small: it reads
// touch and the pad below the screen, mounts the data partition and reads
// and writes the same record store PxOS keeps (store/littlefs_files.h), reads the
// clock chip and the battery gauge, draws every change in Mono and shows it
// with a fast refresh in the background, reading touch all the while (see
// "Refreshing in the background" below), and sleeps on the power button as
// PxOS does, with PxOS's power code (src/power/). It does not copy to the
// card or sync; PxOS's src/main.cpp does all of that for PxOS.
//
// It writes the record store as PxOS does (docs/wxos.md, "The data
// partition"): the same files (store/littlefs_files.h), the same
// collections and so the same safety, each save appended and synced, a
// rewrite through a temp file and a rename, compaction before sleep or
// after a minute untouched (store/compaction.h), deletions a desktop has
// not had held (store/sync.h's marks). It mounts the partition as it is or
// not at all and never formats it, which PxOS does to a blank one.
//
// It keeps its settings in NVS. The frontlight, dark mode and the black
// border are PxOS's: read at boot from PxOS's settings record
// (ui/settings_nvs.h) and written back into that record, in PxOS's format,
// when the device's menu (or, for the light, the power button's hold)
// changes one (storeSettings() below). The sleep picture is WxOS's own, in
// its own namespace, which PxOS never reads (storeSleepPicture() below).
// Nothing else in NVS is written.
//
// Like PxOS, it shows the splash screen (ui/splash.h) at every restart and
// power-on, never at a wake from sleep, with "WxOS" for "PxOS": started
// before the rest of setup(), whose work runs while the panel refreshes.
//
// Log lines start with "wx: " (the glue's and the shell's) or "ui: " (the
// shared parts'). The simulator's x4sim-wx runner builds this file in place
// of src/main.cpp.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <XteinkDetect.h>

#include <x4_build_id.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "esp_system.h"

#ifndef ESP_PLATFORM
#include "sim_host.h"  // the simulator's options (the splash)
#endif

#include "log/serial_log.h"
#include "power/board.h"
#include "power/frontlight.h"
#include "power/power.h"
#include "probe/geometry.h"
#include "store/collection.h"
#include "store/compaction.h"
#include "store/littlefs_files.h"
#include "store/memory.h"
#include "store/sync.h"
#include "ui/gfx.h"
#include "ui/settings.h"
#include "ui/settings_nvs.h"
#include "ui/splash.h"
#include "wx/shell.h"

// Sleep's first stage, as in PxOS (src/main.cpp, docs/power.md): 1, light
// sleep for power::kLightSleepMs, then deep sleep; 0, deep sleep at once.
#ifndef X4_POWER_LIGHT_SLEEP
#define X4_POWER_LIGHT_SLEEP 1
#endif
// Refresh in the background, as PxOS does (src/main.cpp, docs/wxos.md
// "Refreshing in the background"): start the panel's waveform with
// FreeInk's displayBufferAsync() and keep reading touch and the pad while it
// runs, so a key tapped during a refresh is taken at once, drawn while the
// panel is still busy, and shown by the next refresh. Build with
// -DX4_UI_ASYNC_REFRESH=0 for blocking refreshes, as the simulator's
// x4sim-wx-blocking runner does: touch is then not read while the panel
// refreshes, and a tap that starts and ends inside one is lost.
#ifndef X4_UI_ASYNC_REFRESH
#define X4_UI_ASYNC_REFRESH 1
#endif

#ifdef ESP_PLATFORM
// The shell runs on Arduino's loop task: 16 KB of stack, as PxOS's, not the
// core's 8 KB. package.sh fails the build when the deepest chain of calls
// the image shows from it passes 12 KB (scripts/stack_frames.py).
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
#endif

namespace {

EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;

constexpr uint32_t kPollMs = 5;
constexpr uint32_t kClockSyncMs = 60000;
constexpr bool kLightSleep = X4_POWER_LIGHT_SLEEP != 0;
constexpr bool kAsyncRefresh = X4_UI_ASYNC_REFRESH != 0;
// WxOS has no settings yet: auto-sleep is PxOS's default, 2 minutes.
constexpr int kAutoSleepMinutes = 2;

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

// The record store's files: PxOS's (store/littlefs_files.h), so a record
// WxOS writes is one PxOS reads, and every write is open, write, sync and
// close, each answer looked at (store/flash_files.h).
store::LittleFsStoreFiles storeFiles;
store::FlashDataPartition dataPartition;
store::Collection memos("memos", &storeFiles, storeEnv());
store::Collection tasks("tasks", &storeFiles, storeEnv());
store::Collection categories("categories", &storeFiles, categoriesEnv());
// Compaction at a moment nobody is waiting on, as PxOS's: before sleep, or
// after a minute without a touch (store/compaction.h).
store::QuietCompaction quietCompaction;
// How far each desktop has caught up (store/sync.h, /store/sync.txt), read
// before anything can rewrite the memos' file, so a rewrite keeps the
// deletions a desktop has not had, as PxOS's does. WxOS never sets one.
store::SyncMarks syncMarks(&storeFiles);

uint8_t* tones = nullptr;
wx::Shell* shell = nullptr;
uint32_t refreshes = 0;
uint32_t lastClockMs = 0, lastBatteryMs = 0;
bool contact = false;

// --- Sleep (power/power.h, docs/power.md) ---------------------------------------

power::PowerButton powerButton;
power::AutoSleep autoSleep;
bool charging = false;
// A sleep asked for: it starts once the power button is up.
bool sleepPending = false;
power::Cause sleepCause = power::Cause::Button;
power::Press sleepPress = power::Press::None;
uint32_t sleepHeldMs = 0;
// The low battery's rules, PxOS's (docs/power.md, "Low battery"): the
// alert at 10%, the sleep at 3%. Not kept across a deep sleep: WxOS keeps
// no sleep record, so the alert may come once more after one.
power::BatteryWatch batteryWatch;
int criticalPercent = -1;  // the reading that confirmed the battery's sleep

// Mounts the data partition as it is, or not at all. Unlike PxOS's
// storage::mountData(), a blank partition is not formatted: WxOS leaves
// that to PxOS, and on a blank one keeps its records in memory. On a
// partition that mounts, the store's folder is made if it is missing, as
// PxOS makes it.
void mountStorage() {
  const bool found = dataPartition.found();
  const bool mounted = found && dataPartition.mount();
  bool dir = mounted && LittleFS.exists(store::kStoreDir);
  if (mounted && !dir) dir = LittleFS.mkdir(store::kStoreDir);
  storeFiles.mounted = dir;
  serial_log::print("wx: storage mount=%s store_dir=%d writes=%s reason=%s\n", mounted ? "ok" : "failed", dir ? 1 : 0,
                    dir ? "on" : "none", !found ? "no_partition" : !mounted ? "not_mounted" : !dir ? "no_store" : "none");
  if (!dir) return;
  const bool ok = syncMarks.load();
  memos.holdDeletionsAfter(syncMarks.holdFor("memos"));
  if (!ok || syncMarks.holdFor("memos") != store::Collection::kHoldNothing)
    serial_log::print("wx: sync marks ok=%d memos_hold=%lu\n", ok ? 1 : 0,
                      static_cast<unsigned long>(syncMarks.holdFor("memos")));
}

// Writes what the store holds only in memory, as PxOS's flushStore() does:
// before a sleep. Each save has written already; this is for one that
// failed and a change no save carried.
void flushStore() {
  memos.flush();
  tasks.flush();
  categories.flush();
}

// --- The light, dark mode and the border, in PxOS's settings record ------

#define WX_BORDER_FMT "top=%d bottom=%d left=%d right=%d"
#define WX_BORDER_ARGS(b) \
  (b).width(ui::Edge::Top), (b).width(ui::Edge::Bottom), (b).width(ui::Edge::Left), (b).width(ui::Edge::Right)
#define WX_LIGHT_FMT "on=%d brightness=%d warmth=%d"
#define WX_LIGHT_ARGS(s) (s).lightOn ? 1 : 0, (s).lightBrightness + 1, (s).lightWarmth + 1

// What PxOS last stored, read only: PxOS's defaults (the light off at the
// middle steps, Light, every edge Off) when there is no record or this
// build cannot read it.
ui::Settings readSettings() {
  Preferences nvs;
  ui::Settings s = ui::Settings::defaults();
  ui::settings_nvs::Read r = ui::settings_nvs::Read::Missing;
  size_t bytes = 0;
  // Read only: a missing namespace stays missing (the device's NVS refuses
  // to open it, which is the same as no record).
  if (nvs.begin(ui::settings_nvs::kNamespace, true)) {
    r = ui::settings_nvs::read(nvs, s, &bytes);
    nvs.end();
  }
  if (r != ui::settings_nvs::Read::Loaded) s = ui::Settings::defaults();
  serial_log::print("wx: settings read=%s bytes=%u border " WX_BORDER_FMT "\n", ui::settings_nvs::readName(r),
                    static_cast<unsigned>(bytes), WX_BORDER_ARGS(s.border));
  serial_log::print("wx: settings light " WX_LIGHT_FMT " appearance=%s\n", WX_LIGHT_ARGS(s),
                    s.appearance == ui::Appearance::Dark ? "dark" : "light");
  return s;
}

// Which of the shell's settings storeSettings() writes.
enum class Stored : uint8_t { Border, Light, Appearance };

// Writes one of the shell's settings into PxOS's settings record: the
// record read again, that setting replaced, and the whole of it written
// back in the current format, as PxOS's own saveSettings() writes it, so
// the others come back as they were. No record yet: PxOS's defaults with
// that setting, which PxOS would load as it loads no record, but for it.
// A record this build cannot read (a newer PxOS's, or a damaged one) is
// left as it is, and the setting holds until the next boot.
void storeSettings(Stored what) {
  Preferences nvs;
  if (!nvs.begin(ui::settings_nvs::kNamespace, false)) {
    serial_log::print("wx: settings write_refused reason=nvs_open\n");
    return;
  }
  ui::Settings s = ui::Settings::defaults();
  size_t before = 0;
  const ui::settings_nvs::Read r = ui::settings_nvs::read(nvs, s, &before);
  if (r == ui::settings_nvs::Read::Unreadable) {
    nvs.end();
    serial_log::print("wx: settings write_refused reason=unreadable bytes=%u\n", static_cast<unsigned>(before));
    return;
  }
  switch (what) {
    case Stored::Border:
      s.border = shell->border();
      break;
    case Stored::Light:
      s.lightOn = shell->light().on;
      s.lightBrightness = shell->light().brightness;
      s.lightWarmth = shell->light().warmth;
      break;
    case Stored::Appearance:
      s.appearance = shell->appearance();
      break;
  }
  const size_t n = ui::settings_nvs::write(nvs, s);
  nvs.end();
  char detail[48];
  switch (what) {
    case Stored::Border:
      std::snprintf(detail, sizeof(detail), "border " WX_BORDER_FMT, WX_BORDER_ARGS(s.border));
      break;
    case Stored::Light:
      std::snprintf(detail, sizeof(detail), "light " WX_LIGHT_FMT, WX_LIGHT_ARGS(s));
      break;
    case Stored::Appearance:
      std::snprintf(detail, sizeof(detail), "appearance=%s", s.appearance == ui::Appearance::Dark ? "dark" : "light");
      break;
  }
  serial_log::print("wx: settings saved record=%s bytes=%u ok=%d %s\n", ui::settings_nvs::readName(r),
                    static_cast<unsigned>(n), n == ui::kSettingsBytes ? 1 : 0, detail);
}

// --- The frontlight (docs/light.md) ------------------------------------------

// Whether the light was on when last set, for the sleep's line.
bool lightShownOn = false;

// Sets the board's light to what the shell holds, with PxOS's code
// (power/frontlight.h), and logs the duties as PxOS's "ui: light on=" does.
void applyLight(const char* why) {
  const wx::Shell::Light& l = shell->light();
  const power::LightSet set = power::setLight(l.on, l.brightness, l.warmth);
  lightShownOn = l.on;
  serial_log::print("wx: light on=%d brightness=%d warmth=%d cool_duty=%lu warm_duty=%lu full=%lu permille=%lu ok=%d "
                    "why=%s\n",
                    l.on ? 1 : 0, l.brightness + 1, l.warmth + 1, static_cast<unsigned long>(set.duty.cool),
                    static_cast<unsigned long>(set.duty.warm), static_cast<unsigned long>(set.duty.full),
                    static_cast<unsigned long>(power::lightPermille(set.duty)), set.ok ? 1 : 0, why);
}

// --- The sleep picture, in WxOS's own NVS namespace --------------------------

// Namespace "wxos", key "sleep_picture": the choice as the shell keeps it,
// "shuffle" or a picture's key, as bytes. PxOS never opens the namespace.
constexpr const char* kWxNamespace = "wxos";
constexpr const char* kSleepPictureKey = "sleep_picture";
constexpr size_t kSleepPictureMax = 32;

// What was chosen last, read only: Shuffle when nothing was.
std::string readSleepPicture() {
  Preferences nvs;
  std::string choice;
  const char* read = "missing";
  if (nvs.begin(kWxNamespace, true)) {
    char buf[kSleepPictureMax];
    const size_t n = nvs.getBytesLength(kSleepPictureKey);
    if (n > 0 && n <= sizeof(buf) && nvs.getBytes(kSleepPictureKey, buf, n) == n) {
      choice.assign(buf, n);
      read = "loaded";
    } else if (n > 0) {
      read = "unreadable";
    }
    nvs.end();
  }
  serial_log::print("wx: sleep_picture read=%s bytes=%u\n", read, static_cast<unsigned>(choice.size()));
  return choice.empty() ? wx::Shell::kShuffle : choice;
}

void storeSleepPicture(const std::string& choice) {
  Preferences nvs;
  if (!nvs.begin(kWxNamespace, false)) {
    serial_log::print("wx: sleep_picture write_refused reason=nvs_open\n");
    return;
  }
  const size_t n = nvs.putBytes(kSleepPictureKey, choice.data(), choice.size());
  nvs.end();
  serial_log::print("wx: sleep_picture saved choice=%s bytes=%u ok=%d\n", choice.c_str(), static_cast<unsigned>(n),
                    n == choice.size() ? 1 : 0);
}

int readBattery() {
  power::GaugeRegisters g;
  const bool answered = power::board::readGauge(g);
  return power::judgeBattery(answered, g).percent;
}

// A reading, to the status line and the low battery's rules: at 10% the
// alert (the shell opens it, or holds it until a menu closes); at 3%,
// confirmed by a second reading 5 s later, the battery's sleep, straight
// to deep sleep. True when the screen changed.
bool takeBattery(int percent, const char* why) {
  bool changed = shell->setBattery(percent);
  // Each new reading in the log, as PxOS logs its.
  if (changed)
    serial_log::print("wx: battery percent=%d charging=%d why=%s t=%lu\n", percent, charging ? 1 : 0, why,
                      static_cast<unsigned long>(millis()));
  const power::BatteryWatch::Event ev = batteryWatch.update(percent, charging);
  if (ev == power::BatteryWatch::Event::None) return changed;
  serial_log::print("wx: battery %s percent=%d charging=%d why=%s t=%lu\n", power::batteryEventName(ev), percent,
                    charging ? 1 : 0, why, static_cast<unsigned long>(millis()));
  if (ev == power::BatteryWatch::Event::Low) changed |= shell->lowBattery(percent);
  if (ev == power::BatteryWatch::Event::Critical) {
    criticalPercent = percent;
    sleepPending = true;
    sleepCause = power::Cause::Battery;
    sleepPress = power::Press::None;
    sleepHeldMs = 0;
  }
  return changed;
}

// --- Refreshing in the background (docs/wxos.md) ----------------------------
//
// Every change is drawn into the panel's framebuffer at once, and a refresh
// starts as soon as the panel is free with everything drawn since the last
// one started. While a refresh runs the loop goes on: it reads touch and
// the pad, gives each contact to the shell as it is read, and draws what
// changed into the framebuffer ("drawing ahead"), so that when the panel is
// free only the refresh is left to do. FreeInk allows the framebuffer to be
// drawn while the panel is busy: displayBufferAsync() streams it to the
// panel and copies it into the driver's own 48 KB shadow before it returns,
// and the end of the refresh syncs the panel's previous frame from that
// shadow, never from the framebuffer (FreeInkDisplay.cpp, displayAsyncImpl;
// src/main.cpp's drawFrame() says the same for PxOS, where it has run on the
// device). Every path that keeps no shadow (an inverted panel, a driver
// without async, a failed allocation) refreshes blocking, so refreshBusy()
// is never true there. No refresh starts before the last has ended.
//
// The sleep screen still blocks (FreeInk's turnOffScreen with it), and so
// does the splash's wait at boot; every other refresh, full or fast, runs
// in the background, as PxOS's do.

// What has been drawn into the framebuffer since the last refresh started.
struct Drawn {
  bool any = false;
  bool full = false;     // a draw asked for a full refresh (a border, dark mode, a wake)
  int inputs = 0;        // contacts and pad presses that changed the screen
  uint32_t firstAt = 0;  // when the first of those was read
  uint32_t drawMs = 0;   // drawing while the panel was free
  uint32_t aheadMs = 0;  // drawing while it was still busy with the last refresh
};
Drawn drawn;

// The refresh started last, until it is seen done.
struct InFlight {
  bool on = false;
  bool full = false;
  uint32_t n = 0;
  uint32_t startMs = 0;
};
InFlight inFlight;

bool refreshing() { return kAsyncRefresh && display.refreshBusy(); }

// An input read now changed the screen: counted for the refresh that will
// show it.
void inputChanged(uint32_t at) {
  if (drawn.inputs++ == 0) drawn.firstAt = at;
}

// Draws the shell's screen into the panel's framebuffer, without
// refreshing. `full`: the refresh that shows it is a full one. `ahead`: the
// panel is still busy with the last refresh.
void drawFrame(bool full, bool ahead) {
  const uint32_t t0 = millis();
  ui::Surface s(tones, ui::RenderMode::Mono);
  shell->draw(s, t0);
  ui::presentMono(s, display.getFrameBuffer(), display.getDisplayWidthBytes());
  drawn.any = true;
  drawn.full = drawn.full || full;
  (ahead ? drawn.aheadMs : drawn.drawMs) += millis() - t0;
}

void logWake(uint32_t now);

// The last refresh, seen done: FreeInk's finish of it (its sync of the
// panel's previous frame, which would otherwise come at the start of the
// next refresh, in front of the next key), and its line. `ms` is from the
// call that started it until the panel was seen free.
void refreshDone(uint32_t now) {
  if (!inFlight.on) return;
  inFlight.on = false;
  const uint32_t f0 = millis();
  display.waitRefreshComplete();
  serial_log::print("wx: refresh n=%lu mode=%s ms=%lu finish_ms=%lu\n", static_cast<unsigned long>(inFlight.n),
                    inFlight.full ? "full" : "fast", static_cast<unsigned long>(now - inFlight.startMs),
                    static_cast<unsigned long>(millis() - f0));
  logWake(millis());
}

// Refreshes the panel with what drawFrame() drew, in the background but for
// `sleepScreen`: full and blocking, the panel's analog circuits turned off
// after it (FreeInk's turnOffScreen), as PxOS's sleep screen is. The start's
// line says where the time went, as PxOS's `ui: shown` line does: drawing
// while the panel was free (draw_ms) and while it was busy (ahead_ms),
// waiting for the last refresh to end and FreeInk's finish of it (sync_ms),
// the call (call_ms, which returns when the waveform starts), how many
// inputs it shows and how long the first of them waited for it (input_ms).
void refreshPanel(bool sleepScreen = false) {
  const bool full = drawn.full || sleepScreen;
  const uint32_t syncStart = millis();
  display.waitRefreshComplete();
  refreshDone(millis());
  const uint32_t start = millis();
  const auto mode = full ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH;
  if (sleepScreen || !kAsyncRefresh) {
    display.displayBuffer(mode, sleepScreen);
  } else {
    display.displayBufferAsync(mode);
  }
  const uint32_t called = millis();
  ++refreshes;
  serial_log::print("wx: refresh start n=%lu mode=%s inputs=%d draw_ms=%lu ahead_ms=%lu sync_ms=%lu call_ms=%lu "
                    "input_ms=%lu\n",
                    static_cast<unsigned long>(refreshes), full ? "full" : "fast", drawn.inputs,
                    static_cast<unsigned long>(drawn.drawMs), static_cast<unsigned long>(drawn.aheadMs),
                    static_cast<unsigned long>(start - syncStart), static_cast<unsigned long>(called - start),
                    static_cast<unsigned long>(drawn.inputs > 0 ? start - drawn.firstAt : 0));
  inFlight = {true, full, refreshes, start};
  drawn = Drawn{};
  // Blocking, or a driver that fell back to blocking: done already.
  if (!refreshing()) refreshDone(millis());
}

void show(bool full, bool sleepScreen = false) {
  drawFrame(full, false);
  refreshPanel(sleepScreen);
}

// The splash screen (ui/splash.h), as PxOS's src/main.cpp shows it, with
// the same timing line under "wx: " (docs/power.md, "How long a boot
// takes").
struct Splash {
  bool up = false;  // this boot showed it
  uint32_t startMs = 0;
  uint32_t callMs = 0;    // in the driver's call that started its refresh
  uint32_t shownMs = 0;   // from its start until the first screen could follow
  uint32_t waitedMs = 0;  // of that, waiting for the panel with nothing else to do
};
Splash splash;

// Puts the splash on the panel, inside the border PxOS's settings record
// holds and in its appearance, with a full refresh: after a reset the controller does not know
// what it shows. The one refresh WxOS does not block on: it runs while the
// rest of setup() mounts the data partition, reads the records, the clock
// and the battery, and draws Home. Nothing there touches the panel.
void startSplash(const ui::Border& border, bool dark) {
  splash.up = true;
  splash.startMs = millis();
  ui::drawSplash(display.getFrameBuffer(), display.getDisplayWidthBytes(), ui::Orientation::Upright, X4_BUILD_ID,
                 U"WxOS", ui::heldBorder(border, ui::Orientation::Upright), dark);
  serial_log::print("wx: splash start t=%lu held=upright\n", static_cast<unsigned long>(splash.startMs));
  const uint32_t called = millis();
  display.displayBufferAsync(EInkDisplay::FULL_REFRESH);
  splash.callMs = millis() - called;
}

// Waits out the splash's refresh, once the first screen is drawn.
void finishSplash() {
  if (!splash.up) return;
  const uint32_t ready = millis();
  display.waitRefreshComplete();
  const uint32_t now = millis();
  splash.waitedMs = now - ready;
  splash.shownMs = now - splash.startMs;
  serial_log::print("wx: splash shown_ms=%lu waited_ms=%lu start_ms=%lu call_ms=%lu\n",
                    static_cast<unsigned long>(splash.shownMs), static_cast<unsigned long>(splash.waitedMs),
                    static_cast<unsigned long>(splash.startMs), static_cast<unsigned long>(splash.callMs));
}

// Deep sleep, after an hour of light sleep: unmounts the data partition,
// puts the panel's controller in its own deep sleep, and sleeps until the
// power button. The wake is a boot, to Home: WxOS keeps no sleep record.
[[noreturn]] void deepSleepNow() {
  LittleFS.end();
  display.deepSleep();
  power::board::flushLog();
  power::board::deepSleep();
}

// A wake from light sleep, logged once its screen is up: when the refresh
// that shows it is seen done, as PxOS logs its wake.
struct WakeShown {
  bool pending = false;
  int64_t sleptMs = 0;
  const char* sleptFrom = "";
  uint32_t lightMs = 0, touchMs = 0, startMs = 0;
  int battery = -1;
  char chip[24] = {};
};
WakeShown wakeShown;

void logWake(uint32_t now) {
  if (!wakeShown.pending) return;
  wakeShown.pending = false;
  serial_log::print("wx: wake stage=light slept_ms=%lld slept_from=%s light_ms=%lu touch_ms=%lu battery=%d "
                    "clock_chip=%s ms_to_screen=%lu t=%lu\n",
                    static_cast<long long>(wakeShown.sleptMs), wakeShown.sleptFrom,
                    static_cast<unsigned long>(wakeShown.lightMs), static_cast<unsigned long>(wakeShown.touchMs),
                    wakeShown.battery, wakeShown.chip, static_cast<unsigned long>(now - wakeShown.startMs),
                    static_cast<unsigned long>(now));
}

// Back from light sleep: the touch controller powered and reset again,
// the clock and the battery read, and the screen it slept on drawn with a
// full refresh, in the background as every refresh but the sleep screen's.
void wakeFromLight(bool chipOkAtSleep, int64_t chipAtSleep, uint64_t timerAtSleep, uint32_t asleepAt) {
  const uint32_t w0 = millis();
  input.begin();
  const uint32_t touchMs = millis() - w0;
  int64_t chip = 0;
  const bool chipOk = power::board::readClockChip(chip);
  charging = power::board::charging();
  const int battery = readBattery();
  const power::Slept slept =
      power::sleptFor(chipOkAtSleep, chipAtSleep, chipOk, chip, timerAtSleep, power::board::timerUs());
  powerButton.ignoreUntilUp();
  contact = false;
  shell->wake();
  if (chipOk) shell->setClock(chip, millis());
  // An alert that is due is drawn into the wake's refresh.
  takeBattery(battery, "wake");
  // The light back as it was, before the screen's refresh, as PxOS does.
  applyLight("wake");
  wakeShown.pending = true;
  wakeShown.sleptMs = slept.ms;
  wakeShown.sleptFrom = slept.source;
  wakeShown.lightMs = w0 - asleepAt;
  wakeShown.touchMs = touchMs;
  wakeShown.startMs = w0;
  wakeShown.battery = battery;
  power::formatClockChip(chipOk, chip, wakeShown.chip, sizeof(wakeShown.chip));
  show(true);
  const uint32_t now = millis();
  autoSleep.activity(now);
  quietCompaction.activity(now);
  lastClockMs = lastBatteryMs = now;
}

// Sleeps now, the power button up: the sleep screen, the light and the
// touch and card rails off, then light sleep for an hour and deep sleep
// after it. Returns only after a wake from light sleep. The battery's
// sleep goes straight to deep sleep, its sleep screen saying why.
void sleepNow(power::Cause cause, power::Press press, uint32_t heldMs) {
  const uint32_t t0 = millis();
  const bool lowBattery = cause == power::Cause::Battery;
  const bool light = kLightSleep && !lowBattery;
  // Read before the touch controller's rail goes off: it shares their bus.
  const int battery = readBattery();
  int64_t chip = 0;
  const bool chipOk = power::board::readClockChip(chip);
  const uint64_t timer = power::board::timerUs();
  char chipText[24];
  power::formatClockChip(chipOk, chip, chipText, sizeof(chipText));
  serial_log::print("wx: sleep cause=%s press=%s held_ms=%lu stage=%s idle_ms=%lu battery=%d charging=%d "
                    "clock_chip=%s t=%lu\n",
                    power::causeName(cause), power::pressName(press), static_cast<unsigned long>(heldMs),
                    power::stageName(light ? power::Stage::Light : power::Stage::Deep),
                    static_cast<unsigned long>(autoSleep.idleMs(t0)), battery, charging ? 1 : 0, chipText,
                    static_cast<unsigned long>(t0));
  // The sleep screen names the reading that confirmed it, should the
  // gauge not answer now.
  shell->sleep(lowBattery ? (battery >= 0 ? battery : criticalPercent) : -1);
  show(true, true);
  // A compaction that is due runs now, with the sleep screen up and nobody
  // waiting, as PxOS's does (store/compaction.h); then whatever is still
  // only in memory.
  quietCompaction.now("sleep");
  flushStore();
  // The light off through the sleep, its pins held low so they cannot
  // float on. The wake sets it again.
  power::board::frontlightOff(true);
  if (lightShownOn) serial_log::print("wx: light off why=sleep\n");
  power::board::railsOff();
  power::board::flushLog();
  if (light) {
    const uint32_t asleepAt = millis();
    const power::board::Wake w = power::board::lightSleep(power::kLightSleepMs);
    if (w == power::board::Wake::Button) {
      wakeFromLight(chipOk, chip, timer, asleepAt);
      return;
    }
    serial_log::print("wx: sleep stage=deep after_ms=%lu wake=%s t=%lu\n",
                      static_cast<unsigned long>(millis() - asleepAt), power::board::wakeName(w),
                      static_cast<unsigned long>(millis()));
  }
  deepSleepNow();
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);
  serial_log::Carried& logRecord = power::board::logRecord();
  serial_log::resumeCarried(logRecord, serial_log::buildHash(X4_BUILD_ID), power::board::poweredOn());
  power::board::setSerialBlocking(logRecord.blocking != 0);
  serial_log::install(power::board::serialWrite, power::board::microsNow, &logRecord);
#ifdef ESP_PLATFORM
  // Before any record is loaded (store/memory.h).
  store::setBulkMemory(store::psramFirst, free);
#endif

  // A wake from deep sleep is a boot to Home. The power button's pin comes
  // back from the RTC domain the sleep put it in, before InputManager.
  const bool deepWake = power::board::wokeFromDeepSleep();
  if (deepWake) power::board::releaseSleepPins();

  freeink::applyXteinkDisplayController();
  display.begin();
  // PxOS's settings record this early for what the splash needs of it, the
  // border and the appearance.
  const ui::Settings settings = readSettings();
  const ui::Border border = settings.border;
  const bool dark = settings.appearance == ui::Appearance::Dark;
#ifdef ESP_PLATFORM
  constexpr bool splashOn = true;
#else
  const bool splashOn = sim::splash();  // x4sim-wx --splash
#endif
  if (splashOn && ui::splashShows(deepWake)) startSplash(border, dark);
  input.begin();
  charging = power::board::charging();
  // A wake from deep sleep with the battery still at 3% or less and not
  // charging: back to deep sleep at once, as PxOS does, drawing and
  // mounting nothing, so the panel keeps the screen it slept on. WxOS
  // keeps no sleep record, so this is any deep sleep's wake, not only the
  // battery's.
  if (deepWake && !charging) {
    const int b = readBattery();
    if (b >= 0 && b <= power::kCriticalBatteryPercent) {
      serial_log::print("wx: wake refused reason=battery battery=%d charging=0\n", b);
      power::board::railsOff();
      display.deepSleep();
      power::board::flushLog();
      power::board::deepSleep();
    }
  }
  mountStorage();
  tones = static_cast<uint8_t*>(ps_malloc(static_cast<size_t>(ui::kScreenW) * ui::kScreenH));
  if (!tones) {
    serial_log::print("wx: out_of_memory what=tones\n");
    power::board::flushLog();
    abort();
  }

  int64_t seconds = 0;
  const bool clockOk = power::board::readClockChip(seconds);
  static wx::Shell theShell(millis(), clockOk ? seconds : 0, logLine, &memos, &tasks, &categories);
  shell = &theShell;
  shell->setMsClock(msNow);
  shell->setBorder(border, "settings");
  shell->setLight({settings.lightOn, settings.lightBrightness, settings.lightWarmth}, "settings");
  shell->setAppearance(settings.appearance, "settings");
  shell->setSleepPicture(readSleepPicture(), "settings");
  // After the store has loaded, so the records' ids come out as before.
  shell->setShuffleSeed(esp_random());
  quietCompaction.add(&memos);
  quietCompaction.add(&tasks);
  quietCompaction.add(&categories);
  quietCompaction.activity(millis());
  takeBattery(readBattery(), "boot");
  lastClockMs = lastBatteryMs = millis();
  // The simulator saves its screens as the reader holds the device, from
  // this line (docs/simulator.md). WxOS is upright only, for now.
  serial_log::print("ui: orientation=upright why=boot\n");
  serial_log::print("wx: power reset=%s deep_wake=%d charging=%d auto_sleep_min=%d light_sleep_min=%lu\n",
                    power::board::resetReason(), deepWake ? 1 : 0, charging ? 1 : 0, kAutoSleepMinutes,
                    static_cast<unsigned long>(kLightSleep ? power::kLightSleepMs / 60000 : 0));
  serial_log::print("wx: boot board=%s build=\"%s\" clock=%d\n", BoardConfig::ACTIVE.name, X4_BUILD_ID,
                    clockOk ? 1 : 0);
  // The light as PxOS's settings left it: on after a restart, or a wake from
  // deep sleep, if it was on.
  applyLight("boot");
  // The press that turned the device on or woke it is not a press.
  powerButton.ignoreUntilUp();
  // Home, drawn while the splash's refresh runs on. That refresh was the
  // full one a reset needs, so Home replaces it with a fast one, as one
  // screen replaces another. With no splash, a wake from deep sleep, a full
  // one. Its refresh runs on into loop(), which reads touch meanwhile.
  drawFrame(!splash.up, false);
  finishSplash();
  refreshPanel();
  autoSleep.activity(millis());
}

void loop() {
  input.update();
  const uint32_t now = millis();
  bool changed = false;
  const int inputsBefore = drawn.inputs;

  // The power button: a short press sleeps once it comes up (power.h). A
  // long press, held 2 s, turns the light on or off, as PxOS's does; no
  // sleep follows it.
  uint32_t heldMs = 0;
  const power::Press press = powerButton.update(power::board::powerButtonDown(), now, heldMs);
  if (press != power::Press::None) {
    serial_log::print("wx: input power press=%s held_ms=%lu t=%lu\n", power::pressName(press),
                      static_cast<unsigned long>(heldMs), static_cast<unsigned long>(now));
    if (press == power::Press::Long) {
      changed |= shell->toggleLight("power_button");
    } else if (press == power::Press::Short) {
      sleepPending = true;
      sleepCause = power::Cause::Button;
      sleepPress = press;
      sleepHeldMs = heldMs;
    }
  }

  // The pad and touch, read every loop, a refresh running or not, and given
  // to the shell as they are read: a contact's press and its lift, in the
  // order they came. The shell's work for one is small (it draws nothing),
  // so nothing waits in a queue: what changed is drawn below, ahead of the
  // panel if it is busy. FreeInk calls the pad below the screen the Home key.
  if (input.wasHomeKeyTapped() && shell->bottom(now)) {
    changed = true;
    inputChanged(now);
  }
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
    if (shell->release(at.x, at.y, static_cast<uint32_t>(input.lastTouchHeldMs()), now)) {
      changed = true;
      inputChanged(now);
    }
  }

  // Any touch or button starts auto-sleep's wait again, and so does
  // charging: unplugged, the device waits the whole time again.
  if (input.wasHomeKeyTapped() || input.wasPressed(InputManager::BTN_UP) || input.wasPressed(InputManager::BTN_DOWN) ||
      input.wasTouchPressed() || input.isTouchPressed() || powerButton.down()) {
    autoSleep.activity(now);
    quietCompaction.activity(now);
  }
  const bool nowCharging = power::board::charging();
  if (nowCharging != charging) {
    charging = nowCharging;
    serial_log::print("wx: charging=%d t=%lu\n", charging ? 1 : 0, static_cast<unsigned long>(now));
  }
  if (charging) autoSleep.activity(now);

  if (now - lastClockMs >= kClockSyncMs) {
    lastClockMs = now;
    int64_t seconds = 0;
    changed |= power::board::readClockChip(seconds) ? shell->setClock(seconds, now) : shell->tick(now);
  } else {
    changed |= shell->tick(now);
  }
  if (now - lastBatteryMs >= batteryWatch.nextReadMs()) {
    lastBatteryMs = now;
    changed |= takeBattery(readBattery(), "timer");
  }
  // The light, set at once and stored for both shells. A new border lays
  // every screen out again, and the other appearance turns every pixel
  // over: each stored for both shells, and drawn with a full refresh, which
  // leaves no ghost of the old screen.
  if (shell->takeSleepPictureChosen()) storeSleepPicture(shell->sleepPictureChoice());
  if (shell->takeLightChosen()) {
    applyLight("change");
    storeSettings(Stored::Light);
  }
  bool full = false;
  if (shell->takeBorderChosen()) {
    storeSettings(Stored::Border);
    full = true;
  }
  if (shell->takeAppearanceChosen()) {
    storeSettings(Stored::Appearance);
    full = true;
  }
  // What changed, drawn now: ahead of the panel while it is still busy with
  // the last refresh, and refreshed once it is free.
  const bool busyBefore = refreshing();
  if (!busyBefore) refreshDone(now);
  if (full || changed) {
    drawFrame(full, busyBefore);
    if (busyBefore)
      serial_log::print("wx: drawn ahead inputs=%d full=%d\n", drawn.inputs - inputsBefore, full ? 1 : 0);
  }
  if (!busyBefore && drawn.any) refreshPanel();
  // A memo being typed is saved once typing pauses (docs/wxos.md, "Typing
  // in a memo"): only with the panel free and nothing left to draw, and
  // with no finger down, so the write delays no refresh and comes between
  // no tap and the screen it changes.
  const bool busy = refreshing() || drawn.any;
  if (!contact && !busy) shell->saveIfDue(millis());

  // Sleep waits for the panel to be free and nothing left to draw, as
  // PxOS's does; the shell saves the memo first (Shell::sleep()).
  if (!sleepPending && autoSleep.due(now, kAutoSleepMinutes, busy)) {
    sleepPending = true;
    sleepCause = power::Cause::Auto;
    sleepPress = power::Press::None;
    sleepHeldMs = 0;
  }
  if (sleepPending && !busy && !powerButton.down()) {
    sleepPending = false;
    sleepNow(sleepCause, sleepPress, sleepHeldMs);
  } else if (!sleepPending) {
    // A minute untouched, and not about to sleep (which compacts anyway),
    // with the panel free.
    quietCompaction.idle(now, busy || contact || powerButton.down());
  }
  delay(kPollMs);
}
