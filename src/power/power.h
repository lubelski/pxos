// The power button, auto-sleep, and what the firmware keeps across a sleep.
// Pure C++: the rules live here, and src/main.cpp applies them with the
// board's own calls (board.h). See docs/power.md.
//
// Sleep has two stages. The first is light sleep: the chip pauses with
// everything in memory, the panel keeps its image, and the touch
// controller's and the card's rails are off. After kLightSleepMs asleep the
// device moves to deep sleep, which keeps only the chip's RTC memory, and
// waking from it is a boot. Only a press of the power button wakes it from
// either stage.
#pragma once

#include <cstddef>
#include <cstdint>

#include "../ui/clock_chip.h"
#include "../ui/resume.h"

namespace power {

// A press held this long is a long press: it turns the frontlight on or
// off, as Palm handhelds' backlight did, the moment the hold reaches it,
// and the release that follows does nothing. A shorter press sleeps. The
// X4 Pro has no power-off that the firmware can reach (docs/power.md).
constexpr uint32_t kLongPressMs = 2000;
// How long the first stage lasts before the device moves to deep sleep.
constexpr uint32_t kLightSleepMs = 60u * 60u * 1000u;

// A running timer wakes the device at its end (docs/timer.md). The wake
// comes from the chip's RTC timer, which runs from its internal RC
// oscillator and drifts; the clock chip is right. So it is armed a little
// early, 1/32 of the time left and at most kTimerWakeEarlyMaxMs, and the
// App, woken with the chip's time, sounds the timer itself when its end
// comes: a little awake beats a little late.
constexpr uint32_t kTimerWakeEarlyMaxMs = 30000;
// The ms to arm the wake with for a timer that ends `leftMs` from now: 0
// (wake at once) for one that is due.
uint64_t timerWakeInMs(int64_t leftMs);
// The first stage, light sleep, ends at the hour (kLightSleepMs) or at the
// timer's wake, whichever comes first.
struct LightSleepPlan {
  uint32_t ms;
  bool forTimer;  // it ends at the timer's wake, not the hour's
};
LightSleepPlan planLightSleep(int64_t timerLeftMs);

// Why the device went to sleep. Battery: the battery read
// kCriticalBatteryPercent or less, not charging (BatteryWatch).
enum class Cause : uint8_t { Button, Auto, Battery };
const char* causeName(Cause c);  // "button", "auto", "battery"
enum class Stage : uint8_t { Light, Deep };
const char* stageName(Stage s);  // "light", "deep"

// What one poll of the power button finished.
enum class Press : uint8_t { None, Short, Long };
const char* pressName(Press p);  // "none", "short", "long"

// A level must hold this long before the button counts as down or up.
constexpr uint32_t kPowerDebounceMs = 30;

// The power button, from its raw level at each poll. A short press counts
// when the button comes up: a sleep must not be armed while the button is
// still down, or its level would wake the chip at once. A long press counts
// while it is still held, once kLongPressMs have passed, and its release
// is not a press.
class PowerButton {
 public:
  // The press that turned the device on or woke it is not a press: the
  // button is ignored until it is seen up, which may be at once.
  void ignoreUntilUp() { ignoring_ = true; }
  bool ignoring() const { return ignoring_; }
  // `raw` is the button's level now. Returns Short on the poll that sees
  // it come up before kLongPressMs, Long on the poll that sees it held
  // that long, and with either how long it was held.
  Press update(bool raw, uint32_t nowMs, uint32_t& heldMs);
  // Down, after the debounce.
  bool down() const { return down_; }

