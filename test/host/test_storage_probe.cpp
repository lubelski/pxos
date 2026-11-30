// Host tests for the storage and clock probe (src/storage_probe/): the record
// format, the timing test's steps and log lines, the crash test's save, check
// and repair against model volumes that lose power at every step of a save,
// the FAT checker against FAT12, FAT16 and FAT32 images built here, the clock
// chip's registers and dates, and the probe's boot, commands and screen
// against a fake device with a virtual clock. With an argument, also writes
// the screens as portrait PNGs.
//
// Build and run: scripts/host_test.sh [out-dir]

#include <array>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../src/probe/geometry.h"
#include "../../src/probe/render.h"
#include "../../src/storage_probe/fat_check.h"
#include "../../src/storage_probe/probe_app.h"
#include "../../src/storage_probe/records.h"
#include "../../src/storage_probe/rtc.h"
#include "../../src/storage_probe/store_tests.h"
#include "portrait_png.h"

using namespace sprobe;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

bool contains(const std::vector<std::string>& lines, const char* needle) {
  for (const std::string& l : lines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}
int countPrefix(const std::vector<std::string>& lines, const char* prefix) {
  int n = 0;
  for (const std::string& l : lines)
    if (l.rfind(prefix, 0) == 0) ++n;
  return n;
}

// ---- A virtual clock and a log ---------------------------------------------------

struct TestEnv : Env {
  uint64_t us = 1000000;
  std::vector<std::string> lines;
  uint64_t nowUs() override { return us; }
  void log(const char* line) override { lines.emplace_back(line); }
};

// ---- A model volume ------------------------------------------------------------------
//
// What a volume holds lives in FakeFs, so it outlives a FakeVolume the way
// flash outlives a reset. A FakeVolume can be told to lose power at its
// k-th mutating call; that call is cut short and every call after it fails,
// until a new FakeVolume (the next boot) opens the same FakeFs.
//
// How a cut-short call leaves things, per style:
//   littlefs: a write leaves the file as it was before the call, except that
//     a file the call was creating exists, empty (lfs_file_open commits the
//     creation at once); a rename either happened whole or not at all; a
//     remove did not happen.
//   FAT: a write leaves the file with the first `tornBytes` bytes; a rename
//     and a remove did not happen.

struct FakeFs {
  std::map<std::string, std::vector<uint8_t>> files;
  std::set<std::string> dirs;
};

enum class Style { Lfs, Fat };

class FakeVolume : public Volume {
 public:
  FakeVolume(const char* name, Style style, FakeFs& fs, TestEnv& env) : name_(name), style_(style), fs_(fs), env_(env) {}

  bool mountOk = true;
  int cutAt = -1;          // the mutating call (0-based) that loses power; -1 never
  size_t tornBytes = 0;    // FAT style: bytes of a cut write that reach the file
  bool renameLands = false;  // littlefs style: a cut rename happened
  bool dead = false;
  int mutations = 0;
  int failReadOf = -1;  // makes the n-th readFile return a corrupted copy
  int reads = 0;

  const char* name() const override { return name_; }
  bool mount() override {
    env_.us += 2000;
    mounted_ = mountOk && !dead;
    return mounted_;
  }
  void unmount() override { mounted_ = false; }
  bool mounted() const override { return mounted_; }

  bool makeDir(const char* rel) override {
    if (!live() || !relativePathOk(rel)) return false;
    if (cut()) return false;
    fs_.dirs.insert(rel);
    return true;
  }
  bool removeDir(const char* rel) override {
    if (!live() || !fs_.dirs.count(rel)) return false;
    for (auto& f : fs_.files)
      if (parentOf(f.first) == rel) return false;  // not empty
    if (cut()) return false;
    fs_.dirs.erase(rel);
    return true;
  }
  bool writeFile(const char* rel, const uint8_t* data, size_t len) override {
    if (!live() || !relativePathOk(rel) || !fs_.dirs.count(parentOf(rel))) return false;
    env_.us += 3000 + len;
    const bool existed = fs_.files.count(rel) != 0;
    if (cut()) {
      if (style_ == Style::Lfs) {
        if (!existed) fs_.files[rel] = {};
      } else {
        fs_.files[rel] = std::vector<uint8_t>(data, data + (tornBytes < len ? tornBytes : len));
      }
      return false;
    }
    fs_.files[rel] = std::vector<uint8_t>(data, data + len);
    return true;
  }
  long readFile(const char* rel, uint8_t* buf, size_t cap, long& size) override {
    size = -1;
    if (!live()) return -1;
    auto it = fs_.files.find(rel);
    if (it == fs_.files.end()) return -1;
    env_.us += 800;
    size = static_cast<long>(it->second.size());
    const size_t n = it->second.size() < cap ? it->second.size() : cap;
    std::memcpy(buf, it->second.data(), n);
    if (reads++ == failReadOf && n > 60) buf[n - 2] ^= 0x01;
    return static_cast<long>(n);
  }
  bool exists(const char* rel) override { return live() && (fs_.files.count(rel) || fs_.dirs.count(rel)); }
  bool list(const char* rel, std::vector<std::string>& names) override {
    names.clear();
    if (!live() || !fs_.dirs.count(rel)) return false;
    env_.us += 500;
    const std::string prefix = std::string(rel) + "/";
    for (auto& f : fs_.files)
      if (f.first.rfind(prefix, 0) == 0) names.push_back(f.first.substr(prefix.size()));
    return true;
  }
  bool rename(const char* from, const char* to) override {
    if (!live() || !fs_.files.count(from)) return false;
    if (style_ == Style::Fat && fs_.files.count(to)) return false;  // FR_EXIST
    if (cut()) {
      if (style_ == Style::Lfs && renameLands) move(from, to);
      return false;
    }
    move(from, to);
    return true;
  }
  bool renameReplaces() const override { return style_ == Style::Lfs; }
  bool removeFile(const char* rel) override {
    if (!live() || !fs_.files.count(rel)) return false;
    if (cut()) return false;
    fs_.files.erase(rel);
    return true;
  }
  bool space(uint64_t& used, uint64_t& total) override {
    if (!live()) return false;
    used = 0;
    for (auto& f : fs_.files) used += (f.second.size() + 4095) / 4096 * 4096;
    total = 6u << 20;
    return true;
  }
  int lastError() const override { return dead ? -5 : 0; }

 private:
  static std::string parentOf(const std::string& p) {
    const size_t s = p.rfind('/');
    return s == std::string::npos ? std::string() : p.substr(0, s);
  }
  bool live() const { return mounted_ && !dead; }
  // Counts a mutating call; true when this is the one that loses power.
  bool cut() {
    if (cutAt >= 0 && mutations++ == cutAt) {
      dead = true;
      return true;
    }
    if (cutAt < 0) ++mutations;
    return false;
  }
  void move(const char* from, const char* to) {
    fs_.files[to] = fs_.files[from];
    fs_.files.erase(from);
  }

  const char* name_;
  Style style_;
  FakeFs& fs_;
  TestEnv& env_;
  bool mounted_ = false;
};

// ---- Records -------------------------------------------------------------------------

void test_records() {
  uint8_t a[kRecordMax], b[kRecordMax];
  size_t minLen = kRecordMax, maxLen = 0;
  for (int i = 0; i < 400; ++i) {
    char id[16];
    std::snprintf(id, sizeof(id), "r%04d", i);
    const size_t n = makeRecord(id, static_cast<uint32_t>(i * 7 + 1), a, sizeof(a));
    CHECK(n > 0);
    minLen = n < minLen ? n : minLen;
    maxLen = n > maxLen ? n : maxLen;
    Header h;
    CHECK(checkRecord(a, n, h) == Check::Valid);
    CHECK(std::strcmp(h.id, id) == 0);
    CHECK(h.rev == static_cast<uint32_t>(i * 7 + 1));
    CHECK(h.version == 1);
    // The scan reads the first kHeaderReadBytes: enough for the header.
    Header hs;
    CHECK(parseHeader(a, n < kHeaderReadBytes ? n : kHeaderReadBytes, hs));
    CHECK(hs.hash == h.hash && hs.bodyStart == h.bodyStart);
    // Same input, same bytes.
    CHECK(makeRecord(id, static_cast<uint32_t>(i * 7 + 1), b, sizeof(b)) == n && std::memcmp(a, b, n) == 0);
  }
  CHECK(minLen >= 290 && minLen < 400);
  CHECK(maxLen > 1800 && maxLen <= 2048);

  // Every cut of a record is caught.
  const size_t n = makeRecord("c3", 42, a, sizeof(a));
  int caught = 0;
  for (size_t cut = 0; cut < n; ++cut) {
    Header h;
    if (checkRecord(a, cut, h) != Check::Valid) ++caught;
  }
  CHECK(caught == static_cast<int>(n));
  Header h;
  CHECK(checkRecord(a, 0, h) == Check::Empty);
  CHECK(checkRecord(a, 20, h) == Check::BadHeader);
  CHECK(checkRecord(a, n - 1, h) == Check::BadHash);

  // Half new, half old: the new header with the old body's tail.
  const size_t m = makeRecord("c3", 34, b, sizeof(b));
  std::vector<uint8_t> mixed(a, a + n / 2);
  mixed.insert(mixed.end(), b + (m > n / 2 ? n / 2 : 0), b + m);
  CHECK(checkRecord(mixed.data(), mixed.size(), h) != Check::Valid);

  // One flipped bit in the body.
  a[n - 10] ^= 0x04;
  CHECK(checkRecord(a, n, h) == Check::BadHash);

  // Malformed headers.
  const char* bad[] = {"v: 1\nid: c3\nrev: x\nhash: 00000000\n\nbody", "v: 1\nid: c3\nrev: 1\nhash: 0000\n\nbody",
                       "v: 1\nrev: 1\nid: c3\nhash: 00000000\n\nbody", "v: 1\nid: c3\nrev: 1\nhash: 00000000\nbody"};
  for (const char* s : bad) CHECK(!parseHeader(reinterpret_cast<const uint8_t*>(s), std::strlen(s), h));

  CHECK(makeRecord("a-very-long-record-id", 1, a, sizeof(a)) == 0);
  CHECK(makeRecord("c1", 1, a, 100) == 0);

  CHECK(relativePathOk("crash/c1.txt"));
  CHECK(relativePathOk("t1000"));
  CHECK(!relativePathOk("/crash"));
  CHECK(!relativePathOk("../x"));
  CHECK(!relativePathOk("crash/../../x"));
  CHECK(!relativePathOk(nullptr));
}

// ---- Timing --------------------------------------------------------------------------

void test_timing() {
  for (Style style : {Style::Lfs, Style::Fat}) {
    TestEnv env;
    FakeFs fs;
    FakeVolume v(style == Style::Lfs ? "lfs" : "card", style, fs, env);
    CHECK(v.mount());
    uint8_t buf[kRecordMax];
    // Leftovers from an interrupted run are removed first.
    fs.dirs.insert("t100");
    fs.files["t100/r0005.txt"] = {1, 2, 3};
    const TimingSummary s = runTiming(v, 100, env, buf);
    CHECK(s.ran && s.ok);
    CHECK(s.n == 100 && s.bad == 0 && s.headersOk == 100 && s.valid == 100);
    CHECK(s.createMs > 0 && s.scanMs > 0 && s.readMs > 0 && s.remountMs > 0);
    CHECK(s.fileUsMedian > 0 && s.fileUsMedian <= s.fileUsP95 && s.fileUsP95 <= s.fileUsMax);
    CHECK(s.bytes > 100 * 290 && s.bytes < 100 * 2048);
    CHECK(fs.files.empty() && !fs.dirs.count("t100"));
    CHECK(contains(env.lines, "step=cleanup ok=1 removed=1"));
    for (const char* step : {"step=create ok=1", "step=remount ok=1", "step=scan ok=1", "step=read ok=1",
                             "step=delete ok=1 "})
      CHECK(contains(env.lines, step));
    CHECK(countPrefix(env.lines, "sprobe: summary vol=") == 1);
    CHECK(contains(env.lines, "sprobe: summary vol=") && contains(env.lines, " n=100 ok=1 "));
    for (const std::string& l : env.lines) CHECK(l.rfind("sprobe: ", 0) == 0 && l.size() < 400);
  }
  // A file that reads back wrong is counted, and the run still cleans up.
  {
    TestEnv env;
    FakeFs fs;
    FakeVolume v("lfs", Style::Lfs, fs, env);
    v.mount();
    v.failReadOf = 100 + 7;  // the 8th whole-file read, after the 100 header reads
    uint8_t buf[kRecordMax];
    const TimingSummary s = runTiming(v, 100, env, buf);
    CHECK(!s.ok && s.bad == 1 && s.valid == 99 && std::strcmp(s.failedStep, "check") == 0);
    CHECK(fs.files.empty());
  }
  // A remount that fails stops the size.
  {
    TestEnv env;
    FakeFs fs;
    FakeVolume v("card", Style::Fat, fs, env);
    v.mount();
    v.mountOk = false;
    uint8_t buf[kRecordMax];
    const TimingSummary s = runTiming(v, 100, env, buf);
    CHECK(!s.ok && std::strcmp(s.failedStep, "remount") == 0);
    CHECK(contains(env.lines, "sprobe: summary vol=card n=100 ok=0 failed=remount"));
  }
  // Not mounted.
  {
    TestEnv env;
    FakeFs fs;
    FakeVolume v("card", Style::Fat, fs, env);
    uint8_t buf[kRecordMax];
    CHECK(std::strcmp(runTiming(v, 500, env, buf).failedStep, "not_mounted") == 0);
  }
}

// ---- Crash safety ------------------------------------------------------------------------

void test_expected_rev() {
  CHECK(expectedRev(0, 0) == 0 && expectedRev(1, 0) == 0);
  // Saves 1..8 go to c1..c7, then c0.
  CHECK(expectedRev(1, 1) == 1 && expectedRev(2, 1) == 0 && expectedRev(0, 1) == 0);
  CHECK(expectedRev(0, 8) == 8 && expectedRev(7, 8) == 7 && expectedRev(1, 8) == 1);
  CHECK(expectedRev(1, 9) == 9 && expectedRev(2, 9) == 2);
  CHECK(expectedRev(3, 345) == 339 && expectedRev(1, 345) == 345 && expectedRev(2, 345) == 338);
  for (uint32_t c = 1; c < 200; ++c)
    for (int i = 0; i < kCrashRecords; ++i) {
      const uint32_t e = expectedRev(i, c);
      CHECK(e <= c);
      if (e) CHECK(e % kCrashRecords == static_cast<uint32_t>(i) && c - e < kCrashRecords);
      if (!e) CHECK(c < kCrashRecords);
    }
}

// Saves 1..committed on a fresh volume.
void fill(FakeVolume& v, uint32_t committed, uint8_t* buf) {
  v.makeDir(kCrashDir);
  char id[8];
  for (uint32_t n = 1; n <= committed; ++n) {
    crashRecordId(static_cast<int>(n % kCrashRecords), id);
    CHECK(saveRecord(v, kCrashDir, id, n, buf).ok);
  }
}

void test_crash_clean() {
  for (Style style : {Style::Lfs, Style::Fat}) {
    TestEnv env;
    FakeFs fs;
    FakeVolume v("x", style, fs, env);
    v.mount();
    uint8_t buf[kRecordMax];
    fill(v, 5, buf);  // c1..c5 written, c6, c7, c0 not yet
    CrashCheck c = checkCrash(v, 5, env, buf);
    CHECK(c.verdict == Verdict::Ok);
    CHECK(c.inFlight == 6);
    CHECK(c.counts[static_cast<int>(RecState::Intact)] == 5);
    CHECK(c.counts[static_cast<int>(RecState::Unwritten)] == 3);
    CHECK(c.tmpLeft == 0 && c.extras == 0);
    fill(v, 0, buf);
    // Continue to 20: every record written.
    char id[8];
    for (uint32_t n = 6; n <= 20; ++n) {
      crashRecordId(static_cast<int>(n % kCrashRecords), id);
      CHECK(saveRecord(v, kCrashDir, id, n, buf).ok);
    }
    c = checkCrash(v, 20, env, buf);
    CHECK(c.verdict == Verdict::Ok && c.counts[static_cast<int>(RecState::Intact)] == 7 &&
          c.counts[static_cast<int>(RecState::Old)] == 1);
    CHECK(fs.files.size() == kCrashRecords);  // no temps left by a clean save
  }
}

// Interrupts the save of record (committed + 1) at each of its mutating
// calls, for both styles, checks what the next boot finds, repairs, and
// checks that the repair leaves every record at its committed revision.
void test_crash_cut_everywhere() {
  int verdicts[2][4] = {};
  int states[2][kRecStateCount] = {};
  for (Style style : {Style::Lfs, Style::Fat}) {
    const int si = style == Style::Lfs ? 0 : 1;
    // A save is 2 mutating calls on littlefs (write, rename) and 3 on FAT
    // (write, remove, rename) once the record exists.
    for (uint32_t committed : {3u, 7u, 8u, 40u}) {
      for (int cut = 0; cut < 3; ++cut) {
        // A FAT save of a record that does not exist yet has no remove.
        const bool existed = expectedRev(static_cast<int>((committed + 1) % kCrashRecords), committed) != 0;
        if (cut >= (style == Style::Lfs ? 2 : existed ? 3 : 2)) continue;
        for (int variant = 0; variant < 3; ++variant) {
          TestEnv env;
          FakeFs fs;
          uint8_t buf[kRecordMax];
          {
            FakeVolume v("x", style, fs, env);
            v.mount();
            fill(v, committed, buf);
            v.cutAt = v.mutations + cut;
            v.tornBytes = variant == 0 ? 0 : variant == 1 ? 37 : 700;
            v.renameLands = variant == 2;
            char id[8];
            const uint32_t n = committed + 1;
            crashRecordId(static_cast<int>(n % kCrashRecords), id);
            CHECK(!saveRecord(v, kCrashDir, id, n, buf).ok);
            CHECK(v.dead);
          }
          FakeVolume next("x", style, fs, env);  // the next boot
          next.mount();
          const CrashCheck c = checkCrash(next, committed, env, buf);
          ++verdicts[si][static_cast<int>(c.verdict)];
          for (int k = 0; k < kRecStateCount; ++k) states[si][k] += c.counts[k];
          // Every record other than the one being saved is untouched.
          for (int i = 0; i < kCrashRecords; ++i) {
            if (i == c.inFlight) continue;
            CHECK(c.recs[i].state == RecState::Intact || c.recs[i].state == RecState::Unwritten);
          }
          const RecordCheck& r = c.recs[c.inFlight];
          if (style == Style::Lfs) {
            // littlefs: the old or the new version, never anything else.
            CHECK(c.verdict == Verdict::Ok);
            CHECK(r.state == RecState::Old || r.state == RecState::New || r.state == RecState::Unwritten);
          } else {
            // FAT: never damaged. The remove-then-rename gap leaves the record
            // missing with a complete temp: recoverable.
            CHECK(c.verdict == Verdict::Ok || c.verdict == Verdict::Recoverable);
            if (c.verdict == Verdict::Recoverable) CHECK(r.state == RecState::Missing && r.tmpUsable);
          }
          logCrashCheck(c, "x", env);
          CHECK(repairCrash(next, c, env, buf));
          const CrashCheck after = checkCrash(next, committed, env, buf);
          CHECK(after.verdict == Verdict::Ok && after.tmpLeft == 0);
          CHECK(after.recs[after.inFlight].state == RecState::Old ||
                after.recs[after.inFlight].state == RecState::Unwritten);
        }
      }
    }
  }
  // Both styles produced more than one outcome, so the cuts landed in
  // different places.
  CHECK(states[0][static_cast<int>(RecState::Old)] > 0 && states[0][static_cast<int>(RecState::New)] > 0);
  CHECK(verdicts[1][static_cast<int>(Verdict::Recoverable)] > 0 && verdicts[1][static_cast<int>(Verdict::Ok)] > 0);
  CHECK(verdicts[0][static_cast<int>(Verdict::Damaged)] == 0 && verdicts[1][static_cast<int>(Verdict::Damaged)] == 0);
}

// The checker reports what a store must not do.
void test_crash_detects_damage() {
  TestEnv env;
  FakeFs fs;
  uint8_t buf[kRecordMax];
  FakeVolume v("x", Style::Fat, fs, env);
  v.mount();
  fill(v, 30, buf);
  // A committed save lost (c3 back at 19, not 27), a torn record (c4),
  // a missing record (c5) with no temp, and a stray file.
  makeRecord("c3", 19, buf, kRecordMax);
  fs.files["crash/c3.txt"] = std::vector<uint8_t>(buf, buf + makeRecord("c3", 19, buf, kRecordMax));
  fs.files["crash/c4.txt"].resize(100);
  fs.files.erase("crash/c5.txt");
  fs.files["crash/junk.bin"] = {1};
  CrashCheck c = checkCrash(v, 30, env, buf);
  CHECK(c.verdict == Verdict::Damaged);
  CHECK(c.recs[3].state == RecState::Stale && c.recs[3].foundRev == 19 && c.recs[3].expectRev == 27);
  CHECK(c.recs[4].state == RecState::Torn && c.recs[4].check == Check::BadHash);
  CHECK(c.recs[5].state == RecState::Missing && !c.recs[5].tmp);
  CHECK(c.extras == 1);
  logCrashCheck(c, "card", env);
  CHECK(contains(env.lines, "verdict=damaged committed=30 in_flight=c7"));
  CHECK(contains(env.lines, "id=c3 state=stale check=valid found_rev=19 expect_rev=27"));
  CHECK(contains(env.lines, "id=c5 state=missing check=none"));
  CHECK(repairCrash(v, c, env, buf));
  CHECK(!fs.files.count("crash/junk.bin"));
  c = checkCrash(v, 30, env, buf);
  CHECK(c.verdict == Verdict::Ok && c.extras == 0);

  // A record newer than any save started, and one with another record's id.
  fs.files["crash/c1.txt"] = std::vector<uint8_t>(buf, buf + makeRecord("c1", 33, buf, kRecordMax));
  fs.files["crash/c2.txt"] = std::vector<uint8_t>(buf, buf + makeRecord("c6", 26, buf, kRecordMax));
  c = checkCrash(v, 30, env, buf);
  CHECK(c.recs[1].state == RecState::Future);
  CHECK(c.recs[2].state == RecState::Torn && c.recs[2].check == Check::BadHeader);
  CHECK(c.verdict == Verdict::Damaged);

  // A torn record whose temp holds the committed revision is recoverable.
  repairCrash(v, c, env, buf);
  fs.files["crash/c2.txt"].resize(50);
  fs.files["crash/c2.tmp"] = std::vector<uint8_t>(buf, buf + makeRecord("c2", 26, buf, kRecordMax));
  c = checkCrash(v, 30, env, buf);
  CHECK(c.recs[2].state == RecState::Torn && c.recs[2].tmpUsable && c.verdict == Verdict::Recoverable);

  // Not mounted.
  FakeVolume off("x", Style::Fat, fs, env);
  CHECK(checkCrash(off, 30, env, buf).verdict == Verdict::NotMounted);
  CHECK(!repairCrash(off, c, env, buf));
}

// ---- FAT images ----------------------------------------------------------------------------

// A sparse FAT volume built for the tests: sectors not written read as zeros.
class FatImage {
 public:
  storage::FsType type;
  uint32_t vol = 0, spc = 1, reserved = 1, fats = 2, rootEntries = 512, fatSz = 0, total = 0, clusters = 0;
  uint32_t rootStart = 0, rootSectors = 0, dataStart = 0, rootCluster = 2, next = 2;
  std::map<uint32_t, std::array<uint8_t, 512>> sec;
  bool failReads = false;

  FatImage(storage::FsType t, uint32_t totalSectors, uint32_t mbrLba = 0) : type(t), vol(mbrLba), total(totalSectors) {
    if (t == storage::FsType::Fat32) {
      reserved = 32;
      rootEntries = 0;
    }
    rootSectors = (rootEntries * 32 + 511) / 512;
    const uint32_t per = t == storage::FsType::Fat12 ? 3 : t == storage::FsType::Fat16 ? 4 : 8;  // half-bytes
    for (fatSz = 1;; ++fatSz) {
      clusters = (total - reserved - rootSectors - fats * fatSz) / spc;
      if ((static_cast<uint64_t>(clusters) + 2) * per / 2 <= fatSz * 512ull) break;
    }
    rootStart = vol + reserved + fats * fatSz;
    dataStart = rootStart + rootSectors;
    uint8_t* b = s(vol);
    b[0] = 0xEB, b[1] = 0x3C, b[2] = 0x90;
    std::memcpy(b + 3, "MSWIN4.1", 8);
    put16(b + 11, 512);
    b[13] = static_cast<uint8_t>(spc);
    put16(b + 14, static_cast<uint16_t>(reserved));
    b[16] = static_cast<uint8_t>(fats);
    put16(b + 17, static_cast<uint16_t>(rootEntries));
    if (total < 65536) {
      put16(b + 19, static_cast<uint16_t>(total));
    } else {
      put32(b + 32, total);
    }
    b[21] = 0xF8;
    if (t == storage::FsType::Fat32) {
      put32(b + 36, fatSz);
      put32(b + 44, rootCluster);
      put16(b + 48, 1);
      uint8_t* fi = s(vol + 1);
      put32(fi, 0x41615252u);
      put32(fi + 484, 0x61417272u);
      put32(fi + 488, 1234);
      fi[510] = 0x55, fi[511] = 0xAA;
    } else {
      put16(b + 22, static_cast<uint16_t>(fatSz));
    }
    b[510] = 0x55, b[511] = 0xAA;
    if (mbrLba) {
      uint8_t* m = s(0);
      m[446 + 4] = t == storage::FsType::Fat32 ? 0x0C : 0x06;
      put32(m + 446 + 8, mbrLba);
      put32(m + 446 + 12, total);
      m[510] = 0x55, m[511] = 0xAA;
    }
    setEntry(0, 0x0FFFFFF8u & mask());
    setEntry(1, mask());
    if (t == storage::FsType::Fat32) {
      setEntry(rootCluster, mask());
      next = 3;
    }
  }

  uint32_t mask() const {
    return type == storage::FsType::Fat12 ? 0xFFF : type == storage::FsType::Fat16 ? 0xFFFF : 0x0FFFFFFF;
  }
  uint32_t eoc() const { return mask(); }

  static bool read(void* ctx, uint32_t lba, uint8_t* out) {
    FatImage& im = *static_cast<FatImage*>(ctx);
    if (im.failReads) return false;
    auto it = im.sec.find(lba);
    if (it == im.sec.end()) {
      std::memset(out, 0, 512);
    } else {
      std::memcpy(out, it->second.data(), 512);
    }
    return true;
  }

  // Sets a FAT entry in the first copy, and in the second unless told not to.
  void setEntry(uint32_t c, uint32_t v, bool both = true) {
    for (uint32_t f = 0; f < (both ? fats : 1); ++f) {
      const uint32_t base = vol + reserved + f * fatSz;
      if (type == storage::FsType::Fat12) {
        const uint32_t off = c + c / 2;
        for (int k = 0; k < 2; ++k) {
          uint8_t& byte = s(base + (off + k) / 512)[(off + k) % 512];
          if (c & 1) {
            byte = k == 0 ? static_cast<uint8_t>((byte & 0x0F) | (v << 4 & 0xF0)) : static_cast<uint8_t>(v >> 4);
          } else {
            byte = k == 0 ? static_cast<uint8_t>(v) : static_cast<uint8_t>((byte & 0xF0) | (v >> 8 & 0x0F));
          }
        }
      } else if (type == storage::FsType::Fat16) {
        const uint32_t off = c * 2;
        put16(s(base + off / 512) + off % 512, static_cast<uint16_t>(v));
      } else {
        const uint32_t off = c * 4;
        put32(s(base + off / 512) + off % 512, v);
      }
    }
  }

  // A chain of n fresh clusters. Returns its first, 0 for n == 0.
  uint32_t alloc(uint32_t n) {
    if (n == 0) return 0;
    const uint32_t first = next;
    for (uint32_t i = 0; i < n; ++i) setEntry(next + i, i + 1 == n ? eoc() : next + i + 1);
    next += n;
    return first;
  }

  // Writes a folder entry into `dir` (0: the root).
  void entry(uint32_t dir, const char* name83, uint8_t attr, uint32_t start, uint32_t size) {
    const uint32_t first = dir == 0 ? (type == storage::FsType::Fat32 ? dataStart + (rootCluster - 2) * spc : rootStart)
                                    : dataStart + (dir - 2) * spc;
    for (uint32_t sct = first;; ++sct) {
      uint8_t* b = s(sct);
      for (int j = 0; j < 16; ++j) {
        uint8_t* e = b + 32 * j;
        if (e[0] != 0) continue;
        std::memset(e, ' ', 11);
        std::memcpy(e, name83, std::strlen(name83) < 11 ? std::strlen(name83) : 11);
        e[11] = attr;
        put16(e + 26, static_cast<uint16_t>(start));
        put16(e + 20, static_cast<uint16_t>(start >> 16));
        put32(e + 28, size);
        return;
      }
    }
  }

  uint32_t file(uint32_t dir, const char* name83, uint32_t size) {
    const uint32_t cb = spc * 512;
    const uint32_t start = alloc((size + cb - 1) / cb);
    entry(dir, name83, 0x20, start, size);
    return start;
  }
  uint32_t folder(uint32_t dir, const char* name83) {
    const uint32_t start = alloc(1);
    entry(dir, name83, 0x10, start, 0);
    entry(start, ".", 0x10, start, 0);
    entry(start, "..", 0x10, dir, 0);
    return start;
  }

 private:
  uint8_t* s(uint32_t lba) {
    auto it = sec.find(lba);
    if (it == sec.end()) it = sec.emplace(lba, std::array<uint8_t, 512>{}).first;
    return it->second.data();
  }
  static void put16(uint8_t* p, uint16_t v) { p[0] = static_cast<uint8_t>(v), p[1] = static_cast<uint8_t>(v >> 8); }
  static void put32(uint8_t* p, uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
  }
};

// A volume with a few files, a folder with more, a long-name part and a
// deleted entry, all consistent.
void populate(FatImage& im) {
  im.entry(0, "CARD       ", 0x08, 0, 0);  // the volume label
  im.file(0, "README  TXT", 1500);
  im.file(0, "EMPTY   TXT", 0);
  const uint32_t d = im.folder(0, "X4-PRO~1");
  im.entry(0, "\x41p\0r\0o\0", 0x0F, 0, 0);  // a long-name part
  im.file(d, "R0001   TXT", 700);
  im.file(d, "R0002   TXT", 2600);
  im.entry(d, "\xE5" "OLD    TXT", 0x20, 0, 0);
  const uint32_t sub = im.folder(d, "PROBE");
  im.file(sub, "C1      TXT", 512);
}

void test_fat_check() {
  struct Case {
    storage::FsType type;
    uint32_t total;
    uint32_t mbr;
  };
  const Case cases[] = {{storage::FsType::Fat12, 2048, 0},
                        {storage::FsType::Fat16, 20000, 0},
                        {storage::FsType::Fat16, 20000, 63},
                        {storage::FsType::Fat32, 70000, 2048}};
  for (const Case& k : cases) {
    TestEnv env;
    {
      FatImage im(k.type, k.total, k.mbr);
      CHECK(storage::bootSectorType(im.sec[k.mbr].data()) == k.type);
      populate(im);
      const FatReport r = checkFat(FatImage::read, &im, env);
      CHECK(std::strcmp(r.result, "ok") == 0);
      CHECK(std::strcmp(r.fs, storage::fsTypeName(k.type)) == 0);
      CHECK(r.volumeLba == k.mbr);
      CHECK(r.clusters == im.clusters);
      CHECK(r.files == 5 && r.dirs == 2);
      CHECK(r.lost == 0 && r.lostChains == 0 && r.crossLinked == 0 && r.badChains == 0 && r.sizeMismatch == 0);
      CHECK(r.invalid == 0 && r.fatCopyDiffSectors == 0 && r.fats == 2);
      CHECK(r.used == r.referenced && r.used + r.free == r.clusters);
      CHECK(r.fsinfoFree == (k.type == storage::FsType::Fat32 ? 1234 : -1));
      logFatReport(r, env);
      CHECK(contains(env.lines, "sprobe: fat check result=ok fs="));
    }
    {
      // Lost clusters: a 3-cluster chain and a single cluster in no folder
      // (a write cut before its folder entry), a file whose chain is shorter
      // than its size, a cross-link, and a chain that runs into a free
      // entry, with the second FAT copy left behind.
      FatImage im(k.type, k.total, k.mbr);
      populate(im);
      im.alloc(3);
      im.alloc(1);
      const uint32_t f = im.file(0, "SHORT   TXT", 512);
      im.entry(0, "LIAR    TXT", 0x20, f, 5000);  // shares SHORT's cluster, claims more
      const uint32_t g = im.alloc(2);
      im.setEntry(g + 1, g + 10, false);  // FAT1 only: points at a free cluster
      im.entry(0, "BROKEN  TXT", 0x20, g, 1024);
      const FatReport r = checkFat(FatImage::read, &im, env);
      CHECK(std::strcmp(r.result, "ok") == 0);
      CHECK(r.lost == 4 && r.lostChains == 2);
      CHECK(r.crossLinked == 1);
      CHECK(r.sizeMismatch == 1);  // LIAR; BROKEN's chain is cut short, which counts as a bad chain
      CHECK(r.badChains == 1);
      CHECK(r.fatCopyDiffSectors == 1);
    }
  }
  TestEnv env;
  {
    // The longest line a big card can give still fits the log buffer whole.
    FatReport big;
    big.result = "ok";
    big.fs = "FAT32";
    big.volumeLba = big.clusterBytes = big.clusters = big.used = big.free = big.bad = big.invalid = 4000000000u;
    big.referenced = big.lost = big.lostChains = big.crossLinked = big.badChains = big.sizeMismatch = 4000000000u;
    big.files = big.dirs = big.fatCopyDiffSectors = big.sectorsRead = big.ms = 4000000000u;
    big.fsinfoFree = 4000000000;
    logFatReport(big, env);
    CHECK(env.lines.back().size() < 511 && env.lines.back().find(" ms=4000000000") != std::string::npos);
  }
  {
    FatImage im(storage::FsType::Fat16, 20000);
    im.failReads = true;
    CHECK(std::strcmp(checkFat(FatImage::read, &im, env).result, "read_failed") == 0);
  }
  {
    FatImage im(storage::FsType::Fat16, 20000);
    im.sec.clear();
    CHECK(std::strcmp(checkFat(FatImage::read, &im, env).result, "not_fat") == 0);
  }
  {
    FatImage im(storage::FsType::Fat32, 70000);
    CHECK(std::strcmp(checkFat(FatImage::read, &im, env, 4096).result, "too_big") == 0);
  }
}

// ---- Clock --------------------------------------------------------------------------------

void test_rtc() {
  RtcTime t;
  CHECK(parseRtcTime("2026-11-29 15:04:05", t));
  CHECK(t.year == 2026 && t.month == 11 && t.day == 29 && t.hour == 15 && t.minute == 4 && t.second == 5);
  CHECK(t.weekday == 0);  // a Sunday
  CHECK(parseRtcTime("2028-02-29T23:59:59", t));
  CHECK(!parseRtcTime("2027-02-29 00:00:00", t));
  CHECK(!parseRtcTime("2026-13-01 00:00:00", t));
  CHECK(!parseRtcTime("2026-11-29 24:00:00", t));
  CHECK(!parseRtcTime("2026-11-29", t));
  CHECK(!parseRtcTime("1999-12-31 23:59:59", t));
  CHECK(!parseRtcTime("2026-11-29 15:04:05x", t));

  CHECK(parseBuildTime("Nov 29 2026", "15:04:05", t) && t.month == 11 && t.day == 29 && t.year == 2026);
  CHECK(parseBuildTime("Feb  9 2027", "01:02:03", t) && t.month == 2 && t.day == 9 && t.hour == 1);
  CHECK(!parseBuildTime("Foo 29 2026", "15:04:05", t));

  CHECK(weekdayOf(2000, 1, 1) == 6);  // a Saturday
  CHECK(weekdayOf(2024, 2, 29) == 4);
  RtcTime last;
  CHECK(parseRtcTime("2099-12-31 23:59:59", last));
  for (int64_t s = 0; s <= secondsSince2000(last); s += 86400 * 13 + 3607) {
    const RtcTime r = fromSecondsSince2000(s);
    CHECK(validTime(r));
    CHECK(secondsSince2000(r) == s);
    CHECK(r.weekday == weekdayOf(r.year, r.month, r.day));
  }

  // Encode and decode through the registers.
  parseRtcTime("2026-11-29 15:04:05", t);
  uint8_t regs[kRtcRegisterCount] = {};
  encodeRtcTime(t, regs + 2);
  CHECK(regs[2] == 0x05 && regs[3] == 0x04 && regs[4] == 0x15 && regs[5] == 0x29 && regs[6] == 0 && regs[7] == 0x11 &&
        regs[8] == 0x26);
  RtcRead r = decodeRtc(regs);
  CHECK(r.valid && !r.voltageLow && !r.stopped && secondsSince2000(r.time) == secondsSince2000(t));
  regs[2] |= 0x80;  // VL
  regs[0] |= kRtcStopBit;
  regs[7] |= 0x80;  // century
  // Unused bits in the hour, day and weekday registers are ignored.
  regs[4] |= 0xC0;
  r = decodeRtc(regs);
  CHECK(r.valid && r.voltageLow && r.stopped && r.century && r.time.hour == 15);
  regs[3] = 0x6A;  // not BCD
  CHECK(!decodeRtc(regs).valid);
  uint8_t zero[kRtcRegisterCount] = {};
  CHECK(!decodeRtc(zero).valid);  // day 0, month 0

  CHECK(std::strcmp(i2cDeviceName(0x51, 0x5D, 0x14, 0x51, 0x63), "rtc") == 0);
  CHECK(std::strcmp(i2cDeviceName(0x14, 0x5D, 0x14, 0x51, 0x63), "gt911") == 0);
  CHECK(std::strcmp(i2cDeviceName(0x63, 0x5D, 0x14, 0x51, 0x63), "gauge") == 0);
  CHECK(i2cDeviceName(0x20, 0x5D, 0x14, 0x51, 0x63) == nullptr);
}

// ---- The probe on a fake device ---------------------------------------------------------------

constexpr int kWidthBytes = probe::kPanelW / 8;
constexpr size_t kFbBytes = static_cast<size_t>(kWidthBytes) * probe::kPanelH;

// What survives a reset: both volumes, NVS and the clock chip.
struct Persisted {
  FakeFs lfs, card;
  std::map<std::string, uint32_t> nvs;
  uint8_t rtc[kRtcRegisterCount] = {};
  bool rtcPresent = true;
  bool cardPresent = true;
  bool lfsFormatted = false;
};

class FakeDevice : public Device {
 public:
  explicit FakeDevice(Persisted& p, uint32_t startMs = 1000)
      : p_(p), lfsVol_("lfs", Style::Lfs, p.lfs, env_), cardVol_("card", Style::Fat, p.card, env_),
        image_(storage::FsType::Fat16, 20000), fb_(kFbBytes, 0xFF) {
    env_.us = static_cast<uint64_t>(startMs) * 1000;
    lfsVol_.mountOk = p.lfsFormatted;
    cardVol_.mountOk = p.cardPresent;
    populate(image_);
    status_.checked = true;
    status_.present = p.cardPresent;
    status_.mounted = p.cardPresent;
    status_.reason = p.cardPresent ? "none" : "no_card";
    status_.fs = storage::FsType::Fat16;
    status_.sizeBytes = 1950ull << 20;
    status_.freeBytes = 1900ull << 20;
  }

  TestEnv env_;
  ScratchState scratchState{true, ""};
  int refreshes = 0, fullRefreshes = 0;
  bool restarted = false;
  int formats = 0;

  FakeVolume& lfsFake() { return lfsVol_; }
  FakeVolume& cardFake() { return cardVol_; }
  std::vector<std::string>& lines() { return env_.lines; }

  uint64_t nowUs() override { return env_.us; }
  void log(const char* line) override { env_.lines.emplace_back(line); }
  uint32_t nowMs() override { return static_cast<uint32_t>(env_.us / 1000); }
  uint8_t* frameBuffer() override { return fb_.data(); }
  int widthBytes() override { return kWidthBytes; }
  void refresh(bool full) override {
    ++refreshes;
    if (full) ++fullRefreshes;
    env_.us += full ? 1600000 : 600000;
  }
  Volume& lfs() override { return lfsVol_; }
  Volume& card() override { return cardVol_; }
  ScratchState scratch() override { return scratchState; }
  bool formatLfs() override {
    if (!scratchState.allowed) return false;
    ++formats;
    lfsVol_.unmount();
    p_.lfs = FakeFs{};
    p_.lfsFormatted = true;
    lfsVol_.mountOk = true;
    env_.lines.emplace_back("sprobe: lfs format offset=0x1f0000 size=0x600000 ok=1");
    return true;
  }
  const storage::CardStatus& cardStatus() override { return status_; }
  bool readCardSector(uint32_t lba, uint8_t* out) override {
    return cardVol_.mounted() && FatImage::read(&image_, lba, out);
  }
  bool nvsGet(const char* key, uint32_t& value) override {
    auto it = p_.nvs.find(key);
    if (it == p_.nvs.end()) return false;
    value = it->second;
    return true;
  }
  bool nvsSet(const char* key, uint32_t value) override {
    env_.us += 4000;
    p_.nvs[key] = value;
    return true;
  }
  void nvsErase(const char* key) override { p_.nvs.erase(key); }
  bool i2cProbe(uint8_t addr) override { return addr == 0x14 || addr == 0x63 || (addr == 0x51 && p_.rtcPresent); }
  bool i2cRead(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) override {
    if (addr != 0x51 || !p_.rtcPresent || reg + n > kRtcRegisterCount) return false;
    std::memcpy(buf, p_.rtc + reg, n);
    return true;
  }
  bool i2cWrite(uint8_t addr, uint8_t reg, const uint8_t* buf, size_t n) override {
    if (addr != 0x51 || !p_.rtcPresent || reg + n > kRtcRegisterCount) return false;
    std::memcpy(p_.rtc + reg, buf, n);
    return true;
  }
  const char* resetReason() override { return "usb/21"; }
  void restart() override { restarted = true; }

  // Lets the clock chip's time run on by s seconds.
  void advanceClock(int64_t s) {
    const RtcRead r = decodeRtc(p_.rtc);
    if (!r.valid) return;
    encodeRtcTime(fromSecondsSince2000(secondsSince2000(r.time) + s), p_.rtc + 2);
  }

 private:
  Persisted& p_;
  FakeVolume lfsVol_, cardVol_;
  FatImage image_;
  std::vector<uint8_t> fb_;
  storage::CardStatus status_;
};

BusInfo x4Bus() {
  BusInfo b;
  b.sda = 39;
  b.scl = 38;
  b.rtcAddr = 0x51;
  b.touchAddr = 0x5D;
  b.touchAlt = 0x14;
  b.gaugeAddr = 0x63;
  return b;
}

RtcTime buildTime() {
  RtcTime t;
  parseRtcTime("2026-11-29 12:00:00", t);
  return t;
}

void tapButton(Probe& p, Action a) { p.tap(buttonRect(static_cast<int>(a)).center()); }

void savePng(const char* dir, const char* name, FakeDevice& d) {
  if (!dir) return;
  const std::string path = std::string(dir) + "/" + name;
  probe::Canvas c(d.frameBuffer(), kWidthBytes);
  CHECK(probe_png::writePortraitPng(path, c));
}

void test_probe_boot_and_clock(const char* pngDir) {
  Persisted p;
  {
    FakeDevice d(p);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    auto& L = d.lines();
    CHECK(contains(L, "sprobe: boot build=\"b12 abcdef0\" reset=usb/21 scratch_offset=0x1f0000 scratch_size=0x600000 "
                      "scratch=allowed reason=none"));
    // The first boot finds no littlefs: reported, not formatted.
    CHECK(contains(L, "sprobe: volume vol=lfs mounted=0"));
    CHECK(d.formats == 0);
    CHECK(contains(L, "sprobe: volume vol=card mounted=1"));
    CHECK(contains(L, "sprobe: i2c scan sda=39 scl=38 count=3 found=0x14:gt911,0x51:rtc,0x63:gauge"));
    CHECK(contains(L, "sprobe: i2c addresses rtc=0x51 touch=0x5D touch_alt=0x14 gauge=0x63 conflict=0"));
    CHECK(probe.clockFound());
    // An unset chip reads as zeros: found, not valid.
    CHECK(contains(L, "sprobe: clock read why=boot found=1 ok=1 valid=0"));
    CHECK(!contains(L, "sprobe: crash boot"));
    CHECK(d.fullRefreshes == 1);
    CHECK(textOverflows() == 0);
    savePng(pngDir, "storage-probe-boot.png", d);

    tapButton(probe, Action::SetClock);
    CHECK(contains(L, "sprobe: clock set ok=1 source=build to=2026-11-29T12:00:00 readback=2026-11-29T12:00:00 vl=0"));
    CHECK(p.nvs.count("clk_set") == 1);
    d.advanceClock(5);
    tapButton(probe, Action::Restart);
    CHECK(d.restarted);
    CHECK(p.nvs["clk_rst"] == static_cast<uint32_t>(secondsSince2000(buildTime()) + 5));
    CHECK(contains(L, "sprobe: clock restart before=2026-11-29T12:00:05"));
  }
  {
    // The next boot: the chip kept time across the restart.
    FakeDevice d(p);
    d.advanceClock(2);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    CHECK(contains(d.lines(), "sprobe: clock reset_check before=2026-11-29T12:00:05 after=2026-11-29T12:00:07 gap_s=2 "
                              "kept=1"));
    CHECK(probe.resetChecked() && probe.resetGapS() == 2);
    CHECK(p.nvs.count("clk_rst") == 0);
    CHECK(textOverflows() == 0);
  }
  {
    // A chip that lost its time reads as not kept.
    FakeDevice d(p);
    p.nvs["clk_rst"] = static_cast<uint32_t>(secondsSince2000(buildTime()) + 3600);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    CHECK(contains(d.lines(), "gap_s=-3593 kept=0"));
  }
  {
    // No chip at 0x51.
    Persisted q;
    q.rtcPresent = false;
    FakeDevice d(q);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    CHECK(!probe.clockFound());
    CHECK(contains(d.lines(), "found=0x14:gt911,0x63:gauge"));
    CHECK(contains(d.lines(), "sprobe: clock read why=boot found=0 addr=0x51"));
    probe.command("clock set 2026-11-29 10:00:00");
    CHECK(contains(d.lines(), "sprobe: clock set ok=0 reason=not_found"));
    CHECK(textOverflows() == 0);
  }
  {
    // Serial commands for the clock.
    FakeDevice d(p);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    probe.command("clock set 2027-01-02 03:04:05");
    CHECK(contains(d.lines(), "sprobe: clock set ok=1 source=serial to=2027-01-02T03:04:05"));
    probe.command("clock set 2027-02-30 03:04:05");
    CHECK(contains(d.lines(), "sprobe: clock set ok=0 reason=bad_time"));
    probe.command("clock read");
    CHECK(contains(d.lines(), "sprobe: clock read why=request found=1 ok=1 valid=1 time=2027-01-02T03:04:05"));
    // A stopped chip is started by a set.
    p.rtc[0] |= kRtcStopBit;
    probe.command("clock set build");
    CHECK((p.rtc[0] & kRtcStopBit) == 0);
    probe.command("bogus");
    CHECK(contains(d.lines(), "sprobe: command ok=0 reason=unknown"));
    probe.command("help");
    CHECK(contains(d.lines(), "sprobe: help timing"));
  }
}

void test_probe_timing(const char* pngDir) {
  Persisted p;
  FakeDevice d(p);
  Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
  probe.boot();
  tapButton(probe, Action::TimeLfs);
  // The scratch area had no littlefs: the timing test formats it, once.
  CHECK(d.formats == 1);
  for (int i = 0; i < kTimingSizeCount; ++i) CHECK(probe.timing(kVolLfs, i).ok);
  CHECK(contains(d.lines(), "sprobe: summary vol=lfs n=1000 ok=1"));
  probe.command("timing card 500");
  CHECK(!probe.timing(kVolCard, 0).ran && probe.timing(kVolCard, 1).ok && !probe.timing(kVolCard, 2).ran);
  probe.command("timing card 7");
  CHECK(contains(d.lines(), "sprobe: command ok=0 reason=size_not_100_500_1000"));
  probe.command("timing all 100");
  CHECK(probe.timing(kVolCard, 0).ok);
  CHECK(p.lfs.files.empty() && p.card.files.empty());
  CHECK(textOverflows() == 0);
  savePng(pngDir, "storage-probe-timing.png", d);

  // The running screen.
  {
    Persisted q;
    FakeDevice e(q);
    Probe pr(e, "b12 abcdef0", x4Bus(), buildTime());
    e.scratchState = {false, "not_running_from_app1"};
    pr.boot();
    CHECK(contains(e.lines(), "scratch=refused reason=not_running_from_app1"));
    tapButton(pr, Action::TimeLfs);
    CHECK(contains(e.lines(), "sprobe: lfs ok=0 reason=not_running_from_app1"));
    CHECK(e.formats == 0);
    pr.command("lfs format");
    CHECK(e.formats == 0 && contains(e.lines(), "sprobe: lfs format ok=0 reason=not_running_from_app1"));
    CHECK(textOverflows() == 0);
    savePng(pngDir, "storage-probe-refused.png", e);
  }
}

void test_probe_crash(const char* pngDir) {
  Persisted p;
  p.lfsFormatted = true;
  {
    FakeDevice d(p);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    tapButton(probe, Action::Crash);
    CHECK(probe.crashArmed() && p.nvs["armed"] == 1 && p.nvs["seq"] == 0);
    for (int i = 0; i < 50; ++i) probe.tick();
    CHECK(probe.committed() == 50 && p.nvs["seq"] == 50);
    CHECK(countPrefix(d.lines(), "sprobe: crash save n=") == 50);
    CHECK(contains(d.lines(), "sprobe: crash save n=50 id=c2 lfs_us="));
    // Timing is refused while the crash test runs.
    probe.command("timing lfs");
    CHECK(contains(d.lines(), "sprobe: timing ok=0 reason=crash_test_running"));
    // The reset lands inside the card's save of 51: after its old record is
    // removed and before the temp is renamed.
    d.cardFake().cutAt = d.cardFake().mutations + 2;
    probe.tick();
    CHECK(d.cardFake().dead);
    CHECK(probe.committed() == 50);
  }
  {
    FakeDevice d(p);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    auto& L = d.lines();
    CHECK(contains(L, "sprobe: crash boot boot=1 committed=50 armed=1 reset=usb/21"));
    CHECK(contains(L, "sprobe: fat check result=ok fs=FAT16"));
    // littlefs got save 51 whole; the card is missing c3 with its temp complete.
    CHECK(probe.lastCheck(kVolLfs).verdict == Verdict::Ok);
    CHECK(probe.lastCheck(kVolLfs).recs[3].state == RecState::New);
    CHECK(probe.lastCheck(kVolCard).verdict == Verdict::Recoverable);
    CHECK(probe.lastCheck(kVolCard).recs[3].state == RecState::Missing);
    CHECK(contains(L, "sprobe: crash check vol=card verdict=recoverable committed=50 in_flight=c3"));
    CHECK(contains(L, "sprobe: crash record vol=card id=c3 state=missing check=none found_rev=0 expect_rev=43 size=-1 "
                      "tmp=1 tmp_check=valid tmp_rev=51 tmp_usable=1"));
    CHECK(contains(L, "sprobe: crash repair vol=card ok=1 rewritten=1"));
    CHECK(probe.crashArmed());
    CHECK(textOverflows() == 0);
    savePng(pngDir, "storage-probe-crash.png", d);
    // The loop goes on from 51.
    probe.tick();
    CHECK(probe.committed() == 51);
    probe.command("crash report");
    CHECK(contains(L, "sprobe: crash report boot=1 checked=1 armed=1 committed=51"));
    CHECK(contains(L, "sprobe: crash report end"));
    // A check now, with no reset, finds both volumes in order.
    tapButton(probe, Action::CheckNow);
    CHECK(probe.lastCheck(kVolLfs).verdict == Verdict::Ok && probe.lastCheck(kVolCard).verdict == Verdict::Ok);
    tapButton(probe, Action::Crash);
    CHECK(!probe.crashArmed() && p.nvs["armed"] == 0);
    probe.tick();
    CHECK(probe.committed() == 51);
  }
  {
    // A boot after the test stopped still checks, and does not start saving.
    FakeDevice d(p);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    CHECK(probe.crashBoots() == 2 && !probe.crashArmed());
    CHECK(contains(d.lines(), "sprobe: crash check vol=lfs verdict=ok committed=51"));
    probe.tick();
    CHECK(probe.committed() == 51);
    probe.command("crash clear");
    CHECK(p.nvs.count("seq") == 0 && p.card.files.empty() && p.lfs.files.empty());
  }
  {
    // With no card, the crash test does not start.
    Persisted q;
    q.lfsFormatted = true;
    q.cardPresent = false;
    FakeDevice d(q);
    Probe probe(d, "b12 abcdef0", x4Bus(), buildTime());
    probe.boot();
    probe.command("crash start");
    CHECK(!probe.crashArmed() && contains(d.lines(), "sprobe: crash start ok=0 reason=no_card"));
    CHECK(textOverflows() == 0);
  }
}

// Many resets at random points of the loop, as the coordinator's script does.
void test_probe_crash_soak() {
  Persisted p;
  p.lfsFormatted = true;
  {
    FakeDevice d(p);
    Probe probe(d, "b", x4Bus(), buildTime());
    probe.boot();
    probe.command("crash start");
  }
  uint32_t x = 12345;
  int recoverable = 0;
  for (int boot = 1; boot <= 60; ++boot) {
    FakeDevice d(p);
    Probe probe(d, "b", x4Bus(), buildTime());
    probe.boot();
    CHECK(probe.lastCheck(kVolLfs).verdict == Verdict::Ok);
    CHECK(probe.lastCheck(kVolCard).verdict != Verdict::Damaged);
    if (probe.lastCheck(kVolCard).verdict == Verdict::Recoverable) ++recoverable;
    CHECK(probe.crashBoots() == static_cast<uint32_t>(boot));
    x = x * 1103515245u + 12345u;
    const int saves = static_cast<int>(x >> 16) % 7;
    for (int i = 0; i < saves; ++i) probe.tick();
    // Cut one of the next save's calls, on either volume, or the commit.
    x = x * 1103515245u + 12345u;
    const int where = static_cast<int>(x >> 16) % 6;
    FakeVolume& v = where < 2 ? d.lfsFake() : d.cardFake();
    v.cutAt = v.mutations + (where < 2 ? where : where - 2) % 3;
    v.tornBytes = (x >> 8) % 900;
    v.renameLands = (x & 1) != 0;
    probe.tick();
  }
  CHECK(recoverable > 0);
}

}  // namespace

int main(int argc, char** argv) {
  const char* pngDir = argc > 1 ? argv[1] : nullptr;
  test_records();
  test_timing();
  test_expected_rev();
  test_crash_clean();
  test_crash_cut_everywhere();
  test_crash_detects_damage();
  test_fat_check();
  test_rtc();
  test_probe_boot_and_clock(pngDir);
  test_probe_timing(pngDir);
  test_probe_crash(pngDir);
  test_probe_crash_soak();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
