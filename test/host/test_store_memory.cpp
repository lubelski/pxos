// Where the record store's memory goes, on the host, by the device's rule.
//
// On the device, malloc puts a block of 4,096 bytes or less in internal RAM
// and a larger one in PSRAM (CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL); only when
// internal RAM is used up does a small block fall back to PSRAM. Every
// record's text is far smaller than that, so whatever the store keeps per
// record lands in internal RAM unless it asks for PSRAM itself.
//
// This program counts every operator new by that rule ("internal" for 4 KB
// or less, "psram" for more), and the store's own blocks (store/memory.h)
// as PSRAM, the way the device's seam places them. It runs the bench at 100
// and 500 records, and loads a collection of 500 memos as a boot does, and
// reports the most internal RAM in use at each step. It fails when the
// store's per-record memory goes back to the default heap: the bench at 500
// must stay under kInternalBudget of small blocks.
//
// The model flash and the model card keep their files in memory; on the
// device those are flash and the card, so what they store is counted apart
// and not reported. What the store reads back from them is counted, since
// on the device a read lands in RAM too.
//
// The numbers are the host's, a 64-bit build: pointers and std::string are
// larger here than on the ESP32-S3, so the device's are smaller. What
// matters is which side of the line each block falls on, which is the same.
//
// Built without the address sanitizer, since it replaces operator new.
// Run by scripts/host_test.sh.

#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

#include "../../src/storage/card.h"
#include "../../src/store/bench.h"
#include "../../src/store/card_copy.h"
#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/store/memory.h"
#include "fake_card.h"

namespace {

constexpr size_t kAlwaysInternal = 4096;  // the device's sdkconfig
constexpr size_t kHeader = 16;            // each block's size, kept in front of it

struct Pool {
  size_t live = 0, peak = 0;
  void add(size_t n) {
    live += n;
    if (live > peak) peak = live;
  }
  void sub(size_t n) { live -= n; }
};
Pool internal, psram, model;
// Above 0 while the model flash or the model card stores a file.
int storing = 0;

void* take(size_t n, Pool& pool) {
  auto* p = static_cast<unsigned char*>(std::malloc(n + kHeader));
  if (!p) return nullptr;
  const size_t kind = &pool == &internal ? 0 : &pool == &psram ? 1 : 2;
  *reinterpret_cast<size_t*>(p) = n | kind << 62;
  pool.add(n);
  return p + kHeader;
}
void give(void* q) {
  if (!q) return;
  auto* p = static_cast<unsigned char*>(q) - kHeader;
  const size_t tag = *reinterpret_cast<size_t*>(p);
  const size_t n = tag & ~(size_t(3) << 62);
  const size_t kind = tag >> 62;
  (kind == 0 ? internal : kind == 1 ? psram : model).sub(n);
  std::free(p);
}
void* byRule(size_t n) {
  if (storing > 0) return take(n, model);
  return take(n, n <= kAlwaysInternal ? internal : psram);
}

// The store's blocks (store/memory.h): in PSRAM whatever their size, as
// the device's seam places them, or by size, as plain std::string did
// before the seam.
bool seam = false;
void* storeAlloc(size_t n) { return seam ? take(n, psram) : byRule(n); }

}  // namespace

void* operator new(size_t n) {
  if (void* p = byRule(n)) return p;
  throw std::bad_alloc();
}
void* operator new[](size_t n) { return operator new(n); }
void* operator new(size_t n, const std::nothrow_t&) noexcept { return byRule(n); }
void* operator new[](size_t n, const std::nothrow_t&) noexcept { return byRule(n); }
void operator delete(void* p) noexcept { give(p); }
void operator delete[](void* p) noexcept { give(p); }
void operator delete(void* p, size_t) noexcept { give(p); }
void operator delete[](void* p, size_t) noexcept { give(p); }

using namespace store;