 private:
  bool raw_ = false;
  uint32_t rawSince_ = 0;
  bool down_ = false;
  bool ignoring_ = false;
  bool longDone_ = false;  // this press was taken as long
  uint32_t since_ = 0;
};

// The ms from `sinceMs` to `nowMs`, both from millis(), across its 32-bit
// wrap; 0 when `sinceMs` is the later. That happens in the main loop: it
// reads the time once, at the start of a pass, and what runs during the
// pass may take a fresh millis(). Unsigned, the difference would read as
// 49.7 days. Good for waits up to half the wrap, 24.8 days.
constexpr uint32_t elapsedMs(uint32_t nowMs, uint32_t sinceMs) {
  const int32_t ms = static_cast<int32_t>(nowMs - sinceMs);
  return ms > 0 ? static_cast<uint32_t>(ms) : 0;
}

// Auto-sleep: the time since the last touch or button press.
class AutoSleep {
 public:
  // A touch, a button, a wake, or anything that should start the wait again.
  void activity(uint32_t nowMs) { last_ = nowMs; }
  uint32_t idleMs(uint32_t nowMs) const { return elapsedMs(nowMs, last_); }
  // True when `minutes` (0 = never) have passed since the last activity
  // and nothing holds sleep off (`held`: a refresh or a storage write
  // under way). Charging holds it off too: the firmware counts it as
  // activity, so unplugging starts the full wait.
  bool due(uint32_t nowMs, int minutes, bool held) const;

 private:
  uint32_t last_ = 0;
};

// Developer mode's hold on auto-sleep (docs/developer-mode.md): while
// developer mode is on and a computer is on the USB cable, auto-sleep is
// held off entirely, so a script driving the device over the cable never
// finds it asleep. On battery, developer mode's commands only count as
// activity, as a touch does. update() is called on every pass of the loop
// and says when the hold starts or ends, and why: "boot" (the first call),
// "switch" (developer mode turned on or off, which wins when both change
// at once), "usb" (the computer came) or "battery" (it went).
class DevSleepHold {
 public:
  enum class Change : uint8_t { None, On, Off };
  Change update(bool developerMode, bool usbHost, const char*& why);
  bool held() const { return held_; }

