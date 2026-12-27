// The board's side of sleep on the X4 Pro (board.h). Every pin comes from
// FreeInk's XTEINK_X4_PRO profile through BoardConfig::ACTIVE:
//   - the power button: input.power, GPIO3, active-low (pressed reads LOW);
//   - the touch controller's rail: touch.powerEnable, GPIO2, active-low;
//   - the card's rail: sd.powerEnable, GPIO5, active-low;
//   - the master peripheral rail: power.latch0, GPIO1, held HIGH;
//   - the charger's STAT line: batteryChargeStatus, GPIO21, HIGH while
//     charging (batteryChargeStatusActiveHigh);
//   - the clock chip (sensors.rtcAddr, 0x51) and the gauge
//     (batteryGauge.gaugeAddr, 0x63) on the touch controller's I2C bus;
//   - the frontlight: frontlight.gpio, GPIO8, the cool string, and
//     frontlight.gpioWarm, GPIO9, the warm one, LED PWM at 25 kHz and 10
//     bits, active-high.
// docs/power.md gives the lines of BoardConfig.h these come from.

#include "board.h"

#include <Arduino.h>
#include <BoardConfig.h>
#include <Wire.h>

#include <algorithm>
#include <cctype>
#include <cstring>

#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_app_desc.h"
#include "esp_core_dump.h"
#include "esp_rtc_time.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wvolatile"
#include "hal/usb_serial_jtag_ll.h"
#pragma GCC diagnostic pop

#include "crash_report.h"
#include "power.h"

namespace power::board {

namespace {

// RTC_DATA_ATTR memory is kept through deep sleep and set again from the
// image on every other boot, so a record found here is from the last sleep.
RTC_DATA_ATTR uint8_t retained[kSleepRecordBytes];
RTC_DATA_ATTR uint8_t retainedLen;
// The last sleep and wake lines: zeros, two empty lines, on any boot but a
// deep-sleep wake.
RTC_DATA_ATTR LastLines retainedLines;

void startWire() {
  // InputManager starts Wire on these pins for the touch controller; a
  // second begin() on a started bus does nothing.
  const BoardConfig::SensorsConfig& s = BoardConfig::ACTIVE.sensors;
  Wire.begin(s.i2cSda, s.i2cScl, s.i2cHz);
  Wire.setTimeOut(10);
}

bool readRegisters(uint8_t addr, uint8_t reg, uint8_t* out, size_t n) {
  if (addr == 0) return false;
  startWire();
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  const size_t got = Wire.requestFrom(addr, static_cast<uint8_t>(n), static_cast<uint8_t>(true));
  if (got != n) {
    while (Wire.available()) Wire.read();
    return false;
  }
  for (size_t i = 0; i < n; ++i) out[i] = static_cast<uint8_t>(Wire.read());
  return true;
}

bool writeRegisters(uint8_t addr, uint8_t reg, const uint8_t* bytes, size_t n) {
  if (addr == 0) return false;
  startWire();
  Wire.beginTransmission(addr);
  Wire.write(reg);
  for (size_t i = 0; i < n; ++i) Wire.write(bytes[i]);
  return Wire.endTransmission(true) == 0;
}

// The frontlight's channels are attached to the LED PWM (ledcAttach).
bool lightAttached = false;

// Drives a rail's enable to its off level and holds it there through
// sleep. Both rails here are active-low, so off is HIGH.
void holdOff(int8_t pin, bool activeHigh) {
  if (pin < 0) return;
  const auto g = static_cast<gpio_num_t>(pin);
  gpio_hold_dis(g);
  pinMode(pin, OUTPUT);
  digitalWrite(pin, activeHigh ? LOW : HIGH);
  gpio_hold_en(g);
}

}  // namespace

const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:
      return "poweron";
    case ESP_RST_DEEPSLEEP:
      return "deepsleep";
    case ESP_RST_SW:
      return "sw";
    case ESP_RST_USB:
      return "usb";
    case ESP_RST_PANIC:
      return "panic";
    case ESP_RST_TASK_WDT:
      return "task_wdt";
    case ESP_RST_INT_WDT:
      return "int_wdt";
    case ESP_RST_WDT:
      return "wdt";
    case ESP_RST_BROWNOUT:
      return "brownout";
    default:
      return "other";
  }
}

