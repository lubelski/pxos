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

#include "../ui/resume.h"

namespace power {

// A press held this long or longer is a long press. The X4 Pro has no
// power-off that the firmware can reach (docs/power.md), so a long press
// sleeps as a short one does; only the log tells them apart.
constexpr uint32_t kLongPressMs = 3000;
// How long the first stage lasts before the device moves to deep sleep.
constexpr uint32_t kLightSleepMs = 60u * 60u * 1000u;

// Why the device went to sleep.
enum class Cause : uint8_t { Button, Auto };
const char* causeName(Cause c);  // "button", "auto"
enum class Stage : uint8_t { Light, Deep };
const char* stageName(Stage s);  // "light", "deep"

// What one poll of the power button finished.
enum class Press : uint8_t { None, Short, Long };
const char* pressName(Press p);  // "none", "short", "long"

// A level must hold this long before the button counts as down or up.
constexpr uint32_t kPowerDebounceMs = 30;

// The power button, from its raw level at each poll. A press counts when
// the button comes up: a sleep must not be armed while the button is
// still down, or its level would wake the chip at once.
class PowerButton {
 public:
  // The press that turned the device on or woke it is not a press: the
  // button is ignored until it is seen up, which may be at once.
  void ignoreUntilUp() { ignoring_ = true; }
  bool ignoring() const { return ignoring_; }
  // `raw` is the button's level now. Returns Short or Long on the poll
  // that sees it come up, and how long it was held.
  Press update(bool raw, uint32_t nowMs, uint32_t& heldMs);
  // Down, after the debounce.
  bool down() const { return down_; }

 private:
  bool raw_ = false;
  uint32_t rawSince_ = 0;
  bool down_ = false;
  bool ignoring_ = false;
  uint32_t since_ = 0;
};

// Auto-sleep: the time since the last touch or button press.
class AutoSleep {
 public:
  // A touch, a button, a wake, or anything that should start the wait again.
  void activity(uint32_t nowMs) { last_ = nowMs; }
  uint32_t idleMs(uint32_t nowMs) const { return nowMs - last_; }
  // True when `minutes` (0 = never) have passed since the last activity
  // and nothing holds sleep off (`held`: a refresh or a storage write
  // under way). Charging holds it off too: the firmware counts it as
  // activity, so unplugging starts the full wait.
  bool due(uint32_t nowMs, int minutes, bool held) const;

 private:
  uint32_t last_ = 0;
};

// The BM8563 clock chip (PCF8563 registers) at I2C 0x51: registers 0x00
// to 0x08. Seconds since 2000-01-01, or false when the chip says its time
// is not good (STOP set, or VL: its supply dropped) or a field is not a
// valid date and time.
constexpr uint8_t kClockChipRegisters = 9;
bool decodeClockChip(const uint8_t regs[kClockChipRegisters], int64_t& seconds);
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

// What the firmware keeps in RTC memory while it sleeps: where the
// organizer was, and the readings it took when it went to sleep.
struct SleepRecord {
  ui::ResumeState app;
  Cause cause = Cause::Button;
  bool chipOk = false;
  int64_t chipSeconds = 0;  // the clock chip at sleep
  uint64_t timerUs = 0;     // the RTC timer at sleep
  int8_t battery = -1;      // percent at sleep, -1 unknown

  bool operator==(const SleepRecord& o) const {
    return app == o.app && cause == o.cause && chipOk == o.chipOk && chipSeconds == o.chipSeconds &&
           timerUs == o.timerUs && battery == o.battery;
  }
};

// Stored form: "X4SL", version 1, the fields, then a CRC-32 of the rest.
constexpr size_t kSleepRecordBytes = 4 + 1 + 5 + 4 + 2 + 8 + 1 + 1 + 8 + 8 + 1 + 4;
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
