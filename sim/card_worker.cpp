// The simulator's card copy worker (src/store/card_worker.h): no task. The
// main loop runs every waiting job between frames, on the model card's own
// clock, so the work takes none of the simulated time and every run is the
// same.

#include "../src/store/card_worker.h"

#include <Arduino.h>

void startCardWorker(store::CardCopy&) { Serial.printf("ui: card worker started=1 core=sim stack=0\n"); }

void pollCardWorker(store::CardCopy& copy) {
  while (copy.work()) {
  }
}
