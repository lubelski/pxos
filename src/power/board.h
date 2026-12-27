// The board's side of sleep: the calls src/main.cpp makes to read the
// power button, the charger, the battery gauge and the clock chip, to keep
// the sleep record in RTC memory, and to sleep. Pure C++ header.
//
// On the device these are ESP-IDF and Arduino calls, in board.cpp, with
// the pins from FreeInk's X4 Pro profile (docs/power.md says which line of
// BoardConfig.h each comes from). The simulator links sim/power_board.cpp
// instead, a model whose light sleep runs the virtual clock until the
// script presses the power button.
#pragma once

#include <cstddef>
#include <cstdint>

#include "../log/serial_log.h"
#include "../ui/clock_chip.h"

namespace power {
struct LastLines;
struct GaugeRegisters;
struct Crash;
}

namespace power::board {

// Why the chip last reset: "poweron", "deepsleep", "sw", "usb", "panic",
// "task_wdt" (the task watchdog: the loop stopped coming round, or the
// idle task on core 0 was starved), "int_wdt" (the interrupt watchdog),
// "wdt" (another watchdog), "brownout" or "other".
const char* resetReason();

// The loop's watchdog (docs/power.md, "The watchdog"). watchLoop() sets
// ESP-IDF's task watchdog to `timeoutMs`, for the idle task it watches
// already as well, and puts Arduino's loop task under it: Arduino feeds it
// before each loop(), and a loop() that does not come round in time makes
// the chip panic, write a core dump and restart, resetReason() "task_wdt".
// Call it from the loop task, once. False when the watchdog would not take
// it. pauseLoopWatch() takes the loop off it, around a stretch that may
// rightly run longer (a sync session, a light sleep), and resumeLoopWatch()
// puts it back, fed; the pauses nest. The simulator has no watchdog.
bool watchLoop(uint32_t timeoutMs);
void pauseLoopWatch();
void resumeLoopWatch();

// The core dump in flash (power/crash_report.h): its summary, when one is
// there and whole; and erasing it. Neither reads the dump's memory. The
// simulator has none.
bool readCrash(Crash& out);
bool eraseCrash();
// True when this boot is a wake from deep sleep.
bool wokeFromDeepSleep();
// After a deep-sleep wake: gives the power button's pin back to the GPIO
// matrix, from the RTC domain deepSleep() put it in. Call before
// InputManager::begin().
void releaseSleepPins();

// The power button's level: true while it is held down.
bool powerButtonDown();
// The charger's STAT line says it is charging.
bool charging();
// A computer is on the USB cable: the port sees its start-of-frame packets
// (the core's HWCDC::isPlugged()). A charger with no computer does not
// count. Developer mode holds auto-sleep off while it is true
// (power::DevSleepHold).
bool usbHost();
// The battery gauge's registers (power.h, GaugeRegisters), read only.
// False when it does not answer. power::judgeBattery() says what they are
// worth.
bool readGauge(GaugeRegisters& out);
// The battery profile the gauge holds (80 bytes at 0x10), summed up for
// the log, never printed or kept: its CRC-32 and how many of its bytes are
// not zero. False when it does not answer.
bool readGaugeProfileSummary(uint32_t& crc, int& nonZero);
// The clock chip's time, in seconds since 2000-01-01. False when it does
// not answer or says its time is not good (power.h, decodeClockChip).
bool readClockChip(int64_t& seconds);
// The same, telling a chip that does not answer from one whose time is
// not good.
ui::ChipTime clockChipTime(int64_t& seconds);
// Sets the clock chip (power.h, encodeClockChip), clearing STOP first if
// it is set. Only Set Time, Set Date and the first-start prompt call it,
// through the App. False when a write did not go through.
bool setClockChip(int64_t seconds);
// The chip's RTC timer, in microseconds. It runs through light and deep
// sleep, and starts again only on a power-on.
uint64_t timerUs();

// The sleep record, in RTC memory: kept through deep sleep, lost on a
// power-on or a reset other than a deep-sleep wake (believed; see
// docs/power.md).
void saveRecord(const uint8_t* bytes, size_t len);
bool loadRecord(uint8_t* bytes, size_t len);
void clearRecord();

// The last sleep and wake lines (power.h), in RTC memory beside the
// record: kept through light and deep sleep, empty after a power-on or a
// reset other than a deep-sleep wake (believed, as for the record).
// Unlike the record, a wake does not clear them.
LastLines& lastLines();

// The serial log's sink and clock (src/log/serial_log.h). serialWrite()
// hands bytes to the USB port and returns how many it took. Unless the
// log is set to blocking it never waits: on the cable with nothing on the
// computer reading, a write that finds the core's 256-byte transmit
// buffer full returns short at once (docs/serial-log.md). microsNow() is
// the chip's microsecond clock.
size_t serialWrite(const char* text, size_t len);
uint32_t microsNow();
// Blocking is the core's own behaviour, its transmit timeout at 100 ms,
// kept as a choice so the stall can be measured before and after on one
// build (the `log blocking` serial command). Not blocking (the default
// and what each boot starts with) sets that timeout to 0. Call after
// Serial.begin().
void setSerialBlocking(bool blocking);
bool serialBlocking();
// The serial log's record (serial_log::Carried): in RTC memory the boot
// leaves alone, so it outlives a reset, such as the one opening the USB
// port can cause, and deep sleep. Garbage after a power-on, which
// serial_log::resumeCarried() finds and starts afresh. The simulator's is
// plain memory, fresh each run.
serial_log::Carried& logRecord();
// True when this boot is a power-on, which ends the log's record.
bool poweredOn();

// Sends what is logged so far to the host before the USB goes down, as
// far as it can, in about kLogDrainMs (Serial.flush() adds up to 100 ms
// of its own when the host stops reading): waits for the port to count as
// connected (Serial.flush() on a port that does not throws the pending
// text away, so it is not called then), flushes, and waits for the host
// to read the last packet out of the USB FIFO, which Serial.flush() does
// not wait for. Sleep turns the USB off at once. Returns at once with no
// USB host. It is the one place the log waits on purpose: the transmit
// timeout is kLogDrainMs for its flush and goes back to the log's setting
// after, since the core's flush counts its wait in that timeout and, at 0,
// would throw the pending text away at once.
constexpr uint32_t kLogDrainMs = 100;
void flushLog();

// The frontlight (docs/light.md), from FreeInk's X4 Pro profile
// (BoardConfig::ACTIVE.frontlight): the PWM's resolution in bits (10), or
// 0 on a board without one.
int frontlightBits();
// Drives the two channels at these duties (power::lightDuty), attaching
// them to the chip's LED PWM first if they are not. False when there is
// no frontlight or a channel would not attach.
bool setFrontlight(uint32_t coolDuty, uint32_t warmDuty);
// Both channels off: the pins taken back from the PWM and driven to the
// LEDs' off level. `holdForSleep`: and held there through light and deep
// sleep, so they cannot float on. setFrontlight() releases the hold.
void frontlightOff(bool holdForSleep);

// Turns the touch controller's rail and the card's rail off and holds
// them off. The touch controller comes back with InputManager::begin(),
// the card with its next check.
void railsOff();

enum class Wake : uint8_t { Button, Timer, Other };
const char* wakeName(Wake w);  // "button", "timer", "other"
// Light sleep until the power button is pressed or `ms` pass. The button
// must be up when this is called.
Wake lightSleep(uint32_t ms);
// Deep sleep until the power button is pressed, or `timerWakeMs` pass
// when it is not 0 (a running timer's end, docs/timer.md). The rails stay
// as railsOff() left them. Never returns: the wake is a boot.
[[noreturn]] void deepSleep(uint64_t timerWakeMs = 0);
// After a deep sleep: true when the timer woke it, not the button.
bool wokeByTimer();

}  // namespace power::board