 private:
  bool started_ = false;
  bool held_ = false;
  bool mode_ = false;
};

// The BM8563 clock chip (PCF8563 registers) at I2C 0x51: registers 0x00
// to 0x08. Seconds since 2000-01-01, or false when the chip says its time
// is not good (STOP set, or VL: its supply dropped) or a field is not a
// valid date and time.
constexpr uint8_t kClockChipRegisters = 9;
bool decodeClockChip(const uint8_t regs[kClockChipRegisters], int64_t& seconds);
// The same, telling a time the chip does not vouch for (STOP or VL set)
// or that is not a date (NotSet) from a good one. Never NoAnswer.
ui::ChipTime decodeClockChipTime(const uint8_t regs[kClockChipRegisters], int64_t& seconds);
// The seven time registers from 0x02 for `seconds` (2000 to 2099): BCD,
// VL clear (writing the seconds is what clears it), the weekday 0 for
// Sunday, the century bit clear. Control/status 1 (0x00) is not among
// them: its STOP bit is cleared on its own when it is set (board.cpp).
constexpr uint8_t kClockChipTimeRegisters = 7;
void encodeClockChip(int64_t seconds, uint8_t out[kClockChipTimeRegisters]);
// "2026-11-29T09:41:00", or "none" when !valid.
void formatClockChip(bool valid, int64_t seconds, char* out, size_t len);

// How long the device slept, in ms. The clock chip is the better source
// (a crystal); the chip's RTC timer runs from its internal oscillator,
// which drifts. The chip's difference is taken when both readings are good
// and it is not past twice the timer's, plus two minutes; otherwise the
// timer's. The chip counts whole seconds, so its difference is off by
// less than a second either way, and those errors do not add up from one
// sleep to the next.
struct Slept {
  int64_t ms;
  const char* source;  // "chip" or "timer"
};
Slept sleptFor(bool chipAtSleepOk, int64_t chipAtSleep, bool chipNowOk, int64_t chipNow, uint64_t timerAtSleepUs,
               uint64_t timerNowUs);

// --- The battery ---------------------------------------------------------
//
// The CW2017 fuel gauge at I2C 0x63, on the touch controller's bus. The
// firmware only reads it, never writes it. The registers read, as
// FreeInk's BatteryMonitor reads them (upstream, not vendored here; see
// docs/power.md):
//   0x00 VERSION: 0x0D or 0x0F while its calculation runs (0xA0 starting)
//   0x02, 0x03 VCELL: 14 bits, big-endian, 312.5 uV a count
//   0x04 SOC: the state of charge, whole percent
//   0x08 MODE: 0x00 running, 0xF0 asleep or reset, 0x30 restarting
//   0x0B CONFIG: bit 7 set once a battery profile has been loaded
// The gauge's SOC follows the cell only with a battery profile (BATINFO,
// 80 bytes at 0x10 to 0x5F) loaded into it. Without one it reads 0. This
// firmware has none to load: the only one known for this cell is the stock
// firmware's own table (docs/power.md), which this project does not use.
// So the SOC is taken only when the gauge says it holds a profile and is
// running; otherwise the level comes from the cell's voltage.
struct GaugeRegisters {
  uint8_t version = 0;
  uint8_t vcellHigh = 0, vcellLow = 0;
  uint8_t soc = 0;
  uint8_t mode = 0;
  uint8_t config = 0;
};
// The cell's voltage, in mV (VCELL x 5 / 16, rounded).
int gaugeMillivolts(const GaugeRegisters& g);
// The gauge holds a profile and is running: its SOC can be taken.
bool gaugeHasProfile(const GaugeRegisters& g);
// A charge from the cell's voltage, on a simple resting Li-ion curve
// (3.30 V empty, 4.20 V full), 0 to 100. -1 outside 2.5 to 4.5 V, which
// is no cell. Under load the voltage sags a little and the level reads
// low; while charging it reads high.
int percentFromMillivolts(int mv);

enum class BatterySource : uint8_t { None, Gauge, Voltage };
const char* batterySourceName(BatterySource s);  // "none", "gauge", "voltage"
struct Battery {
  int percent = -1;  // 0 to 100, -1 when not known
  BatterySource source = BatterySource::None;
  int millivolts = -1;
  int voltagePercent = -1;  // the curve's level, logged beside the gauge's
};
// What a reading is worth: the gauge's SOC when it holds a profile, else
// the voltage curve's level, else unknown (`answered` false: no reply).
Battery judgeBattery(bool answered, const GaugeRegisters& g);

// How often the battery is read while awake, and how soon a reading at
// kCriticalBatteryPercent or less is read again to confirm it.
constexpr uint32_t kBatteryReadMs = 60000;
constexpr uint32_t kBatteryConfirmMs = 5000;
constexpr int kLowBatteryPercent = 10;
constexpr int kLowBatteryRearmPercent = 15;
constexpr int kCriticalBatteryPercent = 3;

// Low battery, from one reading at a time:
//   - Low: once per discharge, the first reading at kLowBatteryPercent or
//     less while not charging. Charging, or a reading at
//     kLowBatteryRearmPercent or more, starts a new discharge.
//   - Critical: two readings in a row at kCriticalBatteryPercent or less,
//     not charging. The firmware then saves and sleeps deep.
// An unknown level (-1) is neither.
class BatteryWatch {
 public:
  enum class Event : uint8_t { None, Low, Critical };
  Event update(int percent, bool charging);
  // When to read next: kBatteryConfirmMs while a critical reading waits
  // for its second, else kBatteryReadMs.
  uint32_t nextReadMs() const { return criticalReads_ == 1 ? kBatteryConfirmMs : kBatteryReadMs; }
  // The low alert has been shown in this discharge (kept across a deep
  // sleep in the sleep record).
  bool lowShown() const { return lowShown_; }
  void setLowShown(bool shown) { lowShown_ = shown; }