bool wokeFromDeepSleep() { return esp_reset_reason() == ESP_RST_DEEPSLEEP; }

namespace {
bool loopWatched = false;  // watchLoop() put the loop under the watchdog
int loopWatchPauses = 0;
}  // namespace

bool watchLoop(uint32_t timeoutMs) {
  esp_task_wdt_config_t config = {};
  config.timeout_ms = timeoutMs;
  // The idle tasks the framework's sdkconfig has it watch (core 0's), as
  // before: only the timeout is ours.
#if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU0
  config.idle_core_mask |= 1u << 0;
#endif
#if CONFIG_ESP_TASK_WDT_CHECK_IDLE_TASK_CPU1
  config.idle_core_mask |= 1u << 1;
#endif
  config.trigger_panic = true;
  esp_err_t err = esp_task_wdt_reconfigure(&config);
  if (err == ESP_ERR_INVALID_STATE) err = esp_task_wdt_init(&config);  // not started at boot
  if (err != ESP_OK) return false;
  enableLoopWDT();  // Arduino's: subscribes the loop task, and feeds it before each loop()
  loopWatched = esp_task_wdt_status(nullptr) == ESP_OK;
  return loopWatched;
}

void pauseLoopWatch() {
  if (loopWatched && loopWatchPauses++ == 0) disableLoopWDT();
}

void resumeLoopWatch() {
  if (!loopWatched || loopWatchPauses == 0 || --loopWatchPauses > 0) return;
  enableLoopWDT();
  feedLoopWDT();
}

bool readCrash(Crash& out) {
  out = Crash();
  if (esp_core_dump_image_check() != ESP_OK) return false;
  // About 250 bytes: off the stack.
  auto* s = static_cast<esp_core_dump_summary_t*>(calloc(1, sizeof(esp_core_dump_summary_t)));
  if (!s) return false;
  const bool ok = esp_core_dump_get_summary(s) == ESP_OK;
  if (ok) {
    std::memcpy(out.task, s->exc_task, std::min(sizeof(out.task) - 1, sizeof(s->exc_task)));
    out.pc = s->exc_pc;
    out.cause = s->ex_info.exc_cause;
    out.vaddr = s->ex_info.exc_vaddr;
    out.depth = static_cast<int>(std::min<uint32_t>(s->exc_bt_info.depth, Crash::kMaxBacktrace));
    for (int i = 0; i < out.depth; ++i) out.backtrace[i] = s->exc_bt_info.bt[i];
    out.corrupted = s->exc_bt_info.corrupted;
    // The image's ELF SHA-256 as the dump gives it, a few hex digits, beside
    // the running image's to the same length.
    size_t n = 0;
    for (; n < sizeof(s->app_elf_sha256) && n + 1 < sizeof(out.elf) && std::isxdigit(s->app_elf_sha256[n]); ++n)
      out.elf[n] = static_cast<char>(s->app_elf_sha256[n]);
    out.elf[n] = '\0';
    char mine[sizeof(out.elf)] = "";
    esp_app_get_elf_sha256(mine, n + 1);
    out.sameBuild = n > 0 && std::strncmp(mine, out.elf, n) == 0;
    if (esp_core_dump_get_panic_reason(out.reason, sizeof(out.reason)) != ESP_OK) out.reason[0] = '\0';
  }
  free(s);
  return ok;
}

bool eraseCrash() { return esp_core_dump_image_erase() == ESP_OK; }

void releaseSleepPins() {
  const int8_t pin = BoardConfig::ACTIVE.input.power;
  if (pin < 0) return;
  rtc_gpio_hold_dis(static_cast<gpio_num_t>(pin));
  rtc_gpio_deinit(static_cast<gpio_num_t>(pin));
}

