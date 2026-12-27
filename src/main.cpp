// PxOS: the launcher, Preferences, Memos and Tasks. This file is the
// glue between the device and the organizer shell in src/ui/ (pure C++): it
// reads touch, the bottom button (the capacitive pad below the screen) and
// the two side buttons, queues them, feeds them to ui::App, draws the App
// into a portrait tone buffer, presents that to the panel in the render mode
// chosen in ui/config.h, keeps Preferences in NVS, keeps memos and tasks in the record
// store (store/collection.h: one file per app in the flash's data
// partition, littlefs, mounted under the policy in storage/data_mount.h:
// never formatted unless blank), checks the microSD card at boot within a
// time limit (storage/card.h), copies every record to the card as a
// plain-text file from a task of its own (store/card_copy.h,
// store/card_worker.h), takes snapshots on the card and runs Import and
// Restore from Preferences > Storage (store/backups.h), keeps the store's
// records in PSRAM
// (store/memory.h) and compacts its files before sleep or when idle
// (store/compaction.h), runs the store's bench when asked over serial
// ("bench 100"), restarts the device when Preferences > Storage asks, and
// sleeps: on a
// press of the power button or after the Auto-sleep time, light sleep
// first and deep sleep after an hour, waking on the power button only
// (power/power.h, docs/power.md). The clock comes from the clock chip, read
// at boot, at every wake and once a minute, and written by Set Time and Set
// Date. The battery gauge is read at boot, at every wake and once a minute,
// for the launcher's battery icon, a low-battery alert at 10% and a sleep
// at 3%. The frontlight follows Preferences > Screen > Frontlight, the Light action and a
// 2 s hold of the power button, and is off while the device sleeps
// (docs/light.md).
//
// Touch goes through FreeInk's InputManager with the SDK's own X4 Pro profile
// (S-Y), which gives panel coordinates; probe::panelToPortrait turns them
// upright. The touch probe (src/probe/) confirmed that pairing on hardware.
//
// Log lines start with "ui: ". The simulator's scenarios wait on them.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <XteinkDetect.h>

#include <x4_build_id.h>  // X4_BUILD_ID: generated at build time, "sim" in the simulator

#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <new>

#ifdef ESP_PLATFORM
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "drive/usb_phy.h"
#include "esp_heap_caps.h"
#else
#include "sim_host.h"  // the simulator's options (a fixed pairing code for the tests, the splash) and its flash
#endif

#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"

#include "book/card_books.h"
#include "dev/dev_apps.h"
#include "dev/dev_command.h"
#include "drive/drive_records.h"
#include "log/serial_log.h"
#include "power/board.h"
#include "power/crash_report.h"
#include "power/frontlight.h"
#include "picture/draw.h"
#include "power/power.h"
#include "probe/geometry.h"
#include "storage/card.h"
#include "storage/data_mount.h"
#include "storage/sdmmc_card.h"
#include "store/backups.h"
#include "store/card_records.h"
#include "store/bench.h"
#include "store/card_copy.h"
#include "store/card_worker.h"
#include "store/collection.h"
#include "store/compaction.h"
#include "store/flash_files.h"
#include "store/littlefs_files.h"
#include "store/memory.h"
#include "store/sync.h"
#include "store/sync_secure.h"
#include "net/wifi.h"
#include "net/wifi_service.h"
#include "net/wifi_worker.h"
#include "net/root_bundle.h"
#include "net/web_service.h"
#include "net/web_transport.h"
#include "net/tls_memory.h"
#include "net/web_worker.h"
#include "web/instapaper.h"
#include "web/web_pages.h"
#include "ui/app.h"
#include "ui/cover_worker.h"
#include "ui/config.h"
#include "ui/datebook.h"
#include "ui/drive_app.h"
#include "ui/records.h"
#include "ui/settings_nvs.h"
#include "ui/splash.h"
#include "ui/storage.h"

// Refresh in the background: start the panel's waveform and keep reading
// touch while it runs, so taps made during a refresh are queued, not lost,
// and drawn while the panel is still busy. Uses FreeInk's
// displayBufferAsync(). On by default since the first typing session on the
// device (docs/memos.md); build with -DX4_UI_ASYNC_REFRESH=0 for blocking
// refreshes, as the simulator's x4sim-blocking runner does.
#ifndef X4_UI_ASYNC_REFRESH
#define X4_UI_ASYNC_REFRESH 1
#endif
// How a keypress that changes only the cursor's line is shown: 0, a fast
// refresh of the whole screen (known to work); 1, FreeInk's windowed refresh
// of the line's 480 x 56 band, not yet tried on this device. The simulator's
// x4sim-window runner builds with 1.
#ifndef X4_UI_LINE_REFRESH_WINDOW
#define X4_UI_LINE_REFRESH_WINDOW 0
#endif
// Sleep's first stage: 1, light sleep for power::kLightSleepMs, then deep
// sleep; 0, deep sleep at once, for when light sleep turns out to cost more
// than it saves on the device (docs/power.md).
#ifndef X4_POWER_LIGHT_SLEEP
#define X4_POWER_LIGHT_SLEEP 1
#endif

#ifdef ESP_PLATFORM
// The UI runs on Arduino's loop task, which gets this much stack: 16 KB,
// not the core's 8 KB. The deepest chain of calls the image shows from it
// was 6.3 KB, 1.9 KB short of 8 KB, before the calls through pointers
// (the sync step's screen, drawn from inside runDeviceSync), which that
// count leaves out. CrossPoint uses 24 KB on this board for the same
// reason. The stack is internal RAM, taken once at boot. package.sh fails
// the build when that chain passes 12 KB (scripts/stack_frames.py).
SET_LOOP_TASK_STACK_SIZE(16 * 1024);
#endif

namespace {

// Gray4 always refreshes the blocking way: its passes cannot overlap input.
constexpr bool kAsyncRefresh = X4_UI_ASYNC_REFRESH != 0 && ui::kRenderMode == ui::RenderMode::Mono;
constexpr bool kLineRefreshWindow = X4_UI_LINE_REFRESH_WINDOW != 0 && ui::kRenderMode == ui::RenderMode::Mono;
constexpr bool kLightSleep = X4_POWER_LIGHT_SLEEP != 0;

// Pins come from BoardConfig::ACTIVE in begin(); the constructor arguments are
// kept by the SDK only for source compatibility.
EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;
Preferences nvs;

constexpr const char* kNvsNamespace = ui::settings_nvs::kNamespace;
// The data partition, its mount point and the record store's folder
// (store/littlefs_files.h).
using store::kFsPartition;
using store::kStoreDir;
// Where memos were kept, one file each, until the record store: read once
// to move them in (ui/memos.h).
constexpr const char* kLegacyMemoDir = "/memos";
constexpr uint32_t kPollMs = 5;
constexpr uint32_t kHeartbeatMs = 10000;
// How often the clock is read from the clock chip while awake.
constexpr uint32_t kClockSyncMs = 60000;
// How long loop() may take before the watchdog restarts the device
// (docs/power.md, "The watchdog"): many times the longest stretch a pass
// rightly takes; what may rightly take longer pauses it (LoopWatchPause).
constexpr uint32_t kLoopWatchMs = 60000;

// A stretch that may rightly run past kLoopWatchMs, such as a sync session
// waiting on the Mac: the loop is off the watchdog until it ends.
struct LoopWatchPause {
  LoopWatchPause() { power::board::pauseLoopWatch(); }
  ~LoopWatchPause() { power::board::resumeLoopWatch(); }
  LoopWatchPause(const LoopWatchPause&) = delete;
  LoopWatchPause& operator=(const LoopWatchPause&) = delete;
};

uint8_t* tones = nullptr;  // 480 x 800 portrait, one byte per pixel (PSRAM)
uint8_t* grayBase = nullptr;
uint8_t* grayLsb = nullptr;
uint8_t* grayMsb = nullptr;
ui::App* app = nullptr;

// As in the probe: a press counts only if the finger has been up since the
// last refresh ended, so one contact gives at most one action, and a contact
// that began while the panel was refreshing is not taken.
bool armed = false;
bool contactTaken = false;  // the contact down now was taken as a tap: its release is passed on too
bool contactOnKeyboard = false;  // it came down on the on-screen keyboard: its release's place is not logged either
uint32_t pressSeq = 0;
uint32_t refreshCount = 0;
uint32_t lastHeartbeatMs = 0;
bool refreshInFlight = false;  // an async refresh started and not yet seen done
uint32_t refreshStartMs = 0;
bool stepPending = false;      // the refresh running shows a launcher icon pressed: App::afterRefresh() runs once it is done

// A touch's place for the log: "x=X y=Y", portrait, or "kb=1" on the
// on-screen keyboard (App::touchOnKeyboard()), where a place is a key and a
// log kept while a password is typed would hold it.
struct TouchPlace {
  char text[24];
  TouchPlace(bool onKeyboard, int x, int y) {
    if (onKeyboard) {
      std::strcpy(text, "kb=1");
    } else {
      std::snprintf(text, sizeof(text), "x=%d y=%d", x, y);
    }
  }
};

// What has been drawn into the panel's framebuffer since the last refresh
// started, and not yet refreshed.
struct Drawn {
  bool any = false;
  ui::Refresh refresh = ui::Refresh::None;  // what the inputs drawn asked for
  bool oneBand = false;  // every draw was of the same line band, `band`
  ui::Rect band = {0, 0, 0, 0};
  int inputs = 0;
  uint32_t drawMs = 0;   // drawing while the panel was free
  uint32_t aheadMs = 0;  // drawing while it was still busy with the last refresh
  // How the last draw held the screen: the App's orientation, but upright
  // for a sleep picture or cover, whatever the App's.
  ui::Orientation orientation = ui::Orientation::Upright;
};
Drawn drawn;

// Taps and key presses wait here until the panel is free. In the blocking
// mode the queue holds what one poll saw; in the async mode it fills while a
// refresh runs, and every input in it is applied before the next refresh.
// Up is a contact lifting, at its last point after `ms` down: the App
// ends a drag or a flick on content with it (ui::App::release).
struct Input {
  // BottomHold: the home button held (FreeInk's long press), which opens
  // the floating bar. Rest: a contact on a paged screen's content kept
  // still long enough to be a tap (App::takeRestTap()).
  enum Kind : uint8_t { Tap, Bottom, BottomHold, Left, Right, Up, Rest } kind;
  int16_t x, y;
  uint32_t ms;
};
constexpr int kQueueSize = 64;
Input inputQueue[kQueueSize];
int queueHead = 0, queueCount = 0;

void logLine(const char* line) { serial_log::print("%s\n", line); }

void enqueue(Input in) {
  if (queueCount == kQueueSize) {
    serial_log::print("ui: input dropped reason=queue_full\n");
    return;
  }
  inputQueue[(queueHead + queueCount) % kQueueSize] = in;
  ++queueCount;
}

bool refreshing() { return kAsyncRefresh && display.refreshBusy(); }

// A drag near the right edge that has lifted (docs/scrolling.md), until the
// refresh that shows where it went is done.
struct ScrollLift {
  bool waiting = false;
  uint32_t atMs = 0;
  uint32_t refresh = 0;  // that refresh's number
};
ScrollLift scrollLift;

void scrollShown(uint32_t now) {
  if (!scrollLift.waiting || refreshCount < scrollLift.refresh) return;
  scrollLift.waiting = false;
  serial_log::print("ui: scroll shown n=%lu lift_ms=%lu\n", static_cast<unsigned long>(refreshCount),
                    static_cast<unsigned long>(now - scrollLift.atMs));
}

// The old memo files, under /memos in the littlefs partition, one per memo:
// read, and removed once moved into the record store (ui/memos.h). Nothing
// new is written there.
class LegacyMemoFiles : public ui::RecordStore {
 public:
  bool mounted = false;

  bool list(std::vector<std::string>& names) override {
    names.clear();
    if (!mounted || !LittleFS.exists(kLegacyMemoDir)) return false;
    File dir = LittleFS.open(kLegacyMemoDir);
    if (!dir || !dir.isDirectory()) return false;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
      if (f.isDirectory()) continue;
      names.push_back(f.name());
    }
    return true;
  }
  bool read(const std::string& name, std::vector<uint8_t>& out) override {
    if (!mounted) return false;
    File f = LittleFS.open(path(name).c_str(), "r");
    if (!f) return false;
    out.resize(f.size());
    const size_t n = out.empty() ? 0 : f.read(out.data(), out.size());
    f.close();
    return n == out.size();
  }
  bool write(const std::string&, const uint8_t*, size_t) override { return false; }
  bool remove(const std::string& name) override { return mounted && LittleFS.remove(path(name).c_str()); }

 private:
  static std::string path(const std::string& name) { return std::string(kLegacyMemoDir) + "/" + name; }
};
LegacyMemoFiles legacyMemos;

// The record store's files (store/littlefs_files.h).
store::LittleFsStoreFiles storeFiles;

uint32_t msNow() { return millis(); }
// What the store needs from the device: the clock chip for record times
// (read here, on the main loop, which owns the I2C bus it shares with the
// touch controller), the chip's random number generator for ids, the ms
// clock for timings, and the log.
store::Env storeEnv() {
  store::Env e;
  e.clock = power::board::readClockChip;
  e.random = esp_random;
  e.nowMs = msNow;
  e.log = logLine;
  return e;
}
store::Collection memos("memos", &storeFiles, storeEnv());
// Tasks (ui/tasks.h): the same store, its own file, /store/tasks.db.
store::Collection tasks("tasks", &storeFiles, storeEnv());
// Datebook's events (ui/datebook.h): /store/events.db, created at the first
// save. The App loads them and Datebook shows them; the store, its card
// copy, snapshots, Import and Restore keep them as they keep the others.
store::Collection events("events", &storeFiles, storeEnv());
// What card apps keep (ui/card_state.h): /store/app-state.db.
store::Collection cardStates(ui::kCardStateCollection, &storeFiles, storeEnv());
// Memos' and Tasks' categories (store/categories.h): /store/categories.db,
// one record per app. Its ids come from the collection's own sequence, not
// the chip's: two records that never leave the device, and the
// simulator's memo and task ids stay as its scenarios expect.
store::Env categoriesEnv() {
  store::Env e = storeEnv();
  e.random = nullptr;
  return e;
}
store::Collection categories("categories", &storeFiles, categoriesEnv());
// For the store's id, made once (store/backups.h): the chip's random
// number generator. The simulator's counts 1, 2, 3 for record ids, so it
// gives the store a fixed id of its own instead, leaving the record ids
// its scenarios expect as they were.
#ifdef ESP_PLATFORM
uint32_t storeIdRandom() { return esp_random(); }
#else
uint32_t storeIdRandom() { return 0x5eed0001u; }
#endif
store::Env storeIdEnv() {
  store::Env e = storeEnv();
  e.random = storeIdRandom;
  return e;
}
// The clock chip, for the App (ui/clock_chip.h): read on the main loop,
// which owns the I2C bus, as the store's clock is.
class DeviceClockChip : public ui::ClockChip {
 public:
  ui::ChipTime read(int64_t& seconds) override { return power::board::clockChipTime(seconds); }
  bool write(int64_t seconds) override { return power::board::setClockChip(seconds); }
};
DeviceClockChip clockChip;

// Compaction at a moment nobody is waiting on: before sleep, or after a
// minute without a touch (store/compaction.h).
store::QuietCompaction quietCompaction;

#ifdef ESP_PLATFORM
// Out of memory, in the store's containers (store/memory.h) or in any
// operator new. The firmware builds without exceptions, and no caller has
// a way on without the block it asked for, so this logs a line and aborts:
// the reset reason and this line say why. The line fits print()'s stack
// buffer, so logging it asks for no memory. `bytes` is 0 from operator
// new, which does not say how much it wanted.
[[noreturn]] void outOfMemory(size_t bytes) {
  serial_log::print("ui: out_of_memory bytes=%lu free=%lu largest=%lu psram_free=%lu task=%s\n",
                    static_cast<unsigned long>(bytes), static_cast<unsigned long>(ESP.getFreeHeap()),
                    static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                    static_cast<unsigned long>(ESP.getFreePsram()), pcTaskGetName(nullptr));
  std::abort();
}
void storeOutOfMemory(size_t bytes) { outOfMemory(bytes); }
void newOutOfMemory() { outOfMemory(0); }
#endif

store::FlashDataPartition dataPartition;
storage::DataMountResult dataMount;

// How far each desktop has caught up (store/sync.h, /store/sync.txt), read
// before anything can compact the memos, so deletions a desktop has not
// had are held from the start.
store::SyncMarks syncMarks(&storeFiles);
// The Mac's own calendars (store/outside.h, /store/outside.txt): read-only,
// shown in Datebook, replaced by a sync's step 8.
store::OutsideStore outsideCalendars(&storeFiles);
void loadSyncMarks() {
  if (!storeFiles.mounted) return;
  const store::OutsideStore::LoadReport outside = outsideCalendars.load();
  if (!outside.ok || outside.calendars > 0)
    serial_log::print("ui: outside loaded ok=%d calendars=%d events=%d\n", outside.ok ? 1 : 0, outside.calendars,
                      outside.events);
  const bool ok = syncMarks.load();
  memos.holdDeletionsAfter(syncMarks.holdFor("memos"));
  if (!ok || syncMarks.holdFor("memos") != store::Collection::kHoldNothing)
    serial_log::print("ui: sync marks ok=%d memos_hold=%lu\n", ok ? 1 : 0,
                      static_cast<unsigned long>(syncMarks.holdFor("memos")));
}

// Mounts the data partition under the policy in storage/data_mount.h: as it
// is; or, only when every byte is 0xFF, formatted; or not at all, leaving
// it as it was. Then makes the record store's folder.
void mountStorage() {
  dataMount = storage::mountData(dataPartition, logLine);
  const bool ok = dataMount.mounted;
  bool dir = ok && LittleFS.exists(kStoreDir);
  if (ok && !dir) dir = LittleFS.mkdir(kStoreDir);
  storeFiles.mounted = ok && dir;
  legacyMemos.mounted = ok;
  loadSyncMarks();
  const esp_partition_t* p = dataPartition.partition();
  serial_log::print("ui: storage mount=%s formatted=%d store_dir=%d total=%u used=%u reason=%s partition=%s offset=0x%lx "
                    "size=0x%lx\n",
                    ok ? "ok" : "failed", dataMount.formatted ? 1 : 0, dir ? 1 : 0,
                    ok ? static_cast<unsigned>(LittleFS.totalBytes()) : 0u,
                    ok ? static_cast<unsigned>(LittleFS.usedBytes()) : 0u, dataMount.reason, kFsPartition,
                    static_cast<unsigned long>(p ? p->address : 0), static_cast<unsigned long>(p ? p->size : 0));
}

// The microSD card, checked once at boot and again by Test card in
// Preferences > Storage. Never formatted; written only inside its own
// folder (storage/card.h).
storage::Card card(storage::sdmmcCard(), logLine);
// The card copy of every record (store/card_copy.h). Its card I/O runs in
// a task of its own (store/card_worker.h).
store::CardCopy cardCopy(card, logLine);
// Snapshots on the card, Import and Restore (store/backups.h), through the
// card copy's worker.
store::Backups backups(cardCopy, storeEnv());
// Every card app's records (store/card_records.h), made once the App has
// the categories.
store::CardRecords* cardRecords = nullptr;

// Writes what the store holds only in memory: before a restart, a sleep or
// a share.
void flushStore() {
  memos.flush();
  tasks.flush();
  events.flush();
  categories.flush();
  cardStates.flush();
  cardRecords->flush();
}
// The settings file in a snapshot: Preferences as they are now.
// Preferences as they are now, and each app's own preferences after them.
std::string settingsTextNow() { return app ? app->settingsFileText() : std::string(); }

// Restart from Preferences > Storage: lets the last refresh finish, writes
// what the store holds only in memory, waits for the card file in hand,
// unmounts the data partition and closes NVS, then resets the chip.
[[noreturn]] void restartDevice() {
  serial_log::print("ui: restart\n");
  if (kAsyncRefresh) display.waitRefreshComplete();
  flushStore();
  cardCopy.pause();
  LittleFS.end();
  nvs.end();
  power::board::flushLog();
  delay(100);
  esp_restart();
}

// What Preferences > Storage shows: the card, each app's records, the
// card copy and the data partition. The card's state is the card copy's
// last view of it, so drawing never waits on the card's lock.
class DeviceStorage : public ui::Storage {
 public:
  const storage::CardStatus& card() const override { return cardCopy.cardStatus(); }
  const storage::CardTest& lastCardTest() const override { return ::card.lastTest(); }
  bool internalSpace(size_t& used, size_t& total) const override { return storeFiles.space(used, total); }
  int appRecords(AppRecords* out, int max) const override {
    int n = 0;
    for (int i = 0; i < cardCopy.collections() && n < max; ++i)
      out[n++] = {cardCopy.label(i), cardCopy.collection(i).count()};
    return n;
  }
  int cardCopyWaiting() const override { return dataMount.unreadable() ? -1 : cardCopy.waiting(); }
  // Eject waits for the card file in hand, writes the card marks to flash
  // and powers the card down (GPIO5 high); Use card checks it again in the
  // background.
  void eject() override { cardCopy.eject(); }
  void useCard() override { cardCopy.useCard(); }
  bool ejected() const override { return cardCopy.ejected(); }
  bool otherDevice() const override { return cardCopy.otherDevice(); }
  store::Backups* backups() override { return &::backups; }
  // Waits for the card file the copy has in hand, then tests; a card it
  // finds gets a full catch-up.
  void testCard() override {
    {
      std::lock_guard<std::mutex> g(cardCopy.lock());
      ::card.test();
    }
    cardCopy.tested();
  }
  bool internalUnreadable() const override { return dataMount.unreadable(); }
};
DeviceStorage deviceStorage;
// The Reader's books (docs/reader.md): the .epub files in /pxos/books/,
// read under the card's lock while the card is mounted and not ejected.
// Another device's card is fine to read books from.
book::CardBooks cardBooks(card.driver(), storage::sdmmcCardFolders(), cardCopy.lock(),
                          [] { return cardCopy.mounted() && !cardCopy.ejected(); },
                          [] { return cardCopy.cardLooks(); });
