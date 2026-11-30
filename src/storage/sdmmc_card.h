// The microSD slot as a CardDriver (see card.h). Pure C++ header.
//
// On the device the driver is the X4 Pro's SDMMC slot, in sdmmc_card.cpp.
// The simulator links sim/sdmmc_card.cpp instead, a model of a card chosen
// with its --sd-card option.
#pragma once

#include "card.h"

namespace storage {

// The one driver for the slot.
CardDriver& sdmmcCard();

// For code that calls FatFs itself (the storage probe, src/storage_probe/):
// the FatFs path of `path` on the mounted card, "<drive>:" + path, under the
// same rule as every write here: inside kCardFolder only. False when no
// card is mounted or the path is outside the folder. Defined only in the
// probe's build (X4_STORAGE_PROBE), so the organizer's code is unchanged.
bool sdmmcFatPath(const char* path, char* out, size_t len);

}  // namespace storage