bool powerButtonDown() {
  const BoardConfig::InputPins& in = BoardConfig::ACTIVE.input;
  if (in.power < 0) return false;
  return digitalRead(in.power) == (in.powerActiveHigh ? HIGH : LOW);
}

bool usbHost() { return HWCDC::isPlugged(); }

bool charging() {
  const int8_t pin = BoardConfig::ACTIVE.batteryChargeStatus;
  if (pin < 0) return false;
  static bool configured = false;
  if (!configured) {
    // The stock firmware reads it with no pull (the profile's comment).
    pinMode(pin, BoardConfig::ACTIVE.batteryChargeStatusActiveHigh ? INPUT : INPUT_PULLUP);
    configured = true;
  }
  return digitalRead(pin) == (BoardConfig::ACTIVE.batteryChargeStatusActiveHigh ? HIGH : LOW);
}

bool readGauge(GaugeRegisters& out) {
  // One register at a time, as FreeInk's BatteryMonitor reads the CW2017:
  // whether it moves on to the next register within one read is not known.
  const uint8_t addr = BoardConfig::ACTIVE.batteryGauge.gaugeAddr;
  GaugeRegisters g;
  if (!readRegisters(addr, 0x00, &g.version, 1) || !readRegisters(addr, 0x02, &g.vcellHigh, 1) ||
      !readRegisters(addr, 0x03, &g.vcellLow, 1) || !readRegisters(addr, 0x04, &g.soc, 1) ||
      !readRegisters(addr, 0x08, &g.mode, 1) || !readRegisters(addr, 0x0B, &g.config, 1))
    return false;
  out = g;
  return true;
}

