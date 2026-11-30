// X4 Pro organizer: the launcher, Preferences and Memos. This file is the
// glue between the device and the organizer shell in src/ui/ (pure C++): it
// reads touch, the bottom button (the capacitive pad below the screen) and
// the two side buttons, queues them, feeds them to ui::App, draws the App
// into a portrait tone buffer, presents that to the panel in the render mode
// chosen in ui/config.h, keeps Preferences in NVS, and keeps memos as files
// in the flash's littlefs partition.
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

#include "probe/geometry.h"
#include "ui/app.h"
#include "ui/config.h"
#include "ui/records.h"

// Refresh in the background: start the panel's waveform and keep reading
// touch while it runs, so taps made during a refresh are queued, not lost.
// Uses FreeInk's displayBufferAsync(), which has not run on this device.
// Off by default until the refresh probe has tried it; the simulator's
// x4sim-async runner builds with it on.
#ifndef X4_UI_ASYNC_REFRESH
#define X4_UI_ASYNC_REFRESH 0
#endif
// How a keypress that changes only the cursor's line is shown: 0, a fast
// refresh of the whole screen (known to work); 1, FreeInk's windowed refresh
// of the line's 480 x 56 band, not yet tried on this device. The simulator's
// x4sim-window runner builds with 1.
#ifndef X4_UI_LINE_REFRESH_WINDOW
#define X4_UI_LINE_REFRESH_WINDOW 0
#endif

namespace {

// Gray4 always refreshes the blocking way: its passes cannot overlap input.
constexpr bool kAsyncRefresh = X4_UI_ASYNC_REFRESH != 0 && ui::kRenderMode == ui::RenderMode::Mono;
constexpr bool kLineRefreshWindow = X4_UI_LINE_REFRESH_WINDOW != 0 && ui::kRenderMode == ui::RenderMode::Mono;

// Pins come from BoardConfig::ACTIVE in begin(); the constructor arguments are
// kept by the SDK only for source compatibility.
EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;
Preferences nvs;

constexpr const char* kNvsNamespace = "organizer";
constexpr const char* kNvsSettingsKey = "settings";
// The OEM table's last data partition (partitions.csv), mounted for files.
constexpr const char* kFsPartition = "littlefs";
constexpr const char* kFsBase = "/littlefs";
constexpr const char* kMemoDir = "/memos";
constexpr uint32_t kPollMs = 5;
constexpr uint32_t kHeartbeatMs = 10000;

uint8_t* tones = nullptr;  // 480 x 800 portrait, one byte per pixel (PSRAM)
uint8_t* grayBase = nullptr;
uint8_t* grayLsb = nullptr;
uint8_t* grayMsb = nullptr;
ui::App* app = nullptr;

// As in the probe: a press counts only if the finger has been up since the
// last refresh ended, so one contact gives at most one action, and a contact
// that began while the panel was refreshing is not taken.
bool armed = false;
uint32_t pressSeq = 0;
uint32_t refreshCount = 0;
uint32_t lastHeartbeatMs = 0;
bool refreshInFlight = false;  // an async refresh started and not yet seen done
uint32_t refreshStartMs = 0;
bool stepPending = false;      // App::afterRefresh() runs once the refresh is done

// Taps and key presses wait here until the panel is free. In the blocking
// mode the queue holds what one poll saw; in the async mode it fills while a
// refresh runs, and every input in it is applied before the next refresh.
struct Input {
  enum Kind : uint8_t { Tap, Bottom, Left, Right } kind;
  int16_t x, y;
};
constexpr int kQueueSize = 64;
Input inputQueue[kQueueSize];
int queueHead = 0, queueCount = 0;

void logLine(const char* line) { Serial.printf("%s\n", line); }

void enqueue(Input in) {
  if (queueCount == kQueueSize) {
    Serial.printf("ui: input dropped reason=queue_full\n");
    return;
  }
  inputQueue[(queueHead + queueCount) % kQueueSize] = in;
  ++queueCount;
}

bool refreshing() { return kAsyncRefresh && display.refreshBusy(); }

// Memos as files under /memos in the littlefs partition, one per record. A
// write goes to "<name>.new" and is renamed over the record, so a failed or
// interrupted write leaves the old record whole.
class LittleFsRecordStore : public ui::RecordStore {
 public:
  bool mounted = false;

