// A web fetch's task on the device (web_worker.h): made for one fetch, on
// core 0 beside the Wi-Fi driver's own tasks, and ended with it, so its
// stack is internal RAM only while a fetch runs. Around the fetch the heap
// keeps its lowest free internal RAM for the fetch alone, logged at the end
// with the task's deepest stack, so the device's run says how much a TLS
// fetch takes; and mbedTLS's own most, in PSRAM and in internal RAM
// (tls_memory.h).

#include <Arduino.h>

#include <atomic>

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "../log/serial_log.h"
#include "tls_memory.h"
#include "web_worker.h"

namespace {

// mbedTLS's handshake runs on this stack (its record buffers are on the
// heap). ESP-IDF's HTTPS examples give their task 8 KB. scripts/package.sh
// holds the chains the image shows to 12 KB of the 16, as for the loop
// task, until the device's stack_min_free says how much is used.
constexpr uint32_t kStackBytes = 16 * 1024;
constexpr UBaseType_t kPriority = 1;
constexpr BaseType_t kCore = 0;

// The last fetch's task, from its making until its heap line is out: the
// service is idle a moment before then, and a second task would share the
// heap's low-water mark.
std::atomic<bool> running{false};

}  // namespace

// Its name is checked in the built image (scripts/package.sh).
static void webFetchTask(void* arg) {
  auto* web = static_cast<net::WebService*>(arg);
  const uint32_t startFree = ESP.getFreeHeap();
  heap_caps_monitor_local_minimum_free_size_start();
  net::markTlsMemory();
  web->work();
  const uint32_t low = ESP.getMinFreeHeap();
  heap_caps_monitor_local_minimum_free_size_stop();
  const net::TlsMemoryPeaks tls = net::tlsMemoryPeaks();
  serial_log::print(
      "ui: web heap start_free=%lu low_free=%lu most_used=%lu stack_bytes=%lu stack_min_free=%lu tls_psram_most=%lu "
      "tls_internal_most=%lu tls_psram_misses=%u\n",
      static_cast<unsigned long>(startFree), static_cast<unsigned long>(low),
      static_cast<unsigned long>(startFree > low ? startFree - low : 0), static_cast<unsigned long>(kStackBytes),
      static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)), static_cast<unsigned long>(tls.psram),
      static_cast<unsigned long>(tls.internal), tls.misses);
  running = false;
  vTaskDelete(nullptr);
}

bool startWebWorker(net::WebService& web) {
  // The last task has only its line left to print.
  for (int i = 0; running && i < 50; ++i) delay(2);
  if (running) return false;
  running = true;
  if (xTaskCreatePinnedToCore(webFetchTask, "web", kStackBytes, &web, kPriority, nullptr, kCore) == pdPASS) return true;
  running = false;
  return false;
}

void pollWebWorker(net::WebService&) {}
