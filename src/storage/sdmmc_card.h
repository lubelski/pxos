// The microSD slot as a CardDriver (see card.h). Pure C++ header.
//
// On the device the driver is the X4 Pro's SDMMC slot, in sdmmc_card.cpp.
// The simulator links sim/sdmmc_card.cpp instead, a model of a card chosen
// with its --sd-card option.
#pragma once

#include "card.h"
#include "card_folders.h"

namespace storage {

// The one driver for the slot.
CardDriver& sdmmcCard();
// The same card's folders, to look at (card_folders.h).
CardFolders& sdmmcCardFolders();

// For code that calls FatFs itself (the storage probe, src/storage_probe/):
// the FatFs path of `path` on the mounted card, "<drive>:" + path, under the
// same rule as every write here: inside kCardFolder only. False when no
// card is mounted or the path is outside the folder. Defined only in the
// probe's build (X4_STORAGE_PROBE), so the organizer's code is unchanged.
bool sdmmcFatPath(const char* path, char* out, size_t len);

// Drive (src/drive/usb_drive.h, docs/drive.md), device only, called by the
// Drive image alone: the card as numbered 512-byte sectors, for a computer
// that mounts it over USB. Unlike every other call here, these are not held
// to kCardFolder: the computer reads and writes the card's sectors as it
// would through a card reader, and PxOS itself writes nothing. rawOpen ends any mount, powers the slot and
// initializes the card (kMountAttempts tries), and gives its sector count.
// A read or write takes at most 8 sectors (4 KB). lastError() says why one
// failed. The simulator does not define them.
bool sdmmcRawOpen(uint32_t& sectors);
bool sdmmcRawRead(uint32_t lba, uint8_t* out, uint32_t count);
bool sdmmcRawWrite(uint32_t lba, const uint8_t* in, uint32_t count);

}  // namespace storage