  bool list(std::vector<std::string>& names) override {
    names.clear();
    if (!mounted) return false;
    File dir = LittleFS.open(kMemoDir);
    if (!dir || !dir.isDirectory()) return false;
    for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
      if (f.isDirectory()) continue;
      const std::string name = f.name();
      if (name.size() > 4 && name.compare(name.size() - 4, 4, ".new") == 0) continue;
      names.push_back(name);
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
  bool write(const std::string& name, const uint8_t* data, size_t len) override {
    if (!mounted) return false;
    const std::string final = path(name), temp = final + ".new";
    File f = LittleFS.open(temp.c_str(), "w");
    if (!f) return false;
    const size_t n = len ? f.write(data, len) : 0;
    f.close();
    if (n != len) {
      LittleFS.remove(temp.c_str());
      return false;
    }
    if (LittleFS.rename(temp.c_str(), final.c_str())) return true;
    // In case rename will not replace a file: remove it first.
    LittleFS.remove(final.c_str());
    return LittleFS.rename(temp.c_str(), final.c_str());
  }
  bool remove(const std::string& name) override { return mounted && LittleFS.remove(path(name).c_str()); }

 private:
  static std::string path(const std::string& name) { return std::string(kMemoDir) + "/" + name; }
};
LittleFsRecordStore memoStore;

// Mounts the littlefs partition. If it does not mount (nothing valid there),
// formats it, which erases that partition and nothing else, and mounts again.
void mountStorage() {
  bool ok = LittleFS.begin(false, kFsBase, 4, kFsPartition);
  bool formatted = false;
  if (!ok) {
    formatted = LittleFS.format();
    ok = formatted && LittleFS.begin(false, kFsBase, 4, kFsPartition);
  }
  bool dir = ok && LittleFS.exists(kMemoDir);
  if (ok && !dir) dir = LittleFS.mkdir(kMemoDir);
  memoStore.mounted = ok && dir;
  Serial.printf("ui: storage mount=%s formatted=%d memo_dir=%d total=%u used=%u\n", ok ? "ok" : "failed",
                formatted ? 1 : 0, dir ? 1 : 0, ok ? static_cast<unsigned>(LittleFS.totalBytes()) : 0u,
                ok ? static_cast<unsigned>(LittleFS.usedBytes()) : 0u);
}

ui::Settings loadSettings(bool& loaded) {
  ui::Settings s = ui::Settings::defaults();
  loaded = false;
  // The record is the current format's size, or an older, shorter one,
  // which decodes into the current settings (see ui/settings.h).
  uint8_t buf[ui::kSettingsBytes];
  const size_t len = nvs.getBytesLength(kNvsSettingsKey);
  if (len > 0 && len <= sizeof(buf) && nvs.getBytes(kNvsSettingsKey, buf, len) == len) {
    loaded = ui::decodeSettings(buf, len, s);
  }
  return s;
}

void saveSettings(const ui::Settings& s) {
  uint8_t buf[ui::kSettingsBytes];
  ui::encodeSettings(s, buf);
  const size_t n = nvs.putBytes(kNvsSettingsKey, buf, sizeof(buf));
  Serial.printf("ui: settings saved bytes=%u ok=%d\n", static_cast<unsigned>(n), n == sizeof(buf) ? 1 : 0);
}

// The one place a CursorLine refresh goes to the panel when
// kLineRefreshWindow is on: FreeInk's windowed refresh of the band. Portrait
// (x, y) is panel (y, 479 - x), so the full-width band is a strip of the
// panel's native x axis, which the band's 8 px edges keep byte-aligned.
// displayWindow() blocks; there is no async form of it.
void showCursorLine(const ui::Rect& band) {
  display.displayWindow(static_cast<uint16_t>(band.y), 0, static_cast<uint16_t>(band.h), display.getDisplayHeight());
}

// Draws the App and refreshes the panel. Logs how long the refresh call
// blocked: the time until the controller reports done, not until the change
// is visible.
void show(ui::Refresh r) {
  const uint32_t drawStart = millis();
  ui::Surface s(tones, ui::kRenderMode);
  app->draw(s, drawStart);
  const auto mode = r == ui::Refresh::Full ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH;
  const int wb = display.getDisplayWidthBytes();
  if (kAsyncRefresh) display.waitRefreshComplete();  // the framebuffer is ours again
  const uint32_t start = millis();
  if (ui::kRenderMode == ui::RenderMode::Mono) {
    ui::presentMono(s, display.getFrameBuffer(), wb);
    if (r == ui::Refresh::CursorLine && kLineRefreshWindow) {
      showCursorLine(app->cursorLineBand());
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
    ui::presentGray(s, grayBase, grayLsb, grayMsb, wb);
    memcpy(display.getFrameBuffer(), grayBase, static_cast<size_t>(wb) * display.getDisplayHeight());
    if (display.displayGrayscaleBase(freeink::GrayscaleMode::Absolute, mode)) {
      display.copyGrayscaleBuffers(grayLsb, grayMsb);
      display.displayGrayBuffer();
      display.cleanupGrayscaleBuffers(grayBase);
    } else {
      Serial.printf("ui: gray unavailable, showing the 1-bit base\n");
      display.displayBuffer(mode);
    }
  }
  const uint32_t callMs = millis() - start;
  ++refreshCount;
  // Blocking: a contact that began during the refresh is not taken (see
  // docs/simulator.md). Async: touch was read all along, so nothing to drop.
  if (!kAsyncRefresh) armed = false;
  char where[96];
  app->describe(where, sizeof(where));
  Serial.printf("ui: shown %s refresh=%s n=%lu draw_ms=%lu call_ms=%lu\n", where, ui::refreshName(r),
                static_cast<unsigned long>(refreshCount), static_cast<unsigned long>(start - drawStart),
                static_cast<unsigned long>(callMs));
}

// Shows what the inputs asked for, then any second step (an app opening
// after its icon showed inverted), and saves Preferences when they changed.
// In the async mode the second step waits in loop() for the refresh to end.
void handle(ui::Refresh r) {
  if (r != ui::Refresh::None) show(r);
  if (app->takeSettingsChanged()) saveSettings(app->settings());
  if (r == ui::Refresh::None) return;
  if (kAsyncRefresh) {
    stepPending = true;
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
    case Input::Left:
      return app->key(ui::Key::LeftButton, now);
    case Input::Right:
      return app->key(ui::Key::RightButton, now);
  }
  return ui::Refresh::None;
}

// Applies every queued input, then shows them all with one refresh. Stops
// early when an input needs its own refresh first (a launcher icon).
void drainInputs(uint32_t now) {
  ui::Refresh r = ui::Refresh::None;
  int n = 0;
  while (queueCount > 0) {
    const Input in = inputQueue[queueHead];
    queueHead = (queueHead + 1) % kQueueSize;
    --queueCount;
    r = ui::moreRefresh(r, apply(in, now));
    ++n;
    if (app->hasPendingStep()) break;
  }
  if (n > 1) Serial.printf("ui: batch inputs=%d refresh=%s\n", n, ui::refreshName(r));
  if (n > 0) handle(r);
}

uint8_t* allocate(size_t n) {
  auto* p = static_cast<uint8_t*>(ps_malloc(n));
  if (!p) Serial.printf("ui: out of memory bytes=%u\n", static_cast<unsigned>(n));
  return p;
}

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);

