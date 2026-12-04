// The card copy's task on the device (card_worker.h).

#include <Arduino.h>

#include "../log/serial_log.h"
#include "card_worker.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

// FatFs and the jobs' strings live on the heap; the stack holds FatFs's
// directory walk and the copy's own frames.
constexpr uint32_t kStackBytes = 12 * 1024;
// Below the Arduino loop's priority (1), on the other core.
constexpr UBaseType_t kPriority = 1;
constexpr BaseType_t kCore = 0;
// How often an idle worker looks for work. A job waits at most this long.
constexpr TickType_t kIdleTicks = pdMS_TO_TICKS(50);

void run(void* arg) {
  auto* copy = static_cast<store::CardCopy*>(arg);
  for (;;) {
    if (!copy->work()) vTaskDelay(kIdleTicks);
  }
}

}  // namespace

void startCardWorker(store::CardCopy& copy) {
  const BaseType_t ok = xTaskCreatePinnedToCore(run, "card_copy", kStackBytes, &copy, kPriority, nullptr, kCore);
  serial_log::print("ui: card worker started=%d core=%d stack=%lu\n", ok == pdPASS ? 1 : 0, static_cast<int>(kCore),
                    static_cast<unsigned long>(kStackBytes));
}

void pollCardWorker(store::CardCopy&) {}
