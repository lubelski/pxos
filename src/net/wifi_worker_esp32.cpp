// Preferences > Wi-Fi's radio task on the device (wifi_worker.h).

#include <Arduino.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "../log/serial_log.h"
#include "wifi_worker.h"

namespace {

// The Wi-Fi driver keeps its own tasks and buffers; this one only waits on
// its calls.
constexpr uint32_t kStackBytes = 6 * 1024;
constexpr UBaseType_t kPriority = 1;
constexpr BaseType_t kCore = 0;
constexpr TickType_t kIdleTicks = pdMS_TO_TICKS(50);

void run(void* arg) {
  auto* wifi = static_cast<net::WifiService*>(arg);
  for (;;) {
    if (!wifi->work()) vTaskDelay(kIdleTicks);
  }
}

}  // namespace

void startWifiWorker(net::WifiService& wifi) {
  const BaseType_t ok = xTaskCreatePinnedToCore(run, "wifi", kStackBytes, &wifi, kPriority, nullptr, kCore);
  serial_log::print("ui: wifi worker started=%d core=%d stack=%lu\n", ok == pdPASS ? 1 : 0, static_cast<int>(kCore),
                    static_cast<unsigned long>(kStackBytes));
}

void pollWifiWorker(net::WifiService&) {}