// The web pages `web fetch` keeps in /pxos/web/ (docs/web.md), for the
// Reader's `web open`: read as the books are.
web::CardPages webPages(card.driver(), cardCopy.lock(), [] { return cardCopy.mounted() && !cardCopy.ejected(); });
// The card, for what follows it as it comes and goes: card apps and Files.
ui::CardAt cardAt() {
  return cardCopy.ejected()    ? ui::CardAt::Out
         : cardCopy.checking() ? ui::CardAt::Checking
         : cardCopy.mounted()  ? ui::CardAt::In
                               : ui::CardAt::Out;
}
// The apps on the card (ui/card_apps.h), in /pxos/apps/. Any device's card
// will do, as for books.
class DeviceCardApps : public ui::CardAppSource {
 public:
  DeviceCardApps() : CardAppSource(card.driver(), cardCopy.lock()) {}
  ui::CardAt at() const override { return cardAt(); }

 protected:
  bool mounted() override { return cardCopy.mountedOrCheck(); }
  void readFailed() override { cardCopy.recheck(); }
};
DeviceCardApps cardApps;
dev::AppFiles devAppFiles(cardApps);
// The card's folders, for Files (ui/files.h), which has no other way to it.
class DeviceFiles : public ui::CardFiles {
 public:
  DeviceFiles() : CardFiles(storage::sdmmcCardFolders(), cardCopy.lock()) {}
  ui::CardAt at() const override { return cardAt(); }
  void look() override { cardCopy.recheck(); }

 protected:
  bool mounted() override { return card.status().mounted; }
};
DeviceFiles deviceFiles;

// The settings record (ui/settings_nvs.h), which WxOS reads and writes too.
ui::Settings loadSettings(bool& loaded) {
  ui::Settings s = ui::Settings::defaults();
  loaded = ui::settings_nvs::read(nvs, s) == ui::settings_nvs::Read::Loaded;
  return s;
}

void saveSettings(const ui::Settings& s) {
  const size_t n = ui::settings_nvs::write(nvs, s);
  serial_log::print("ui: settings saved bytes=%u ok=%d\n", static_cast<unsigned>(n), n == ui::kSettingsBytes ? 1 : 0);
}

// Each app's own preferences (ui/app_prefs.h): one NVS record per app,
// "ap-<app>", beside the settings, and each app's state, where it was left,
// under "as-<app>". A missing, damaged or unknown-version record leaves
// that app at its defaults. State is logged as "ui: app state read" and
// "ui: app state written", the App's own "save" and "load" lines being
// what it decided.
ui::AppPrefs loadAppPrefs() {
  ui::AppPrefs p = ui::organizerAppPrefs();
  for (int a = 0; a < p.apps(); ++a) {
    const std::string key = ui::appPrefsKey(p.spec(a));
    uint8_t buf[ui::kMaxAppPrefsBytes];
    const size_t len = nvs.getBytesLength(key.c_str());
    size_t got = 0;
    if (len > 0 && len <= sizeof(buf)) got = nvs.getBytes(key.c_str(), buf, len);
    // A record too long for this build is read as damaged.
    const ui::AppPrefsLoad l = len > sizeof(buf) ? p.decode(a, buf, 1) : p.decode(a, buf, got);
    const bool state = p.spec(a).kind == ui::AppPrefsKind::Unsaved;
    serial_log::print("ui: %s app=%s key=%s bytes=%u result=%s\n", state ? "app state read" : "app prefs load", p.spec(a).app,
                      key.c_str(), static_cast<unsigned>(len), ui::appPrefsLoadName(l));
  }
  return p;
}

// Saves the apps whose bits are set in `changed` (App::takeAppPrefsChanged).
void saveAppPrefs(const ui::AppPrefs& p, uint32_t changed) {
  std::vector<uint8_t> buf;
  for (int a = 0; a < p.apps(); ++a) {
    if (!(changed & (1u << a))) continue;
    p.encode(a, buf);
    const std::string key = ui::appPrefsKey(p.spec(a));
    const size_t n = nvs.putBytes(key.c_str(), buf.data(), buf.size());
    const bool state = p.spec(a).kind == ui::AppPrefsKind::Unsaved;
    serial_log::print("ui: %s app=%s key=%s bytes=%u ok=%d\n", state ? "app state written" : "app prefs saved", p.spec(a).app,
                      key.c_str(), static_cast<unsigned>(n), n == buf.size() ? 1 : 0);
  }
}

// The card's apps as the launcher last had them, for its first draw after
// the next boot (App::setCardApps).
constexpr const char* kNvsCardApps = "card-apps";
constexpr size_t kCardAppsMax = 4096;

// Their icons, which NVS has no room for.
constexpr const char* kCardIconsFile = "app-icons.bin";
uint32_t cardIconsCrc = 0;  // of what that holds

std::vector<uint8_t> loadCardIcons() {
  std::vector<uint8_t> icons;
  if (!storeFiles.read(kCardIconsFile, icons)) icons.clear();
  cardIconsCrc = ui::crc32(icons.data(), icons.size());
  return icons;
}

void saveCardApps() {
  if (!app->takeCardAppsChanged()) return;
  const std::string list = app->cardAppsKnown();
  if (list.empty()) {
    nvs.remove(kNvsCardApps);
    return;  // the icons stay for when the card is back
  }
  nvs.putBytes(kNvsCardApps, list.data(), list.size());
  const std::vector<uint8_t> icons = app->cardIconsKnown();
  const uint32_t crc = ui::crc32(icons.data(), icons.size());
  if (crc == cardIconsCrc) return;
  const bool ok = storeFiles.replace(kCardIconsFile, icons.data(), icons.size());
  if (ok) cardIconsCrc = crc;
  serial_log::print("ui: card icons saved bytes=%u ok=%d\n", static_cast<unsigned>(icons.size()), ok ? 1 : 0);
}

// Going back to a card app after a deep sleep takes the card, which is
// looked at beside the rest of setup() and waited for no longer than this
// from when that began. A card that answers the first time takes about
// 600 ms, and with none in the check takes 800 ms or more.
constexpr uint32_t kCardWakeMs = 1000;

void startCardCheck() {
  cardCopy.woke();
  cardCopy.service();
  startCardWorker(cardCopy);
}

// Whether a card is in and can be read, once that is known.
bool waitForCard(uint32_t since) {
  const uint32_t t0 = millis();
  bool checked = false, in = false;
  for (;;) {
    {
      // Held by the check while it runs.
      std::unique_lock<std::mutex> g(cardCopy.lock(), std::try_to_lock);
      if (g.owns_lock()) {
        checked = card.status().checked;
        in = card.status().mounted;
      }
    }
    if (checked || millis() - since >= kCardWakeMs) break;
    pollCardWorker(cardCopy);
    delay(5);
  }
  // None: its apps are off the launcher before that is drawn.
  if (checked && !in) cardCopy.service();
  serial_log::print("ui: card wake in=%d checked=%d waited_ms=%lu since_ms=%lu\n", in ? 1 : 0, checked ? 1 : 0,
                    static_cast<unsigned long>(millis() - t0), static_cast<unsigned long>(millis() - since));
  return in;
}

void saveChanged() {
  if (app->takeSettingsChanged()) saveSettings(app->settings());
  if (const uint32_t c = app->takeAppPrefsChanged()) saveAppPrefs(app->appPrefs(), c);
}

// The one place a CursorLine refresh goes to the panel when
// kLineRefreshWindow is on: FreeInk's windowed refresh of the band, in the
// panel's own frame (ui::panelRect). Upright, portrait (x, y) is panel
// (y, 479 - x), so the full-width band is a strip of the panel's native x
// axis, which the band's 8 px edges keep byte-aligned; turned, the band
// runs along that axis, from 0 to 800. displayWindow() blocks; there is no
// async form of it.
void showCursorLine(const ui::Rect& band) {
  const ui::Rect n = ui::panelRect(app->orientation(), band);
  display.displayWindow(static_cast<uint16_t>(n.x), static_cast<uint16_t>(n.y), static_cast<uint16_t>(n.w),
                        static_cast<uint16_t>(n.h));
}

// Draws the App into the tone buffer and presents what it drew into the
// panel's framebuffer, without refreshing. The tone buffer and the
// framebuffer keep the last draw, so a keypress on the cursor's line redraws
// and presents only that line's band.
//
// In the async mode this also runs while the panel is still busy with the
// last refresh ("drawing ahead"). FreeInk allows it: displayBufferAsync()
// streams the framebuffer to the panel's RAM and copies it to its own 48 KB
// shadow before it returns, and the end of the refresh syncs the panel's
// previous-frame plane from that shadow, never from the framebuffer
// (FreeInkDisplay.cpp, displayAsyncImpl). Every path that does not keep the
// shadow (an inverted panel, a driver without async, the X3, a failed
// allocation) refreshes blocking, so refreshBusy() is never true there.
void drawFrame(ui::Refresh r, bool ahead) {
  const uint32_t t0 = millis();
  ui::Surface s(tones, ui::kRenderMode, app->orientation());
  const ui::Rect area = app->draw(s, t0, true);
  drawn.orientation = s.orientation();
  // Gray4 presents the whole screen when it refreshes: its planes are built
  // together.
  if (ui::kRenderMode == ui::RenderMode::Mono) ui::presentMono(s, display.getFrameBuffer(), display.getDisplayWidthBytes(), area);
  const bool band = area.h < s.height();
  const bool sameBand = band && drawn.band.y == area.y && drawn.band.h == area.h;
  drawn.oneBand = drawn.any ? drawn.oneBand && sameBand : band;
  drawn.band = area;
  drawn.any = true;
  drawn.refresh = ui::moreRefresh(drawn.refresh, r);
  (ahead ? drawn.aheadMs : drawn.drawMs) += millis() - t0;
}

// Pictures in 4-level gray, in the Mono build (docs/power.md#the-gray-pass):
// the Book cover sleep screen, and a picture of a book's shown on the whole
// screen (docs/reader.md#pictures-in-the-text). Its 1-bit picture is drawn
// and refreshed first, full, so it stays on the panel if the gray pass is
// not run. Then the 2-bit picture goes over it as FreeInk's absolute
// planes, every pixel's level, in one gray waveform, and the driver is
// given the 1-bit frame back as its baseline: the next full refresh (the
// wake's, a deep wake's boot, or the page's after the picture's view) then
// starts clean. The same calls, in the same order, as CrossPoint's gray
// sleep cover through this FreeInk commit.
struct GrayPass {
  freeink::GrayscaleMode mode = freeink::GrayscaleMode::Overlay;
  freeink::GrayscaleCapabilities caps;
  bool run = false;               // the gray pass runs after the 1-bit refresh
  const char* skipped = nullptr;  // or why it does not, for the log
};

uint8_t* allocate(size_t n);

// Before the 1-bit refresh, with the frame buffer holding the 1-bit
// picture: whether the gray pass will run (`wanted`: there is a 2-bit
// picture), the frame copied for the driver's baseline. Direct, one
// activation with the full image waveform, where the panel's controller
// offers it (FreeInk's UC8179 and UC8279 do), else Absolute (its SSD1677);
// the controller is the one boot found (applyXteinkDisplayController(), the
// `ui: boot` line's).
GrayPass grayReady(bool wanted) {
  GrayPass g;
  if (ui::kRenderMode != ui::RenderMode::Mono || !wanted) return g;
  const bool direct = display.grayscaleCapabilities(freeink::GrayscaleMode::Direct).supported();
  g.mode = direct ? freeink::GrayscaleMode::Direct : freeink::GrayscaleMode::Absolute;
  g.caps = display.grayscaleCapabilities(g.mode);
  if (!g.caps.supported()) {
    g.skipped = "panel";
    return g;
  }
  // Kept from the first gray pass on, in PSRAM: 3 x 48,000 bytes.
  const size_t plane = static_cast<size_t>(display.getDisplayWidthBytes()) * display.getDisplayHeight();
  if (!grayBase) grayBase = allocate(plane);
  if (!grayLsb) grayLsb = allocate(plane);
  if (!grayMsb) grayMsb = allocate(plane);
  if (!grayBase || !grayLsb || !grayMsb) {
    g.skipped = "memory";
    return g;
  }
  // Now: a refresh may swap the frame buffer for the one before.
  memcpy(grayBase, display.getFrameBuffer(), plane);
  g.run = true;
  return g;
}

// The sleep cover's planes: the 2-bit cover, upright on the panel; `tones`
// is drawn again whole at the wake.
void sleepCoverPlanes() {
  ui::Surface s(tones, ui::RenderMode::Gray4, ui::Orientation::Upright);
  s.clear(ui::kWhite);
  picture::draw(s, *app->sleepGrayCover(), 0, 0, false);
}

// The picture view's planes: the App's screen drawn in Gray4, which draws
// the view's 2-bit picture, in the App's orientation.
void pictureViewPlanes() {
  ui::Surface s(tones, ui::RenderMode::Gray4, app->orientation());
  app->draw(s, millis());
}

enum class GrayPicture : uint8_t { SleepCover, PictureView };

// After the 1-bit refresh. Draws the 2-bit picture into a Gray4 surface
// over `tones`, which it leaves holding it (called directly, not through a
// pointer, so package.sh's stack check follows the draw). Logs `ui: <what>`
// (sleep_gray, picture_gray), with how long the planes took to make and
// the gray waveform to run, or why it was skipped; returns "shown" or that
// reason ("panel", "memory", "refused").
const char* grayRun(const GrayPass& g, const char* what, GrayPicture picture) {
  if (!g.run) {
    if (g.skipped) serial_log::print("ui: %s skipped why=%s\n", what, g.skipped);
    return g.skipped ? g.skipped : "none";
  }
  const uint32_t t0 = millis();
  const int wb = display.getDisplayWidthBytes();
  if (picture == GrayPicture::SleepCover)
    sleepCoverPlanes();
  else
    pictureViewPlanes();
  ui::Surface s(tones, ui::RenderMode::Gray4, drawn.orientation);
  ui::presentGray(s, nullptr, grayLsb, grayMsb, wb);
  memcpy(display.getFrameBuffer(), grayBase, static_cast<size_t>(wb) * display.getDisplayHeight());
  const uint32_t t1 = millis();
  const char* modeName = g.mode == freeink::GrayscaleMode::Direct ? "direct" : "absolute";
  const char* baseName = g.caps.base == freeink::GrayscaleBase::Combined ? "combined" : "separate";
  if (!display.displayGrayscaleBase(g.mode)) {
    serial_log::print("ui: %s skipped why=refused mode=%s\n", what, modeName);
    return "refused";
  }
  display.copyGrayscaleBuffers(grayLsb, grayMsb);
  display.displayGrayBuffer(true);
  const uint32_t t2 = millis();
  display.cleanupGrayscaleBuffers(grayBase);
  serial_log::print("ui: %s mode=%s base=%s planes_ms=%lu gray_ms=%lu cleanup_ms=%lu\n", what, modeName, baseName,
                    static_cast<unsigned long>(t1 - t0), static_cast<unsigned long>(t2 - t1),
                    static_cast<unsigned long>(millis() - t2));
  return "shown";
}

// Refreshes the panel with what drawFrame() drew. Logs how long each part
// took: drawing while the panel was free and while it was busy, finishing
// the last refresh (FreeInk's sync of the panel's previous frame), and the
// refresh call itself, which in the async mode returns when the waveform
// starts, not when the change is visible. `sleepScreen`: the refresh
// blocks, and the panel's analog circuits are turned off after it
// (FreeInk's turnOffScreen), so the panel sits idle while the device sleeps.
void refreshPanel(bool sleepScreen = false) {
  const ui::Refresh r = drawn.refresh;
  // A line refresh whose draws were not all of one band (lines changed on
  // two rows, drawn ahead and then after) shows the whole screen.
  const ui::Refresh shown = r == ui::Refresh::CursorLine && !drawn.oneBand ? ui::Refresh::Fast : r;
  const auto mode = shown == ui::Refresh::Full ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH;
  const uint32_t syncStart = millis();
  if (kAsyncRefresh) display.waitRefreshComplete();
  const uint32_t start = millis();
  // A picture's view, the first refresh that shows it: full and blocking,
  // then its gray pass.
  const bool pictureGray = ui::kRenderMode == ui::RenderMode::Mono && !sleepScreen &&
                           shown == ui::Refresh::Full && app->readerGrayPicture() != nullptr;
  if (pictureGray) {
    const GrayPass gray = grayReady(true);
    display.displayBuffer(mode);
    app->readerGrayPictureShown(grayRun(gray, "picture_gray", GrayPicture::PictureView));
    // `tones` back to the 1-bit view the frame buffer holds, for what is
    // drawn over it next.
    ui::Surface m(tones, ui::kRenderMode, app->orientation());
    app->draw(m, millis());
    // Blocking, as with no async refresh: a contact begun meanwhile is not
    // taken, so it does not close the view it was waiting for.
    armed = false;
  } else if (ui::kRenderMode == ui::RenderMode::Mono) {
    if (sleepScreen) {
      display.displayBuffer(mode, true);
    } else if (shown == ui::Refresh::CursorLine && kLineRefreshWindow) {
      showCursorLine(drawn.band);
    } else if (kAsyncRefresh) {
      display.displayBufferAsync(mode);
      refreshInFlight = true;
      refreshStartMs = start;
    } else {
      display.displayBuffer(mode);
    }
  } else {
    // Untested on the device. FreeInk's absolute 4-level path: show the
    // 1-bit base, upload both planes, run the gray waveform, then restore
    // the driver's 1-bit baseline (docs/grayscale-capabilities.md upstream).
    const int wb = display.getDisplayWidthBytes();
    ui::Surface s(tones, ui::kRenderMode, drawn.orientation);
    ui::presentGray(s, grayBase, grayLsb, grayMsb, wb);
    memcpy(display.getFrameBuffer(), grayBase, static_cast<size_t>(wb) * display.getDisplayHeight());
    if (display.displayGrayscaleBase(freeink::GrayscaleMode::Absolute, mode)) {
      display.copyGrayscaleBuffers(grayLsb, grayMsb);
      display.displayGrayBuffer();
      display.cleanupGrayscaleBuffers(grayBase);
    } else {
      serial_log::print("ui: gray unavailable, showing the 1-bit base\n");
      display.displayBuffer(mode);
    }
  }
  const uint32_t callMs = millis() - start;
  ++refreshCount;
  // Blocking: a contact that began during the refresh is not taken (see
  // docs/simulator.md). Async: touch was read all along, so nothing to drop.
  if (!kAsyncRefresh) armed = false;
  if (drawn.inputs > 1) serial_log::print("ui: batch inputs=%d refresh=%s\n", drawn.inputs, ui::refreshName(shown));
  char where[128];
  app->describe(where, sizeof(where));
  serial_log::print("ui: shown %s refresh=%s n=%lu draw_ms=%lu call_ms=%lu drawn=%s ahead_ms=%lu sync_ms=%lu\n", where,
                    ui::refreshName(shown), static_cast<unsigned long>(refreshCount),
                    static_cast<unsigned long>(drawn.drawMs), static_cast<unsigned long>(callMs),
                    !drawn.oneBand ? "screen" : drawn.refresh == ui::Refresh::CursorLine ? "line" : "bar",
                    static_cast<unsigned long>(drawn.aheadMs),
                    static_cast<unsigned long>(start - syncStart));
  drawn = Drawn{};
  if (!refreshInFlight) scrollShown(millis());
}

void show(ui::Refresh r) {
  drawFrame(r, false);
  refreshPanel();
}

// Saves Preferences when they changed, then, after a refresh, runs any
// second step (an app opening after its icon showed inverted). In the async
// mode the second step waits in loop() for the refresh to end.
void afterShown(bool refreshed) {
  saveChanged();
  if (!refreshed) return;
  if (kAsyncRefresh) {
    stepPending = app->hasPendingStep();
    return;
  }
  for (ui::Refresh next; (next = app->afterRefresh(millis())) != ui::Refresh::None;) show(next);
}

ui::Refresh apply(const Input& in, uint32_t now) {
  switch (in.kind) {
    case Input::Tap:
      return app->tap(in.x, in.y, now);
    case Input::Bottom:
      return app->key(ui::Key::BottomButton, now);
    case Input::BottomHold:
      return app->holdHome(now);
    case Input::Left:
      return app->key(ui::Key::LeftButton, now);
    case Input::Right:
      return app->key(ui::Key::RightButton, now);
    case Input::Up:
      return app->release(in.x, in.y, in.ms, now);
    case Input::Rest:
      return app->restTap(now);
  }
  return ui::Refresh::None;
}

// Applies every queued input and draws them all at once. Stops when an input
// needs its own refresh first (a launcher icon): the rest wait for its
// second step.
void applyQueued(uint32_t now, bool ahead) {
  ui::Refresh r = ui::Refresh::None;
  int n = 0;
  while (queueCount > 0 && !app->hasPendingStep()) {
    const Input in = inputQueue[queueHead];
    queueHead = (queueHead + 1) % kQueueSize;
    --queueCount;
    r = ui::moreRefresh(r, apply(in, now));
    if (in.kind != Input::Up && in.kind != Input::Rest) ++n;  // a release or a rest is part of its tap
  }
  if (app->takeScrollLifted()) scrollLift = {true, now, refreshCount + 1};
  drawn.inputs += n;
  if (r == ui::Refresh::None) return;
  drawFrame(r, ahead);
  if (ahead) serial_log::print("ui: drawn ahead inputs=%d refresh=%s\n", n, ui::refreshName(r));
}

// Commands typed at the serial console, one per line. They are:
//   bench N   the store's measurement (store/bench.h): N scratch records,
//             at most 2000, timed, then deleted. It blocks the screen while
//             it saves; the card part runs in the background.
//   timer N   starts the timer for N seconds, 1 to 5999, wherever the
//             screen is (docs/timer.md), to try its sleep wake without
//             touching the device.
//   memo ...  adds, edits, deletes or lists memos (memoCommand below).
//   sync host:port [cut=N]
//             one sync session with a desktop over Wi-Fi (docs/sync.md)
//   wifi ...  the network to join, and a probe of joining it (wifiCommand)
//   store compact
//             the memos' file compacted now, for the sync tests
//   dev ...   developer mode's: taps, buttons, apps, settle, screenshot
//             (devCommand below, docs/developer-mode.md)
// What Preferences > Storage last showed of the card copy and the
// backups (loop()).
uint64_t shownStorageState = ~0ull;

