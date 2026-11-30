#include "store_tests.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace sprobe {

namespace {

uint32_t msSince(Env& env, uint64_t t0) { return static_cast<uint32_t>((env.nowUs() - t0) / 1000); }
uint32_t usSince(Env& env, uint64_t t0) { return static_cast<uint32_t>(env.nowUs() - t0); }

// Nearest-rank percentile of an unsorted copy.
uint32_t percentile(std::vector<uint32_t> v, int pct) {
  if (v.empty()) return 0;
  std::sort(v.begin(), v.end());
  size_t rank = (v.size() * static_cast<size_t>(pct) + 99) / 100;
  if (rank == 0) rank = 1;
  return v[rank - 1];
}

// Removes every file in `dir`, then `dir`. Returns how many files it removed.
int removeAll(Volume& v, const char* dir, bool& ok) {
  ok = true;
  std::vector<std::string> names;
  if (!v.list(dir, names)) {
    ok = !v.exists(dir);
    return 0;
  }
  int removed = 0;
  char path[64];
  for (const std::string& n : names) {
    std::snprintf(path, sizeof(path), "%s/%s", dir, n.c_str());
    if (v.removeFile(path)) {
      ++removed;
    } else {
      ok = false;
    }
  }
  if (!v.removeDir(dir)) ok = false;
  return removed;
}

void logStepFail(Env& env, const char* vol, int n, const char* step, int err) {
  logf(env, "sprobe: timing vol=%s n=%d step=%s ok=0 err=%d", vol, n, step, err);
}

}  // namespace

// ---- Timing ------------------------------------------------------------------

