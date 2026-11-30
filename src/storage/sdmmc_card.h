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

}  // namespace storage
