// Whether the card's FAT volume was closed cleanly (docs/drive.md). Pure
// C++, tested on the host (test/host/test_drive.cpp).
//
// FAT16 and FAT32 keep a "volume clean" bit in the second entry of the
// first FAT (FAT[1]: bit 15 on FAT16, bit 27 on FAT32), and a computer that
// mounts the volume for writing clears it, setting it again when it
// unmounts the volume cleanly. Windows also keeps a "dirty" bit in the boot
// sector (byte 0x25 on FAT16, 0x41 on FAT32, bit 0). The Drive image reads
// both before it shares the card and again after, so PxOS can say when a
// share ended with the volume still open (an unplug without an eject).
// FAT12 and exFAT keep no such bit here: NotFat or Unknown.
//
// Reads only: the card is never written by this.
#pragma once

#include <cstdint>
#include <functional>

#include "drive_records.h"

namespace drive {

// Reads 512-byte sector `lba` into `out`. False when the read failed.
using SectorRead = std::function<bool(uint32_t lba, uint8_t* out)>;

// The volume on the card, as the computer would find it: a FAT boot sector
// at sector 0, or the first FAT partition of an MBR. `scratch` is 512 bytes.
FatState fatVolumeState(const SectorRead& read, uint8_t* scratch);

}  // namespace drive