TimingSummary runTiming(Volume& v, int n, Env& env, uint8_t* buf) {
  TimingSummary s;
  s.ran = true;
  s.n = n;
  const char* vol = v.name();
  char dir[16], path[64], id[16];
  std::snprintf(dir, sizeof(dir), "t%d", n);

  auto fail = [&](const char* step) {
    s.failedStep = step;
    logStepFail(env, vol, n, step, v.lastError());
    logf(env, "sprobe: summary vol=%s n=%d ok=0 failed=%s", vol, n, step);
    return s;
  };

  if (!v.mounted()) return fail("not_mounted");

  // What an interrupted run left behind.
  if (v.exists(dir)) {
    bool ok;
    const uint64_t t0 = env.nowUs();
    const int removed = removeAll(v, dir, ok);
    logf(env, "sprobe: timing vol=%s n=%d step=cleanup ok=%d removed=%d ms=%lu", vol, n, ok ? 1 : 0, removed,
         static_cast<unsigned long>(msSince(env, t0)));
    if (!ok) return fail("cleanup");
  }
  if (!v.makeDir(dir)) return fail("mkdir");

  // Create.
  std::vector<uint32_t> fileUs;
  fileUs.reserve(static_cast<size_t>(n));
  uint64_t t0 = env.nowUs();
  for (int i = 1; i <= n; ++i) {
    std::snprintf(id, sizeof(id), "r%04d", i);
    std::snprintf(path, sizeof(path), "%s/%s.txt", dir, id);
    const size_t len = makeRecord(id, 1, buf, kRecordMax);
    const uint64_t f0 = env.nowUs();
    if (!v.writeFile(path, buf, len)) return fail("create");
    fileUs.push_back(usSince(env, f0));
    s.bytes += len;
  }
  s.createMs = msSince(env, t0);
  s.fileUsMedian = percentile(fileUs, 50);
  s.fileUsP95 = percentile(fileUs, 95);
  s.fileUsMax = percentile(fileUs, 100);
  uint64_t used = 0, total = 0;
  const bool haveSpace = v.space(used, total);
  logf(env,
       "sprobe: timing vol=%s n=%d step=create ok=1 ms=%lu files=%d bytes=%llu file_us_med=%lu file_us_p95=%lu "
       "file_us_max=%lu used_kb=%llu total_kb=%llu",
       vol, n, static_cast<unsigned long>(s.createMs), n, static_cast<unsigned long long>(s.bytes),
       static_cast<unsigned long>(s.fileUsMedian), static_cast<unsigned long>(s.fileUsP95),
       static_cast<unsigned long>(s.fileUsMax), static_cast<unsigned long long>(haveSpace ? used / 1024 : 0),
       static_cast<unsigned long long>(haveSpace ? total / 1024 : 0));

  // Remount, so the scan starts cold.
  t0 = env.nowUs();
  v.unmount();
  if (!v.mount()) return fail("remount");
  s.remountMs = msSince(env, t0);
  logf(env, "sprobe: timing vol=%s n=%d step=remount ok=1 ms=%lu", vol, n, static_cast<unsigned long>(s.remountMs));

  // Cold scan: list, then each file's header lines.
  std::vector<std::string> names;
  t0 = env.nowUs();
  if (!v.list(dir, names)) return fail("list");
  s.listMs = msSince(env, t0);
  std::vector<uint32_t> scanUs;
  scanUs.reserve(names.size());
  std::vector<bool> good(names.size(), false);
  for (size_t k = 0; k < names.size(); ++k) {
    std::snprintf(path, sizeof(path), "%s/%s", dir, names[k].c_str());
    const uint64_t f0 = env.nowUs();
    long size = 0;
    const long got = v.readFile(path, buf, kHeaderReadBytes, size);
    Header h;
    const bool ok = got > 0 && parseHeader(buf, static_cast<size_t>(got), h) &&
                    names[k] == std::string(h.id) + ".txt";
    scanUs.push_back(usSince(env, f0));
    if (ok) ++s.headersOk;
    good[k] = ok;
  }
  s.scanMs = msSince(env, t0);
  s.scanUsMedian = percentile(scanUs, 50);
  s.scanUsMax = percentile(scanUs, 100);
  logf(env,
       "sprobe: timing vol=%s n=%d step=scan ok=%d ms=%lu list_ms=%lu files=%d headers_ok=%d file_us_med=%lu "
       "file_us_max=%lu",
       vol, n, s.headersOk == n && static_cast<int>(names.size()) == n ? 1 : 0, static_cast<unsigned long>(s.scanMs),
       static_cast<unsigned long>(s.listMs), static_cast<int>(names.size()), s.headersOk,
       static_cast<unsigned long>(s.scanUsMedian), static_cast<unsigned long>(s.scanUsMax));

  // Read every file whole and check it.
  t0 = env.nowUs();
  uint64_t readBytes = 0;
  for (size_t k = 0; k < names.size(); ++k) {
    std::snprintf(path, sizeof(path), "%s/%s", dir, names[k].c_str());
    long size = 0;
    const long got = v.readFile(path, buf, kRecordMax, size);
    Header h;
    const bool ok = got >= 0 && got == size && checkRecord(buf, static_cast<size_t>(got), h) == Check::Valid;
    if (got > 0) readBytes += static_cast<uint64_t>(got);
    if (ok) {
      ++s.valid;
    } else {
      good[k] = false;
    }
  }
  s.readMs = msSince(env, t0);
  for (size_t k = 0; k < good.size(); ++k)
    if (!good[k]) ++s.bad;
  s.bad += n - static_cast<int>(names.size()) > 0 ? n - static_cast<int>(names.size()) : 0;
  logf(env, "sprobe: timing vol=%s n=%d step=read ok=%d ms=%lu files=%d valid=%d bytes=%llu", vol, n,
       s.valid == n ? 1 : 0, static_cast<unsigned long>(s.readMs), static_cast<int>(names.size()), s.valid,
       static_cast<unsigned long long>(readBytes));

  // Delete every file, then the folder.
  t0 = env.nowUs();
  bool delOk;
  const int removed = removeAll(v, dir, delOk);
  s.deleteMs = msSince(env, t0);
  logf(env, "sprobe: timing vol=%s n=%d step=delete ok=%d ms=%lu removed=%d", vol, n, delOk ? 1 : 0,
       static_cast<unsigned long>(s.deleteMs), removed);
  if (!delOk) return fail("delete");

  s.ok = s.bad == 0;
  if (!s.ok) s.failedStep = "check";
  logf(env,
       "sprobe: summary vol=%s n=%d ok=%d create_ms=%lu remount_ms=%lu scan_ms=%lu list_ms=%lu read_ms=%lu "
       "delete_ms=%lu bad=%d bytes=%llu",
       vol, n, s.ok ? 1 : 0, static_cast<unsigned long>(s.createMs), static_cast<unsigned long>(s.remountMs),
       static_cast<unsigned long>(s.scanMs), static_cast<unsigned long>(s.listMs), static_cast<unsigned long>(s.readMs),
       static_cast<unsigned long>(s.deleteMs), s.bad, static_cast<unsigned long long>(s.bytes));
  return s;
}

// ---- Crash safety ------------------------------------------------------------

void crashRecordId(int i, char out[8]) { std::snprintf(out, 8, "c%d", i); }

uint32_t expectedRev(int i, uint32_t committed) {
  if (committed == 0) return 0;
  const uint32_t k = kCrashRecords;
  const uint32_t r = committed % k;
  const uint32_t diff = (r + k - static_cast<uint32_t>(i)) % k;
  if (diff >= committed) return 0;  // that save would be at or before 0
  return committed - diff;
}