// Free memory, for the bench, the boot and the Reader: internal RAM (where
// malloc puts every block of 4 KB or less), its low-water mark, its largest
// free block, and PSRAM; then the calling task's stack, the least that has
// been left free on it since it started, and the task's name (the UI's is
// loopTask, 16 KB). During a bench, min_free is the lowest since the bench
// started; otherwise since boot. Device only: the simulator has no such
// numbers.
void logHeap(const char* when) {
#ifdef ESP_PLATFORM
  serial_log::print(
      "ui: heap when=%s free=%lu min_free=%lu largest=%lu psram_free=%lu stack_min_free=%lu task=%s\n", when,
      static_cast<unsigned long>(ESP.getFreeHeap()), static_cast<unsigned long>(ESP.getMinFreeHeap()),
      static_cast<unsigned long>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
      static_cast<unsigned long>(ESP.getFreePsram()),
      static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)), pcTaskGetName(nullptr));
#else
  (void)when;
#endif
}

// A bench from its start to the end of its card part, which runs in the
// worker after the command returns. A second "bench" waits for it.
std::atomic<bool> benchRunning{false};
#ifdef ESP_PLATFORM
uint32_t benchStartFree = 0;
#endif

// The bench's heap lines (store/bench.h): at its start, after the saves,
// when the store part is done, after the card copy, and at the end. From
// the start, the heap tracks its lowest free internal RAM for the bench
// alone, so every line's min_free is the bench's own low so far; the end
// logs that low as `ui: bench heap`. Called from the main loop and, for the
// card part, from the card copy's worker.
void benchHeap(const char* when) {
  const bool start = std::strcmp(when, "bench_start") == 0, end = std::strcmp(when, "bench_end") == 0;
#ifdef ESP_PLATFORM
  if (start) {
    benchStartFree = ESP.getFreeHeap();
    heap_caps_monitor_local_minimum_free_size_start();
  }
  logHeap(when);
  if (end) {
    const uint32_t low = ESP.getMinFreeHeap();
    heap_caps_monitor_local_minimum_free_size_stop();
    serial_log::print("ui: bench heap start_free=%lu low_free=%lu most_used=%lu\n",
                      static_cast<unsigned long>(benchStartFree), static_cast<unsigned long>(low),
                      static_cast<unsigned long>(benchStartFree > low ? benchStartFree - low : 0));
  }
#else
  (void)start;
#endif
  if (end) benchRunning = false;
}

// Room for a memo typed at the console ("memo add ...").
char commandLine[600];
size_t commandLen = 0;

// A memo's text in a log line: a backslash, a quote and a line break
// escaped, so one memo is one line.
std::string escapedText(std::string_view t) {
  std::string out;
  for (char c : t) {
    if (c == '\\' || c == '"') {
      out += '\\';
      out += c;
    } else if (c == '\n') {
      out += "\\n";
    } else {
      out += c;
    }
  }
  return out;
}
// The text of a console command: "\n" is a line break, "\\" a backslash.
std::string unescapedText(std::string_view t) {
  std::string out;
  for (size_t i = 0; i < t.size(); ++i) {
    if (t[i] == '\\' && i + 1 < t.size()) {
      out += t[i + 1] == 'n' ? '\n' : t[i + 1];
      ++i;
    } else {
      out += t[i];
    }
  }
  return out;
}

// The memo commands, for scripted sync tests (sync-tests/): the record
// store's memos changed and read without the screen. The Memos app sees
// the change the next time it draws its list.
//   memo add <text>         a new memo
//   memo edit <id> <text>   memo <id>'s text, its category kept
//   memo delete <id>
//   memo file <id> <name>   memo <id> into a category, or Unfiled
//   memo list               one "ui: memo id=... rev=... category=... text=..." each
void memoCommand(std::string_view rest) {
  const size_t sp = rest.find(' ');
  const std::string_view verb = rest.substr(0, sp);
  const std::string_view args = sp == std::string_view::npos ? std::string_view() : rest.substr(sp + 1);
  bool stored = false;
  if (verb == "add") {
    const std::string text = unescapedText(args);
    const int i = memos.put(0, ui::kMemoRecordVersion, ui::memoTitle(text), {}, text, stored);
    if (i < 0) {
      serial_log::print("ui: command memo refused reason=fields\n");
      return;
    }
    serial_log::print("ui: command memo add id=%08lx rev=%lu stored=%d\n", static_cast<unsigned long>(memos.at(i).id),
                      static_cast<unsigned long>(memos.at(i).rev), stored ? 1 : 0);
    return;
  }
  if (verb == "list") {
    serial_log::print("ui: memo list count=%d\n", memos.count());
    for (int i = 0; i < memos.count(); ++i) {
      const store::Record& r = memos.at(i);
      const store::Categories& cats = app->categories();
      const std::string cat = cats.list(cats.find("memos")).nameOf(store::categoryOf(r.fields));
      serial_log::print("ui: memo id=%08lx rev=%lu category=\"%s\" text=\"%s\"\n", static_cast<unsigned long>(r.id),
                        static_cast<unsigned long>(r.rev), escapedText(cat).c_str(), escapedText(r.body).c_str());
    }
    serial_log::print("ui: memo list end\n");
    return;
  }
  uint32_t id = 0;
  const std::string_view idText = args.substr(0, args.find(' '));
  const int i = store::parseId(idText.data(), idText.size(), id) ? memos.indexOf(id) : -1;
  if (verb == "file" && i >= 0) {
    // memo file <id> <category name, or Unfiled>
    store::Categories& cats = app->categories();
    const int ci = cats.find("memos");
    const std::string name = args.size() > idText.size() ? std::string(args.substr(idText.size() + 1)) : "";
    const store::Category* c = cats.list(ci).findName(store::trimName(name));
    if (!c && !store::builtInName(store::trimName(name))) {
      serial_log::print("ui: command memo refused reason=no_category\n");
      return;
    }
    store::Fields fields = memos.at(i).fields;
    store::setCategory(fields, c ? c->number : store::kUnfiled);
    const std::string text(memos.at(i).body);
    const int j = memos.put(id, ui::kMemoRecordVersion, ui::memoTitle(text), fields, text, stored);
    serial_log::print("ui: command memo file id=%08lx rev=%lu category=%lu stored=%d\n", static_cast<unsigned long>(id),
                      static_cast<unsigned long>(j >= 0 ? memos.at(j).rev : 0),
                      static_cast<unsigned long>(c ? c->number : 0), stored ? 1 : 0);
    return;
  }
  if ((verb != "edit" && verb != "delete") || i < 0) {
    serial_log::print("ui: command memo refused reason=%s\n", i < 0 ? "unknown" : "verb");
    return;
  }
  if (verb == "delete") {
    stored = memos.remove(id);
    serial_log::print("ui: command memo delete id=%08lx stored=%d\n", static_cast<unsigned long>(id), stored ? 1 : 0);
    return;
  }
  const std::string text = unescapedText(args.size() > idText.size() ? args.substr(idText.size() + 1) : "");
  const store::Fields fields = memos.at(i).fields;
  const int j = memos.put(id, ui::kMemoRecordVersion, ui::memoTitle(text), fields, text, stored);
  serial_log::print("ui: command memo edit id=%08lx rev=%lu stored=%d\n", static_cast<unsigned long>(id),
                    static_cast<unsigned long>(j >= 0 ? memos.at(j).rev : 0), stored ? 1 : 0);
}

// Memos' categories, for scripted sync tests, as Memos > Category… edits
// them: a delete moves the memos in it to Unfiled first.
//   category add <name>
//   category rename <old name> = <new name>
//   category delete <name>
//   category list            one "ui: category number=... name=..." each
void categoryCommand(std::string_view rest) {
  store::Categories& cats = app->categories();
  const int ci = cats.find("memos");
  const size_t sp = rest.find(' ');
  const std::string_view verb = rest.substr(0, sp);
  const std::string arg = sp == std::string_view::npos ? std::string() : std::string(rest.substr(sp + 1));
  bool stored = true;
  if (verb == "list") {
    const store::CategoryList& l = cats.list(ci);
    serial_log::print("ui: category list count=%d\n", l.count());
    for (int i = 0; i < l.count(); ++i)
      serial_log::print("ui: category number=%lu name=\"%s\"\n", static_cast<unsigned long>(l.at(i).number),
                        l.at(i).name.c_str());
    serial_log::print("ui: category list end\n");
    return;
  }
  if (verb == "add") {
    const uint32_t n = cats.add(ci, arg, stored);
    serial_log::print("ui: command category add number=%lu stored=%d\n", static_cast<unsigned long>(n), stored ? 1 : 0);
    return;
  }
  if (verb == "rename") {
    const size_t eq = arg.find(" = ");
    const store::Category* c = eq == std::string::npos ? nullptr : cats.list(ci).findName(arg.substr(0, eq));
    const bool ok = c && cats.rename(ci, c->number, arg.substr(eq + 3), stored);
    if (ok) {
      std::vector<uint32_t> ids;
      for (int i = 0; i < memos.count(); ++i)
        if (store::categoryOf(memos.at(i).fields) == c->number) ids.push_back(memos.at(i).id);
      memos.recopy(ids);
    }
    serial_log::print("ui: command category rename ok=%d stored=%d\n", ok ? 1 : 0, stored ? 1 : 0);
    return;
  }
  if (verb == "delete") {
    const store::Category* c = cats.list(ci).findName(arg);
    if (!c) {
      serial_log::print("ui: command category delete ok=0\n");
      return;
    }
    const uint32_t number = c->number;
    int moved = 0;
    for (int i = 0; i < memos.count(); ++i) {
      if (store::categoryOf(memos.at(i).fields) != number) continue;
      store::Fields fields = memos.at(i).fields;
      store::setCategory(fields, store::kUnfiled);
      const std::string text(memos.at(i).body);
      bool s2 = true;
      memos.put(memos.at(i).id, ui::kMemoRecordVersion, ui::memoTitle(text), fields, text, s2);
      ++moved;
    }
    const bool ok = cats.remove(ci, number, stored);
    serial_log::print("ui: command category delete ok=%d moved=%d stored=%d\n", ok ? 1 : 0, moved, stored ? 1 : 0);
    return;
  }
  serial_log::print("ui: command category refused reason=verb\n");
}

power::Battery readBattery(const char* why, uint32_t now);

// Wi-Fi, for sync and nothing else (net/wifi.h, docs/sync.md "Over
// Wi-Fi"). The network and its password are kept in NVS under these keys,
// set over serial; the password is never printed, logged or echoed. The
// radio is on only inside a probe or a session.
constexpr const char* kNvsWifiNetwork = "wifi-network";
constexpr const char* kNvsWifiPassword = "wifi-password";
constexpr size_t kWifiNetworkMax = 32;
constexpr size_t kWifiPasswordMax = 64;

std::string nvsText(const char* key, size_t max) {
  const size_t n = nvs.getBytesLength(key);
  if (n == 0 || n > max) return std::string();
  std::string out(n, '\0');
  if (nvs.getBytes(key, out.data(), n) != n) return std::string();
  return out;
}

net::Credentials wifiCredentials() {
  net::Credentials c;
  c.network = nvsText(kNvsWifiNetwork, kWifiNetworkMax);
  c.password = nvsText(kNvsWifiPassword, kWifiPasswordMax);
  return c;
}

constexpr const char* kNvsWifiOn = "wifi-on";

// Preferences > Wi-Fi's network, kept in NVS under the keys above: the
// same the serial commands set.
class NvsWifiStore : public net::CredentialStore {
 public:
  net::Credentials load() override { return wifiCredentials(); }
  bool save(const net::Credentials& c) override {
    if (c.network.empty() || c.network.size() > kWifiNetworkMax || c.password.size() > kWifiPasswordMax) return false;
    bool ok = nvs.putBytes(kNvsWifiNetwork, c.network.data(), c.network.size()) == c.network.size();
    if (c.password.empty()) {
      nvs.remove(kNvsWifiPassword);
    } else {
      ok = nvs.putBytes(kNvsWifiPassword, c.password.data(), c.password.size()) == c.password.size() && ok;
    }
    return ok;
  }
  void clear() override {
    nvs.remove(kNvsWifiNetwork);
    nvs.remove(kNvsWifiPassword);
  }
  bool enabled() override {
    uint8_t on = 0;
    if (nvs.getBytes(kNvsWifiOn, &on, 1) == 1) return on != 0;
    return wifiCredentials().set();
  }
  void setEnabled(bool on) override {
    const uint8_t v = on ? 1 : 0;
    nvs.putBytes(kNvsWifiOn, &v, 1);
  }
};
NvsWifiStore wifiStore;
net::WifiService wifiService({net::radioScan, net::radioJoin, net::radioOff, net::radioLastMs}, wifiStore, logLine);

void logJoin(const char* what, const net::JoinReport& j) {
  serial_log::print("ui: wifi %s ok=%d reason=%s radio_ms=%lu joined_ms=%lu address_ms=%lu rssi=%d disconnect_reason=%d\n",
                    what, j.ok ? 1 : 0, j.reason, static_cast<unsigned long>(j.radioMs),
                    static_cast<unsigned long>(j.joinedMs), static_cast<unsigned long>(j.addressMs), j.rssi,
                    j.disconnectReason);
}

// Radio off, timed.
uint32_t wifiOff() {
  const uint32_t t0 = millis();
  net::radioOff();
  const uint32_t ms = millis() - t0;
  serial_log::print("ui: wifi off ms=%lu\n", static_cast<unsigned long>(ms));
  return ms;
}

// The Wi-Fi commands. Every line starting "wifi" ends here, and none is
// ever echoed, so a mistyped password command does not print it.
//   wifi network <name>       the network to join (1 to 32 bytes)
//   wifi password <password>  its password (up to 64 bytes; none for an open network)
//   wifi clear                both forgotten
//   wifi status               whether each is set, and the radio
//   wifi probe                radio on, join, times and signal, radio off
void wifiCommand(std::string_view rest) {
  const size_t sp = rest.find(' ');
  const std::string_view verb = rest.substr(0, sp);
  const std::string_view arg = sp == std::string_view::npos ? std::string_view() : rest.substr(sp + 1);
  if (verb == "network") {
    const bool good = !arg.empty() && arg.size() <= kWifiNetworkMax;
    const bool ok = good && nvs.putBytes(kNvsWifiNetwork, arg.data(), arg.size()) == arg.size();
    serial_log::print("ui: wifi network set=%d bytes=%u\n", ok ? 1 : 0, static_cast<unsigned>(arg.size()));
    wifiService.load();
  } else if (verb == "password") {
    const bool good = arg.size() <= kWifiPasswordMax;
    bool ok = false;
    if (good) ok = arg.empty() ? (nvs.remove(kNvsWifiPassword), true)
                               : nvs.putBytes(kNvsWifiPassword, arg.data(), arg.size()) == arg.size();
    serial_log::print("ui: wifi password set=%d\n", ok ? 1 : 0);
    wifiService.load();
  } else if (verb == "clear" && arg.empty()) {
    nvs.remove(kNvsWifiNetwork);
    nvs.remove(kNvsWifiPassword);
    serial_log::print("ui: wifi cleared\n");
    wifiService.load();
  } else if (verb == "status" && arg.empty()) {
    const net::Credentials c = wifiCredentials();
    serial_log::print("ui: wifi status network=%s password=%s radio=%s\n", c.set() ? "set" : "unset",
                      c.password.empty() ? "unset" : "set", net::radioIsOn() ? "on" : "off");
  } else if (verb == "probe" && arg.empty()) {
    const power::Battery before = readBattery("wifi_before", millis());
    logHeap("wifi_before");
    const uint32_t t0 = millis();
    const net::JoinReport j = net::radioJoin(wifiCredentials());
    logJoin("probe", j);
    if (j.ok) logHeap("wifi_joined");
    const uint32_t offMs = net::radioIsOn() ? wifiOff() : 0;
    const power::Battery after = readBattery("wifi_after", millis());
    serial_log::print("ui: wifi probe done ok=%d total_ms=%lu off_ms=%lu battery_before=%d battery_after=%d\n",
                      j.ok ? 1 : 0, static_cast<unsigned long>(millis() - t0), static_cast<unsigned long>(offMs),
                      before.percent, after.percent);
  } else {
    // Not the line: it may hold a password.
    serial_log::print("ui: command wifi refused reason=unknown\n");
  }
}

// A web fetch to the card (net/web_service.h, docs/web.md), from the serial
// command `web fetch`: a task of its own on the device, the main loop in
// the simulator. Pages go to /pxos/web/ on any card, as books are read from
// any card, and only while it is in and not ejected.
// What a page's write leaves free on the card at least.
constexpr uint64_t kWebCardSpareBytes = 1024 * 1024;

// A file written as a temporary one, then renamed over any earlier one of
// its name, so a write cut short never leaves half a file under the name.
bool replaceCardFile(storage::CardDriver& d, const std::string& path, const uint8_t* data, size_t len) {
  const std::string temp = path + ".tmp";
  d.removeFile(temp.c_str());
  if (!d.writeFile(temp.c_str(), data, len)) {
    d.removeFile(temp.c_str());
    return false;
  }
  d.removeFile(path.c_str());
  return d.renameFile(temp.c_str(), path.c_str());
}

// On the fetch's worker, under the card's lock: the body, then its sidecar
// (web/web_pages.h), each replacing any earlier fetch's of the same URL. A
// page whose sidecar did not write opens all the same, with no title and
// its links only those written whole.
const char* saveWebPage(const std::string& name, const uint8_t* data, size_t len, const std::string& meta) {
  std::lock_guard<std::mutex> g(cardCopy.lock());
  if (cardCopy.ejected() || !card.status().mounted) return "no_card";
  storage::CardDriver& d = card.driver();
  uint64_t total = 0, free = 0;
  if (!d.space(total, free)) return "card_write";
  if (free < len + kWebCardSpareBytes) return "card_full";
  if (!d.makeFolder(storage::kCardFolder) || !d.makeFolder(net::kWebFolder)) return "card_write";
  const std::string path = std::string(net::kWebFolder) + "/" + name;
  if (!replaceCardFile(d, path, data, len)) return "card_write";
  const std::string metaPath = web::metaName(path);
  return replaceCardFile(d, metaPath, reinterpret_cast<const uint8_t*>(meta.data()), meta.size()) ? "none"
                                                                                                 : "card_write";
}

uint32_t webNowMs() { return millis(); }

net::WebService webService({net::radioJoin, net::radioOff, net::radioIsOn, wifiCredentials, saveWebPage, logHeap,
                            logLine, webNowMs},
                           net::webTransport());

void webOpenCommand(std::string_view arg, uint32_t now);
void webListCommand();

// The clock a fetch checks certificates' dates by, read here on the main
// loop, which owns the clock (the fetch's task does not touch it):
// net::kNoClock while the organizer's clock is not vouched for (never set,
// or running from the settings with no chip), when no dates are checked.
int64_t webClockSeconds() {
  if (!app->clockVouched()) return net::kNoClock;
  const int64_t ms = app->clockMs(millis());
  return (ms - ((ms % 1000) + 1000) % 1000) / 1000;
}

// Why a fetch cannot start now, or null: one user of the radio at a time,
// and of the heap's low-water mark; Wi-Fi Off means off, as for Sync. An
// API call kept in memory (`needCard` false) needs no card.
const char* webRefusal(bool needCard = true) {
  if (webService.busy()) return "busy";
  if (wifiService.busy()) return "radio_busy";
  if (benchRunning) return "bench";
  if (!wifiService.enabled()) return "wifi_off";
  if (!wifiCredentials().set()) return "no_network";
  if (needCard && (cardCopy.ejected() || !card.status().mounted)) return "no_card";
  return nullptr;
}

// The Browser's fetches (docs/browser.md): asked for by the App and run as
// `web fetch` runs them, but a radio a fetch turned on stays on after it,
// while the Browser shows, for kBrowserRadioMs after the last fetch ended,
// so the pages read in one sitting cost one join. Leaving the Browser, a
// sleep, or another user of the radio turns it off at once.
constexpr uint32_t kBrowserRadioMs = 3 * 60 * 1000;
bool browserFetching = false;  // a fetch the Browser asked for is running
bool browserFetchingList = false;  // and it is Instapaper's list, kept in memory
std::atomic<bool> browserRadio{false};  // the radio is on, kept for the Browser (read by the Wi-Fi task)
uint32_t browserRadioSince = 0;
net::WebService::Step browserStepShown = net::WebService::Step::Idle;

void releaseBrowserRadio(const char* why) {
  if (!browserRadio || webService.busy()) return;
  browserRadio = false;
  const uint32_t offMs = net::radioIsOn() ? wifiOff() : 0;
  serial_log::print("ui: browser radio off why=%s ms=%lu\n", why, static_cast<unsigned long>(offMs));
}

// Instapaper (web/instapaper.h, docs/instapaper.md): the account's token,
// kept in NVS under its own key, never in the settings record, a snapshot,
// a backup or the card's copy. No serial command takes it or prints it.
constexpr const char* kNvsInstapaperToken = "ip-token";

class NvsTokenStore : public web::TokenStore {
 public:
  bool load(std::string& token) override {
    token = nvsText(kNvsInstapaperToken, web::kTokenMaxBytes);
    return !token.empty();
  }
  bool save(std::string_view token) override {
    if (token.empty() || token.size() > web::kTokenMaxBytes) return false;
    return nvs.putBytes(kNvsInstapaperToken, token.data(), token.size()) == token.size();
  }
  void clear() override { nvs.remove(kNvsInstapaperToken); }
};

// The card's web::kTokenFile, under the card's lock (the card copy's
// worker shares the card), and only while a card is in and not ejected.
class CardTokenFile : public web::TokenFile {
 public:
  Read read(std::string& text, size_t max) override {
    std::lock_guard<std::mutex> g(cardCopy.lock());
    if (cardCopy.ejected() || !card.status().mounted) return Read::Missing;
    storage::CardDriver& d = card.driver();
    size_t bytes = 0;
    if (!d.fileSize(web::kTokenFile, bytes)) return Read::Missing;
    if (bytes > max) return Read::TooLarge;
    std::vector<uint8_t> data;
    if (!d.readWhole(web::kTokenFile, data, max)) return Read::Failed;
    text.assign(reinterpret_cast<const char*>(data.data()), data.size());
    std::fill(data.begin(), data.end(), 0);
    return Read::Ok;
  }
  bool remove() override {
    std::lock_guard<std::mutex> g(cardCopy.lock());
    if (cardCopy.ejected() || !card.status().mounted) return false;
    return card.driver().removeFile(web::kTokenFile);
  }
};