namespace {

struct Storing {
  Storing() { ++storing; }
  ~Storing() { --storing; }
};

// The model card and the model flash, with what they store counted apart.
class Card : public fake_card::FakeCard {
 public:
  bool makeFolder(const char* path) override {
    Storing s;
    return FakeCard::makeFolder(path);
  }
  bool writeFile(const char* path, const uint8_t* data, size_t len) override {
    Storing s;
    return FakeCard::writeFile(path, data, len);
  }
  bool renameFile(const char* from, const char* to) override {
    Storing s;
    return FakeCard::renameFile(from, to);
  }
};
class Flash : public MemoryFiles {
 public:
  bool append(const std::string& name, const uint8_t* data, size_t len) override {
    Storing s;
    return MemoryFiles::append(name, data, len);
  }
  bool replace(const std::string& name, const uint8_t* data, size_t len) override {
    Storing s;
    return MemoryFiles::replace(name, data, len);
  }
  bool rename(const std::string& from, const std::string& to) override {
    Storing s;
    return MemoryFiles::rename(from, to);
  }
};

int failures = 0;
#define CHECK(cond)                                                                 \
  do {                                                                              \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

// The bench at 500 may use at most this much internal RAM at its peak, here.
// Before the seam it was over 600 KB on the host.
constexpr size_t kInternalBudget = 48 * 1024;

uint32_t ids = 0;
uint32_t nextId() { return ++ids; }

// The bench's heap probe: the most internal RAM in use since the bench
// started, at each of its steps.
size_t benchBase = 0;
struct Step {
  std::string when;
  long long live, peak;
};
std::vector<Step>* steps = nullptr;
void probe(const char* when) {
  if (std::string(when) == "bench_start") {
    benchBase = internal.live;
    internal.peak = internal.live;
  }
  if (steps)
    steps->push_back({when, static_cast<long long>(internal.live) - static_cast<long long>(benchBase),
                      static_cast<long long>(internal.peak) - static_cast<long long>(benchBase)});
}

void quiet(const char*) {}

long long kb(long long n) { return (n + (n < 0 ? -512 : 512)) / 1024; }

// The bench, as "bench N" runs it on the device: the store part on the main
// loop, the card part in the worker.
size_t bench(int n, bool useSeam) {
  seam = useSeam;
  Card fake;
  storage::Card card(fake, quiet);
  Flash files;
  CardCopy copy(card, quiet);
  card.check();
  copy.booted();
  copy.setHeapProbe(probe);
  Env env;
  env.random = nextId;
  std::vector<Step> got;
  got.reserve(16);
  steps = &got;
  const size_t psram0 = psram.live;
  psram.peak = psram.live;
  runBench(files, n, env, &copy, probe);
  for (int i = 0; i < 4; ++i) {
    copy.service();
    while (copy.work()) {
    }
  }
  steps = nullptr;
  long long worst = 0;
  std::printf("  bench %d, store blocks %s:\n", n, seam ? "in PSRAM (the seam)" : "by size (as before)");
  for (const Step& s : got) {
    std::printf("    %-12s internal in use %4lld KB, most so far %4lld KB\n", s.when.c_str(), kb(s.live), kb(s.peak));
    if (s.peak > worst) worst = s.peak;
  }
  std::printf("    psram most %lld KB\n", kb(static_cast<long long>(psram.peak - psram0)));
  return static_cast<size_t>(worst);
}

// A boot's load of 500 memos of 300 bytes: what stays in internal RAM, and
// the most the load itself takes.
void boot(bool useSeam) {
  seam = useSeam;
  Flash files;
  Env env;
  env.random = nextId;
  {
    Collection fill("memos", &files, env);
    fill.load();
    std::vector<Record> recs(500);
    for (Record& r : recs) {
      r.body.assign(300, 'm');
      r.title = "Memo";
    }
    fill.insert(std::move(recs));
  }
  const size_t base = internal.live;
  internal.peak = internal.live;
  Collection memos("memos", &files, env);
  memos.load();
  std::printf("  boot, 500 memos, store blocks %s: internal held %lld KB, most during the load %lld KB\n",
              seam ? "in PSRAM (the seam)" : "by size (as before)",
              kb(static_cast<long long>(internal.live) - static_cast<long long>(base)),
              kb(static_cast<long long>(internal.peak - base)));
  if (seam) CHECK(internal.live - base < 8 * 1024);
}

// A container that gets no block: with exceptions on, as here, the
// allocator throws std::bad_alloc as the standard one does, and the hook
// for the firmware's logged abort (built without exceptions) is not called.
void* noBlock(size_t) { return nullptr; }
int exhaustedCalls = 0;
void countExhausted(size_t) { ++exhaustedCalls; }
void outOfMemory() {
  setBulkMemory(noBlock, give);
  setBulkExhausted(countExhausted);
  bool threw = false;
  try {
    Text t(100, 'x');
  } catch (const std::bad_alloc&) {
    threw = true;
  }
  CHECK(threw);
  CHECK(exhaustedCalls == 0);
  setBulkExhausted(nullptr);
}

}  // namespace

int main() {
  outOfMemory();
  setBulkMemory(storeAlloc, give);
  bench(100, false);
  const size_t before = bench(500, false);
  bench(100, true);
  const size_t after = bench(500, true);
  boot(false);
  boot(true);
  CHECK(before > 4 * kInternalBudget);  // the measurement sees the problem
  CHECK(after < kInternalBudget);
  std::printf("%d failures\n", failures);
  return failures == 0 ? 0 : 1;
}
