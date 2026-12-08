// Drive mode, a probe: the microSD card shown to a computer as a USB drive,
// as a Kobo's is, so books can be copied without taking the card out.
// Device only (docs/drive-mode.md).
//
// The ESP32-S3 has one USB PHY and two controllers for it: USB Serial/JTAG,
// which this firmware runs (ARDUINO_USB_MODE=1: the serial log, the serial
// commands, and esptool's flashing), and USB OTG, which mass storage needs
// (TinyUSB's MSC class, compiled into the framework whatever
// ARDUINO_USB_MODE says). Drive mode moves the PHY to OTG at run time, for
// as long as it lasts, and the way back is a restart: the serial port is
// gone from the computer while the drive is shown.
//
// The PHY's choice is two bits in RTC_CNTL_USB_CONF_REG, and the RTC
// domain keeps them through esp_restart(), a watchdog or a panic, which
// reset only the digital core. So drive mode clears them before its own
// restart, and every boot clears them first thing (restoreSerialJtag), in
// case a drive mode ended any other way.
//
// The steps are separate so that a Drive app can draw its own screen
// between them: openCard(), start(), then poll() from its loop until it
// says the session is over, then finish(). The probe's serial command
// (`drive start`, src/main.cpp) runs them in a plain loop.
#pragma once

#include <cstddef>
#include <cstdint>

namespace usb_drive {

// First thing in setup(), before Serial.begin(): gives the USB PHY back to
// USB Serial/JTAG if a drive mode left it on OTG. True when it had to.
bool restoreSerialJtag();

// The last drive mode's summary, kept in RTC memory through its restart
// and later ones, as one "ui: drive last ..." line (no newline) written to
// `out`. False when there is none since the last power-on.
bool lastLine(char* out, size_t len);

// Why a drive mode ended. None while it goes on.
enum class End : uint8_t { None, Eject, Unplugged, NoHost, Idle, Button, Error };
const char* endName(End e);

struct Options {
  // End after this long with no read or write from the computer, once it
  // has set the drive up.
  uint32_t idleMs = 5u * 60u * 1000u;
  // End when no computer has set the drive up after this long.
  uint32_t noHostMs = 60u * 1000u;
};

// Opens the card as raw sectors. The caller has stopped the card copy,
// powered the card down, and holds the card's lock from here on. False,
// with `reason` ("no_card"), when it cannot: the PHY has not moved, the
// serial port is still there, and the caller goes on as before (Use card).
bool openCard(const char*& reason, uint32_t& sectors);

// Moves the USB PHY to OTG and shows the card, `sectors` of 512 bytes, as
// a USB drive. From here the serial log goes nowhere until the restart.
// False when TinyUSB did not start; finish() then restarts all the same.
bool start(const Options& options, uint32_t sectors);

// What the computer is doing, for a screen and for the log after.
struct Progress {
  bool hostSetUp = false;  // the computer configured the device
  bool ejected = false;    // it sent the eject (START STOP UNIT, LoEj)
  uint64_t readBytes = 0;
  uint64_t writtenBytes = 0;
  uint32_t errors = 0;     // failed reads or writes: the first stops all card I/O
};
Progress progress();

// Call often (every 20 ms or so) after start(), from the task that called
// start(): it feeds the task watchdog start() subscribed that task to.
// Returns why the session should end, or End::None. `buttonDown` is the
// power button's level.
End poll(uint32_t nowMs, bool buttonDown);

// Lets the computer see the drive go, powers the card down, records the
// session for lastLine(), gives the PHY back to USB Serial/JTAG and
// restarts. Does not return.
[[noreturn]] void finish(End why);

}  // namespace usb_drive