NvsTokenStore instapaperTokens;
CardTokenFile instapaperTokenFile;
web::InstapaperAccount instapaperAccount(instapaperTokens);
bool instapaperChecking = false;  // a check the App asked for is running

// The web commands. Every line starting "web" ends here, and the URL is
// never echoed: a link may carry a token. The fetch's own lines give the
// host and the file.
//   web fetch <url>            the page, gzip asked for, to /pxos/web/
//   web fetch <url> identity   the same, identity asked for
//   web status                 whether a fetch is running
//   web list                   the pages in /pxos/web/
//   web open <name>            a page of those in the Reader; or by its URL
void webCommand(std::string_view rest) {
  const size_t sp = rest.find(' ');
  const std::string_view verb = rest.substr(0, sp);
  std::string_view arg = sp == std::string_view::npos ? std::string_view() : rest.substr(sp + 1);
  if (verb == "status" && arg.empty()) {
    serial_log::print("ui: web status busy=%d radio=%s\n", webService.busy() ? 1 : 0, net::radioIsOn() ? "on" : "off");
    return;
  }
  if (verb == "list" && arg.empty()) return webListCommand();
  if (verb == "open" && !arg.empty()) return webOpenCommand(arg, millis());
  if (verb != "fetch" || arg.empty()) {
    serial_log::print("ui: command web refused reason=unknown\n");
    return;
  }
  bool gzip = true;
  const size_t opt = arg.find(' ');
  if (opt != std::string_view::npos) {
    if (arg.substr(opt + 1) != "identity") {
      serial_log::print("ui: web fetch refused reason=option\n");
      return;
    }
    gzip = false;
    arg = arg.substr(0, opt);
  }
  const char* why = webRefusal();
  if (why) {
    // said below
  } else if (!webService.start(std::string(arg), gzip, why, false, webClockSeconds())) {
    // why: "busy" or "url"
  } else if (!startWebWorker(webService)) {
    webService.drop();
    why = "task";
  }
  if (why) {
    serial_log::print("ui: web fetch refused reason=%s\n", why);
    return;
  }
  serial_log::print("ui: web fetch queued encoding=%s\n", gzip ? "gzip" : "identity");
}

// A session's one line: how far it got and what it moved, with each part's
// time. The sync tests read it (sync-tests/run_sessions.py).
void logSyncReport(const store::DeviceSyncReport& r, uint32_t storeId, uint32_t joinMs, uint32_t connectMs,
                   uint32_t sessionMs, uint32_t offMs, uint32_t totalMs) {
  serial_log::print("ui: sync %s step=%d reason=%s store=%08lx desktop=%08lx since=%lu top=%lu through=%lu records=%d "
                    "deletions=%d writes=%d applied=%d refused=%d category_writes=%d category_applied=%d desktop_sync=%d "
                    "sync=%d backup=%s backup_files=%d backup_bytes=%lu join_ms=%lu connect_ms=%lu session_ms=%lu "
                    "off_ms=%lu ms=%lu\n",
                    r.ok ? "done" : "failed", r.step, r.reason, static_cast<unsigned long>(storeId),
                    static_cast<unsigned long>(r.desktop), static_cast<unsigned long>(r.since),
                    static_cast<unsigned long>(r.top), static_cast<unsigned long>(r.through), r.records, r.deletions,
                    r.writes, r.applied, r.refused, r.categoryWrites, r.categoryApplied, r.desktopVersion,
                    store::kSyncProtocolVersion, r.backup, r.backupFiles,
                    static_cast<unsigned long>(r.backupBytes), static_cast<unsigned long>(joinMs),
                    static_cast<unsigned long>(connectMs), static_cast<unsigned long>(sessionMs),
                    static_cast<unsigned long>(offMs), static_cast<unsigned long>(totalMs));
}

// The whole device's backup a sync sends the Mac (step 6, docs/sync.md):
// the card snapshot's files, made from the store in memory.
uint64_t syncBackupState(void*) { return backups.state(); }
store::SnapshotFiles syncBackupFiles(void*) {
  int64_t now = store::kNoTime;
  if (!power::board::readClockChip(now)) now = store::kNoTime;
  const uint32_t storeId = storeFiles.mounted ? store::loadStoreId(storeFiles, storeIdEnv()) : 0;
  return backups.snapshotFiles(storeId, now, true);
}

// A restore from the Mac (step 7, docs/sync.md): the settings too or not, as
// the person chose, and what it took. Nothing is applied with the battery
// low (under kRestoreMinBattery and not charging), nor unless every file
// checks (Backups::restoreFrom).
constexpr int kRestoreMinBattery = 20;
bool syncRestoreSettings = false;
uint32_t syncRestoreMs = 0;
bool syncRestoreApply(void*, const std::vector<std::pair<std::string, store::Text>>& files, uint64_t state,
                      store::SyncRestoreCounts& counts) {
  const uint32_t t0 = millis();
  if (app->batteryPercent() >= 0 && app->batteryPercent() < kRestoreMinBattery && !app->batteryCharging()) {
    counts.failed = "battery";
    syncRestoreMs = millis() - t0;
    return false;
  }
  const store::Backups::Outcome o = backups.restoreFrom(files, state, syncRestoreSettings);
  if (!o.ok) {
    counts.failed = o.failed;
    syncRestoreMs = millis() - t0;
    return false;
  }
  counts.changed = o.changed;
  counts.added = o.added;
  counts.removed = o.removed;
  counts.unchanged = o.unchanged;
  if (syncRestoreSettings && !o.settingsText.empty()) {
    ui::Refresh r = ui::Refresh::None;
    counts.settings = app->applyRestoredSettings(o.settingsText, "sync restore", r);
  }
  syncRestoreMs = millis() - t0;
  return true;
}

// What a sync's restore did, for the log: `ui: sync restore`.
void logSyncRestore(const store::DeviceSyncReport& r) {
  if (std::strcmp(r.restore, "none") == 0) return;
  serial_log::print("ui: sync restore result=%s state=%016llx store=%08lx failed=%s changed=%d added=%d removed=%d "
                    "unchanged=%d settings=%d bytes=%lu ms=%lu\n",
                    r.restore, static_cast<unsigned long long>(r.offer.state ? r.offer.state : 0),
                    static_cast<unsigned long>(r.offer.store), r.restored.failed, r.restored.changed,
                    r.restored.added, r.restored.removed, r.restored.unchanged, r.restored.settings ? 1 : 0,
                    static_cast<unsigned long>(r.restoreBytes), static_cast<unsigned long>(syncRestoreMs));
}

store::DeviceSyncOptions memosSyncOptions() {
  store::DeviceSyncOptions o;
  o.restoreApply = syncRestoreApply;
  o.backupState = syncBackupState;
  o.backupFiles = syncBackupFiles;
  o.app = "memos";
  o.title = ui::memoTitle;
  o.maxBody = ui::kMemoMaxBytes;
  o.categories = &app->categories();
  o.categoryApp = app->categories().find("memos");
  o.firmware = X4_BUILD_ID;
  o.outside = storeFiles.mounted ? &outsideCalendars : nullptr;
  return o;
}

// What a sync's step 8 did with the Mac's own calendars: `ui: sync
// outside`. Counts only, never a name or a title.
void logSyncOutside(const store::DeviceSyncReport& r) {
  if (std::strcmp(r.outside, "none") == 0) return;
  serial_log::print("ui: sync outside result=%s why=%s calendars=%d events=%d sent=%d bytes=%lu stored=%d\n", r.outside,
                    r.outsideWhy, r.outsideCalendars, r.outsideEvents, r.outsideSent,
                    static_cast<unsigned long>(r.outsideBytes), r.outsideStored ? 1 : 0);
}

// --- Pairing and sealed sessions (store/sync_secure.h, docs/sync.md) --------------------------
// The pairing with a Mac, kept in NVS (sync-pair): the Mac's id for it, its
// desktop id and the 32-byte key. Never printed or logged, nor the code.
// sync-repair is set when the Mac said it does not know this device: the
// next sync pairs again, and the old pairing is kept until a new one
// completes, so a forged "not paired" cannot take it away.
constexpr const char* kNvsSyncPair = "sync-pair";
constexpr const char* kNvsSyncRepair = "sync-repair";

store::Pairing loadPairing() {
  store::Pairing p;
  uint8_t b[64];
  const size_t n = nvs.getBytesLength(kNvsSyncPair);
  if (n > 0 && n <= sizeof(b) && nvs.getBytes(kNvsSyncPair, b, n) == n) store::Pairing::parse(b, n, p);
  std::fill(std::begin(b), std::end(b), 0);
  return p;
}

bool syncNeedsPairing() {
  uint8_t repair = 0;
  return !loadPairing().set() || (nvs.getBytes(kNvsSyncRepair, &repair, 1) == 1 && repair != 0);
}

bool savePairing(const store::Pairing& p) {
  std::vector<uint8_t> b = p.bytes();
  const bool ok = nvs.putBytes(kNvsSyncPair, b.data(), b.size()) == b.size();
  std::fill(b.begin(), b.end(), 0);
  if (ok) nvs.remove(kNvsSyncRepair);
  return ok;
}

void forgetPairing() {
  nvs.remove(kNvsSyncPair);
  nvs.remove(kNvsSyncRepair);
  app->setSyncPaired(false);
}

// The code the tests pair with (the simulator's --pair-code); empty on the
// device, which makes one at random for each pairing.
std::string pairCodeForTests() {
#ifdef ESP_PLATFORM
  return std::string();
#else
  return sim::pairCode();
#endif
}

// mbedTLS refused one of this device's own calls (reason "crypto"): which,
// and its code, so the device's error is not taken for the Mac's.
void logSyncCrypto() {
  const store::SyncCryptoError e = store::lastSyncCryptoError();
  serial_log::print("ui: sync crypto failed where=%s code=-0x%04x\n", e.where, static_cast<unsigned>(-e.code));
}

// What a sync did before and around its session: whether it paired first,
// and how long pairing and the handshake took.
struct SealedSync {
  store::DeviceSyncReport r;
  bool paired = false;
};

// The sync over an open link: pairs first when the device needs to, with
// `code` (empty: it may not, and stops with reason=not_paired), which
// `showCode` puts on screen and takes off again (empty); then the session,
// sealed (store/sync_secure.h). Logs `ui: sync pair ...` and `ui: sync
// secure ...`, with their times.
SealedSync sealedSync(store::SyncLink& link, uint32_t storeId, const store::DeviceSyncOptions& o,
                      const std::string& code, void (*showCode)(const std::string&)) {
  SealedSync s;
  s.r.step = 1;
  store::Pairing pairing = loadPairing();
  if (syncNeedsPairing()) {
    if (code.empty()) {
      s.r.reason = "not_paired";
      return s;
    }
    if (showCode) showCode(code);
    const uint32_t t = millis();
    store::Pairing fresh;
    const store::SecureReport p =
        store::runDevicePairing(link, store::syncHelloLine(storeId, o.app, o.firmware, "new"), code, fresh);
    if (showCode) showCode(std::string());
    serial_log::print("ui: sync pair ok=%d reason=%s desktop_sync=%d ms=%lu\n", p.ok ? 1 : 0, p.reason,
                      p.desktopVersion, static_cast<unsigned long>(millis() - t));
    if (!p.ok) {
      if (std::strcmp(p.reason, "crypto") == 0) logSyncCrypto();
      s.r.reason = p.reason;
      s.r.desktopVersion = p.desktopVersion;
      return s;
    }
    if (!savePairing(fresh)) {
      s.r.reason = "pair_not_stored";
      return s;
    }
    pairing = fresh;
    s.paired = true;
    app->setSyncPaired(true);
  }
  const uint32_t t = millis();
  store::SecureReport h;
  std::unique_ptr<store::SecureLink> secure = store::openSecureSession(
      link, store::syncHelloLine(storeId, o.app, o.firmware, pairing.id.c_str()), pairing, h);
  serial_log::print("ui: sync secure ok=%d reason=%s handshake_ms=%lu\n", h.ok ? 1 : 0, h.reason,
                    static_cast<unsigned long>(millis() - t));
  if (!secure) {
    if (std::strcmp(h.reason, "crypto") == 0) logSyncCrypto();
    s.r.reason = h.reason;
    s.r.desktopVersion = h.desktopVersion;
    if (std::strcmp(h.reason, "not_paired") == 0) {
      const uint8_t one = 1;
      nvs.putBytes(kNvsSyncRepair, &one, 1);
      app->setSyncPaired(false);
    }
    return s;
  }
  s.r = store::runDeviceSync(memos, storeId, syncMarks, *secure, o);
  if (secure->tampered()) s.r.reason = "tampered";
  if (secure->cryptoFailed()) {
    logSyncCrypto();
    s.r.reason = "crypto";
  }
  return s;
}

// One sync session with a desktop at "host:port" (store/sync.h): the
// memo being typed saved first (App::beforeSync), the radio on and
// joined, one TCP connection, the session, the radio off, the memo on
// screen reloaded (App::afterSync). All on the main loop: the screen
// waits, as it does for Import. A failed join or a dropped connection
// leaves the store as a session cut off at that step does (docs/sync.md).
// "cut=N" stops the device's side after step N, for the sync tests. The
// device pairs first when it needs to, only with the simulator's
// --pair-code: on the device, pair from the Sync app, which shows the code.
// "sync forget" forgets the pairing.
void syncCommand(std::string_view rest) {
  if (rest == "forget") {
    forgetPairing();
    serial_log::print("ui: sync pairing forgotten\n");
    return;
  }
  const size_t sp = rest.find(' ');
  const std::string address(rest.substr(0, sp));
  store::DeviceSyncOptions o = memosSyncOptions();
  syncRestoreSettings = false;
  syncRestoreMs = 0;
  if (sp != std::string_view::npos) {
    // "cut=N", "restore" (whatever the Mac offers), "restore=settings".
    const std::string opts(rest.substr(sp + 1));
    int cut = 0;
    const size_t c = opts.find("cut=");
    if (c != std::string::npos && std::sscanf(opts.c_str() + c, "cut=%d", &cut) == 1) o.cutAfter = cut;
    if (opts.find("restore") != std::string::npos) o.restoreWant = store::kSyncRestoreAny;
    if (opts.find("restore=settings") != std::string::npos) syncRestoreSettings = true;
  }
  serial_log::print("ui: sync start address=%s app=memos cut=%d\n", address.c_str(), o.cutAfter);
  const uint32_t storeId = storeFiles.mounted ? store::loadStoreId(storeFiles, storeIdEnv()) : 0;
  if (storeId == 0) {
    serial_log::print("ui: sync failed step=0 reason=no_store\n");
    return;
  }
  releaseBrowserRadio("sync");
  if (wifiService.busy() || webService.busy()) {
    // Preferences > Wi-Fi is scanning or joining, or a web fetch runs: one
    // user of the radio at a time.
    serial_log::print("ui: sync failed step=0 reason=radio_busy\n");
    return;
  }
  app->beforeSync();
  // A join, then a session whose length grows with the records.
  const LoopWatchPause pause;
  const uint32_t t0 = millis();
  const net::JoinReport j = net::radioJoin(wifiCredentials());
  logJoin("join", j);
  const uint32_t joinMs = millis() - t0;
  store::DeviceSyncReport r;
  uint32_t connectMs = 0, sessionMs = 0;
  if (!j.ok) {
    r.reason = "join";
  } else {
    const uint32_t t1 = millis();
    store::SyncLink* link = store::openSyncLink(address.c_str());
    connectMs = millis() - t1;
    if (!link) {
      r.reason = "connect";
    } else {
      const uint32_t t2 = millis();
      r = sealedSync(*link, storeId, o, pairCodeForTests(), nullptr).r;
      store::closeSyncLink(link);
      sessionMs = millis() - t2;
    }
  }
  const uint32_t offMs = net::radioIsOn() ? wifiOff() : 0;
  logSyncReport(r, storeId, joinMs, connectMs, sessionMs, offMs, millis() - t0);
  logSyncRestore(r);
  logSyncOutside(r);
  const ui::Refresh redraw = app->afterSync();
  if (redraw != ui::Refresh::None && !app->hasPendingStep()) drawFrame(redraw, refreshing());
}

// --- The Sync app's session (docs/sync-app.md) ---------------------------------------------
// Pressed in the Sync app: Wi-Fi checked, the network joined, the Mac
// found (DNS-SD), the session run, the radio off. On the main loop, as the
// serial command's: nothing else touches the store meanwhile. Each step is
// drawn as it starts; taps are read between steps and while the radio
// waits (net::setWaitHook), so Stop is seen within a few tens of ms and any
// other tap is logged as ignored, not lost.

// The Mac chosen, by its name as it advertises itself.
constexpr const char* kNvsSyncMac = "sync-mac";
constexpr size_t kSyncMacMax = 64;

uint32_t syncPolledMs = 0;

// Reads input while a session runs. True once Stop has been pressed.
bool syncPollInput() {
  const uint32_t now = millis();
  if (now - syncPolledMs < 30) return app->syncStopping();
  syncPolledMs = now;
  input.update();
  if (input.wasTouchPressed()) {
    ++pressSeq;
    const InputManager::TouchPoint p = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({p.x, p.y});
    serial_log::print("ui: tap seq=%lu %s t=%lu\n", static_cast<unsigned long>(pressSeq),
                      TouchPlace(app->touchOnKeyboard(at.x, at.y), at.x, at.y).text, static_cast<unsigned long>(now));
    if (app->syncTapDuringSession(at.x, at.y)) show(ui::Refresh::Fast);
  }
  if (input.wasHomeKeyTapped() || input.wasHomeKeyLongPressed() || input.wasPressed(InputManager::BTN_UP) ||
      input.wasPressed(InputManager::BTN_DOWN))
    serial_log::print("ui: input ignored reason=syncing t=%lu\n", static_cast<unsigned long>(now));
  return app->syncStopping();
}

bool syncWaitHook() { return syncPollInput(); }

// The next step on screen: `doing` now, the line before it reading `did`.
void syncShowStep(const std::string& doing, const std::string& did) {
  if (app->syncStep(doing, did) != ui::Refresh::None) show(ui::Refresh::Fast);
  syncPollInput();
}

// The connecting line's words once the hello is answered: "Connected", or
// "Paired" after pairing.
std::string syncStepContext;

// The code on screen while the device pairs, and off again (empty).
void syncShowCode(const std::string& code) {
  if (app->syncPairing(code) != ui::Refresh::None) show(ui::Refresh::Fast);
  syncPollInput();
}

// The store's steps 2 to 5 (store::DeviceSyncOptions::onStep).
bool syncOnStep(void* context, int step, const store::DeviceSyncReport& soFar) {
  (void)context;
  if (syncPollInput()) return false;
  const int sent = soFar.records + soFar.deletions;
  switch (step) {
    case 2:
      // The hello answered: connected.
      syncShowStep("Sending changes…", syncStepContext);
      break;
    case 3:
      syncShowStep("Receiving changes…",
                   sent == 0 ? "Nothing to send" : "Sent " + std::to_string(sent) + (sent == 1 ? " memo" : " memos"));
      break;
    case 7:
      // Only when the Mac offers a restore; shown when one was confirmed.
      if (context) syncShowStep("Restoring…", "Finished");
      break;
    case 4:
      syncShowStep("Finishing…", soFar.applied == 0
                                     ? "Nothing received"
                                     : "Received " + std::to_string(soFar.applied) +
                                           (soFar.applied == 1 ? " memo" : " memos"));
      break;
    default:
      break;
  }
  return !app->syncStopping();
}

