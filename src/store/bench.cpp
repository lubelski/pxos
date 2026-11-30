#include "bench.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace store {

namespace {

void say(const Env& env, const char* line) {
  if (env.log) env.log(line);
}

uint32_t now(const Env& env) { return env.nowMs ? env.nowMs() : 0; }

// About 300 bytes, like a short memo.
std::string body(int i) {
  char head[64];
  std::snprintf(head, sizeof(head), "Bench record %d\n", i);
  std::string s = head;
  while (s.size() < 300) s += "The quick brown fox jumps over the lazy dog. ";
  s.resize(300);
  return s;
}

}  // namespace

BenchReport runBench(Files& files, int n, const Env& env, CardCopy* copy, HeapFn heap) {
  BenchReport rep;
  char line[200];
  if (n < 1 || n > kBenchMax) {
    std::snprintf(line, sizeof(line), "ui: bench refused n=%d max=%d", n, kBenchMax);
    say(env, line);
    return rep;
  }
  rep.ran = true;
  rep.n = n;
  const std::string file = std::string(kBenchCollection) + ".db";
  // What an earlier bench cut off may have left.
  files.remove(file);
  files.remove(file + ".tmp");
  if (heap) heap("bench_start");
  std::snprintf(line, sizeof(line), "ui: bench start n=%d app=%s", n, kBenchCollection);
  say(env, line);

  // Saves, one record each, logged only in sum.
  Env quiet = env;
  quiet.log = nullptr;
  Collection fill(kBenchCollection, &files, quiet);
  fill.load();
  List<uint32_t> ms;
  ms.reserve(static_cast<size_t>(n));
  int failed = 0, rewrites = 0;
  for (int i = 0; i < n; ++i) {
    bool stored;
    const uint32_t t0 = now(env);
    fill.put(0, 1, "Bench", {}, body(i), stored);
    ms.push_back(now(env) - t0);
    failed += stored ? 0 : 1;
    rewrites += std::string(fill.lastWriteMode()) == "rewrite" ? 1 : 0;
  }
  List<uint32_t> sorted = ms;
  std::sort(sorted.begin(), sorted.end());
  for (uint32_t m : ms) rep.saveTotalMs += m;
  rep.saveMinMs = sorted.front();
  rep.saveMedianMs = sorted[sorted.size() / 2];
  rep.saveMaxMs = sorted.back();
  std::snprintf(line, sizeof(line),
                "ui: bench save n=%d failed=%d rewrites=%d total_ms=%u min_ms=%u median_ms=%u max_ms=%u "
                "last_ms=%u file_bytes=%u",
                n, failed, rewrites, static_cast<unsigned>(rep.saveTotalMs), static_cast<unsigned>(rep.saveMinMs),
                static_cast<unsigned>(rep.saveMedianMs), static_cast<unsigned>(rep.saveMaxMs),
                static_cast<unsigned>(ms.back()), static_cast<unsigned>(fill.fileBytes()));
  say(env, line);
  // Every record saved is held in memory now.
  if (heap) heap("bench_saves");

  // The whole file rewritten, as compaction does it.
  uint32_t t0 = now(env);
  const bool rewrote = fill.compact();
  rep.rewriteMs = now(env) - t0;
  rep.fileBytes = static_cast<uint32_t>(fill.fileBytes());
  std::snprintf(line, sizeof(line), "ui: bench rewrite n=%d ok=%d bytes=%u ms=%u", n, rewrote ? 1 : 0,
                static_cast<unsigned>(rep.fileBytes), static_cast<unsigned>(rep.rewriteMs));
  say(env, line);

  // A cold load: a new collection reads the file.
  Collection cold(kBenchCollection, &files, quiet);
  t0 = now(env);
  const LoadReport lr = cold.load();
  rep.loadMs = now(env) - t0;
  rep.loaded = lr.records;
  std::snprintf(line, sizeof(line), "ui: bench load n=%d records=%d damaged=%d bytes=%u ms=%u", n, lr.records,
                lr.damaged, static_cast<unsigned>(lr.bytes), static_cast<unsigned>(rep.loadMs));
  say(env, line);

  if (copy) {
    List<CopyItem> items;
    items.reserve(static_cast<size_t>(cold.count()));
    for (int i = 0; i < cold.count(); ++i) {
      const Record& r = cold.at(i);
      items.push_back({r.id, r.rev, r.hash, false, cardText(r)});
    }
    copy->benchCard(std::move(items));
    say(env, "ui: bench card queued");
  }

  rep.removed = files.remove(file);
  files.remove(file + ".tmp");
  std::snprintf(line, sizeof(line), "ui: bench done n=%d store_removed=%d", n, rep.removed ? 1 : 0);
  say(env, line);
  if (heap) heap("bench_done");
  // The card part, if any, goes on in the background and ends the bench
  // (CardCopy::benchCard); with none, the bench ends here.
  if (heap && !copy) heap("bench_end");
  return rep;
}

}  // namespace store
