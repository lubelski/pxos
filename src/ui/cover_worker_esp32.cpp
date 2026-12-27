// The cover worker's task on the device (cover_worker.h).

#include <Arduino.h>

#include <atomic>

#include "../log/serial_log.h"
#include "cover_worker.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace {

// The book's directory and package are parsed, and the picture decoded (a
// cover, or a picture in a book's text), on this stack; the decoders' state, the picture's bytes and the cover are
// bulk memory (docs/reader.md#covers). The same 16 KB as the UI's task,
// where the covers were made before, and the web fetch's; scripts/
// package.sh holds the chain the image shows to 12 KB of it.
constexpr uint32_t kStackBytes = 16 * 1024;
// The loop's priority (1), on the other core, as the card copy's worker.
constexpr UBaseType_t kPriority = 1;
constexpr BaseType_t kCore = 0;
// How often an idle task looks for the next job, and how many looks with
// none before it ends: about half a second, longer than the App takes to
// hand out the next of a page's covers.
constexpr TickType_t kIdleTicks = pdMS_TO_TICKS(20);
constexpr int kIdleLooks = 25;

// The task, from its making until its last line is out.
std::atomic<bool> running{false};
bool failedSaid = false;

// A tick's wait, so core 0's idle task runs: the task watchdog watches it
// (60 s, docs/power.md "The watchdog", then a reset), and a large
// picture's decoding has no wait of its own. The job does this every
// CoverWork::kYieldEveryMs at most.
void letIdleRun() { vTaskDelay(1); }

// The least of this task's stack ever free, in bytes (ESP-IDF counts a
// stack in bytes), after each job: the App logs it with a picture in a
// book's text (CoverResult::stackFree).
uint32_t stackFreeNow() { return static_cast<uint32_t>(uxTaskGetStackHighWaterMark(nullptr)); }

}  // namespace

// Its name is checked in the built image (scripts/package.sh).
static void coverWorkerTask(void* arg) {
  auto* work = static_cast<ui::CoverWork*>(arg);
  int jobs = 0;
  for (int idle = 0; idle < kIdleLooks;) {
    if (work->work()) {
      ++jobs;
      idle = 0;
    } else {
      ++idle;
      vTaskDelay(kIdleTicks);
    }
  }
  serial_log::print("ui: cover worker end jobs=%d stack_bytes=%lu stack_min_free=%lu\n", jobs,
                    static_cast<unsigned long>(kStackBytes),
                    static_cast<unsigned long>(uxTaskGetStackHighWaterMark(nullptr)));
  // A job handed out after the last look is the next task's: main.cpp
  // starts one on its next pass.
  running = false;
  vTaskDelete(nullptr);
}

void startCoverWorker(ui::CoverWork& work) {
  if (!work.waiting() || running) return;
  running = true;
  work.setYield(letIdleRun);
  work.setStackFree(stackFreeNow);
  if (xTaskCreatePinnedToCore(coverWorkerTask, "cover", kStackBytes, &work, kPriority, nullptr, kCore) == pdPASS) {
    serial_log::print("ui: cover worker start core=%d stack=%lu\n", static_cast<int>(kCore),
                      static_cast<unsigned long>(kStackBytes));
    failedSaid = false;
    return;
  }
  running = false;
  // No memory for its stack: the job waits, and is tried each pass; said once.
  if (!failedSaid) serial_log::print("ui: cover worker start failed stack=%lu\n", static_cast<unsigned long>(kStackBytes));
  failedSaid = true;
}

void pollCoverWorker(ui::CoverWork&) {}
