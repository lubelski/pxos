// The Drive app (docs/drive.md): what PxOS checks before it restarts into
// the Drive image, and the words for why it would not. Pure C++. The
// checks are gathered in src/main.cpp; driveRefusal() decides, and the
// host tests try every case (test/host/test_ui_drive.h).
#pragma once

#include <cstdint>

#include "../drive/drive_records.h"

namespace ui {

// Why Share did not start. None: it may.
enum class DriveRefusal : uint8_t {
  None,
  NoImage,     // app1 holds no Drive image
  OldImage,    // the Drive image speaks another record format
  Battery,     // too low, and not charging
  WifiBusy,    // Preferences > Wi-Fi is scanning or joining
  StorageBusy, // a snapshot, Import or Restore is at work
  NoCard,      // no card answered the check
  BootFailed,  // app1 could not be made the boot partition
};
const char* driveRefusalName(DriveRefusal r);

// What main.cpp found, in the order the checks run: the cheap ones first,
// then the card, which takes a check of its own (cardChecked).
struct DriveChecks {
  bool imageFound = false;   // a Drive image id in app1
  uint32_t imageFormat = 0;  // its record format
  int batteryPercent = -1;   // -1 when not read
  bool charging = false;
  bool wifiBusy = false;
  bool storageBusy = false;
  bool cardChecked = false;  // the card check has run: cardPresent says
  bool cardPresent = false;
};
// The battery at or under this, not charging, refuses: a share can run
// for a long time, and the computer's cable may not charge it.
constexpr int kDriveMinBattery = 10;
// The first refusal, or None. Before the card's check has run
// (cardChecked false) the card is not judged.
DriveRefusal driveRefusal(const DriveChecks& c);

}  // namespace ui
