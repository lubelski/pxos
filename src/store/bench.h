// The store's measurement, for the coordinator on the device: fills a
// scratch collection, "bench", with N records, times each save, a rewrite
// of the whole file (compaction) and a cold load, then deletes it. With a
// card copy, it also writes the N records' files to
// /x4-pro-organizer/bench/ in the background, reads each back, and removes
// them and the folder (CardCopy::benchCard). Started over serial with
// "bench 100" or "bench 500" (src/main.cpp, docs/storage.md).
//
// It never opens another collection: its only files are "bench.db" (and
// "bench.db.tmp") in the store's folder, and the card's bench folder. Pure
// C++.
#pragma once

#include "card_copy.h"
#include "collection.h"
#include "files.h"

namespace store {

constexpr int kBenchMax = 2000;

struct BenchReport {
  bool ran = false;
  int n = 0;
  uint32_t saveTotalMs = 0, saveMinMs = 0, saveMedianMs = 0, saveMaxMs = 0;
  uint32_t rewriteMs = 0;
  uint32_t loadMs = 0;
  int loaded = 0;
  uint32_t fileBytes = 0;
  bool removed = false;
};

// Logs "ui: bench ..." lines. `copy` may be null (no card part).
//
// `heap`, when given, is called at each step so the device can log its free
// memory: "bench_start", "bench_saves" (every record saved and held),
// "bench_done" (the store part over). The card part calls it from the
// worker with "bench_card" (every record's file written, all still held)
// and "bench_end" (cleaned up): set the same function on the card copy
// (CardCopy::setHeapProbe). Without a card copy, runBench calls
// "bench_end" itself.
BenchReport runBench(Files& files, int n, const Env& env, CardCopy* copy, HeapFn heap = nullptr);

}  // namespace store