SaveResult saveRecord(Volume& v, const char* dir, const char* id, uint32_t rev, uint8_t* buf) {
  SaveResult t;
  char tmp[48], fin[48];
  std::snprintf(tmp, sizeof(tmp), "%s/%s.tmp", dir, id);
  std::snprintf(fin, sizeof(fin), "%s/%s.txt", dir, id);
  const size_t len = makeRecord(id, rev, buf, kRecordMax);
  if (!v.writeFile(tmp, buf, len)) {
    t.failed = "write";
    return t;
  }
  if (!v.renameReplaces() && v.exists(fin)) {
    // FatFs: f_rename will not replace, so the old record goes first.
    if (!v.removeFile(fin)) {
      t.failed = "remove";
      return t;
    }
  }
  if (!v.rename(tmp, fin)) {
    t.failed = "rename";
    return t;
  }
  t.ok = true;
  return t;
}

const char* recStateName(RecState s) {
  switch (s) {
    case RecState::Intact:
      return "intact";
    case RecState::Old:
      return "old";
    case RecState::New:
      return "new";
    case RecState::Unwritten:
      return "unwritten";
    case RecState::Missing:
      return "missing";
    case RecState::Torn:
      return "torn";
    case RecState::Stale:
      return "stale";
    case RecState::Future:
      return "future";
  }
  return "?";
}

const char* verdictName(Verdict v) {
  switch (v) {
    case Verdict::NotMounted:
      return "not_mounted";
    case Verdict::Ok:
      return "ok";
    case Verdict::Recoverable:
      return "recoverable";
    case Verdict::Damaged:
      return "damaged";
  }
  return "?";
}

namespace {

// Reads and checks one file. Returns false when it cannot be opened.
bool readChecked(Volume& v, const char* path, const char* id, uint8_t* buf, long& size, Check& check,
                 uint32_t& rev) {
  size = -1;
  rev = 0;
  long got = v.readFile(path, buf, kRecordMax, size);
  if (got < 0) return false;
  Header h;
  check = checkRecord(buf, static_cast<size_t>(got), h);
  // A file larger than any record is torn whatever its first bytes say.
  if (check == Check::Valid && size != got) check = Check::BadHash;
  if (check != Check::BadHeader && check != Check::Empty) {
    rev = h.rev;
    if (std::strcmp(h.id, id) != 0) check = Check::BadHeader;
  }
  return true;
}

bool has(const std::vector<std::string>& names, const std::string& n) {
  return std::find(names.begin(), names.end(), n) != names.end();
}

bool isCrashName(const std::string& n) {
  if (n.size() != 6 || n[0] != 'c' || n[1] < '0' || n[1] >= '0' + kCrashRecords) return false;
  return n.compare(2, 4, ".txt") == 0 || n.compare(2, 4, ".tmp") == 0;
}

}  // namespace

CrashCheck checkCrash(Volume& v, uint32_t committed, Env& env, uint8_t* buf) {
  CrashCheck c;
  c.committed = committed;
  const uint32_t newRev = committed + 1;
  c.inFlight = static_cast<int>(newRev % kCrashRecords);
  if (!v.mounted()) return c;
  const uint64_t t0 = env.nowUs();

  std::vector<std::string> names;
  v.list(kCrashDir, names);  // a missing folder reads as an empty one
  for (const std::string& n : names)
    if (!isCrashName(n)) ++c.extras;

  bool recoverable = true, problem = false;
  char id[8], path[48];
  for (int i = 0; i < kCrashRecords; ++i) {
    RecordCheck& r = c.recs[i];
    crashRecordId(i, id);
    const bool inFlight = i == c.inFlight;
    r.expectRev = expectedRev(i, committed);

    std::snprintf(path, sizeof(path), "%s/%s.tmp", kCrashDir, id);
    if (has(names, std::string(id) + ".tmp")) {
      r.tmp = true;
      ++c.tmpLeft;
      long size;
      if (!readChecked(v, path, id, buf, size, r.tmpCheck, r.tmpRev)) r.tmpCheck = Check::BadHeader;
      r.tmpUsable = r.tmpCheck == Check::Valid &&
                    ((r.expectRev != 0 && r.tmpRev == r.expectRev) || (inFlight && r.tmpRev == newRev));
      if (r.tmpUsable) ++c.tmpUsable;
    }

    std::snprintf(path, sizeof(path), "%s/%s.txt", kCrashDir, id);
    if (!has(names, std::string(id) + ".txt")) {
      r.state = r.expectRev == 0 ? RecState::Unwritten : RecState::Missing;
    } else if (!readChecked(v, path, id, buf, r.size, r.check, r.foundRev)) {
      r.state = RecState::Torn;
      r.check = Check::BadHeader;
    } else if (r.check != Check::Valid) {
      r.state = RecState::Torn;
    } else if (inFlight && r.foundRev == newRev) {
      r.state = RecState::New;
    } else if (r.foundRev == r.expectRev) {
      r.state = inFlight ? RecState::Old : RecState::Intact;
    } else if (r.foundRev > (inFlight ? newRev : r.expectRev)) {
      r.state = RecState::Future;
    } else {
      r.state = RecState::Stale;
    }
    ++c.counts[static_cast<int>(r.state)];

    const bool bad = r.state == RecState::Missing || r.state == RecState::Torn || r.state == RecState::Stale ||
                     r.state == RecState::Future;
    if (bad) {
      problem = true;
      if (!((r.state == RecState::Missing || r.state == RecState::Torn) && r.tmpUsable)) recoverable = false;
    }
  }
  c.verdict = !problem ? Verdict::Ok : recoverable ? Verdict::Recoverable : Verdict::Damaged;
  c.ms = msSince(env, t0);
  return c;
}