void syncAppSession(const std::string& chosen) {
  // Joining takes up to 20 s, pairing waits up to 130 s for the code, and
  // the session's length grows with the records; Stop and the session's
  // own timeouts end it.
  const LoopWatchPause pause;
  ui::SyncEnd end;
  const uint32_t t0 = millis();
  std::vector<std::string> choices;
  auto finish = [&]() {
    if (net::radioIsOn()) wifiOff();
    net::setWaitHook(nullptr);
    serial_log::print("ui: sync app outcome=%s ms=%lu\n", ui::syncOutcomeName(end.outcome),
                      static_cast<unsigned long>(millis() - t0));
    const ui::Refresh r = app->syncEnded(end, millis(), choices);
    // The log and the last sync (as-sync) reach NVS now, not at the
    // loop's next save.
    saveChanged();
    if (r != ui::Refresh::None) show(ui::Refresh::Fast);
  };
  const net::Credentials creds = wifiCredentials();
  end.network = creds.network;
  // No network chosen: the way to choose one. Then Preferences > Wi-Fi's
  // switch is the one word on the radio: Off, and Sync does not turn it
  // on.
  if (!creds.set()) {
    end.outcome = ui::SyncOutcome::NoNetwork;
    return finish();
  }
  if (!wifiService.enabled()) {
    end.outcome = ui::SyncOutcome::WifiOff;
    return finish();
  }
  releaseBrowserRadio("sync");
  if (wifiService.busy() || webService.busy()) {
    end.outcome = ui::SyncOutcome::Busy;
    return finish();
  }
  const uint32_t storeId = storeFiles.mounted ? store::loadStoreId(storeFiles, storeIdEnv()) : 0;
  if (storeId == 0) {
    end.outcome = ui::SyncOutcome::Failed;
    return finish();
  }
  std::string kept = chosen.empty() ? nvsText(kNvsSyncMac, kSyncMacMax) : chosen;
  // A restore the person confirmed in Sync's question: asked for in this
  // session, after the memos and the backup.
  syncRestoreSettings = false;
  syncRestoreMs = 0;
  const uint64_t restoreWant = app->takeSyncRestore(syncRestoreSettings);
  app->beforeSync();
  if (app->syncBegan(millis()) != ui::Refresh::None) show(ui::Refresh::Fast);
  net::setWaitHook(syncWaitHook);
  syncPolledMs = 0;

  syncShowStep("Joining " + creds.network + "…", "");
  const net::JoinReport j = net::radioJoin(creds);
  logJoin("join", j);
  const uint32_t joinMs = millis() - t0;
  if (!j.ok) {
    end.outcome = app->syncStopping() ? ui::SyncOutcome::Stopped : ui::SyncOutcome::JoinFailed;
    end.joinReason = j.reason;
    return finish();
  }

  syncShowStep("Looking for a Mac…", "Joined " + creds.network);
  bool found = false, stopped = false;
  const std::vector<net::FoundMac> macs = net::findMacs(found, stopped);
  serial_log::print("ui: sync app found ok=%d macs=%d ms=%lu\n", found ? 1 : 0, static_cast<int>(macs.size()),
                    static_cast<unsigned long>(net::radioLastMs()));
  if (stopped || app->syncStopping()) {
    end.outcome = ui::SyncOutcome::Stopped;
    return finish();
  }
  if (macs.empty()) {
    end.outcome = ui::SyncOutcome::NoMac;
    return finish();
  }
  // The Mac kept, if it answered; the only one, if one did; else a choice.
  const net::FoundMac* mac = nullptr;
  for (const net::FoundMac& m : macs)
    if (m.name == kept) mac = &m;
  if (!mac && macs.size() == 1) mac = &macs[0];
  if (!mac) {
    end.outcome = ui::SyncOutcome::Choose;
    end.macs = static_cast<int>(macs.size());
    for (const net::FoundMac& m : macs) choices.push_back(m.name);
    return finish();
  }
  end.mac = mac->name;
  if (mac->name != nvsText(kNvsSyncMac, kSyncMacMax)) {
    nvs.putBytes(kNvsSyncMac, mac->name.data(), std::min(mac->name.size(), kSyncMacMax));
    app->setSyncMac(mac->name);
    serial_log::print("ui: sync app mac kept bytes=%d\n", static_cast<int>(mac->name.size()));
  }

  syncShowStep("Connecting…", "Found " + mac->name);
  const uint32_t t1 = millis();
  const std::string address = mac->host + ":" + std::to_string(mac->port);
  store::SyncLink* link = store::openSyncLink(address.c_str());
  const uint32_t connectMs = millis() - t1;
  store::DeviceSyncReport r;
  uint32_t sessionMs = 0;
  if (!link) {
    r.reason = "connect";
    end.outcome = app->syncStopping() ? ui::SyncOutcome::Stopped : ui::SyncOutcome::Unreachable;
  } else {
    store::DeviceSyncOptions o = memosSyncOptions();
    o.onStep = syncOnStep;
    o.restoreWant = restoreWant;
    // syncOnStep's context: non-null when a restore was confirmed.
    o.stepContext = restoreWant ? &syncRestoreSettings : nullptr;
    syncStepContext = "Connected";
    const uint32_t t2 = millis();
    std::string code;
    if (syncNeedsPairing()) {
      code = pairCodeForTests();
      if (code.empty()) code = store::makePairCode();
      syncShowStep("Pairing…", "Connected");
      syncStepContext = "Paired";
    }
    r = sealedSync(*link, storeId, o, code, syncShowCode).r;
    code.assign(code.size(), '0');
    store::closeSyncLink(link);
    sessionMs = millis() - t2;
    // The UI task's stack low-water mark once a session has run: the
    // deepest it goes is in here (runDeviceSync's frame is about 1.9 KB).
    logHeap("sync_end");
    const std::string why = r.reason;
    if (r.ok) {
      end.outcome = ui::SyncOutcome::Done;
    } else if (why == "stopped" || app->syncStopping()) {
      end.outcome = ui::SyncOutcome::Stopped;
    } else if (why == "other_device") {
      end.outcome = ui::SyncOutcome::Refused;
    } else if (why == "not_paired") {
      end.outcome = ui::SyncOutcome::NotPaired;
    } else if (why == "code") {
      end.outcome = ui::SyncOutcome::CodeWrong;
    } else if (why == "cancelled") {
      end.outcome = ui::SyncOutcome::PairCancelled;
    } else if (why == "timeout") {
      end.outcome = ui::SyncOutcome::PairTimeout;
    } else if (why == "busy") {
      end.outcome = ui::SyncOutcome::MacBusy;
    } else if (why == "handshake" || why == "confirm") {
      end.outcome = ui::SyncOutcome::Unproven;
    } else if (why == "crypto") {
      end.outcome = ui::SyncOutcome::DeviceCrypto;
    } else if (why == "version") {
      end.outcome = r.desktopVersion > store::kSyncProtocolVersion ? ui::SyncOutcome::DeviceOlder
                                                                    : ui::SyncOutcome::MacOlder;
    } else if (why == "closed" || why == "link" || why == "tampered") {
      end.outcome = ui::SyncOutcome::Lost;
    } else {
      end.outcome = ui::SyncOutcome::Failed;
    }
    end.sent = r.records + r.deletions;
    end.received = r.applied;
  }
  // The restore: offered for the person to confirm, or how the one they
  // confirmed went.
  end.store = storeId;
  end.restore = r.restore;
  if (restoreWant && end.restore == "none") end.restore = "not_reached";
  end.restoreFailed = r.restored.failed;
  end.restoreChanged = r.restored.changed;
  end.restoreAdded = r.restored.added;
  end.restoreRemoved = r.restored.removed;
  end.restoreSettings = r.restored.settings;
  end.offer.state = r.offer.state;
  end.offer.store = r.offer.store;
  end.offer.taken = r.offer.taken;
  end.offer.settings = r.offer.settings;
  end.offer.memos = r.offer.memos;
  end.offer.tasks = r.offer.tasks;
  end.offer.events = r.offer.events;
  end.offer.cardRecords = r.offer.cardRecords;
  const uint32_t offMs = net::radioIsOn() ? wifiOff() : 0;
  logSyncReport(r, storeId, joinMs, connectMs, sessionMs, offMs, millis() - t0);
  logSyncRestore(r);
  logSyncOutside(r);
  const ui::Refresh redraw = app->afterSync();
  (void)redraw;  // Sync is on screen: its end redraws it
  finish();
}

// `log`: the serial log's counters since boot or the last reset
// (docs/serial-log.md). `log reset` zeroes them; `log blocking` and
// `log nonblocking` choose how a write that finds the port's buffer full
// behaves, and zero them too, so a measurement starts clean.
// The serial log's counters as one line (docs/serial-log.md): `ui: log`
// then `label`, if any. boot= is this boot's number since the last
// power-on, since= the boot the counters started in.
void printLogStats(const char* label) {
  const serial_log::Carried c = serial_log::carried();
  const serial_log::Stats s = serial_log::stats();
  serial_log::print("ui: log %smode=%s lines=%lu dropped_lines=%lu dropped_bytes=%lu notes=%lu write_ms=%lu "
                    "write_max_us=%lu slow_writes=%lu boot=%lu since=%lu\n",
                    label, power::board::serialBlocking() ? "blocking" : "nonblocking",
                    static_cast<unsigned long>(s.lines), static_cast<unsigned long>(s.droppedLines),
                    static_cast<unsigned long>(s.droppedBytes), static_cast<unsigned long>(s.notes),
                    static_cast<unsigned long>(s.writeUs / 1000), static_cast<unsigned long>(s.writeMaxUs),
                    static_cast<unsigned long>(s.slowWrites), static_cast<unsigned long>(c.boot),
                    static_cast<unsigned long>(c.since));
}

// `log`: the serial log's counters since they last started (a power-on,
// `log reset`, or a mode chosen), kept through resets other than a
// power-on. `log reset` zeroes them; `log blocking` and `log nonblocking`
// choose how a write that finds the port's buffer full behaves, kept
// through those resets too, and zero them, so a measurement starts clean.
void logCommand(const char* arg) {
  if (std::strcmp(arg, "blocking") == 0 || std::strcmp(arg, "nonblocking") == 0) {
    power::board::setSerialBlocking(arg[0] == 'b');
    serial_log::setBlocking(arg[0] == 'b');
  } else if (std::strcmp(arg, "reset") == 0) {
    serial_log::resetStats();
  } else if (arg[0] != '\0') {
    serial_log::print("ui: command log refused reason=unknown\n");
    return;
  }
  printLogStats("");
}

// Developer mode's `dev ...` commands (docs/developer-mode.md), below with
// the sleep's state they use.
void devCommand(const char* rest, uint32_t now);
// `drive last`: the last share's result line again (docs/drive.md), below
// with the records it is read from.
void driveLastCommand();

// The last crash, as the core dump in flash sums it up
// (power/crash_report.h, docs/serial-log.md "After a crash"): at the boot
// after one (`when=boot`), and for `coredump` (`when=command`). The summary
// is addresses and names, never the dump's memory.
void printCrash(const char* when) {
  power::Crash c;
  if (!power::board::readCrash(c)) {
    serial_log::print("ui: coredump when=%s found=0\n", when);
    return;
  }
  static char fields[512];  // off the loop task's stack
  power::formatCrash(c, fields, sizeof(fields));
  serial_log::print("ui: coredump when=%s found=1 %s\n", when, fields);
}

void runCommand(const char* line) {
  if (std::strcmp(line, "dev") == 0 || std::strncmp(line, "dev ", 4) == 0) {
    devCommand(line[3] == ' ' ? line + 4 : "", millis());
    return;
  }
  if (std::strncmp(line, "memo ", 5) == 0) {
    memoCommand(line + 5);
    return;
  }
  if (std::strncmp(line, "sync ", 5) == 0) {
    syncCommand(line + 5);
    return;
  }
  if (std::strncmp(line, "category ", 9) == 0) {
    categoryCommand(line + 9);
    return;
  }
  if (std::strcmp(line, "store compact") == 0) {
    // The memos' file rewritten now, as compaction before sleep does, for
    // the sync tests: deletions a desktop has not had are kept.
    const int before = static_cast<int>(memos.tombstones().size());
    const bool ok = memos.compact();
    serial_log::print("ui: command store compact app=memos ok=%d records=%d deleted_before=%d deleted_after=%d hold=%lu\n",
                      ok ? 1 : 0, memos.count(), before, static_cast<int>(memos.tombstones().size()),
                      static_cast<unsigned long>(memos.heldAfter()));
    return;
  }
  if (std::strcmp(line, "web") == 0 || std::strncmp(line, "web ", 4) == 0) {
    webCommand(line[3] == ' ' ? line + 4 : "");
    return;
  }
  if (std::strncmp(line, "wifi", 4) == 0) {
    wifiCommand(line[4] == ' ' ? line + 5 : "");
    return;
  }
  if (std::strcmp(line, "log") == 0 || std::strncmp(line, "log ", 4) == 0) {
    logCommand(line[3] == ' ' ? line + 4 : "");
    return;
  }
  if (std::strcmp(line, "drive last") == 0) {
    driveLastCommand();
    return;
  }
  if (std::strcmp(line, "coredump") == 0) {
    printCrash("command");
    return;
  }
  if (std::strcmp(line, "coredump erase") == 0) {
    serial_log::print("ui: coredump erase ok=%d\n", power::board::eraseCrash() ? 1 : 0);
    return;
  }
  int n = 0;
  char extra = 0;
  if (std::sscanf(line, "bench %d %c", &n, &extra) == 1) {
    serial_log::print("ui: command bench n=%d\n", n);
    if (!storeFiles.mounted) {
      serial_log::print("ui: bench refused reason=no_storage\n");
      return;
    }
    if (benchRunning) {
      serial_log::print("ui: bench refused reason=busy\n");
      return;
    }
    if (webService.busy()) {
      // The fetch's task keeps the heap's low-water mark for its own line.
      serial_log::print("ui: bench refused reason=web\n");
      return;
    }
    benchRunning = true;
    const LoopWatchPause pause;  // as long as `n` records take
    const store::BenchReport rep = store::runBench(storeFiles, n, storeEnv(), &cardCopy, benchHeap);
    if (!rep.ran) benchRunning = false;
    return;
  }
  int seconds = 0;
  if (std::strncmp(line, "timer", 5) == 0) {
    if (!ui::parseTimerCommand(line, seconds)) {
      serial_log::print("ui: command timer refused line=\"%s\"\n", line);
      return;
    }
    serial_log::print("ui: command timer seconds=%d\n", seconds);
    const ui::Refresh r = app->startTimer(seconds, millis(), "serial");
    if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
    return;
  }
  serial_log::print("ui: command unknown line=\"%s\"\n", line);
}

void readCommands() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c < 0) break;
    if (c == '\n' || c == '\r') {
      commandLine[commandLen] = '\0';
      if (commandLen > 0) runCommand(commandLine);
      commandLen = 0;
    } else if (commandLen + 1 < sizeof(commandLine)) {
      commandLine[commandLen++] = static_cast<char>(c);
    }
  }
}

uint8_t* allocate(size_t n) {
  auto* p = static_cast<uint8_t*>(ps_malloc(n));
  if (!p) serial_log::print("ui: out of memory bytes=%u\n", static_cast<unsigned>(n));
  return p;
}

// --- Sleep (power/power.h, docs/power.md) -------------------------------------

power::PowerButton powerButton;
power::AutoSleep autoSleep;
// Developer mode's hold on auto-sleep while a computer is on the cable.
power::DevSleepHold devSleepHold;
bool charging = false;
// The battery: the last reading, when it was taken, and the low-battery
// rules (power::BatteryWatch). The clock's last read from the chip.
power::Battery battery;
power::BatteryWatch batteryWatch;
uint32_t lastBatteryReadMs = 0;
uint32_t lastClockSyncMs = 0;
// A sleep asked for and not started yet: it starts once nothing is left
// to draw or refresh.
bool sleepPending = false;
power::Cause sleepCause = power::Cause::Button;
power::Press sleepPress = power::Press::None;
uint32_t sleepHeldMs = 0;
// A wake whose screen is still refreshing: its line is logged when the
// refresh is done, with the time from the wake to then.
bool wakePending = false;
uint32_t wakeStartMs = 0;
char wakeLine[power::kLastLineBytes];  // the wake line's fields, but ms_to_screen and t
// The last sleep, wake and first screen lines are printed again with each
// alive line for a while after a boot or a wake (power::LastLines), for a
// host that opened the port after they went out.
bool repeatingLastLines = true;
uint32_t lastLinesSince = 0;

// The frontlight as it was last set on the board, to set it again only when
// Preferences change it (docs/light.md).
struct ShownLight {
  bool valid = false;
  bool on = false;
  uint8_t brightness = 0, warmth = 0;
};
ShownLight shownLight;

// Sets the frontlight to what Preferences > Screen > Frontlight holds, when that is not
// what it shows already (or always, with `force`), and logs the duties.
// While the timer's alert blinks, the light pulses with it: on at full
// brightness, at the warmth Preferences holds, whenever the screen shows
// inverted, even when the light is off; back as it was after
// (docs/timer.md).
void applyLight(const char* why, bool force = false) {
  ui::Settings s = app->settings();
  if (app->timerLightPulse()) {
    s.lightOn = true;
    s.lightBrightness = ui::kLightSteps - 1;
    why = "timer";
  }
  if (!force && shownLight.valid && shownLight.on == s.lightOn && shownLight.brightness == s.lightBrightness &&
      shownLight.warmth == s.lightWarmth)
    return;
  shownLight = {true, s.lightOn, s.lightBrightness, s.lightWarmth};
  const power::LightSet set = power::setLight(s.lightOn, s.lightBrightness, s.lightWarmth);
  const power::LightDuty& d = set.duty;
  const bool ok = set.ok;
  serial_log::print("ui: light on=%d brightness=%d warmth=%d cool_duty=%lu warm_duty=%lu full=%lu permille=%lu ok=%d "
                    "why=%s\n",
                    s.lightOn ? 1 : 0, s.lightBrightness + 1, s.lightWarmth + 1, static_cast<unsigned long>(d.cool),
                    static_cast<unsigned long>(d.warm), static_cast<unsigned long>(d.full),
                    static_cast<unsigned long>(power::lightPermille(d)), ok ? 1 : 0, why);
}

// The organizer's clock, for the log: "none" while it is not set.
void formatAppClock(uint32_t now, char* out, size_t len) {
  const int64_t ms = app->clockMs(now);
  power::formatClockChip(app->clockKnown(), (ms - ((ms % 1000) + 1000) % 1000) / 1000, out, len);
}

// What the gauge holds, once at boot, for checking on the device whether
// it still has a battery profile (power.h, GaugeRegisters). The profile
// itself is summed up, never printed.
void logGauge() {
  power::GaugeRegisters g;
  if (!power::board::readGauge(g)) {
    serial_log::print("ui: gauge answered=0\n");
    return;
  }
  uint32_t crc = 0;
  int nonZero = -1;
  if (!power::board::readGaugeProfileSummary(crc, nonZero)) nonZero = -1;
  serial_log::print("ui: gauge answered=1 version=0x%02x mode=0x%02x config=0x%02x update_flag=%d soc=%u vcell_mv=%d "
                    "has_profile=%d profile_nonzero=%d profile_crc=0x%08lx\n",
                    g.version, g.mode, g.config, (g.config & 0x80) ? 1 : 0, g.soc, power::gaugeMillivolts(g),
                    power::gaugeHasProfile(g) ? 1 : 0, nonZero, static_cast<unsigned long>(crc));
}

// Reads the battery (power.h, judgeBattery) and logs it.
power::Battery readBattery(const char* why, uint32_t now) {
  power::GaugeRegisters g;
  const bool answered = power::board::readGauge(g);
  const power::Battery b = power::judgeBattery(answered, g);
  serial_log::print("ui: battery percent=%d source=%s soc=%d mv=%d volt_percent=%d charging=%d why=%s t=%lu\n", b.percent,
                    power::batterySourceName(b.source), answered ? g.soc : -1, b.millivolts, b.voltagePercent,
                    charging ? 1 : 0, why, static_cast<unsigned long>(now));
  lastBatteryReadMs = now;
  return b;
}

