// Where the card copy's I/O runs (card_copy.h, CardCopy::work).
//
// On the device, card_worker_esp32.cpp starts a FreeRTOS task of its own
// on core 0, at low priority, so writing and reading card files never
// holds up the main loop's touch, typing or refreshes on core 1;
// pollCardWorker() does nothing there. The simulator links
// sim/card_worker.cpp instead: no task, and pollCardWorker() runs the
// waiting jobs in the main loop, so every run is the same. The model card
// keeps its own clock, so that work takes none of the simulated time.
#pragma once

#include "card_copy.h"

void startCardWorker(store::CardCopy& copy);
void pollCardWorker(store::CardCopy& copy);