bool readGaugeProfileSummary(uint32_t& crc, int& nonZero) {
  const uint8_t addr = BoardConfig::ACTIVE.batteryGauge.gaugeAddr;
  uint32_t c = 0xFFFFFFFFu;
  int n = 0;
  for (uint8_t reg = 0x10; reg < 0x60; ++reg) {
    uint8_t b = 0;
    if (!readRegisters(addr, reg, &b, 1)) return false;
    if (b != 0) ++n;
    c ^= b;
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  crc = c ^ 0xFFFFFFFFu;
  nonZero = n;
  return true;
}

bool readClockChip(int64_t& seconds) { return clockChipTime(seconds) == ui::ChipTime::Good; }

ui::ChipTime clockChipTime(int64_t& seconds) {
  uint8_t regs[kClockChipRegisters];
  if (!readRegisters(BoardConfig::ACTIVE.sensors.rtcAddr, 0x00, regs, sizeof(regs))) return ui::ChipTime::NoAnswer;
  return decodeClockChipTime(regs, seconds);
}

bool setClockChip(int64_t seconds) {
  const uint8_t addr = BoardConfig::ACTIVE.sensors.rtcAddr;
  // STOP (bit 5 of control/status 1) holds the clock still: cleared, and
  // only it, when set. The other bits are written back as they were.
  uint8_t control = 0;
  if (!readRegisters(addr, 0x00, &control, 1)) return false;
  if (control & 0x20) {
    const uint8_t cleared = static_cast<uint8_t>(control & ~0x20);
    if (!writeRegisters(addr, 0x00, &cleared, 1)) return false;
  }
  uint8_t regs[kClockChipTimeRegisters];
  encodeClockChip(seconds, regs);
  return writeRegisters(addr, 0x02, regs, sizeof(regs));
}

uint64_t timerUs() { return esp_rtc_get_time_us(); }

void saveRecord(const uint8_t* bytes, size_t len) {
  if (len > sizeof(retained)) len = 0;
  memcpy(retained, bytes, len);
  retainedLen = static_cast<uint8_t>(len);
}

bool loadRecord(uint8_t* bytes, size_t len) {
  if (retainedLen != len || len > sizeof(retained)) return false;
  memcpy(bytes, retained, len);
  return true;
}

void clearRecord() {
  memset(retained, 0, sizeof(retained));
  retainedLen = 0;
}

LastLines& lastLines() { return retainedLines; }

namespace {
// The core's own transmit timeout (HWCDC.cpp, tx_timeout_ms).
constexpr uint32_t kCoreTxTimeoutMs = 100;
bool logBlocking = false;
}  // namespace

size_t serialWrite(const char* text, size_t len) {
  return Serial.write(reinterpret_cast<const uint8_t*>(text), len);
}

uint32_t microsNow() { return static_cast<uint32_t>(micros()); }

void setSerialBlocking(bool blocking) {
  logBlocking = blocking;
  Serial.setTxTimeoutMs(blocking ? kCoreTxTimeoutMs : 0);
}

bool serialBlocking() { return logBlocking; }

namespace {
// Raw bytes, not a serial_log::Carried, so no constructor runs over them at
// boot. RTC_NOINIT_ATTR memory is not set by any boot, and is lost only
// when the RTC domain loses power.
RTC_NOINIT_ATTR alignas(8) uint8_t logRecordBytes[sizeof(serial_log::Carried)];
}  // namespace

serial_log::Carried& logRecord() { return *reinterpret_cast<serial_log::Carried*>(logRecordBytes); }

bool poweredOn() { return esp_reset_reason() == ESP_RST_POWERON; }

void flushLog() {
  // Serial is the USB Serial/JTAG port (ARDUINO_USB_MODE=1). Its flush()
  // waits until its ring buffer is empty, which leaves the last packet in
  // the USB FIFO, and on a port that does not count as connected it throws
  // the ring buffer away instead. The port can stop counting as connected
  // for a moment while plugged in (the core's comments say its SOF check
  // flaps), and asking kicks it back, so wait a little for that.
  if (!HWCDC::isPlugged()) return;
  const uint32_t start = millis();
  while (!Serial) {
    if (millis() - start >= kLogDrainMs) return;
    delay(1);
  }
  Serial.setTxTimeoutMs(kLogDrainMs);
  Serial.flush();
  Serial.setTxTimeoutMs(logBlocking ? kCoreTxTimeoutMs : 0);
  // The FIFO's "free" bit is 0 from the packet's WR_DONE until the host has
  // read it (the ESP32-S3's register description).
  while (!usb_serial_jtag_ll_txfifo_writable() && millis() - start < kLogDrainMs) delay(1);
}

void railsOff() {
  const BoardConfig::TouchConfig& t = BoardConfig::ACTIVE.touch;
  // The touch controller's reset and interrupt lines stop being driven
  // before its rail goes off, so they do not feed it through its pins.
  if (t.reset >= 0) pinMode(t.reset, INPUT);
  if (t.irq >= 0) pinMode(t.irq, INPUT);
  holdOff(t.powerEnable, t.powerEnableActiveHigh);
  holdOff(BoardConfig::ACTIVE.sd.powerEnable, BoardConfig::ACTIVE.sd.powerActiveHigh);
}

int frontlightBits() {
  const BoardConfig::FrontlightConfig& fl = BoardConfig::ACTIVE.frontlight;
  return fl.gpio < 0 ? 0 : fl.pwmResolutionBits;
}

bool setFrontlight(uint32_t coolDuty, uint32_t warmDuty) {
  const BoardConfig::FrontlightConfig& fl = BoardConfig::ACTIVE.frontlight;
  if (fl.gpio < 0) return false;
  const uint32_t full = (1u << fl.pwmResolutionBits) - 1u;
  const int8_t pins[2] = {fl.gpio, fl.gpioWarm};
  const uint32_t duty[2] = {coolDuty, warmDuty};
  if (!lightAttached) {
    for (const int8_t pin : pins) {
      if (pin < 0) continue;
      // A hold left by the last sleep keeps the pad from following the PWM.
      gpio_hold_dis(static_cast<gpio_num_t>(pin));
      if (!ledcAttach(pin, fl.pwmFrequency, fl.pwmResolutionBits)) return false;
    }
    lightAttached = true;
  }
  for (int i = 0; i < 2; ++i) {
    if (pins[i] < 0) continue;
    const uint32_t d = duty[i] > full ? full : duty[i];
    ledcWrite(pins[i], fl.activeHigh ? d : full - d);
  }
  return true;
}

void frontlightOff(bool holdForSleep) {
  const BoardConfig::FrontlightConfig& fl = BoardConfig::ACTIVE.frontlight;
  for (const int8_t pin : {fl.gpio, fl.gpioWarm}) {
    if (pin < 0) continue;
    const auto g = static_cast<gpio_num_t>(pin);
    // The PWM let go first, or its output keeps the pad.
    if (lightAttached) ledcDetach(pin);
    gpio_hold_dis(g);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, fl.activeHigh ? LOW : HIGH);
    if (holdForSleep) gpio_hold_en(g);
  }
  lightAttached = false;
}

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
  const auto button = static_cast<gpio_num_t>(BoardConfig::ACTIVE.input.power);
  const bool activeHigh = BoardConfig::ACTIVE.input.powerActiveHigh;
  // The master rail stays on through sleep. holdPowerRails() releases the
  // hold at the next boot.
  if (BoardConfig::ACTIVE.power.latch0 >= 0) gpio_hold_en(static_cast<gpio_num_t>(BoardConfig::ACTIVE.power.latch0));
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  // A level, not an edge: the edge detector is not clocked in light sleep.
  gpio_wakeup_enable(button, activeHigh ? GPIO_INTR_HIGH_LEVEL : GPIO_INTR_LOW_LEVEL);
  esp_sleep_enable_gpio_wakeup();
  const uint64_t start = esp_rtc_get_time_us();
  const uint64_t span = static_cast<uint64_t>(ms) * 1000u;
  Wake wake = Wake::Timer;
  for (;;) {
    const uint64_t gone = esp_rtc_get_time_us() - start;
    if (gone >= span) break;
    esp_sleep_enable_timer_wakeup(span - gone);
    esp_light_sleep_start();
    const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    if (cause == ESP_SLEEP_WAKEUP_GPIO) {
      wake = Wake::Button;
      break;
    }
    if (cause == ESP_SLEEP_WAKEUP_TIMER) break;
    // Anything else: back to sleep for the time that is left.
  }
  gpio_wakeup_disable(button);
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  if (BoardConfig::ACTIVE.power.latch0 >= 0) gpio_hold_dis(static_cast<gpio_num_t>(BoardConfig::ACTIVE.power.latch0));
  return wake;
}