// A new reading, to the App and the low-battery rules: the alert at 10%,
// a sleep at 3% (power::BatteryWatch). `draw`: draw what the App asks for
// now (not before the first screen at boot, which draws it all).
void takeBattery(const power::Battery& b, uint32_t now, bool draw) {
  battery = b;
  ui::Refresh r = app->setBattery(b.percent, charging);
  const power::BatteryWatch::Event ev = batteryWatch.update(b.percent, charging);
  if (ev != power::BatteryWatch::Event::None)
    serial_log::print("ui: battery %s percent=%d source=%s t=%lu\n", power::batteryEventName(ev), b.percent,
                      power::batterySourceName(b.source), static_cast<unsigned long>(now));
  if (ev == power::BatteryWatch::Event::Low) r = ui::moreRefresh(r, app->lowBattery());
  if (ev == power::BatteryWatch::Event::Critical) {
    sleepPending = true;
    sleepCause = power::Cause::Battery;
    sleepPress = power::Press::None;
    sleepHeldMs = 0;
  }
  if (draw && r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
}

// The boot's first screen: when it was ready to go to the panel, which
// refresh showed it, and when that refresh was done. From the start of the
// app: the ROM's and the bootloader's time before it is not counted.
struct FirstScreen {
  bool waiting = false;  // its refresh has started and is not done
  uint32_t readyMs = 0;
  uint32_t upMs = 0;
  ui::Refresh refresh = ui::Refresh::Full;
};
FirstScreen firstScreen;

// How long the boot took, once its first screen is on the panel.
void logFirstScreen() {
  serial_log::print("ui: first_screen up_ms=%lu ready_ms=%lu refresh=%s\n", static_cast<unsigned long>(firstScreen.upMs),
                    static_cast<unsigned long>(firstScreen.readyMs), ui::refreshName(firstScreen.refresh));
}

void firstScreenUp(uint32_t now) {
  firstScreen.waiting = false;
  firstScreen.upMs = now;
  logFirstScreen();
}

// The splash screen (ui/splash.h), while the device starts.
struct Splash {
  bool up = false;  // this boot showed it
  uint32_t startMs = 0;
  uint32_t callMs = 0;    // in the driver's call that started its refresh
  uint32_t shownMs = 0;   // from its start until the first screen could follow
  uint32_t waitedMs = 0;  // of that, waiting for the panel with nothing else to do
};
Splash splash;

void logSplash() {
  serial_log::print("ui: splash shown_ms=%lu waited_ms=%lu start_ms=%lu call_ms=%lu\n",
                    static_cast<unsigned long>(splash.shownMs), static_cast<unsigned long>(splash.waitedMs),
                    static_cast<unsigned long>(splash.startMs), static_cast<unsigned long>(splash.callMs));
}

// Puts the splash on the panel, which needs a full refresh: after a reset
// the controller does not know what it shows. It runs in the background
// while the rest of setup() loads the records and checks the card. Nothing
// there touches the panel: the card is on the SDMMC pins, and the touch
// controller, clock and gauge on I2C. The first screen can be drawn
// meanwhile too (drawFrame()).
void startSplash(ui::Orientation o) {
  splash.up = true;
  splash.startMs = millis();
  ui::drawSplash(display.getFrameBuffer(), display.getDisplayWidthBytes(), o, X4_BUILD_ID);
  serial_log::print("ui: splash start t=%lu held=%s\n", static_cast<unsigned long>(splash.startMs),
                    ui::orientationLogName(o));
  const uint32_t called = millis();
  if (kAsyncRefresh) {
    display.displayBufferAsync(EInkDisplay::FULL_REFRESH);
  } else {
    display.displayBuffer(EInkDisplay::FULL_REFRESH);
  }
  splash.callMs = millis() - called;
}

// Waits out the splash's refresh, once the first screen is ready to follow.
void finishSplash() {
  if (!splash.up) return;
  const uint32_t ready = millis();
  if (kAsyncRefresh) display.waitRefreshComplete();
  const uint32_t now = millis();
  splash.waitedMs = now - ready;
  splash.shownMs = now - splash.startMs;
  logSplash();
}

// The wake's line, once its screen is on the panel. Kept, to be printed
// again as `ui: last_wake`.
void logWake(uint32_t now) {
  wakePending = false;
  char fields[power::kLastLineBytes];
  std::snprintf(fields, sizeof(fields), "%s ms_to_screen=%lu t=%lu", wakeLine,
                static_cast<unsigned long>(now - wakeStartMs), static_cast<unsigned long>(now));
  power::board::lastLines().woke(fields);
  serial_log::print("ui: wake %s\n", fields);
}

// `ui: last_sleep` and `ui: last_wake`: the fields of the last `ui: sleep`
// and `ui: wake` lines, as they were, when there are any. Then the boot's
// `ui: splash` and `ui: first_screen` lines again.
void logLastLines() {
  const power::LastLines& last = power::board::lastLines();
  if (last.sleep[0] != '\0') serial_log::print("ui: last_sleep %s\n", last.sleep);
  if (last.wake[0] != '\0') serial_log::print("ui: last_wake %s\n", last.wake);
  if (firstScreen.upMs > 0) {
    if (splash.up) logSplash();
    logFirstScreen();
  }
}

// Deep sleep: the record is in RTC memory already. Unmounts the data
// partition, closes NVS, puts the panel's controller in its deep sleep and
// sleeps until the power button. The wake is a boot (setup()).
// `timerWakeMs`: a running timer's wake, 0 for none (docs/timer.md).
[[noreturn]] void deepSleepNow(uint64_t timerWakeMs) {
  LittleFS.end();
  nvs.end();
  display.deepSleep();
  power::board::flushLog();
  power::board::deepSleep(timerWakeMs);
}

// The deep sleep's timer wake for the timer running now, logged; 0 for
// none.
uint64_t armTimerForDeepSleep(uint32_t now) {
  const int64_t left = app->timerMsLeft(now);
  if (left < 0) return 0;
  // At least 1 ms: 0 would arm nothing.
  const uint64_t wake = std::max<uint64_t>(1, power::timerWakeInMs(left));
  serial_log::print("ui: timer sleep_arm stage=deep left_ms=%lld wake_in_ms=%llu\n", static_cast<long long>(left),
                    static_cast<unsigned long long>(wake));
  return wake;
}

// Back from light sleep: the touch controller is powered and reset again
// (InputManager::begin), the clock moves on by the time asleep, and the
// screen it went to sleep on is drawn with a full refresh. The card is
// checked in the background afterwards, by the card copy.
// `cause`: "button", or "timer" when a running timer's wake ended it.
void wakeFromLight(const power::SleepRecord& rec, uint32_t asleepAt, const char* cause) {
  const uint32_t w0 = millis();
  input.begin();
  const uint32_t touchMs = millis() - w0;
  int64_t chip = 0;
  const bool chipOk = power::board::readClockChip(chip);
  charging = power::board::charging();
  const power::Battery woke = readBattery("wake", w0);
  const power::Slept slept =
      power::sleptFor(rec.chipOk, rec.chipSeconds, chipOk, chip, rec.timerUs, power::board::timerUs());
  power::board::clearRecord();
  // The clock is read from the chip again by App::wake(); this is what it
  // falls back on when the chip does not read well.
  const int64_t clock = rec.app.clockMs + slept.ms;
  wakePending = true;
  wakeStartMs = w0;
  repeatingLastLines = true;
  lastLinesSince = w0;
  powerButton.ignoreUntilUp();
  queueHead = queueCount = 0;
  armed = false;
  app->setBattery(woke.percent, charging);
  // The light back as it was, before the screen's refresh.
  applyLight("wake", true);
  // A timer due now goes off in the same refresh: the alert and the first
  // blink.
  const ui::Refresh woken = app->wake(millis(), clock);
  drawFrame(ui::moreRefresh(woken, app->tick(millis())), false);
  // A low-battery alert, if it is due, is drawn into the same refresh.
  takeBattery(woke, millis(), true);
  refreshPanel();
  lastClockSyncMs = millis();
  char chipText[24], clockText[24];
  power::formatClockChip(chipOk, chip, chipText, sizeof(chipText));
  formatAppClock(millis(), clockText, sizeof(clockText));
  std::snprintf(wakeLine, sizeof(wakeLine),
                "stage=light cause=%s reset=none slept_ms=%lld slept_from=%s light_ms=%lu touch_ms=%lu "
                "battery=%d clock_chip=%s clock=%s",
                cause, static_cast<long long>(slept.ms), slept.source, static_cast<unsigned long>(w0 - asleepAt),
                static_cast<unsigned long>(touchMs), woke.percent, chipText, clockText);
  autoSleep.activity(millis());
  quietCompaction.activity(millis());
  if (!refreshing()) logWake(millis());
  cardCopy.resume();
  cardCopy.woke();
}

// Sleeps now. Draws the sleep screen, keeps the record, turns the touch
// and card rails off, and sleeps light, then deep. Returns only after a
// wake from light sleep, with the App's screen refreshing.
void sleepNow(power::Cause cause, power::Press press, uint32_t heldMs) {
  if (kAsyncRefresh) display.waitRefreshComplete();
  const uint32_t t0 = millis();
  char where[128];
  app->describe(where, sizeof(where));
  // Read before the touch controller's rail goes off: it shares their bus.
  battery = readBattery("sleep", t0);
  int64_t chip = 0;
  const bool chipOk = power::board::readClockChip(chip);
  const uint64_t timer = power::board::timerUs();
  // The battery's sleep goes straight to deep sleep: nothing then wakes
  // it but the power button, which it answers only once charging.
  const bool lowBattery = cause == power::Cause::Battery;
  const bool light = kLightSleep && !lowBattery;

  app->sleep(t0, battery.percent, lowBattery);
  releaseBrowserRadio("sleep");
  saveChanged();
  power::SleepRecord rec;
  rec.app = app->resumeState(t0);
  rec.cause = cause;
  rec.chipOk = chipOk;
  rec.chipSeconds = chip;
  rec.timerUs = timer;
  rec.battery = static_cast<int8_t>(battery.percent);
  rec.lowBatteryShown = batteryWatch.lowShown();
  uint8_t bytes[power::kSleepRecordBytes];
  power::encodeSleepRecord(rec, bytes);
  power::board::saveRecord(bytes, sizeof(bytes));

  char chipText[24], clockText[24];
  power::formatClockChip(chipOk, chip, chipText, sizeof(chipText));
  formatAppClock(t0, clockText, sizeof(clockText));
  char fields[power::kLastLineBytes];
  std::snprintf(fields, sizeof(fields),
                "cause=%s press=%s held_ms=%lu stage=%s idle_ms=%lu from=\"%s\" battery=%d charging=%d "
                "clock_chip=%s clock=%s t=%lu",
                power::causeName(cause), power::pressName(press), static_cast<unsigned long>(heldMs),
                power::stageName(light ? power::Stage::Light : power::Stage::Deep),
                static_cast<unsigned long>(autoSleep.idleMs(t0)), where, battery.percent, charging ? 1 : 0, chipText,
                clockText, static_cast<unsigned long>(t0));
  // Kept in RTC memory, to be printed again as `ui: last_sleep` after the
  // wake: the USB goes down with the sleep, and this line can be lost.
  power::board::lastLines().slept(fields);
  serial_log::print("ui: sleep %s\n", fields);

  // The sleep screen, full and blocking; the panel idles after it. A book
  // cover then goes to gray.
  drawFrame(ui::Refresh::Full, false);
  const GrayPass gray = grayReady(app->sleepGrayCover() != nullptr);
  const ui::Orientation shownAs = drawn.orientation;
  refreshPanel(true);
  drawn.orientation = shownAs;
  grayRun(gray, "sleep_gray", GrayPicture::SleepCover);
  drawn = Drawn{};
  // A compaction that is due runs now, with the sleep screen up and
  // nobody waiting (store/compaction.h). Card copies made since the last
  // save are marked in flash, and the copy stops after the file in hand;
  // what is left waits for the wake.
  quietCompaction.now("sleep");
  flushStore();
  cardCopy.pause();
  // The light off through the sleep, its pins held low. The wake sets it
  // again from Preferences.
  power::board::frontlightOff(true);
  if (shownLight.valid && shownLight.on) serial_log::print("ui: light off why=sleep\n");
  shownLight.valid = false;
  power::board::railsOff();
  power::board::flushLog();

  if (light) {
    const uint32_t asleepAt = millis();
    // The hour, or a running timer's end if that comes first.
    const int64_t timerLeft = app->timerMsLeft(t0);
    const power::LightSleepPlan plan = power::planLightSleep(timerLeft);
    if (plan.forTimer)
      serial_log::print("ui: timer sleep_arm stage=light left_ms=%lld wake_in_ms=%lu\n", static_cast<long long>(timerLeft),
                        static_cast<unsigned long>(plan.ms));
    power::board::flushLog();
    power::board::pauseLoopWatch();  // up to an hour asleep
    const power::board::Wake w = power::board::lightSleep(plan.ms);
    power::board::resumeLoopWatch();
    if (w == power::board::Wake::Button) {
      wakeFromLight(rec, asleepAt, "button");
      return;
    }
    if (w == power::board::Wake::Timer && plan.forTimer) {
      serial_log::print("ui: timer wake stage=light after_ms=%lu\n", static_cast<unsigned long>(millis() - asleepAt));
      wakeFromLight(rec, asleepAt, "timer");
      return;
    }
    serial_log::print("ui: sleep stage=deep after_ms=%lu wake=%s t=%lu\n", static_cast<unsigned long>(millis() - asleepAt),
                      power::board::wakeName(w), static_cast<unsigned long>(millis()));
  }
  // The battery's sleep arms nothing: it wakes only on the charger's
  // press.
  if (lowBattery && app->timerMsLeft(millis()) >= 0) serial_log::print("ui: timer sleep_arm skipped reason=battery\n");
  deepSleepNow(lowBattery ? 0 : armTimerForDeepSleep(millis()));
}

// --- Developer mode (dev/dev_command.h, docs/developer-mode.md) ---------------

// The finger down is at portrait (x, y): the App follows it, and a contact
// on content that has kept still long enough is a tap now, queued behind
// what is waiting.
void followTouch(int x, int y, uint32_t now) {
  app->move(x, y, now);
  if (app->takeRestTap()) enqueue({Input::Rest, static_cast<int16_t>(x), static_cast<int16_t>(y), 0});
}

// A touch a `dev` command put down: its release is queued once its time
// comes, or at `dev up`, with how long it was held, as the touch
// controller's release is. Until then it is at (x, y), or on its way from
// there to (endX, endY).
struct DevContact {
  bool down = false;
  bool held = false;     // `dev down`: until `dev up`, or kMaxDownMs
  int16_t x = 0, y = 0;  // portrait, as the touch controller reports
  uint32_t downAt = 0, ms = 0;
  int16_t endX = 0, endY = 0;
  uint32_t moveAt = 0, moveMs = 0;
  bool onKeyboard = false;  // a place of it was on the on-screen keyboard: the rest are not logged either

  bool moving(uint32_t now) const { return down && now - moveAt < moveMs; }
  ui::Point at(uint32_t now) const {
    if (!moving(now)) return {endX, endY};
    const int32_t ms = static_cast<int32_t>(now - moveAt), all = static_cast<int32_t>(moveMs);
    return {x + (endX - x) * ms / all, y + (endY - y) * ms / all};
  }
};
DevContact devContact;
// A `dev settle` or `dev shot` waiting for the screen to settle.
struct DevWait {
  bool waiting = false;
  dev::Kind kind = dev::Kind::Settle;
  uint32_t since = 0, timeoutMs = 0;
};
DevWait devWait;
uint32_t devShotCount = 0;

// Nothing is left to draw or refresh, and no input or second step waits:
// what is on the panel is what the App last drew. A `dev down` touch that
// is keeping still is nothing to wait for.
bool devSettled() {
  const uint32_t now = millis();
  return !refreshing() && !drawn.any && !stepPending && queueCount == 0 &&
         (!devContact.down || (devContact.held && !devContact.moving(now))) && !app->scrollStepDue(now) &&
         !app->hasPendingStep() && !sleepPending;
}

// What `dev status` and `dev screen` say of the screen: App::describe(),
// then how it is held and its size, as a screenshot of it would be.
void devDescribe(const char* what) {
  char where[128];
  app->describe(where, sizeof(where));
  const ui::Orientation o = app->orientation();
  serial_log::print("ui: dev %s %s orientation=%s w=%d h=%d\n", what, where, ui::orientationLogName(o),
                    ui::screenWidth(o), ui::screenHeight(o));
}

// The screen as held, from the tone buffer the App draws into (drawFrame),
// as framed log lines (dev_command.h). The port waits for the computer
// while it goes out, as the core's own writes do, and gives up at the
// first line the computer does not take.
void devSendShot(bool settled) {
  const ui::Orientation o = app->orientation();
  const int w = ui::screenWidth(o), h = ui::screenHeight(o);
  const int bits = ui::kRenderMode == ui::RenderMode::Mono ? 1 : 2;
  const size_t bytes = dev::shotBytes(w, h, bits);
  uint8_t* packed = allocate(bytes);
  const unsigned long id = ++devShotCount;
  if (!packed) {
    serial_log::print("ui: dev shot refused id=%lu reason=memory\n", id);
    return;
  }
  dev::packShotInto(tones, w, h, bits, packed);
  const size_t lines = dev::shotLines(bytes);
  const bool wasBlocking = power::board::serialBlocking();
  power::board::setSerialBlocking(true);
  const uint32_t droppedBefore = serial_log::stats().droppedLines;
  const uint32_t start = millis();
  serial_log::print("ui: dev shot begin id=%lu w=%d h=%d bits=%d orientation=%s bytes=%u lines=%u crc32=%08lx settled=%d\n",
                    id, w, h, bits, ui::orientationLogName(o), static_cast<unsigned>(bytes),
                    static_cast<unsigned>(lines), static_cast<unsigned long>(dev::crc32(packed, bytes)), settled ? 1 : 0);
  bool whole = true;
  for (size_t i = 0; i < lines && whole; ++i) {
    const size_t at = i * dev::kShotLineBytes;
    const std::string text = dev::base64(packed + at, std::min(dev::kShotLineBytes, bytes - at));
    serial_log::print("ui: dev shot data id=%lu i=%u %s\n", id, static_cast<unsigned>(i), text.c_str());
    whole = serial_log::stats().droppedLines == droppedBefore;
  }
  power::board::setSerialBlocking(wasBlocking);
  free(packed);
  if (whole) {
    serial_log::print("ui: dev shot end id=%lu ms=%lu\n", id, static_cast<unsigned long>(millis() - start));
  } else {
    serial_log::print("ui: dev shot aborted id=%lu reason=port\n", id);
  }
}

// Each pass of the loop: a held touch lifts when its time comes, and a
// settle or a screenshot waiting answers once the screen has settled, or
// its time is up.
void serviceDev(uint32_t now) {
  if (devContact.down) {
    const ui::Point p = devContact.at(now);
    if (now - devContact.downAt >= (devContact.held ? dev::kMaxDownMs : devContact.ms)) {
      devContact.down = false;
      enqueue({Input::Up, static_cast<int16_t>(p.x), static_cast<int16_t>(p.y), now - devContact.downAt});
    } else if (queueCount == 0) {
      followTouch(p.x, p.y, now);
    }
  }
  if (!devWait.waiting) return;
  const bool settled = devSettled();
  const uint32_t waited = now - devWait.since;
  if (!settled && waited < devWait.timeoutMs) return;
  devWait.waiting = false;
  if (devWait.kind == dev::Kind::Shot) {
    if (!settled) serial_log::print("ui: dev settle timeout ms=%lu\n", static_cast<unsigned long>(waited));
    devSendShot(settled);
    return;
  }
  if (settled) {
    serial_log::print("ui: dev settled ms=%lu refreshes=%lu\n", static_cast<unsigned long>(waited),
                      static_cast<unsigned long>(refreshCount));
  } else {
    serial_log::print("ui: dev settle timeout ms=%lu\n", static_cast<unsigned long>(waited));
  }
}

bool devOffScreen(int x, int y) {
  const ui::Orientation o = app->orientation();
  if (x < ui::screenWidth(o) && y < ui::screenHeight(o)) return false;
  serial_log::print("ui: dev refused reason=off_screen x=%d y=%d w=%d h=%d\n", x, y, ui::screenWidth(o),
                    ui::screenHeight(o));
  return true;
}

// `dev move` and `dev up`, of the touch `dev down` put down.
void devMove(const dev::Command& c, uint32_t now) {
  if (!devContact.down || !devContact.held) {
    serial_log::print("ui: dev refused reason=no_touch command=%s\n", dev::kindName(c.kind));
    return;
  }
  const ui::Point at = devContact.at(now);
  if (c.kind == dev::Kind::Up) {
    devContact.down = false;
    const uint32_t heldMs = now - devContact.downAt;
    if (devContact.onKeyboard || app->touchOnKeyboard(at.x, at.y)) {
      serial_log::print("ui: dev up kb=1 held_ms=%lu\n", static_cast<unsigned long>(heldMs));
    } else {
      serial_log::print("ui: dev up portrait=%d,%d held_ms=%lu\n", at.x, at.y, static_cast<unsigned long>(heldMs));
    }
    enqueue({Input::Up, static_cast<int16_t>(at.x), static_cast<int16_t>(at.y), heldMs});
    return;
  }
  if (devOffScreen(c.x, c.y)) return;
  const ui::Point p = ui::screenToPortrait(app->orientation(), c.x, c.y);
  if (app->touchOnKeyboard(p.x, p.y)) devContact.onKeyboard = true;
  if (devContact.onKeyboard) {
    serial_log::print("ui: dev move kb=1 ms=%lu\n", static_cast<unsigned long>(c.ms));
  } else {
    serial_log::print("ui: dev move x=%d y=%d portrait=%d,%d ms=%lu\n", c.x, c.y, p.x, p.y,
                      static_cast<unsigned long>(c.ms));
  }
  devContact.x = static_cast<int16_t>(at.x);
  devContact.y = static_cast<int16_t>(at.y);
  devContact.endX = static_cast<int16_t>(p.x);
  devContact.endY = static_cast<int16_t>(p.y);
  devContact.moveAt = now;
  devContact.moveMs = c.ms;
}

// A touch at screen point (x, y), as held, put through the same queue as
// the touch controller's: down now, up after `ms`, or at `dev up`.
void devTouch(const dev::Command& c, uint32_t now) {
  const ui::Orientation o = app->orientation();
  if (devOffScreen(c.x, c.y)) return;
  if (devContact.down) {
    serial_log::print("ui: dev refused reason=touch_down command=%s\n", dev::kindName(c.kind));
    return;
  }
  const bool flick = c.kind == dev::Kind::Flick;
  if (flick && devOffScreen(c.x2, c.y2)) return;
  const ui::Point p = ui::screenToPortrait(o, c.x, c.y);
  // A flick lifts where it ends, moving there at an even speed.
  const ui::Point e = flick ? ui::screenToPortrait(o, c.x2, c.y2) : p;
  // On the keyboard (where it comes down, or a flick's end), the
  // command's places are left out, as a touch's are: they are keys.
  const bool onKeyboard = app->touchOnKeyboard(p.x, p.y) || (flick && app->touchOnKeyboard(e.x, e.y));
  if (onKeyboard) {
    serial_log::print("ui: dev %s kb=1 ms=%lu\n", dev::kindName(c.kind), static_cast<unsigned long>(c.ms));
  } else if (flick) {
    serial_log::print("ui: dev flick x=%d y=%d to=%d,%d portrait=%d,%d to=%d,%d ms=%lu\n", c.x, c.y, c.x2, c.y2, p.x,
                      p.y, e.x, e.y, static_cast<unsigned long>(c.ms));
  } else {
    serial_log::print("ui: dev %s x=%d y=%d portrait=%d,%d ms=%lu\n", dev::kindName(c.kind), c.x, c.y, p.x, p.y,
                      static_cast<unsigned long>(c.ms));
  }
  devContact = {true, c.kind == dev::Kind::Down, static_cast<int16_t>(p.x), static_cast<int16_t>(p.y), now, c.ms,
                static_cast<int16_t>(e.x), static_cast<int16_t>(e.y), now, flick ? c.ms : 0, onKeyboard};
  enqueue({Input::Tap, static_cast<int16_t>(p.x), static_cast<int16_t>(p.y), 0});
}

void devPress(const dev::Command& c, uint32_t now) {
  switch (c.button) {
    case dev::Button::Left:
      serial_log::print("ui: dev press button=left\n");
      enqueue({Input::Left, 0, 0, 0});
      return;
    case dev::Button::Right:
      serial_log::print("ui: dev press button=right\n");
      enqueue({Input::Right, 0, 0, 0});
      return;
    case dev::Button::Bottom:
      serial_log::print("ui: dev press button=bottom\n");
      enqueue({Input::Bottom, 0, 0, 0});
      return;
    case dev::Button::BottomLong:
      serial_log::print("ui: dev press button=bottom-long\n");
      enqueue({Input::BottomHold, 0, 0, 0});
      return;
    case dev::Button::Power:
      // A short press: the device sleeps once nothing is left to draw, as
      // after the button's release. Nothing over the cable wakes it.
      serial_log::print("ui: dev press button=power\n");
      sleepPending = true;
      sleepCause = power::Cause::Button;
      sleepPress = power::Press::Short;
      sleepHeldMs = dev::kTapMs;
      return;
    case dev::Button::PowerLong: {
      // Held 2 s: the light on or off, no sleep.
      serial_log::print("ui: dev press button=power-long\n");
      const ui::Refresh r = app->toggleLight("dev", now);
      if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
      return;
    }
  }
}

// `dev apps` lists the card's apps; `dev apps forget KEY` deletes what one
// keeps on this device; the rest is dev/dev_apps.h's.
void devApps(const std::string& what) {
  std::string answer;
  bool changed = false;
  char key[20];
  if (what.empty()) {
    serial_log::print("ui: dev apps found=%d card=%s\n", static_cast<int>(app->cardApps().size()),
                      cardApps.at() == ui::CardAt::In ? "in" : "out");
    for (const ui::CardApp& a : app->cardApps())
      serial_log::print("ui: dev apps app=%s name=\"%s\" category=\"%s\"\n", a.key.c_str(), a.name.c_str(),
                        a.category.c_str());
  } else if (std::sscanf(what.c_str(), "forget %19s", key) == 1) {
    serial_log::print("ui: dev apps forgot app=%s found=%d\n", key, app->cardStates().forget(key) ? 1 : 0);
  } else if (devAppFiles.run(what, answer, changed)) {
    serial_log::print("%s\n", answer.c_str());
    if (changed) app->relistCardApps();
  } else {
    serial_log::print("ui: dev refused reason=unknown line=\"apps %s\"\n", what.c_str());
  }
}

// `web open`: a page kept in /pxos/web/ in the Reader, by its file's name
// or by the URL it was fetched from (its name worked out as the fetch did,
// as HTML). Its name is logged, not a URL.
// The Browser's side of the loop: a fetch it asked for started (or refused
// at once), Cancel passed on, the step it is at shown, its end told, and
// the radio kept on for it turned off when its time is up.
void serviceBrowser() {
  auto shown = [](ui::Refresh r) {
    if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
  };
  std::string url;
  ui::InstapaperAsk ask;
  const bool page = app->takeWebFetch(url);
  const bool instapaper = !page && app->takeInstapaperFetch(ask);
  if (page || instapaper) {
    // A page, or from Instapaper (docs/instapaper.md) with the token: its
    // list kept in memory and read here, an article made into its page on
    // the worker and kept on the card as any page is.
    const char* why = webRefusal();
    net::WebRequest q;
    q.url = url;
    q.keepRadio = true;
    q.clockSeconds = webClockSeconds();
    if (instapaper && !why) {
      q.url = ask.article ? web::instapaperParseUrl(ask.id)
                          : web::instapaperBookmarksUrl(web::kInstapaperListLimit, 0);
      q.bearer = instapaperAccount.token();
      q.accept = "application/json";
      if (ask.article) {
        q.saveAs = web::instapaperPageName(ask.id);
        q.pageUrl = ask.pageUrl;
        q.shape = web::instapaperArticlePage;
      } else {
        q.toMemory = true;
      }
      if (q.bearer.empty()) why = "no_token";
    }
    browserFetchingList = instapaper && !ask.article;
    if (!why && webService.start(std::move(q), why)) {
      // Cancel ends a join's wait, as Sync's Stop does (Sync sets its own).
      net::setWaitHook([] { return webService.cancelled(); });
      if (!startWebWorker(webService)) {
        webService.drop();
        why = "task";
      }
    }
    web::wipe(q.bearer);
    if (why) {
      serial_log::print("ui: browser fetch refused reason=%s\n", why);
      ui::WebFetchEnd e;
      e.reason = why;
      e.network = wifiCredentials().network;
      shown(browserFetchingList ? app->instapaperListEnded(e, nullptr, millis()) : app->webFetchEnded(e, millis()));
    } else {
      browserFetching = true;
      browserStepShown = net::WebService::Step::Idle;
      autoSleep.activity(millis());
    }
  }
  if (browserFetching && app->takeWebCancel()) webService.cancel();
  if (browserFetching && webService.busy()) {
    const net::WebService::Step step = webService.step();
    if (step != browserStepShown && step != net::WebService::Step::Idle) {
      browserStepShown = step;
      shown(app->webFetchStep(step == net::WebService::Step::Joining ? ui::WebStep::Joining : ui::WebStep::Loading,
                              wifiCredentials().network));
    }
  }
  if (browserFetching && !webService.busy()) {
    browserFetching = false;
    const net::WebService::Done& d = webService.last();
    if (d.radioKept) browserRadio = true;
    browserRadioSince = millis();
    ui::WebFetchEnd e;
    e.ok = d.ok;
    e.reason = d.reason;
    e.status = d.fetch.status;
    e.certOutOfDate = e.reason == "tls" && net::certOnlyOutOfDate(d.fetch.tlsFlags);
    const size_t slash = d.file.rfind('/');
    e.name = slash == std::string::npos ? d.file : d.file.substr(slash + 1);
    e.network = wifiCredentials().network;
    if (browserFetchingList) {
      // Instapaper's list: read here from the answer kept in memory.
      net::WebBody body;
      web::BookmarkPage list;
      const bool read = d.ok && webService.takeBody(body) &&
                        web::parseBookmarks(std::string_view(reinterpret_cast<const char*>(body.data()), body.size()),
                                            list, web::kInstapaperListLimit);
      shown(app->instapaperListEnded(e, read ? &list : nullptr, millis()));
    } else {
      shown(app->webFetchEnded(e, millis()));
    }
    autoSleep.activity(millis());
  }
  if (browserRadio && !webService.busy()) {
    if (!net::radioIsOn()) {
      browserRadio = false;  // turned off by another
    } else if (wifiService.busy()) {
      releaseBrowserRadio("wifi");  // Preferences > Wi-Fi's scan or join waits for it
    } else if (!app->browserShown()) {
      releaseBrowserRadio("left");
    } else if (millis() - browserRadioSince >= kBrowserRadioMs) {
      releaseBrowserRadio("idle");
    }
  }
}

// Instapaper's check (docs/instapaper.md): GET /api/2/me with the token,
// run as the Browser's fetches are, its answer kept in memory and read
// here. The token is read from NVS for the request and wiped after; it is
// in no log line, no error and no report.
void serviceInstapaper() {
  auto shown = [](ui::Refresh r) {
    if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
  };
  if (app->takeInstapaperCheck()) {
    const char* why = webRefusal(false);
    net::WebRequest q;
    if (!why) {
      q.url = web::kInstapaperMeUrl;
      q.keepRadio = true;  // as the Browser's: the dialog is over it
      q.clockSeconds = webClockSeconds();
      q.bearer = instapaperAccount.token();
      q.accept = "application/json";
      q.toMemory = true;
      if (q.bearer.empty()) why = "no_token";
    }
    if (!why && webService.start(std::move(q), why)) {
      net::setWaitHook([] { return webService.cancelled(); });
      if (!startWebWorker(webService)) {
        webService.drop();
        why = "task";
      }
    }
    web::wipe(q.bearer);
    if (why) {
      serial_log::print("ui: instapaper check refused reason=%s\n", why);
      ui::WebFetchEnd e;
      e.reason = why;
      e.network = wifiCredentials().network;
      shown(app->instapaperChecked(static_cast<uint8_t>(web::Check::Failed), web::Account(), e));
    } else {
      instapaperChecking = true;
      autoSleep.activity(millis());
    }
  }
  if (instapaperChecking && !webService.busy()) {
    instapaperChecking = false;
    const net::WebService::Done& d = webService.last();
    if (d.radioKept) browserRadio = true;
    browserRadioSince = millis();
    net::WebBody body;
    webService.takeBody(body);
    web::Account account;
    const web::Check c =
        web::checkOf(d.ok, d.reason, d.fetch.status,
                     std::string_view(reinterpret_cast<const char*>(body.data()), body.size()), account);
    ui::WebFetchEnd e;
    e.ok = d.ok;
    e.reason = d.reason;
    e.status = d.fetch.status;
    e.certOutOfDate = e.reason == "tls" && net::certOnlyOutOfDate(d.fetch.tlsFlags);
    e.network = wifiCredentials().network;
    shown(app->instapaperChecked(static_cast<uint8_t>(c), account, e));
    autoSleep.activity(millis());
  }
}

void webOpenCommand(std::string_view arg, uint32_t now) {
  std::string name(arg);
  if (arg.find("://") != std::string_view::npos) {
    net::Url url;
    if (!net::parseUrl(arg, url)) {
      serial_log::print("ui: web open refused reason=url\n");
      return;
    }
    name = net::webFileName(url.text(), "text/html");
  }
  autoSleep.activity(now);
  bool found = false;
  const ui::Refresh r = app->openWebPage(name, now, found);
  if (!found) {
    serial_log::print("ui: web open refused reason=%s\n", webPages.ready() ? "missing" : "no_card");
    return;
  }
  if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
}

// `web list`: each page's name and size, A to Z, and whether it has its
// sidecar.
void webListCommand() {
  std::vector<web::PageFile> pages;
  if (!webPages.list(pages)) {
    serial_log::print("ui: web list refused reason=%s\n", webPages.ready() ? "card" : "no_card");
    return;
  }
  for (const web::PageFile& p : pages) {
    web::PageMeta meta;
    serial_log::print("ui: web page name=%s bytes=%llu meta=%d\n", p.name.c_str(),
                      static_cast<unsigned long long>(p.size), webPages.readMeta(p.name, meta) ? 1 : 0);
  }
  serial_log::print("ui: web list pages=%u\n", static_cast<unsigned>(pages.size()));
}

// `dev hang` and `dev crash` (docs/developer-mode.md): the loop's watchdog
// and the core dump tried on purpose. What is saved is saved first, as at
// a restart. A hang spins until the watchdog restarts the device
// (kLoopWatchMs, `reset=task_wdt`); a crash aborts at once (`reset=panic`).
// The simulator, with no watchdog to end a hang, refuses both.
void devBreak(dev::Kind kind) {
#ifdef ESP_PLATFORM
  const bool hang = kind == dev::Kind::Hang;
  serial_log::print("ui: dev %s saving=1 watchdog_s=%lu\n", dev::kindName(kind),
                    static_cast<unsigned long>(kLoopWatchMs / 1000));
  if (kAsyncRefresh) display.waitRefreshComplete();
  saveChanged();
  flushStore();
  cardCopy.pause();
  LittleFS.end();
  nvs.end();
  power::board::flushLog();
  if (!hang) abort();
  volatile uint32_t spins = 0;
  for (;;) spins = spins + 1;
#else
  serial_log::print("ui: dev refused reason=simulator command=%s\n", dev::kindName(kind));
#endif
}

void devCommand(const char* rest, uint32_t now) {
  dev::Command c;
  const char* why = "";
  if (!dev::parse(rest, c, why)) {
    serial_log::print("ui: dev refused reason=%s line=\"%s\"\n", why, rest);
    return;
  }
  const bool on = app->settings().developerMode;
  if (c.kind == dev::Kind::Status) {
    char where[128];
    app->describe(where, sizeof(where));
    const ui::Orientation o = app->orientation();
    serial_log::print("ui: dev status mode=%s %s orientation=%s w=%d h=%d bits=%d floating_bar_slots=%d settled=%d\n",
                      on ? "on" : "off", where, ui::orientationLogName(o), ui::screenWidth(o), ui::screenHeight(o),
                      ui::kRenderMode == ui::RenderMode::Mono ? 1 : 2, app->settings().floatSlots,
                      devSettled() ? 1 : 0);
    return;
  }
  if (!on) {
    serial_log::print("ui: dev refused reason=off command=%s\n", dev::kindName(c.kind));
    return;
  }
  switch (c.kind) {
    case dev::Kind::Status:
      return;
    case dev::Kind::Screen:
      devDescribe("screen");
      return;
    case dev::Kind::Settle:
    case dev::Kind::Shot:
      if (devWait.waiting) {
        serial_log::print("ui: dev refused reason=waiting command=%s\n", dev::kindName(c.kind));
        return;
      }
      devWait = {true, c.kind, now, c.ms};
      serviceDev(now);
      return;
    default:
      break;
  }
  // The rest act on the interface: activity, as a touch is.
  autoSleep.activity(now);
  quietCompaction.activity(now);
  switch (c.kind) {
    case dev::Kind::Tap:
    case dev::Kind::Hold:
    case dev::Kind::Flick:
    case dev::Kind::Down:
      devTouch(c, now);
      return;
    case dev::Kind::Move:
    case dev::Kind::Up:
      devMove(c, now);
      return;
    case dev::Kind::Press:
      devPress(c, now);
      return;
    case dev::Kind::Open: {
      bool found = false;
      const ui::Refresh r = app->devOpenApp(c.name, now, found);
      if (!found) {
        serial_log::print("ui: dev refused reason=no_app name=\"%s\"\n", c.name.c_str());
        return;
      }
      if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
      return;
    }
    case dev::Kind::Apps:
      devApps(c.name);
      return;
    case dev::Kind::Home: {
      serial_log::print("ui: dev home\n");
      const ui::Refresh r = app->devHome(now);
      if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
      return;
    }
    case dev::Kind::Hang:
    case dev::Kind::Crash:
      devBreak(c.kind);
      return;
    default:
      return;
  }
}

}  // namespace