  // X4 Pro batches carry SSD1677, UC8179, or UC8279 controllers. Promote
  // ACTIVE.displayController before begin() picks the driver.
  const bool promoted = freeink::applyXteinkDisplayController();
  display.begin();
  input.begin();
  nvs.begin(kNvsNamespace, false);
  mountStorage();

  tones = allocate(static_cast<size_t>(ui::kScreenW) * ui::kScreenH);
  if (ui::kRenderMode == ui::RenderMode::Gray4) {
    const size_t plane = static_cast<size_t>(display.getDisplayWidthBytes()) * display.getDisplayHeight();
    grayBase = allocate(plane);
    grayLsb = allocate(plane);
    grayMsb = allocate(plane);
  }

  bool loaded;
  const ui::Settings settings = loadSettings(loaded);
  static ui::App theApp(settings, millis(), logLine, X4_BUILD_ID, &memoStore);
  app = &theApp;

  Serial.printf("ui: boot board=%s controller=%u promoted=%d panel=%ux%u render=%s settings=%s build=\"%s\"\n",
                BoardConfig::ACTIVE.name, static_cast<unsigned>(BoardConfig::ACTIVE.displayController),
                promoted ? 1 : 0, display.getDisplayWidth(), display.getDisplayHeight(),
                ui::renderModeName(ui::kRenderMode), loaded ? "loaded" : "defaults", X4_BUILD_ID);
  Serial.printf("ui: refresh async=%d driver_async=%d line_window=%d\n", kAsyncRefresh ? 1 : 0,
                display.supportsAsyncRefresh() ? 1 : 0, kLineRefreshWindow ? 1 : 0);
  show(ui::Refresh::Full);
}

void loop() {
  input.update();
  const uint32_t now = millis();

  // FreeInk calls the bottom button the Home key.
  if (input.wasHomeKeyTapped()) {
    Serial.printf("ui: input bottom t=%lu\n", static_cast<unsigned long>(now));
    enqueue({Input::Bottom, 0, 0});
  }
  // The X4 Pro's two side keys: FreeInk maps Left to BTN_UP, Right to BTN_DOWN.
  if (input.wasPressed(InputManager::BTN_UP)) {
    Serial.printf("ui: input left t=%lu\n", static_cast<unsigned long>(now));
    enqueue({Input::Left, 0, 0});
  }
  if (input.wasPressed(InputManager::BTN_DOWN)) {
    Serial.printf("ui: input right t=%lu\n", static_cast<unsigned long>(now));
    enqueue({Input::Right, 0, 0});
  }

  if (input.wasTouchPressed()) {
    ++pressSeq;
    const InputManager::TouchPoint p = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({p.x, p.y});
    if (armed || kAsyncRefresh) {
      Serial.printf("ui: tap seq=%lu x=%d y=%d t=%lu%s\n", static_cast<unsigned long>(pressSeq), at.x, at.y,
                    static_cast<unsigned long>(now), refreshing() ? " during_refresh=1" : "");
      enqueue({Input::Tap, static_cast<int16_t>(at.x), static_cast<int16_t>(at.y)});
    } else {
      Serial.printf("ui: ignored seq=%lu reason=not_released_since_refresh x=%d y=%d t=%lu\n",
                    static_cast<unsigned long>(pressSeq), at.x, at.y, static_cast<unsigned long>(now));
    }
  }
  if (input.wasTouchReleased()) {
    const InputManager::TouchPoint last = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({last.x, last.y});
    Serial.printf("ui: up seq=%lu held_ms=%lu last=%d,%d\n", static_cast<unsigned long>(pressSeq),
                  input.lastTouchHeldMs(), at.x, at.y);
  }
  if (!input.isTouchPressed()) armed = true;

  if (!refreshing()) {
    if (refreshInFlight) {
      refreshInFlight = false;
      Serial.printf("ui: refresh done n=%lu busy_ms=%lu\n", static_cast<unsigned long>(refreshCount),
                    static_cast<unsigned long>(now - refreshStartMs));
    }
    if (stepPending) {
      stepPending = false;
      const ui::Refresh next = app->afterRefresh(now);
      if (next != ui::Refresh::None) {
        show(next);
        stepPending = true;
      }
    } else {
      drainInputs(now);
    }
  }

  if (now - lastHeartbeatMs >= kHeartbeatMs) {
    lastHeartbeatMs = now;
    Serial.printf("ui: alive t=%lu presses=%lu refreshes=%lu\n", static_cast<unsigned long>(now),
                  static_cast<unsigned long>(pressSeq), static_cast<unsigned long>(refreshCount));
  }
  delay(kPollMs);
}