void logCrashCheck(const CrashCheck& c, const char* vol, Env& env) {
  if (c.verdict == Verdict::NotMounted) {
    logf(env, "sprobe: crash check vol=%s verdict=not_mounted committed=%lu", vol,
         static_cast<unsigned long>(c.committed));
    return;
  }
  char id[8];
  crashRecordId(c.inFlight, id);
  logf(env,
       "sprobe: crash check vol=%s verdict=%s committed=%lu in_flight=%s intact=%d old=%d new=%d unwritten=%d "
       "missing=%d torn=%d stale=%d future=%d tmp=%d tmp_usable=%d extras=%d ms=%lu",
       vol, verdictName(c.verdict), static_cast<unsigned long>(c.committed), id, c.counts[0], c.counts[1],
       c.counts[2], c.counts[3], c.counts[4], c.counts[5], c.counts[6], c.counts[7], c.tmpLeft, c.tmpUsable, c.extras,
       static_cast<unsigned long>(c.ms));
  for (int i = 0; i < kCrashRecords; ++i) {
    const RecordCheck& r = c.recs[i];
    if ((r.state == RecState::Intact || r.state == RecState::Unwritten) && !r.tmp) continue;
    crashRecordId(i, id);
    char tmp[96] = "tmp=0";
    if (r.tmp)
      std::snprintf(tmp, sizeof(tmp), "tmp=1 tmp_check=%s tmp_rev=%lu tmp_usable=%d", checkName(r.tmpCheck),
                    static_cast<unsigned long>(r.tmpRev), r.tmpUsable ? 1 : 0);
    logf(env, "sprobe: crash record vol=%s id=%s state=%s check=%s found_rev=%lu expect_rev=%lu size=%ld %s", vol, id,
         recStateName(r.state), r.size < 0 ? "none" : checkName(r.check), static_cast<unsigned long>(r.foundRev),
         static_cast<unsigned long>(r.expectRev), r.size, tmp);
  }
}

bool repairCrash(Volume& v, const CrashCheck& c, Env& env, uint8_t* buf) {
  if (!v.mounted()) return false;
  const uint64_t t0 = env.nowUs();
  bool ok = v.makeDir(kCrashDir);
  int rewritten = 0, removed = 0, tmpRemoved = 0, extrasRemoved = 0;
  char id[8], path[48];
  for (int i = 0; i < kCrashRecords; ++i) {
    const RecordCheck& r = c.recs[i];
    crashRecordId(i, id);
    std::snprintf(path, sizeof(path), "%s/%s.txt", kCrashDir, id);
    if (r.expectRev == 0) {
      if (r.size >= 0 || v.exists(path)) {
        if (v.removeFile(path)) {
          ++removed;
        } else {
          ok = false;
        }
      }
    } else if (!(r.check == Check::Valid && r.size >= 0 && r.foundRev == r.expectRev)) {
      if (saveRecord(v, kCrashDir, id, r.expectRev, buf).ok) {
        ++rewritten;
      } else {
        ok = false;
      }
    }
    std::snprintf(path, sizeof(path), "%s/%s.tmp", kCrashDir, id);
    if (v.exists(path)) {
      if (v.removeFile(path)) {
        ++tmpRemoved;
      } else {
        ok = false;
      }
    }
  }
  if (c.extras > 0) {
    std::vector<std::string> names;
    v.list(kCrashDir, names);
    for (const std::string& n : names) {
      if (isCrashName(n)) continue;
      std::snprintf(path, sizeof(path), "%s/%s", kCrashDir, n.c_str());
      if (v.removeFile(path)) {
        ++extrasRemoved;
      } else {
        ok = false;
      }
    }
  }
  logf(env, "sprobe: crash repair vol=%s ok=%d rewritten=%d removed=%d tmp_removed=%d extras_removed=%d ms=%lu",
       v.name(), ok ? 1 : 0, rewritten, removed, tmpRemoved, extrasRemoved, static_cast<unsigned long>(msSince(env, t0)));
  return ok;
}

bool clearCrashDir(Volume& v) {
  if (!v.exists(kCrashDir)) return true;
  bool ok;
  removeAll(v, kCrashDir, ok);
  return ok;
}

}  // namespace sprobe
