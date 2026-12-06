// Where the record store keeps what grows with the number of records: each
// record's title, fields and body, the collections' tables, and the card
// copy's file bytes. Pure C++, header only.
//
// Why: on the device, malloc puts every block of 4 KB or less in internal
// RAM (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL) and only larger ones in PSRAM.
// A record's text is a few hundred bytes, so with plain std::string every
// record sat in internal RAM while PSRAM sat free: the bench at 500 records
// took free internal RAM down to 2,432 bytes with about 7 MB of PSRAM free
// (docs/storage.md, "Memory").
//
// So the store's strings and containers use BulkAllocator, which asks the
// function set with setBulkMemory() for its blocks. The device sets one that
// asks for PSRAM (src/main.cpp); the host tests and the simulator leave the
// default, std::malloc and std::free. Either way the types are the same, so
// the store stays plain C++.
//
// Set it once, at the start, before any collection is loaded: a block must
// go back to the function that matches the one that gave it. (On the
// device both are the heap's own, and free() takes any block, so a late
// change would do no harm there.)
#pragma once

#include <cstddef>
#include <cstdlib>
#include <functional>
#include <limits>
#include <map>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace store {

using BulkAllocFn = void* (*)(size_t bytes);
using BulkFreeFn = void (*)(void* block);

namespace detail {
inline BulkAllocFn bulkAlloc = nullptr;
inline BulkFreeFn bulkFree = nullptr;
}  // namespace detail

// Null for either: std::malloc, std::free.
inline void setBulkMemory(BulkAllocFn alloc, BulkFreeFn release) {
  detail::bulkAlloc = alloc;
  detail::bulkFree = release;
}

inline void* bulkAlloc(size_t bytes) {
  if (bytes == 0) bytes = 1;
  return detail::bulkAlloc ? detail::bulkAlloc(bytes) : std::malloc(bytes);
}
// What happens when a BulkAllocator gets no block: the containers built on
// it cannot take a null one back, and nothing in the store catches an
// exception. With exceptions on (the host tests, the simulator) it throws
// std::bad_alloc, as the standard allocator does. The firmware builds with
// -fno-exceptions: there it calls the function set with
// setBulkExhausted(), which logs, and then aborts, so the reset reason and
// the log line say why. Code that can live without the block asks
// bulkAlloc() itself and checks for null (book/inflate.cpp does).
using BulkExhaustedFn = void (*)(size_t bytes);
namespace detail {
inline BulkExhaustedFn bulkExhausted = nullptr;
}  // namespace detail
inline void setBulkExhausted(BulkExhaustedFn fn) { detail::bulkExhausted = fn; }

// `bytes` is what was asked for, or SIZE_MAX for a count too large to
// size at all.
[[noreturn]] inline void bulkOutOfMemory(size_t bytes) {
#if defined(__cpp_exceptions)
  if (bytes == std::numeric_limits<size_t>::max()) throw std::bad_array_new_length();
  throw std::bad_alloc();
#else
  if (detail::bulkExhausted) detail::bulkExhausted(bytes);
  std::abort();
#endif
}

inline void bulkFree(void* block) {
  if (detail::bulkFree) {
    detail::bulkFree(block);
  } else {
    std::free(block);
  }
}

template <class T>
struct BulkAllocator {
  using value_type = T;
  BulkAllocator() noexcept = default;
  template <class U>
  BulkAllocator(const BulkAllocator<U>&) noexcept {}
  T* allocate(size_t n) {
    if (n > std::numeric_limits<size_t>::max() / sizeof(T)) bulkOutOfMemory(std::numeric_limits<size_t>::max());
    void* p = bulkAlloc(n * sizeof(T));
    if (!p) bulkOutOfMemory(n * sizeof(T));
    return static_cast<T*>(p);
  }
  void deallocate(T* p, size_t) noexcept { bulkFree(p); }
  template <class U>
  bool operator==(const BulkAllocator<U>&) const noexcept {
    return true;
  }
  template <class U>
  bool operator!=(const BulkAllocator<U>&) const noexcept {
    return false;
  }
};

// Text the store keeps. It converts to std::string_view, and a std::string
// takes it by assignment (s = text) or construction (std::string(text)).
using Text = std::basic_string<char, std::char_traits<char>, BulkAllocator<char>>;
template <class T>
using List = std::vector<T, BulkAllocator<T>>;
template <class K, class V>
using Map = std::map<K, V, std::less<K>, BulkAllocator<std::pair<const K, V>>>;

}  // namespace store
