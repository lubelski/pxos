// X4 Pro refresh and tap probe: how fast a windowed (partial) refresh is, and
// whether taps are lost while the panel refreshes. A measurement firmware, not
// an application. It builds as its own env, x4pro-refresh-probe (see
// docs/refresh-probe.md); the screens and tests are in refresh_probe.cpp.
//
// This file is the device side of rprobe::Device:
//   - Refreshes go through FreeInk's FreeInkDisplay: displayBuffer(),
//     displayWindow(), and displayBufferAsync() with refreshBusy() and
//     waitRefreshComplete().
//   - FreeInk's busy-wait hooks time the panel's BUSY waits. The begin hook
//     fires once a wait has run past 20 ms, the end hook when it finishes.
//   - The busy-wait slice hook, which FreeInk calls on every idle step of a
//     long wait, reads touch during a blocking refresh when the polled
//     lost-taps test asks for it.
//   - An interrupt handler counts edges on the GT911's INT line, so taps made
//     while the firmware is stuck in a refresh still leave a count.
// Touch uses FreeInk's own X4 Pro profile, as the organizer does, and
// probe::panelToPortrait turns it upright.

#include <Arduino.h>
#include <BoardConfig.h>
#include <EInkDisplay.h>
#include <InputManager.h>
#include <XteinkDetect.h>

#include <x4_build_id.h>  // X4_BUILD_ID: generated at build time

#include "probe/geometry.h"
#include "refresh_probe.h"

namespace {

// Pins come from BoardConfig::ACTIVE in begin(); the constructor arguments are
// kept by the SDK only for source compatibility.
EInkDisplay display(-1, -1, -1, -1, -1, -1);
InputManager input;
rprobe::Probe* app = nullptr;

constexpr uint32_t kPollMs = 5;
constexpr uint32_t kHeartbeatMs = 10000;
// EpdBus fires the begin hook on the first idle step after a wait passes
// BUSY_WAIT_HOOK_THRESHOLD_MS (20 ms), so a wait began about 21 ms before it.
constexpr uint32_t kHookLagMs = 21;
// INT edges closer together than this belong to one touch. The GT911 reports
// about every 10 ms while touched (belief, not measured here).
constexpr uint32_t kIntGroupGapUs = 40000;

// --- Touch controller INT line ------------------------------------------------
volatile uint32_t gIntEdges = 0;
volatile uint32_t gIntGroups = 0;
volatile uint32_t gIntLastUs = 0;

void ARDUINO_ISR_ATTR onTouchInt() {
  const uint32_t us = micros();
  // Plain assignments: C++20 deprecates ++ on a volatile.
  if (gIntEdges == 0 || us - gIntLastUs > kIntGroupGapUs) gIntGroups = gIntGroups + 1;
  gIntLastUs = us;
  gIntEdges = gIntEdges + 1;
}

// --- Busy-wait hooks ------------------------------------------------------------
uint32_t hookBeginAt = 0;
uint32_t hookEndAt = 0;
uint32_t hookWaitMs = 0;
uint8_t hookWaits = 0;
uint16_t hookPolls = 0;
bool pollDuringRefresh = false;
uint32_t lastHookPollAt = 0;

void onBusyBegin() {
  hookBeginAt = millis();
  ++hookWaits;
}

void onBusyEnd() {
  hookEndAt = millis();
  hookWaitMs += hookEndAt - hookBeginAt + kHookLagMs;
}

void resetHooks() {
  hookBeginAt = hookEndAt = hookWaitMs = 0;
  hookWaits = 0;
  hookPolls = 0;
}

// Reads touch and the bottom pad once and hands the events to the probe. The
// events are copied first: a touch-down can start a refresh whose own polls
// call input.update() again.
void pollInput() {
  input.update();
  const bool home = input.wasHomeKeyTapped();
  const bool pressed = input.wasTouchPressed();
  const InputManager::TouchPoint p = input.getTouchPoint();
  const bool released = input.wasTouchReleased();
  const unsigned long held = input.lastTouchHeldMs();
  if (home) app->bottomButton();
  if (pressed) app->touchDown(probe::panelToPortrait({p.x, p.y}));
  if (released) app->touchUp(held);
}

// Called by FreeInk on each idle step of a BUSY wait past 20 ms. Returning
// false keeps FreeInk's own 1 ms delay, so the wait itself is unchanged.
bool onBusySlice(int8_t /*busyPin*/, uint8_t /*busyLevel*/) {
  if (!pollDuringRefresh || app == nullptr) return false;
  const uint32_t now = millis();
  if (now - lastHookPollAt < kPollMs) return false;
  lastHookPollAt = now;
  ++hookPolls;
  pollInput();
  return false;
}

class FirmwareDevice : public rprobe::Device {
 public:
  uint32_t now() override { return millis(); }
  void log(const char* line) override { Serial.printf("%s\n", line); }
  uint8_t* frameBuffer() override { return display.getFrameBuffer(); }
  int widthBytes() override { return display.getDisplayWidthBytes(); }

