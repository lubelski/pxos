// mbedTLS's allocator on the device (tls_memory.h, docs/web.md "Memory").
// mbedTLS calls it from whichever task uses it: the web fetch's, Wi-Fi's
// supplicant during a join, the UI's for a sync session. So the counts are
// atomics, and the allocator never blocks beyond the heap's own lock.

#include <mbedtls/platform.h>

#include <atomic>

#include "esp_heap_caps.h"
#include "esp_memory_utils.h"
#include "tls_memory.h"

namespace {

std::atomic<size_t> psramLive{0}, internalLive{0};
std::atomic<size_t> psramPeak{0}, internalPeak{0};
std::atomic<unsigned> misses{0};

void raisePeak(std::atomic<size_t>& peak, size_t now) {
  size_t was = peak.load(std::memory_order_relaxed);
  while (now > was && !peak.compare_exchange_weak(was, now, std::memory_order_relaxed)) {
  }
}

void add(void* p) {
  const size_t got = heap_caps_get_allocated_size(p);
  if (esp_ptr_external_ram(p))
    raisePeak(psramPeak, psramLive.fetch_add(got, std::memory_order_relaxed) + got);
  else
    raisePeak(internalPeak, internalLive.fetch_add(got, std::memory_order_relaxed) + got);
}

// Never below zero: a block from before the allocator was installed (there
// should be none) is freed here too.
void take(std::atomic<size_t>& live, size_t bytes) {
  size_t was = live.load(std::memory_order_relaxed);
  while (!live.compare_exchange_weak(was, was > bytes ? was - bytes : 0, std::memory_order_relaxed)) {
  }
}

void* tlsCalloc(size_t n, size_t size) {
  size_t bytes = 0;
  if (!net::tlsCallocBytes(n, size, bytes)) return nullptr;
  void* p = nullptr;
  const bool psramFirst = net::tlsPsramFirst(bytes);
  if (psramFirst) p = heap_caps_calloc(n, size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!p) {
    p = heap_caps_calloc(n, size, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (p && psramFirst) misses.fetch_add(1, std::memory_order_relaxed);
  }
  if (p) add(p);
  return p;
}

// heap_caps_free() takes a block from either kind of RAM, as ESP-IDF's own
// esp_mbedtls_mem_free() does.
void tlsFree(void* p) {
  if (!p) return;
  const size_t bytes = heap_caps_get_allocated_size(p);
  take(esp_ptr_external_ram(p) ? psramLive : internalLive, bytes);
  heap_caps_free(p);
}

}  // namespace

namespace net {

bool useTlsMemoryInPsram() { return mbedtls_platform_set_calloc_free(tlsCalloc, tlsFree) == 0; }

void markTlsMemory() {
  psramPeak.store(psramLive.load(std::memory_order_relaxed), std::memory_order_relaxed);
  internalPeak.store(internalLive.load(std::memory_order_relaxed), std::memory_order_relaxed);
  misses.store(0, std::memory_order_relaxed);
}

TlsMemoryPeaks tlsMemoryPeaks() {
  TlsMemoryPeaks p;
  p.psram = psramPeak.load(std::memory_order_relaxed);
  p.internal = internalPeak.load(std::memory_order_relaxed);
  p.misses = misses.load(std::memory_order_relaxed);
  return p;
}

}  // namespace net