 private:
  bool lowShown_ = false;
  int criticalReads_ = 0;
};
const char* batteryEventName(BatteryWatch::Event e);  // "none", "low", "critical"

// --- The frontlight (docs/light.md) ---------------------------------------
//
// Two LED strings behind the panel, cool and warm, each on its own PWM
// channel (FreeInk's X4 Pro profile: GPIO8 cool, GPIO9 warm, 25 kHz,
// 10 bits, active-high). Brightness is the two channels' total; warmth is
// how that total is shared, so the light stays about as bright as it
// warms. The five brightness steps are spaced evenly in perceived light:
// duty grows as the square of the step, 4%, 16%, 36%, 64% and 100% of
// full. Warmth gives the warm string 0%, 25%, 50%, 75% or 100% of it.
struct LightDuty {
  uint32_t cool = 0, warm = 0;
  uint32_t full = 0;  // the duty of a channel fully on: 2^bits - 1
};
// Off, or a step out of range, is both channels at 0.
LightDuty lightDuty(bool on, int brightness, int warmth, int resolutionBits);
// The total duty in permille of one channel fully on, for the log.
uint32_t lightPermille(const LightDuty& d);

// What the firmware keeps in RTC memory while it sleeps: where the
// organizer was, and the readings it took when it went to sleep.
struct SleepRecord {
  ui::ResumeState app;
  Cause cause = Cause::Button;
  bool chipOk = false;
  int64_t chipSeconds = 0;  // the clock chip at sleep
  uint64_t timerUs = 0;     // the RTC timer at sleep
  int8_t battery = -1;      // percent at sleep, -1 unknown
  bool lowBatteryShown = false;  // BatteryWatch::lowShown()

  bool operator==(const SleepRecord& o) const {
    return app == o.app && cause == o.cause && chipOk == o.chipOk && chipSeconds == o.chipSeconds &&
           timerUs == o.timerUs && battery == o.battery && lowBatteryShown == o.lowBatteryShown;
  }
};

// Stored form: "X4SL", version 2, the fields, then a CRC-32 of the rest.
// The Preferences panel may be any there is (ui::kResumePrefsPanels); its
// byte's top bit says Preferences showed its index, which a record from
// before the index never sets.
// Version 2 adds the low-battery byte before the CRC. A version 1 record
// is not read: RTC memory holds one only across a deep sleep, and a new
// firmware is flashed with a reset.
constexpr size_t kSleepRecordBytes = 4 + 1 + 5 + 4 + 2 + 8 + 1 + 1 + 8 + 8 + 1 + 1 + 4;
void encodeSleepRecord(const SleepRecord& r, uint8_t out[kSleepRecordBytes]);
// False, leaving `out` unchanged, when the bytes are short, damaged, or
// hold a value out of range.
bool decodeSleepRecord(const uint8_t* in, size_t len, SleepRecord& out);

// The fields of the last `ui: sleep` and `ui: wake` lines, everything after
// "ui: sleep " and "ui: wake ". Sleep turns the chip's USB off, so the
// sleep line can be lost on its way out and the wake line printed before a
// host has the port open again. The firmware keeps them in RTC memory
// (board::lastLines()) and prints them again as `ui: last_sleep` and
// `ui: last_wake`, with each `ui: alive` line for kRepeatLastLinesMs after
// a boot or a wake (docs/power.md).
//
// Plain data with no constructor: RTC memory is not set up by the program
// on a deep-sleep wake, and zeros, as a power-on leaves it, are two empty
// lines.
constexpr size_t kLastLineBytes = 320;
constexpr uint32_t kRepeatLastLinesMs = 5u * 60u * 1000u;
struct LastLines {
  char sleep[kLastLineBytes];  // "" when there is none
  char wake[kLastLineBytes];   // "" when there is none, or not yet after the last sleep

  // A sleep starts: its line, and no wake yet.
  void slept(const char* fields);
  // The wake's line, once its screen is shown.
  void woke(const char* fields);
};

}  // namespace power