  rprobe::Timing refresh(rprobe::Refresh kind, const rprobe::Rect& window) override {
    resetHooks();
    const uint32_t t0 = millis();
    switch (kind) {
      case rprobe::Refresh::Full:
        display.displayBuffer(EInkDisplay::FULL_REFRESH);
        break;
      case rprobe::Refresh::Fast:
      case rprobe::Refresh::FastAsync:
        display.displayBuffer(EInkDisplay::FAST_REFRESH);
        break;
      case rprobe::Refresh::Window: {
        const rprobe::PanelRect r = rprobe::toPanel(window);
        display.displayWindow(static_cast<uint16_t>(r.x), static_cast<uint16_t>(r.y), static_cast<uint16_t>(r.w),
                              static_cast<uint16_t>(r.h));
        break;
      }
    }
    rprobe::Timing t;
    t.callMs = millis() - t0;
    t.doneMs = hookWaits > 0 ? hookEndAt - t0 : 0;
    t.waitMs = hookWaitMs;
    t.longWaits = hookWaits;
    t.polls = hookPolls;
    return t;
  }

  bool asyncSupported() override { return display.supportsAsyncRefresh(); }
  uint32_t startAsync() override {
    resetHooks();
    const uint32_t t0 = millis();
    display.displayBufferAsync(EInkDisplay::FAST_REFRESH);
    return millis() - t0;
  }
  bool asyncBusy() override { return display.refreshBusy(); }
  uint32_t finishAsync() override {
    const uint32_t t0 = millis();
    display.waitRefreshComplete();
    return millis() - t0;
  }

  void setPollDuringRefresh(bool on) override { pollDuringRefresh = on; }
  uint32_t intEdges() override { return gIntEdges; }
  uint32_t intGroups() override { return gIntGroups; }
};

FirmwareDevice device;
uint32_t lastHeartbeatMs = 0;

}  // namespace

void setup() {
  BoardConfig::holdPowerRails();
  Serial.begin(115200);

  // X4 Pro batches carry SSD1677, UC8179, or UC8279 controllers. Promote
  // ACTIVE.displayController before begin() picks the driver.
  const bool promoted = freeink::applyXteinkDisplayController();
  display.begin();
  display.setBusyWaitHooks(onBusyBegin, onBusyEnd);
  display.setBusyWaitSliceHook(onBusySlice);
  input.begin();

  // FreeInk leaves the GT911 INT pin as a plain input after its reset and
  // address dance (no INT wake in this build), so counting its edges does not
  // change how touch is read.
  const int8_t irq = BoardConfig::ACTIVE.touch.irq;
  if (irq >= 0) attachInterrupt(digitalPinToInterrupt(irq), onTouchInt, CHANGE);

  const char* controller = display.getControllerName();
  Serial.printf(
      "rprobe: boot board=%s controller=%u driver=%s promoted=%d panel=%ux%u async_supported=%d int_pin=%d "
      "poll_ms=%lu build=\"%s\"\n",
      BoardConfig::ACTIVE.name, static_cast<unsigned>(BoardConfig::ACTIVE.displayController),
      controller ? controller : "none", promoted ? 1 : 0, display.getDisplayWidth(), display.getDisplayHeight(),
      display.supportsAsyncRefresh() ? 1 : 0, static_cast<int>(irq), static_cast<unsigned long>(kPollMs), X4_BUILD_ID);

  static rprobe::Probe probeApp(device, X4_BUILD_ID);
  app = &probeApp;
  app->start();
}

void loop() {
  pollInput();
  app->tick(input.isTouchPressed());

  const uint32_t now = millis();
  if (now - lastHeartbeatMs >= kHeartbeatMs) {
    lastHeartbeatMs = now;
    Serial.printf("rprobe: alive t=%lu screen=%s int_edges=%lu int_groups=%lu\n", static_cast<unsigned long>(now),
                  rprobe::screenName(app->screen()), static_cast<unsigned long>(gIntEdges),
                  static_cast<unsigned long>(gIntGroups));
  }
  delay(kPollMs);
}