namespace {

// --- Drive (docs/drive.md) ---------------------------------------------------------------------
// The card shared with a computer as a USB drive, by the Drive image in
// app1: PxOS checks, saves, hands over through NVS (drive/drive_records.h)
// and restarts into it; it restarts back, and the boot finds its result.

// The Drive image's id in app1, read from its image file
// (drive::kImageIdOffset). False when app1 holds anything else, or there
// is no app1 (the simulator).
bool readDriveImage(drive::ImageId& id) {
  const esp_partition_t* p = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, nullptr);
  uint8_t bytes[drive::kImageIdBytes];
  return p && esp_partition_read(p, drive::kImageIdOffset, bytes, sizeof(bytes)) == ESP_OK &&
         drive::parseImageId(bytes, sizeof(bytes), id);
}

// The share that ended in the restart that started this boot, if any,
// from the handoff and result records. Both are removed once read, so the
// result is shown once.
bool driveReportAtBoot = false;
drive::Report driveReport;
uint32_t driveSession = 0;

// The share's log line: at boot, and again for `drive last`.
void printDriveResult() {
  const drive::Result& x = driveReport.result;
  serial_log::print("ui: drive result session=%lu outcome=%s end=%s found=%d host=%d forced=%d seconds=%lu "
                    "read_kb=%llu write_kb=%llu card_read_ms=%lu card_write_ms=%lu errors=%lu err=0x%lx ejects=%u "
                    "suspends=%u eject_after_ms=%ld fat_before=%s fat_after=%s unclean=%d image_build=\"%s\" "
                    "build_match=%d\n",
                    static_cast<unsigned long>(driveSession), drive::outcomeName(driveReport.outcome),
                    drive::endName(x.end), driveReport.haveResult ? 1 : 0, x.hostSetUp ? 1 : 0, x.forced ? 1 : 0,
                    static_cast<unsigned long>(x.seconds), static_cast<unsigned long long>(x.readBytes / 1024),
                    static_cast<unsigned long long>(x.writtenBytes / 1024), static_cast<unsigned long>(x.readMs),
                    static_cast<unsigned long>(x.writeMs), static_cast<unsigned long>(x.errors),
                    static_cast<unsigned long>(static_cast<uint32_t>(x.lastError)), static_cast<unsigned>(x.ejects),
                    static_cast<unsigned>(x.suspends),
                    x.ejectAfterMs == UINT32_MAX ? -1L : static_cast<long>(x.ejectAfterMs),
                    drive::fatStateName(x.fatBefore), drive::fatStateName(x.fatAfter), driveReport.unclean ? 1 : 0,
                    x.build, driveReport.haveResult && !driveReport.buildDiffers ? 1 : 0);
}
void takeDriveRecords() {
  Preferences d;
  if (!d.begin(drive::kNvsNamespace, false)) return;
  uint8_t hb[drive::kHandoffBytes], rb[drive::kResultBytes];
  const size_t hl = d.getBytesLength(drive::kHandoffKey), rl = d.getBytesLength(drive::kResultKey);
  drive::Handoff h;
  drive::Result r;
  const bool handed =
      hl == sizeof(hb) && d.getBytes(drive::kHandoffKey, hb, hl) == hl && drive::decodeHandoff(hb, hl, h);
  const bool result =
      rl == sizeof(rb) && d.getBytes(drive::kResultKey, rb, rl) == rl && drive::decodeResult(rb, rl, r);
  if (hl > 0) d.remove(drive::kHandoffKey);
  if (rl > 0) d.remove(drive::kResultKey);
  d.end();
  if (!handed) {
    if (hl > 0 || rl > 0) serial_log::print("ui: drive records dropped handoff_bytes=%u result_bytes=%u\n",
                                            static_cast<unsigned>(hl), static_cast<unsigned>(rl));
    return;
  }
  driveReport = drive::reportOf(h, result, r, X4_BUILD_ID);
  driveReportAtBoot = true;
  driveSession = h.session;
  printDriveResult();
}

void driveLastCommand() {
  if (driveReportAtBoot) {
    printDriveResult();
  } else {
    serial_log::print("ui: drive result none\n");
  }
}

// The Drive app's Share: the checks, then everything saved, the handoff
// written, app1 made the boot partition, and a restart into the Drive
// image. Any refusal leaves PxOS as it was, the card back in use.
void driveShare() {
  // Waits for the card copy's file in hand and the card's check, and
  // checks the Drive image in app1 whole; ends in a restart or a refusal.
  const LoopWatchPause pause;
  ui::DriveChecks c;
  drive::ImageId image;
  c.imageFound = readDriveImage(image);
  c.imageFormat = image.format;
  c.batteryPercent = battery.percent;
  c.charging = charging;
  c.wifiBusy = wifiService.busy() || webService.busy();
  const store::Backups::Op op = backups.op();
  c.storageBusy = op == store::Backups::Op::Listing || op == store::Backups::Op::Scanning ||
                  op == store::Backups::Op::Importing || op == store::Backups::Op::Restoring ||
                  op == store::Backups::Op::Snapshotting;
  serial_log::print("ui: drive checks image=%d format=%lu image_build=\"%s\" battery=%d charging=%d wifi_busy=%d "
                    "storage_busy=%d\n",
                    c.imageFound ? 1 : 0, static_cast<unsigned long>(c.imageFormat), image.build, c.batteryPercent,
                    c.charging ? 1 : 0, c.wifiBusy ? 1 : 0, c.storageBusy ? 1 : 0);
  auto refuse = [](ui::DriveRefusal r) {
    const ui::Refresh x = app->driveRefused(r);
    if (x != ui::Refresh::None) show(x);
  };
  ui::DriveRefusal why = ui::driveRefusal(c);
  if (why != ui::DriveRefusal::None) return refuse(why);
  {
    const ui::Refresh x = app->driveStarting();
    if (x != ui::Refresh::None) show(x);
  }
  if (kAsyncRefresh) display.waitRefreshComplete();
  // As Eject: the card copy stops after the file in hand and writes its
  // marks to flash, and the card is powered down. Then a check of its own:
  // a card that does not answer stays here.
  cardCopy.eject();
  {
    std::lock_guard<std::mutex> g(cardCopy.lock());
    c.cardPresent = card.check().present;
    c.cardChecked = true;
  }
  why = ui::driveRefusal(c);
  if (why != ui::DriveRefusal::None) {
    cardCopy.useCard();
    return refuse(why);
  }
  // As Restart: what the store holds only in memory, and Preferences.
  flushStore();
  saveChanged();
#ifdef ESP_PLATFORM
  drive::Handoff h;
  h.session = esp_random() | 1u;
  h.orientation = static_cast<uint8_t>(app->orientation());
  h.fontFamily = static_cast<uint8_t>(app->settings().fontFamily);
  drive::copyBuild(h.build, X4_BUILD_ID);
  uint8_t bytes[drive::kHandoffBytes];
  drive::encodeHandoff(h, bytes);
  Preferences d;
  bool ok = d.begin(drive::kNvsNamespace, false);
  if (ok) {
    d.remove(drive::kResultKey);
    ok = d.putBytes(drive::kHandoffKey, bytes, sizeof(bytes)) == sizeof(bytes);
  }
  // esp_ota_set_boot_partition() checks the whole image in app1 first.
  const esp_partition_t* app1 =
      esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_1, nullptr);
  const esp_err_t err = ok && app1 ? esp_ota_set_boot_partition(app1) : ESP_FAIL;
  if (err != ESP_OK) {
    d.remove(drive::kHandoffKey);
    d.end();
    serial_log::print("ui: drive boot_partition err=0x%x handoff=%d\n", static_cast<unsigned>(err), ok ? 1 : 0);
    cardCopy.useCard();
    return refuse(ui::DriveRefusal::BootFailed);
  }
  d.end();
  serial_log::print("ui: drive restart session=%lu image_build=\"%s\"\n", static_cast<unsigned long>(h.session),
                    image.build);
  cardCopy.pause();
  LittleFS.end();
  nvs.end();
  power::board::flushLog();
  delay(100);
  esp_restart();
#else
  // The simulator has no Drive image: readDriveImage() refused above.
  cardCopy.useCard();
  refuse(ui::DriveRefusal::NoImage);
#endif
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
#ifdef ESP_PLATFORM
  // Before Serial: a Drive session that ended in anything but its own
  // restart (a panic, the watchdog) left the USB PHY on OTG, and the RTC
  // keeps that through the reset (drive/usb_phy.h).
  const bool usbPhyRestored = usb_drive::restoreSerialJtag();
#endif
  Serial.begin(115200);
  // Logging never waits on the USB port (src/log/serial_log.h).
  // The counters and mode go on from the last boot unless this is a
  // power-on: opening the port can reset the chip (docs/serial-log.md).
  serial_log::Carried& logRecord = power::board::logRecord();
  serial_log::resumeCarried(logRecord, serial_log::buildHash(X4_BUILD_ID), power::board::poweredOn());
  power::board::setSerialBlocking(logRecord.blocking != 0);
  serial_log::install(power::board::serialWrite, power::board::microsNow, &logRecord);
  printLogStats("at_boot ");
#ifdef ESP_PLATFORM
  if (usbPhyRestored) serial_log::print("ui: drive usb_phy restored=1\n");
  // Before any record is loaded (store/memory.h).
  store::setBulkMemory(store::psramFirst, free);
  store::setBulkExhausted(storeOutOfMemory);
  std::set_new_handler(newOutOfMemory);
  // mbedTLS's large blocks in PSRAM, before Wi-Fi or a sync uses it
  // (net/tls_memory.h, docs/web.md "Memory").
  serial_log::print("ui: tls_memory psram_from=%u on=%d\n", static_cast<unsigned>(net::kTlsPsramFromBytes),
                    net::useTlsMemoryInPsram() ? 1 : 0);
#endif

  // A wake from deep sleep goes back to where the organizer was, from the
  // record kept in RTC memory, and skips the boot's card check: the card
  // copy checks it in the background once the screen is up.
  const bool deepWake = power::board::wokeFromDeepSleep();
  power::SleepRecord rec;
  bool resumed = false;
  if (deepWake) {
    power::board::releaseSleepPins();
    uint8_t bytes[power::kSleepRecordBytes];
    resumed = power::board::loadRecord(bytes, sizeof(bytes)) && power::decodeSleepRecord(bytes, sizeof(bytes), rec);
  }
  power::board::clearRecord();

  // X4 Pro batches carry SSD1677, UC8179, or UC8279 controllers. Promote
  // ACTIVE.displayController before begin() picks the driver.
  const bool promoted = freeink::applyXteinkDisplayController();
  display.begin();
  // Preferences this early for the one thing the splash needs of them, how
  // the screen is held.
  nvs.begin(kNvsNamespace, false);
  bool loaded;
  const ui::Settings settings = loadSettings(loaded);
#ifdef ESP_PLATFORM
  constexpr bool splashOn = true;
#else
  const bool splashOn = sim::splash();  // x4sim --splash
