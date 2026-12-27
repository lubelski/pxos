// Where mbedTLS's memory comes from on the device (docs/web.md, "Memory").
// ESP-IDF's mbedTLS takes every block from internal RAM
// (CONFIG_MBEDTLS_INTERNAL_MEM_ALLOC). PxOS gives it an allocator of its
// own at boot (mbedtls_platform_set_calloc_free) that puts a block of
// kTlsPsramFromBytes or more in PSRAM when it can, and internal RAM
// otherwise. The large blocks, the record buffers (about 16.7 KB each way)
// and the certificates' copies, are most of the bytes, and nothing reads
// them by DMA without ESP-IDF's own handling: the AES and SHA drivers
// check every buffer they are given and copy or flush it as the hardware
// needs. The small blocks (contexts, big numbers' limbs, the parsed names)
// stay in faster internal RAM.
//
// The decision is pure, for the host tests; tls_memory_esp32.cpp is the
// device's allocator and its counts.
#pragma once

#include <cstddef>

namespace net {

// The smallest block offered to PSRAM first. Above every context and every
// big number a handshake makes (an RSA-4096 number is 512 bytes, AES-GCM's
// context under 500), below the record buffers and a certificate's copy.
constexpr size_t kTlsPsramFromBytes = 1024;

// n * size, false when it overflows (calloc's own check, done first so the
// size can be looked at).
inline bool tlsCallocBytes(size_t n, size_t size, size_t& bytes) {
  if (size != 0 && n > static_cast<size_t>(-1) / size) return false;
  bytes = n * size;
  return true;
}

inline bool tlsPsramFirst(size_t bytes) { return bytes >= kTlsPsramFromBytes; }

// mbedTLS's live bytes at their most since markTlsMemory(), in each kind
// of RAM (as the heap counts a block, its rounding included), and how many
// blocks PSRAM could not give that internal RAM then did.
struct TlsMemoryPeaks {
  size_t psram = 0;
  size_t internal = 0;
  unsigned misses = 0;
};

// The device only (tls_memory_esp32.cpp). useTlsMemoryInPsram() installs
// the allocator: once, at boot, before anything uses mbedTLS. It returns
// false when mbedTLS would not take it. markTlsMemory() starts a fetch's
// peaks at what is live now; tlsMemoryPeaks() reads them.
bool useTlsMemoryInPsram();
void markTlsMemory();
TlsMemoryPeaks tlsMemoryPeaks();

}  // namespace net
