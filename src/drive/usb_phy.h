// The USB PHY back on USB Serial/JTAG, first thing at boot (docs/drive.md).
// Device only. Both images call it: the Drive image moves the PHY to USB
// OTG for a session (usb_drive.h), the RTC domain keeps that choice through
// a restart, a watchdog or a panic, and the serial port, flashing and the
// log need Serial/JTAG. This file touches registers only, so PxOS links it
// without anything of TinyUSB.
#pragma once

namespace usb_drive {

// Before Serial.begin(): gives the USB PHY back to USB Serial/JTAG if a
// session left it on OTG. True when it had to.
bool restoreSerialJtag();

}  // namespace usb_drive