bool wokeByTimer() { return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER; }

void deepSleep(uint64_t timerWakeMs) {
  const auto button = static_cast<gpio_num_t>(BoardConfig::ACTIVE.input.power);
  const bool activeHigh = BoardConfig::ACTIVE.input.powerActiveHigh;
  esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
  // The button's pull, kept by the RTC domain while the chip sleeps.
  rtc_gpio_init(button);
  rtc_gpio_set_direction(button, RTC_GPIO_MODE_INPUT_ONLY);
  if (activeHigh) {
    rtc_gpio_pullup_dis(button);
    rtc_gpio_pulldown_en(button);
  } else {
    rtc_gpio_pulldown_dis(button);
    rtc_gpio_pullup_en(button);
  }
  esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
  esp_sleep_enable_ext1_wakeup_io(1ULL << button, activeHigh ? ESP_EXT1_WAKEUP_ANY_HIGH : ESP_EXT1_WAKEUP_ANY_LOW);
  // A running timer's end, beside the button (docs/timer.md).
  if (timerWakeMs > 0) esp_sleep_enable_timer_wakeup(timerWakeMs * 1000u);
  if (BoardConfig::ACTIVE.power.latch0 >= 0) gpio_hold_en(static_cast<gpio_num_t>(BoardConfig::ACTIVE.power.latch0));
  esp_deep_sleep_start();
}

}  // namespace power::board
