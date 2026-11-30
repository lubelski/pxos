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

namespace power::board {

// Why the chip last reset: "poweron", "deepsleep", "sw", "usb", "panic",
// "wdt", "brownout" or "other".
const char* resetReason();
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
// The battery gauge's state of charge, 0 to 100, or -1 when it does not
// answer or reads out of range.
int batteryPercent();
// The clock chip's time, in seconds since 2000-01-01. False when it does
// not answer or says its time is not good (power.h, decodeClockChip).
bool readClockChip(int64_t& seconds);
// The chip's RTC timer, in microseconds. It runs through light and deep
// sleep, and starts again only on a power-on.
uint64_t timerUs();

// The sleep record, in RTC memory: kept through deep sleep, lost on a
// power-on or a reset other than a deep-sleep wake (believed; see
// docs/power.md).
void saveRecord(const uint8_t* bytes, size_t len);
bool loadRecord(uint8_t* bytes, size_t len);
void clearRecord();

// Turns the touch controller's rail and the card's rail off and holds
// them off. The touch controller comes back with InputManager::begin(),
// the card with its next check.
void railsOff();

enum class Wake : uint8_t { Button, Timer, Other };
const char* wakeName(Wake w);  // "button", "timer", "other"
// Light sleep until the power button is pressed or `ms` pass. The button
// must be up when this is called.
Wake lightSleep(uint32_t ms);
// Deep sleep until the power button is pressed. The rails stay as
// railsOff() left them. Never returns: the wake is a boot.
[[noreturn]] void deepSleep();

}  // namespace power::board
