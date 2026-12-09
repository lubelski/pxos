// The microSD card shown to a computer as a USB drive (docs/drive.md).
// Device only, and only in the Drive image (env x4pro-drive): PxOS's own
// image never links this file, so it carries none of TinyUSB's buffers.
//
// The ESP32-S3 has one USB PHY and two controllers for it: USB Serial/JTAG
// (the serial log, the serial commands, and esptool's flashing), which both
// images start on, and USB OTG, which mass storage needs (TinyUSB's MSC
// class, compiled into the framework whatever ARDUINO_USB_MODE says). The
// Drive image moves the PHY to OTG for the session, and the way back is a
// restart: the serial port is gone from the computer while the drive is
// shown.
//
// The PHY's choice is two bits in RTC_CNTL_USB_CONF_REG, and the RTC
// domain keeps them through esp_restart(), a watchdog or a panic, which
// reset only the digital core. So the session clears them before its own
// restart, and both images clear them first thing at boot
// (restoreSerialJtag), in case a session ended any other way.
//
// The steps are separate so that the Drive image can draw its screen
// between them: openCard(), start(), poll() from its loop until it says
// the session is over, stop(), then handBackAndRestart().
#pragma once

#include <cstddef>
#include <cstdint>

#include "drive_session.h"
#include "usb_phy.h"  // restoreSerialJtag()

namespace usb_drive {

// Opens the card as raw sectors: the power cycle and init PxOS's card
// check uses, four tries, no FatFs mount. False when no card answers.
bool openCard(uint32_t& sectors);
// Reads one 512-byte sector of the open card, outside a session or after
// stop(): for the volume's clean mark (fat_volume.h).
bool readSector(uint32_t lba, uint8_t* out);
// The card driver's last esp_err_t.
int32_t cardError();

// Moves the USB PHY to OTG and shows the card, `sectors` of 512 bytes, as
// a USB drive. From here the serial log goes nowhere until the restart.
// False when TinyUSB did not start.
bool start(const drive::SessionTiming& timing, uint32_t sectors);

// What the computer has done so far, for the screen and the result.
struct Progress {
  uint64_t readBytes = 0;
  uint64_t writtenBytes = 0;
  uint32_t readMs = 0;  // time inside card reads
  uint32_t writeMs = 0;
  uint32_t errors = 0;  // failed reads or writes: the first stops all card I/O
  int32_t lastError = 0;
  uint32_t ejects = 0;  // START STOP UNIT with LoEj
};
Progress progress();

// Call often (every 20 ms or so) after start(), from the task that called
// start(): it feeds the task watchdog start() subscribed that task to.
// Returns why the session should end, or End::None.
drive::End poll(uint32_t nowMs, bool buttonDown);
const drive::Session& session();

// Ends the session's card I/O: a new read or write is refused, the one in
// progress (at most 4 KB) finishes on the card, the medium is marked not
// present and the computer sees the drive go (a USB soft disconnect). The
// card stays powered, for readSector().
void stop();

// Powers the card off, gives the PHY back to USB Serial/JTAG and restarts.
// Does not return.
[[noreturn]] void handBackAndRestart();

}  // namespace usb_drive