#endif
  if (splashOn && ui::splashShows(deepWake)) startSplash(settings.orientation);
  input.begin();
  charging = power::board::charging();
  if (charging) serial_log::print("ui: charging=1 t=%lu\n", static_cast<unsigned long>(millis()));

  // Asleep because the battery ran down, and still down and not charging:
  // back to sleep at once, as it was, the low-battery screen still on the
  // panel. Nothing is mounted yet.
  if (resumed && rec.cause == power::Cause::Battery) {
    const power::Battery b = readBattery("wake", millis());
    if (!charging && b.percent >= 0 && b.percent <= power::kCriticalBatteryPercent) {
      serial_log::print("ui: wake refused reason=battery battery=%d charging=0\n", b.percent);
      uint8_t bytes[power::kSleepRecordBytes];
      power::encodeSleepRecord(rec, bytes);
      power::board::saveRecord(bytes, sizeof(bytes));
      power::board::railsOff();
      nvs.end();
      display.deepSleep();
      power::board::flushLog();
      power::board::deepSleep();
    }
  }

  const bool cardWake = resumed && ui::resumesCardApp(rec.app);
  const uint32_t cardSince = millis();
  if (cardWake) startCardCheck();

  // A share that just ended (docs/drive.md): its result screen opens below.
  takeDriveRecords();
  mountStorage();
  // Before the App exists, so its clock does not count the check. Logs
  // the "ui: sd" line.
  if (!resumed) card.check();

  tones = allocate(static_cast<size_t>(ui::kScreenW) * ui::kScreenH);
  if (ui::kRenderMode == ui::RenderMode::Gray4) {
    const size_t plane = static_cast<size_t>(display.getDisplayWidthBytes()) * display.getDisplayHeight();
    grayBase = allocate(plane);
    grayLsb = allocate(plane);
    grayMsb = allocate(plane);
  }

  static ui::App theApp(settings, millis(), logLine, X4_BUILD_ID, &memos, &deviceStorage, &legacyMemos, &tasks,
                        &categories, &events, &cardStates);
  app = &theApp;
  app->setOutsideCalendars(&outsideCalendars);
  app->setAppPrefs(loadAppPrefs());
  if (app->settings().developerMode) serial_log::print("ui: developer_mode on why=boot\n");
  // The clock from the clock chip (logs "ui: clock boot"), and the
  // battery, before the first screen is drawn.
  app->useClockChip(&clockChip, millis());
  lastClockSyncMs = millis();
  if (resumed) batteryWatch.setLowShown(rec.lowBatteryShown);
  logGauge();
  // After the App has loaded the memos (and moved old ones in), so the
  // load itself does not count as a change to copy. The store's id names
  // the card's folder as this device's (store/card_copy.h).
  cardCopy.setStoreId(storeFiles.mounted ? store::loadStoreId(storeFiles, storeIdEnv()) : 0);
  cardCopy.add(&memos, "Memos");
  cardCopy.add(&tasks, "Tasks");
  cardCopy.add(&events, "Events");
  cardCopy.add(&cardStates, "App state");
  backups.add(&memos, ui::memoRules());
  backups.add(&tasks, ui::taskRules());
  backups.add(&events, ui::eventRules());
  backups.add(&cardStates, ui::cardStateRules());
  // Card apps' records, by what is in flash: before anything is copied or
  // backed up, whatever is on the card.
  static store::CardRecords records(&storeFiles, storeEnv(), app->categories(), cardCopy, backups, quietCompaction);
  cardRecords = &records;
  cardRecords->find();
  app->setCardRecords(cardRecords);
  if (!cardWake) cardCopy.booted();  // else it is being checked now
  backups.setSettings(settingsTextNow);
  backups.setCategories(&app->categories());
  backups.booted();
  cardCopy.setHeapProbe(benchHeap);
  quietCompaction.add(&memos);
  quietCompaction.add(&tasks);
  quietCompaction.add(&events);
  quietCompaction.add(&cardStates);
  quietCompaction.add(&categories);
  quietCompaction.activity(millis());
  logHeap("boot");
  if (resumed && !cardWake) cardCopy.woke();
  if (!cardWake) startCardWorker(cardCopy);
  // Preferences > Wi-Fi: the network kept in NVS, and its radio work on a
  // task of its own.
  wifiService.load();
  app->setWifi(&wifiService);
  app->setBooks(&cardBooks);
  app->setWebPages(&webPages);
  // Instapaper's token, and a file of it left on the card (after a share
  // with a computer, which restarts into this boot): taken now.
  instapaperAccount.load();
  app->setInstapaper(&instapaperAccount, &instapaperTokenFile);
  if (!resumed) app->instapaperLookAtCard("boot");
  app->setReaderFiles(&storeFiles);
  app->setFiles(&deviceFiles);
  {
    const std::string known = nvsText(kNvsCardApps, kCardAppsMax);
    app->setCardApps(&cardApps, known, known.empty() ? std::vector<uint8_t>() : loadCardIcons());
  }
  app->setHeapProbe(logHeap);
  app->setSyncMac(nvsText(kNvsSyncMac, kSyncMacMax));
  app->setSyncPaired(!syncNeedsPairing());
  // Preferences > Wi-Fi's jobs wait while a web fetch has the radio.
  // On the Wi-Fi worker's task: a scan or join waits for a fetch, and for
  // a radio kept on for the Browser, which serviceBrowser() turns off.
  wifiService.setHold([] { return webService.busy() || browserRadio.load(); });
  startWifiWorker(wifiService);

  serial_log::print("ui: boot board=%s controller=%u promoted=%d panel=%ux%u render=%s settings=%s build=\"%s\"\n",
                    BoardConfig::ACTIVE.name, static_cast<unsigned>(BoardConfig::ACTIVE.displayController),
                    promoted ? 1 : 0, display.getDisplayWidth(), display.getDisplayHeight(),
                    ui::renderModeName(ui::kRenderMode), loaded ? "loaded" : "defaults", X4_BUILD_ID);
  // The stipple trials (docs/launcher.md#stippled-icons): logged only in a
  // build that asks for one, so a flash can be checked. The picks, the
  // default, log nothing.
  if (ui::stippleSampler() || ui::iconStyle() != ui::IconStyle::Picks)
    serial_log::print("ui: stipple sampler=%d style=%d variants=%d\n", ui::stippleSampler() ? 1 : 0,
                      static_cast<int>(ui::iconStyle()), ui::kClockVariantCount);
  serial_log::print("ui: refresh async=%d driver_async=%d line_window=%d\n", kAsyncRefresh ? 1 : 0,
                    display.supportsAsyncRefresh() ? 1 : 0, kLineRefreshWindow ? 1 : 0);
  // Which slot the bootloader started, for checking a flash, and the Drive
  // image beside it in app1: built from the same commit when match=1.
  const esp_partition_t* running = esp_ota_get_running_partition();
  serial_log::print("ui: flash app=%s app_offset=0x%lx\n", running ? running->label : "unknown",
                    static_cast<unsigned long>(running ? running->address : 0));
  {
    drive::ImageId image;
    const bool found = readDriveImage(image);
    const bool match = found && image.format == drive::kRecordFormat && std::strcmp(image.build, X4_BUILD_ID) == 0;
    serial_log::print("ui: drive image found=%d format=%lu build=\"%s\" match=%d\n", found ? 1 : 0,
                      static_cast<unsigned long>(image.format), image.build, match ? 1 : 0);
  }
  serial_log::print("ui: power reset=%s resumed=%d auto_sleep_min=%d light_sleep_min=%lu\n",
                    power::board::resetReason(), resumed ? 1 : 0, app->settings().autoSleepMinutes,
                    static_cast<unsigned long>(kLightSleep ? power::kLightSleepMs / 60000 : 0));
  // After a crash, what the core dump says of it, once (`coredump` again).
  if (power::crashReset(power::board::resetReason())) printCrash("boot");

  const power::Battery booted = readBattery(resumed ? "wake" : "boot", millis());
  if (resumed) {
    int64_t chip = 0;
    const bool chipOk = power::board::readClockChip(chip);
    const power::Slept slept =
        power::sleptFor(rec.chipOk, rec.chipSeconds, chipOk, chip, rec.timerUs, power::board::timerUs());
    // What the clock falls back on when the chip does not read well.
    const int64_t clock = rec.app.clockMs + slept.ms;
    // Without the card, the launcher.
    if (cardWake && !waitForCard(cardSince)) rec.app.screen = 0;
    app->restore(rec.app, millis(), clock);
    char chipText[24], clockText[24];
    power::formatClockChip(chipOk, chip, chipText, sizeof(chipText));
    formatAppClock(millis(), clockText, sizeof(clockText));
    const bool byTimer = power::board::wokeByTimer();
    if (byTimer) serial_log::print("ui: timer wake stage=deep slept_ms=%lld\n", static_cast<long long>(slept.ms));
    std::snprintf(wakeLine, sizeof(wakeLine),
                  "stage=deep cause=%s reset=%s slept_ms=%lld slept_from=%s battery=%d clock_chip=%s "
                  "clock=%s",
                  byTimer ? "timer" : "button", power::board::resetReason(), static_cast<long long>(slept.ms), slept.source, booted.percent,
                  chipText, clockText);
    // From the start of the app: the ROM's and the bootloader's time before
    // it is not counted.
    wakePending = true;
    wakeStartMs = 0;
  }
  // After restore(), which closes anything drawn over the screen: a
  // low-battery alert that is due opens on the first screen.
  takeBattery(booted, millis(), false);
  // Back from a share: the Drive app's result, over whatever the boot
  // opened. The card's check, the card copy's catch-up and its store.txt
  // check ran or start as at any boot; the Reader lists the card afresh.
  if (driveReportAtBoot) app->showDriveResult(driveReport);
  // The light as Preferences left it: on after a wake from deep sleep, or a
  // restart, when it was on before.
  applyLight(resumed ? "wake" : "boot", true);
  // The press that turned the device on or woke it is not a press.
  powerButton.ignoreUntilUp();
  // The splash's refresh was the full one a reset needs, so the first screen
  // replaces it with a fast one, as one screen replaces another. A timer
  // that ended while the device was off or asleep goes off in the same
  // refresh: its alert and its first blink.
  const ui::Refresh first =
      ui::moreRefresh(splash.up ? ui::Refresh::Fast : ui::Refresh::Full, app->tick(millis()));
  drawFrame(first, refreshing());
  firstScreen = {true, static_cast<uint32_t>(millis()), 0, first};
  finishSplash();
  refreshPanel();
  autoSleep.activity(millis());
  if (!refreshing()) firstScreenUp(millis());
  if (wakePending && !refreshing()) logWake(millis());
  // From here on a loop() that stops coming round restarts the device.
  serial_log::print("ui: loop_watchdog timeout_s=%lu on=%d\n", static_cast<unsigned long>(kLoopWatchMs / 1000),
                    power::board::watchLoop(kLoopWatchMs) ? 1 : 0);
}

void loop() {
  input.update();
  const uint32_t now = millis();

  // The power button: a press sleeps once it comes up (power.h).
  uint32_t heldMs = 0;
  const power::Press press = powerButton.update(power::board::powerButtonDown(), now, heldMs);
  if (press != power::Press::None) {
    serial_log::print("ui: input power press=%s held_ms=%lu t=%lu\n", power::pressName(press),
                      static_cast<unsigned long>(heldMs), static_cast<unsigned long>(now));
    if (press == power::Press::Long) {
      // Held 2 s: the light on or off, as Palm's backlight was. No sleep.
      const ui::Refresh r = app->toggleLight("power_button", now);
      if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
    } else {
      sleepPending = true;
      sleepCause = power::Cause::Button;
      sleepPress = press;
      sleepHeldMs = heldMs;
    }
  }

  // Any touch or button starts auto-sleep's wait again, and idle
  // compaction's.
  if (input.wasHomeKeyTapped() || input.wasHomeKeyLongPressed() || input.wasPressed(InputManager::BTN_UP) ||
      input.wasPressed(InputManager::BTN_DOWN) || input.wasTouchPressed() || input.isTouchPressed() || powerButton.down()) {
    autoSleep.activity(now);
    quietCompaction.activity(now);
  }
  // So does charging: unplugged, the device waits the whole time again.
  const bool nowCharging = power::board::charging();
  if (nowCharging != charging) {
    charging = nowCharging;
    serial_log::print("ui: charging=%d t=%lu\n", charging ? 1 : 0, static_cast<unsigned long>(now));
    // The charging mark at once, with the last level read.
    const ui::Refresh r = app->setBattery(battery.percent, charging);
    if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
  }
  if (charging) autoSleep.activity(now);
  // Developer mode with a computer on the cable holds auto-sleep off
  // (docs/developer-mode.md): a script driving the device never finds it
  // asleep. On battery its commands only count as activity.
  {
    const char* why = "";
    const power::DevSleepHold::Change c = devSleepHold.update(app->settings().developerMode,
                                                              power::board::usbHost(), why);
    if (c != power::DevSleepHold::Change::None)
      serial_log::print("ui: developer_mode sleep_hold %s why=%s\n",
                        c == power::DevSleepHold::Change::On ? "on" : "off", why);
    if (devSleepHold.held()) autoSleep.activity(now);
  }
  // So does the timer's alert while it blinks, for its minute.
  if (app->timerAlerting()) autoSleep.activity(now);

  // The battery, once a minute (sooner to confirm a reading at 3%), and the
  // clock from the clock chip, once a minute.
  if (now - lastBatteryReadMs >= batteryWatch.nextReadMs()) takeBattery(readBattery("timer", now), now, true);
  if (now - lastClockSyncMs >= kClockSyncMs) {
    lastClockSyncMs = now;
    app->syncClock(now);
  }

  // FreeInk calls the bottom button the Home key. A tap is Home; a hold of
  // 700 ms (FreeInk's long press, fired while it is still down) opens the
  // floating bar, and its lift is no tap.
  if (input.wasHomeKeyTapped()) {
    serial_log::print("ui: input bottom t=%lu\n", static_cast<unsigned long>(now));
    enqueue({Input::Bottom, 0, 0, 0});
  }
  if (input.wasHomeKeyLongPressed()) {
    serial_log::print("ui: input bottom_hold t=%lu\n", static_cast<unsigned long>(now));
    enqueue({Input::BottomHold, 0, 0, 0});
  }
  // The X4 Pro's two side keys: FreeInk maps Left to BTN_UP, Right to BTN_DOWN.
  if (input.wasPressed(InputManager::BTN_UP)) {
    serial_log::print("ui: input left t=%lu\n", static_cast<unsigned long>(now));
    enqueue({Input::Left, 0, 0, 0});
  }
  if (input.wasPressed(InputManager::BTN_DOWN)) {
    serial_log::print("ui: input right t=%lu\n", static_cast<unsigned long>(now));
    enqueue({Input::Right, 0, 0, 0});
  }

  if (input.wasTouchPressed()) {
    ++pressSeq;
    const InputManager::TouchPoint p = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({p.x, p.y});
    contactTaken = armed || kAsyncRefresh;
    contactOnKeyboard = app->touchOnKeyboard(at.x, at.y);
    const TouchPlace place(contactOnKeyboard, at.x, at.y);
    if (contactTaken) {
      serial_log::print("ui: tap seq=%lu %s t=%lu%s\n", static_cast<unsigned long>(pressSeq), place.text,
                        static_cast<unsigned long>(now), refreshing() ? " during_refresh=1" : "");
      enqueue({Input::Tap, static_cast<int16_t>(at.x), static_cast<int16_t>(at.y), 0});
    } else {
      serial_log::print("ui: ignored seq=%lu reason=not_released_since_refresh %s t=%lu\n",
                        static_cast<unsigned long>(pressSeq), place.text, static_cast<unsigned long>(now));
    }
  }
  if (input.wasTouchReleased()) {
    const InputManager::TouchPoint last = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({last.x, last.y});
    // Neither place of a contact that came down on the keyboard, nor of
    // one that lifted there.
    if (contactOnKeyboard || app->touchOnKeyboard(at.x, at.y)) {
      serial_log::print("ui: up seq=%lu held_ms=%lu kb=1\n", static_cast<unsigned long>(pressSeq),
                        input.lastTouchHeldMs());
    } else {
      serial_log::print("ui: up seq=%lu held_ms=%lu last=%d,%d\n", static_cast<unsigned long>(pressSeq),
                        input.lastTouchHeldMs(), at.x, at.y);
    }
    if (contactTaken)
      enqueue({Input::Up, static_cast<int16_t>(at.x), static_cast<int16_t>(at.y),
               static_cast<uint32_t>(input.lastTouchHeldMs())});
    contactTaken = false;
    contactOnKeyboard = false;
  }
  if (!input.isTouchPressed()) armed = true;
  // A drag near the right edge follows the finger; one whose lift was
  // missed is over.
  if (queueCount == 0 && app->scrollTouch()) {
    if (contactTaken) {
      const InputManager::TouchPoint p = input.getTouchPoint();
      const probe::Point at = probe::panelToPortrait({p.x, p.y});
      followTouch(at.x, at.y, now);
    } else if (!devContact.down) {
      const ui::Refresh r = app->dropTouch("no_lift");
      if (r != ui::Refresh::None) drawFrame(r, refreshing());
    }
  }

  // Preferences > Storage follows the card copy and the backups as they
  // move on; Import and Restore go on to their next screen.
  {
    const storage::CardStatus& c = cardCopy.cardStatus();
    const uint64_t state = (static_cast<uint64_t>(cardCopy.waiting()) << 40) ^
                           (static_cast<uint64_t>(cardCopy.revision()) << 20) ^ backups.revision() ^
                           (c.checked ? 1ull << 60 : 0) ^ (c.present ? 1ull << 61 : 0) ^ (c.mounted ? 1ull << 62 : 0);
    if (state != shownStorageState) {
      shownStorageState = state;
      const ui::Refresh r = app->storageChanged();
      if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
    }
  }

  // What the passing of time changes on screen: Clock's minute.
  {
    const ui::Refresh r = app->tick(now);
    saveCardApps();
    if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
  }

  if (!refreshing()) {
    if (refreshInFlight) {
      refreshInFlight = false;
      serial_log::print("ui: refresh done n=%lu busy_ms=%lu\n", static_cast<unsigned long>(refreshCount),
                        static_cast<unsigned long>(now - refreshStartMs));
      scrollShown(now);
      if (firstScreen.waiting) firstScreenUp(now);
      if (wakePending) logWake(now);
    }
    if (stepPending) {
      stepPending = false;
      const ui::Refresh next = app->afterRefresh(now);
      if (next != ui::Refresh::None) {
        show(next);
        afterShown(true);
      }
    } else {
      applyQueued(now, false);
      // A drag's bar, at the page it is at now: the pages it passed while
      // the panel was busy are never drawn.
      if (!app->hasPendingStep()) {
        const ui::Refresh r = app->scrollStep(now);
        if (r != ui::Refresh::None) drawFrame(r, false);
      }
      const bool refresh = drawn.any;
      if (refresh) refreshPanel();
      drawn.inputs = 0;
      afterShown(refresh);
    }
  } else if (queueCount > 0 && !app->hasPendingStep()) {
    // The panel is busy: draw what is queued now, so that only what arrives
    // later is left to draw when it is free.
    applyQueued(now, true);
  }

  // The card copy: results in, the next job out. On the device its I/O runs
  // in its own task; in the simulator, here.
  cardCopy.service();
  backups.service();
  pollCardWorker(cardCopy);
  // Preferences > Wi-Fi: a scan or a join finished, or the next began.
  pollWifiWorker(wifiService);
  // A web fetch: the simulator runs it here; a card write that failed has
  // the card looked at again.
  pollWebWorker(webService);
  if (webService.takeCardFailed()) cardCopy.recheck();
  // A cover for Books' library or the sleep screen: on the device a task of
  // its own makes it; the simulator, here.
  startCoverWorker(app->coverWork());
  pollCoverWorker(app->coverWork());
  serviceBrowser();
  serviceInstapaper();
  if (wifiService.service(millis())) {
    const ui::Refresh r = app->wifiChanged();
    if (r != ui::Refresh::None && !app->hasPendingStep()) drawFrame(r, refreshing());
  }
  readCommands();
  // Developer mode: a held touch lifting, a settle or screenshot answering.
  serviceDev(millis());

  // The Sync app: a session asked for, or the Mac kept forgotten.
  {
    std::string mac;
    if (app->takeSyncRequest(mac)) {
      syncAppSession(mac);
      // A session is activity: auto-sleep and idle compaction wait again.
      autoSleep.activity(millis());
      quietCompaction.activity(millis());
    }
    if (app->takeDriveRequest()) {
      driveShare();
      // So is a share that was refused.
      autoSleep.activity(millis());
    }
    if (app->takeForgetMac()) {
      nvs.remove(kNvsSyncMac);
      forgetPairing();
      serial_log::print("ui: sync app mac forgotten pairing=1\n");
    }
  }

  // The light follows Preferences at once: a choice in Light, the Light
  // action, the power button's hold.
  applyLight("change");

  // Restart once nothing is left to draw: the confirmed dialog's close has
  // gone to the panel (restartDevice waits for that refresh to finish).
  if (app->restartRequested() && !drawn.any && !stepPending) restartDevice();

  // Sleep once nothing is left to draw or refresh. A storage write never
  // spans two polls: the App's saves finish inside the call that makes
  // them, so between polls none is under way.
  // A web fetch holds the radio and the card: sleep waits for it.
  const bool busy = refreshing() || drawn.any || stepPending || queueCount > 0 || webService.busy();
  if (!sleepPending && autoSleep.due(now, app->settings().autoSleepMinutes, busy)) {
    sleepPending = true;
    sleepCause = power::Cause::Auto;
    sleepPress = power::Press::None;
    sleepHeldMs = 0;
  }
  if (sleepPending && !busy && !powerButton.down()) {
    sleepPending = false;
    sleepNow(sleepCause, sleepPress, sleepHeldMs);
  } else if (!sleepPending) {
    // A minute untouched, and not about to sleep (which compacts anyway).
    quietCompaction.idle(now, busy || powerButton.down());
  }

  if (now - lastHeartbeatMs >= kHeartbeatMs) {
    lastHeartbeatMs = now;
    serial_log::print("ui: alive t=%lu presses=%lu refreshes=%lu\n", static_cast<unsigned long>(now),
                      static_cast<unsigned long>(pressSeq), static_cast<unsigned long>(refreshCount));
    // A wake in this pass is later than `now`.
    if (repeatingLastLines && power::elapsedMs(now, lastLinesSince) >= power::kRepeatLastLinesMs)
      repeatingLastLines = false;
    if (repeatingLastLines) logLastLines();
  }
  delay(kPollMs);
}
