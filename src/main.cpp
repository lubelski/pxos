// X4 Pro organizer, v0.2: the launcher and Preferences. This file is the glue
// between the device and the organizer shell in src/ui/ (pure C++): it reads
// touch, the bottom button (the capacitive pad below the screen) and the two
// side buttons, feeds them to ui::App, draws the App into a portrait tone
// buffer, presents that to the panel in the render mode chosen in
// ui/config.h, and keeps Preferences in NVS.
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
#include <Preferences.h>
#include <XteinkDetect.h>

#include <x4_build_id.h>  // X4_BUILD_ID: generated at build time, "sim" in the simulator

#include "probe/geometry.h"
#include "ui/app.h"
#include "ui/config.h"

namespace {

// Pins come from BoardConfig::ACTIVE in begin(); the constructor arguments are
// kept by the SDK only for source compatibility.
EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;
Preferences nvs;

constexpr const char* kNvsNamespace = "organizer";
constexpr const char* kNvsSettingsKey = "settings";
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

void logLine(const char* line) { Serial.printf("%s\n", line); }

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

// Draws the App and refreshes the panel. Logs how long the refresh call
// blocked: the time until the controller reports done, not until the change
// is visible.
void show(ui::Refresh r) {
  const uint32_t drawStart = millis();
  ui::Surface s(tones, ui::kRenderMode);
  app->draw(s, drawStart);
  const auto mode = r == ui::Refresh::Full ? EInkDisplay::FULL_REFRESH : EInkDisplay::FAST_REFRESH;
  const int wb = display.getDisplayWidthBytes();
  const uint32_t start = millis();
  if (ui::kRenderMode == ui::RenderMode::Mono) {
    ui::presentMono(s, display.getFrameBuffer(), wb);
    display.displayBuffer(mode);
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
  armed = false;
  char where[96];
  app->describe(where, sizeof(where));
  Serial.printf("ui: shown %s refresh=%s n=%lu draw_ms=%lu call_ms=%lu\n", where, ui::refreshName(r),
                static_cast<unsigned long>(refreshCount), static_cast<unsigned long>(start - drawStart),
                static_cast<unsigned long>(callMs));
}

// Shows what an input asked for, then any second step (an app opening after
// its icon showed inverted), and saves Preferences when they changed.
void handle(ui::Refresh r) {
  if (r != ui::Refresh::None) show(r);
  if (app->takeSettingsChanged()) saveSettings(app->settings());
  if (r == ui::Refresh::None) return;
  for (ui::Refresh next; (next = app->afterRefresh(millis())) != ui::Refresh::None;) show(next);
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

  tones = allocate(static_cast<size_t>(ui::kScreenW) * ui::kScreenH);
  if (ui::kRenderMode == ui::RenderMode::Gray4) {
    const size_t plane = static_cast<size_t>(display.getDisplayWidthBytes()) * display.getDisplayHeight();
    grayBase = allocate(plane);
    grayLsb = allocate(plane);
    grayMsb = allocate(plane);
  }

  bool loaded;
  const ui::Settings settings = loadSettings(loaded);
  static ui::App theApp(settings, millis(), logLine, X4_BUILD_ID);
  app = &theApp;

  Serial.printf("ui: boot board=%s controller=%u promoted=%d panel=%ux%u render=%s settings=%s build=\"%s\"\n",
                BoardConfig::ACTIVE.name, static_cast<unsigned>(BoardConfig::ACTIVE.displayController),
                promoted ? 1 : 0, display.getDisplayWidth(), display.getDisplayHeight(),
                ui::renderModeName(ui::kRenderMode), loaded ? "loaded" : "defaults", X4_BUILD_ID);
  show(ui::Refresh::Full);
}

void loop() {
  input.update();
  const uint32_t now = millis();

  // FreeInk calls the bottom button the Home key.
  if (input.wasHomeKeyTapped()) {
    Serial.printf("ui: input bottom t=%lu\n", static_cast<unsigned long>(now));
    handle(app->key(ui::Key::BottomButton, now));
  }
  // The X4 Pro's two side keys: FreeInk maps Left to BTN_UP, Right to BTN_DOWN.
  if (input.wasPressed(InputManager::BTN_UP)) {
    Serial.printf("ui: input left t=%lu\n", static_cast<unsigned long>(now));
    handle(app->key(ui::Key::LeftButton, now));
  }
  if (input.wasPressed(InputManager::BTN_DOWN)) {
    Serial.printf("ui: input right t=%lu\n", static_cast<unsigned long>(now));
    handle(app->key(ui::Key::RightButton, now));
  }

  if (input.wasTouchPressed()) {
    ++pressSeq;
    const InputManager::TouchPoint p = input.getTouchPoint();
    const probe::Point at = probe::panelToPortrait({p.x, p.y});
    if (armed) {
      Serial.printf("ui: tap seq=%lu x=%d y=%d t=%lu\n", static_cast<unsigned long>(pressSeq), at.x, at.y,
                    static_cast<unsigned long>(now));
      handle(app->tap(at.x, at.y, now));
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

  if (now - lastHeartbeatMs >= kHeartbeatMs) {
    lastHeartbeatMs = now;
    Serial.printf("ui: alive t=%lu presses=%lu refreshes=%lu\n", static_cast<unsigned long>(now),
                  static_cast<unsigned long>(pressSeq), static_cast<unsigned long>(refreshCount));
  }
  delay(kPollMs);
}
