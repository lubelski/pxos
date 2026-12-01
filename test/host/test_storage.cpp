// Host tests for the microSD card's checks (src/storage/card.cpp) against a
// model card (fake_card.h): telling file systems apart from their boot
// sectors, what a check finds in each kind of slot, Test card, the log
// lines, and the two rules for the owner's card: nothing is formatted
// (CardDriver has no call for it) and nothing is written outside the
// project's folder (counted by the model, and checked in every case here).
// Also the check's time limit, and the internal flash's mount policy
// (src/storage/data_mount.cpp) against a model partition: a partition is
// formatted only when every byte of it is 0xFF.
//
// Build and run: scripts/host_test.sh

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../../src/storage/card.h"
#include "../../src/storage/data_mount.h"
#include "fake_card.h"

using namespace storage;
using fake_card::FakeCard;
using fake_card::Mode;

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

std::vector<std::string> lines;
void collect(const char* line) { lines.push_back(line); }

void put16(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}
void put32(uint8_t* p, uint32_t v) {
  put16(p, v & 0xFFFF);
  put16(p + 2, v >> 16);
}

// A FAT boot sector with the given geometry. FAT12 and FAT16 give their
// FAT size and total in the 16-bit fields when they fit, as formatters do.
std::vector<uint8_t> fatBoot(uint32_t total, uint32_t spc, uint32_t reserved, uint32_t fatSize, uint32_t rootEntries) {
  std::vector<uint8_t> s(kSectorBytes, 0);
  s[0] = 0xEB;
  s[1] = 0x3C;
  s[2] = 0x90;
  put16(&s[11], 512);
  s[13] = static_cast<uint8_t>(spc);
  put16(&s[14], reserved);
  s[16] = 2;
  put16(&s[17], rootEntries);
  if (total < 0x10000) {
    put16(&s[19], total);
  } else {
    put32(&s[32], total);
  }
  if (rootEntries) {
    put16(&s[22], fatSize);
  } else {
    put32(&s[36], fatSize);
  }
  s[510] = 0x55;
  s[511] = 0xAA;
  return s;
}

void test_paths() {
  CHECK(insideCardFolder("/pxos"));
  CHECK(insideCardFolder("/pxos/card-test.bin"));
  CHECK(insideCardFolder(kTestFile));
  CHECK(!insideCardFolder(nullptr));
  CHECK(!insideCardFolder(""));
  CHECK(!insideCardFolder("/"));
  CHECK(!insideCardFolder("/DCIM/photo.jpg"));
  CHECK(!insideCardFolder("/pxos-old/file"));
  CHECK(!insideCardFolder("/pxosx"));
  CHECK(!insideCardFolder("/pxos/../DCIM"));
  CHECK(!insideCardFolder("/pxos/.."));
  CHECK(!insideCardFolder("pxos/file"));
  // The folder older builds used is outside: only the check's rename
  // touches it.
  CHECK(!insideCardFolder(kOldCardFolder));
  CHECK(!insideCardFolder("/x4-pro-organizer/store.txt"));
}

void test_boot_sectors() {
  // A 1.44 MB floppy: 2847 clusters, FAT12.
  CHECK(bootSectorType(fatBoot(2880, 1, 1, 9, 224).data()) == FsType::Fat12);
  // 256 MB with 4 KB clusters: about 65,000 clusters, FAT16.
  CHECK(bootSectorType(fatBoot(500000, 8, 4, 245, 512).data()) == FsType::Fat16);
  // The edges of the cluster counts, 4085 and 65525.
  CHECK(bootSectorType(fatBoot(1 + 2 * 12 + 14 + 4084, 1, 1, 12, 224).data()) == FsType::Fat12);
  CHECK(bootSectorType(fatBoot(1 + 2 * 12 + 14 + 4085, 1, 1, 12, 224).data()) == FsType::Fat16);
  CHECK(bootSectorType(fatBoot(32 + 2 * 512 + 65524 * 8, 8, 32, 512, 0).data()) == FsType::Fat16);
  CHECK(bootSectorType(fatBoot(32 + 2 * 512 + 65525 * 8, 8, 32, 512, 0).data()) == FsType::Fat32);
  // A 32 GB card: FAT32.
  CHECK(bootSectorType(fatBoot(62325760, 64, 32, 7608, 0).data()) == FsType::Fat32);

  std::vector<uint8_t> s(kSectorBytes, 0);
  CHECK(bootSectorType(s.data()) == FsType::Unknown);  // blank
  s[510] = 0x55;
  s[511] = 0xAA;
  CHECK(bootSectorType(s.data()) == FsType::Unknown);  // an MBR, not a boot sector
  std::memcpy(&s[3], "EXFAT   ", 8);
  CHECK(bootSectorType(s.data()) == FsType::ExFat);
  std::memcpy(&s[3], "NTFS    ", 8);
  CHECK(bootSectorType(s.data()) == FsType::Ntfs);
  // Broken BPBs are not FAT.
  std::vector<uint8_t> b = fatBoot(62325760, 64, 32, 7608, 0);
  b[13] = 3;  // sectors per cluster not a power of two
  CHECK(bootSectorType(b.data()) == FsType::Unknown);
  b = fatBoot(62325760, 64, 32, 7608, 0);
  put16(&b[11], 500);
  CHECK(bootSectorType(b.data()) == FsType::Unknown);
  b = fatBoot(62325760, 64, 32, 7608, 0);
  b[510] = 0;
  CHECK(bootSectorType(b.data()) == FsType::Unknown);

  CHECK(std::strcmp(fsTypeName(FsType::Fat32), "FAT32") == 0);
  CHECK(std::strcmp(fsTypeName(FsType::ExFat), "exFAT") == 0);
  CHECK(std::strcmp(fsTypeName(FsType::None), "none") == 0);
}

// A check reads only: no folder, no file, nothing outside the folder.
void checkReadOnly(const FakeCard& c) {
  CHECK(c.folders.empty());
  CHECK(c.files.empty());
  CHECK(c.fileWrites == 0);
  CHECK(c.outsideCalls == 0);
}

void test_check_each_card() {
  {
    FakeCard c(Mode::Fat32);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(s.checked && s.present && s.mounted);
    CHECK(std::strcmp(s.reason, "none") == 0);
    CHECK(s.fs == FsType::Fat32);
    CHECK(s.attempts == 1 && c.powerCycles == 1);
    CHECK(s.cardBytes == uint64_t(FakeCard::kCardSectors) * 512);
    CHECK(s.sizeBytes > 0 && s.freeBytes < s.sizeBytes);
    CHECK(s.rootEntries == 3);
    CHECK(c.mounted);  // stays mounted for Test card
    checkReadOnly(c);
    CHECK(lines.size() == 1);
    CHECK(lines[0] ==
          "ui: sd present=1 mount=ok reason=none fs=FAT32 size_mb=30425 free_mb=29196 root_entries=3 mount_ms=273 "
          "card_mb=30436 attempts=1 err=0x0 gave_up=none");
  }
  {
    FakeCard c(Mode::None);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(s.checked && !s.present && !s.mounted);
    CHECK(std::strcmp(s.reason, "no_card") == 0);
    CHECK(s.attempts == kMountAttempts && c.powerCycles == kMountAttempts);
    CHECK(!c.started);  // the slot is released and powered off
    checkReadOnly(c);
    CHECK(lines.size() == 1 && lines[0].rfind("ui: sd present=0 mount=fail reason=no_card fs=none ", 0) == 0);
    CHECK(std::strcmp(s.gaveUp, "attempts") == 0);
    CHECK(lines[0].find(" attempts=4 err=0x0 gave_up=attempts") != std::string::npos);
    CHECK(s.checkMs < kCheckLimitMs);
  }
  {
    FakeCard c(Mode::ExFat);
    Card card(c, collect);
    const CardStatus& s = card.check();
    CHECK(s.present && !s.mounted);
    CHECK(std::strcmp(s.reason, "exfat_unsupported") == 0);
    CHECK(s.fs == FsType::ExFat);
    CHECK(s.cardBytes > 0);
    CHECK(!c.started);
    checkReadOnly(c);
  }
  {
    // The failing mount: a card that answers but does not read. Every
    // attempt is a whole power cycle, init and read.
    FakeCard c(Mode::ReadFail);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(s.present && !s.mounted);
    CHECK(std::strcmp(s.reason, "read_failed") == 0);
    CHECK(s.attempts == kMountAttempts);
    CHECK(s.error == 0x107);
    checkReadOnly(c);
    CHECK(lines.size() == 1 && lines[0].find(" err=0x107") != std::string::npos);
  }
  {
    FakeCard c(Mode::Blank);
    Card card(c, collect);
    const CardStatus& s = card.check();
    CHECK(s.present && !s.mounted);
    CHECK(std::strcmp(s.reason, "no_filesystem") == 0);
    checkReadOnly(c);
  }
  {
    // A second check ends the first mount before it powers the slot again.
    FakeCard c(Mode::Fat32);
    Card card(c, collect);
    card.check();
    card.check();
    CHECK(c.begins == 2 && c.powerCycles == 2);
    CHECK(card.status().mounted);
    checkReadOnly(c);
  }
}

void test_card_test() {
  {
    FakeCard c(Mode::Fat32);
    Card card(c, collect);
    card.check();
    const uint64_t freeBefore = card.status().freeBytes;
    lines.clear();
    const CardTest& t = card.test();
    CHECK(t.ran && t.pass);
    CHECK(std::strcmp(t.reason, "none") == 0);
    CHECK(t.bytes == kTestBytes);
    CHECK(c.fileWrites == 1);
    CHECK(c.files.empty());  // the test file is deleted
    CHECK(c.folders.size() == 1 && c.folders.count(kCardFolder) == 1);
    CHECK(c.outsideCalls == 0);
    CHECK(t.writeMs == 165 && t.readMs == 55);
    CHECK(t.writeKBps() == 387 && t.readKBps() == 1163);
    // The folder now takes a cluster.
    CHECK(card.status().freeBytes == freeBefore - FakeCard::kClusterBytes);
    CHECK(lines.size() == 1);
    CHECK(lines[0] ==
          "ui: sd test pass=1 reason=none bytes=65536 write_ms=165 read_ms=55 write_kbps=387 read_kbps=1163");
    // A second test reuses the folder.
    CHECK(card.test().pass);
    CHECK(c.folders.size() == 1 && c.files.empty() && c.outsideCalls == 0);
  }
  {
    // No card: the test checks the slot first, finds nothing, writes nothing.
    FakeCard c(Mode::None);
    Card card(c, collect);
    card.check();
    const CardTest& t = card.test();
    CHECK(t.ran && !t.pass);
    CHECK(std::strcmp(t.reason, "no_card") == 0);
    CHECK(c.begins == 2);
    checkReadOnly(c);
  }
  {
    // A card put in after boot: Test card finds and mounts it.
    FakeCard c(Mode::None);
    Card card(c, collect);
    card.check();
    c.mode = Mode::Fat32;
    CHECK(card.test().pass);
    CHECK(card.status().mounted);
    CHECK(c.files.empty() && c.outsideCalls == 0);
  }
  {
    // A card taken out after boot: the test fails and the check after it
    // shows the slot empty.
    FakeCard c(Mode::Fat32);
    Card card(c, collect);
    card.check();
    c.mode = Mode::None;
    const CardTest& t = card.test();
    CHECK(!t.pass);
    CHECK(std::strcmp(t.reason, "folder") == 0);
    CHECK(!card.status().present && std::strcmp(card.status().reason, "no_card") == 0);
    CHECK(c.outsideCalls == 0);
  }
  {
    FakeCard c(Mode::WriteFail);
    Card card(c, collect);
    card.check();
    const CardTest& t = card.test();
    CHECK(!t.pass);
    CHECK(std::strcmp(t.reason, "write") == 0);
    CHECK(c.files.empty() && c.outsideCalls == 0);
    CHECK(card.status().mounted);  // checked again: it still mounts
  }
  {
    // A card that does not mount: the test cannot start.
    FakeCard c(Mode::ExFat);
    Card card(c, collect);
    card.check();
    const CardTest& t = card.test();
    CHECK(!t.pass);
    CHECK(std::strcmp(t.reason, "not_mounted") == 0);
    checkReadOnly(c);
  }
  {
    // Bytes that read back wrong: compare fails, and the file is still deleted.
    FakeCard c(Mode::Fat32);
    c.corruptReads = true;
    Card card(c, collect);
    card.check();
    const CardTest& t = card.test();
    CHECK(!t.pass);
    CHECK(std::strcmp(t.reason, "compare") == 0);
    CHECK(c.files.empty() && c.outsideCalls == 0);
  }
  {
    // The model refuses and counts anything outside the folder, as the
    // device driver refuses it (cardPath in sdmmc_card.cpp).
    FakeCard c(Mode::Fat32);
    Card card(c, collect);
    card.check();
    const uint8_t b[4] = {1, 2, 3, 4};
    CHECK(!c.writeFile("/notes.txt", b, 4));
    CHECK(!c.makeFolder("/DCIM"));
    CHECK(!c.removeFile("/pxos/../notes.txt"));
    CHECK(c.outsideCalls == 3 && c.files.empty() && c.folders.empty());
  }
}

// Before the device sleeps the slot is powered off, and the card counts as
// not checked: Test card checks it again after the wake.
void test_power_down() {
  FakeCard c(Mode::Fat32);
  Card card(c, collect);
  card.check();
  CHECK(c.mounted && c.started);
  lines.clear();
  card.powerDown();
  CHECK(!c.mounted && !c.started);
  CHECK(!card.status().checked && !card.status().mounted);
  CHECK(lines.size() == 1 && lines[0] == "ui: sd off was_mounted=1");
  const int cyclesBefore = c.powerCycles;
  const CardTest& t = card.test();
  CHECK(t.pass);
  CHECK(card.status().mounted);
  CHECK(c.powerCycles == cyclesBefore + 1);  // checked again first
  // Powering down a card that was never checked ends nothing that runs.
  FakeCard none(Mode::None);
  Card idle(none, collect);
  lines.clear();
  idle.powerDown();
  CHECK(lines.size() == 1 && lines[0] == "ui: sd off was_mounted=0");
}

void test_formats() {
  char b[32];
  formatBytes(0, b, sizeof(b));
  CHECK(std::strcmp(b, "0 bytes") == 0);
  formatBytes(81920, b, sizeof(b));
  CHECK(std::strcmp(b, "80 KB") == 0);
  formatBytes(12 * 1024 + 900, b, sizeof(b));
  CHECK(std::strcmp(b, "12 KB") == 0);
  formatBytes(512ull << 20, b, sizeof(b));
  CHECK(std::strcmp(b, "512 MB") == 0);
  formatBytes(uint64_t(FakeCard::kCardSectors) * 512, b, sizeof(b));
  CHECK(std::strcmp(b, "29.7 GB") == 0);
  formatSpeed(387, b, sizeof(b));
  CHECK(std::strcmp(b, "387 KB/s") == 0);
  formatSpeed(1163, b, sizeof(b));
  CHECK(std::strcmp(b, "1.1 MB/s") == 0);
  CardTest t;
  CHECK(t.writeKBps() == 0 && t.readKBps() == 0);
  char line[200];
  formatTestLine(t, line, sizeof(line));
  CHECK(std::string(line) == "ui: sd test pass=0 reason=not_run bytes=0 write_ms=0 read_ms=0 write_kbps=0 read_kbps=0");
}

}  // namespace

// The check gives up at kCheckLimitMs whatever the card does, and says so.
void test_check_time_limit() {
  {
    // A card that never finishes initializing: one attempt takes 1.7 s, and
    // a second would start with less than kAttemptMinMs left.
    FakeCard c(Mode::Stall);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(!s.present && !s.mounted);
    CHECK(std::strcmp(s.reason, "no_card") == 0);
    CHECK(std::strcmp(s.gaveUp, "time") == 0);
    CHECK(s.attempts == 1);
    CHECK(s.checkMs <= kCheckLimitMs);
    CHECK(!c.deadlineSet);  // cleared for Test card's own reads and writes
    CHECK(!c.started);
    CHECK(lines.size() == 1 && lines[0].find(" gave_up=time") != std::string::npos);
    checkReadOnly(c);
  }
  {
    // Mounted, but counting the free space would take 5 s: cut at the limit,
    // the card stays mounted, and its size is not known yet.
    FakeCard c(Mode::SlowFat);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(s.present && s.mounted);
    CHECK(std::strcmp(s.reason, "none") == 0);
    CHECK(std::strcmp(s.gaveUp, "time") == 0);
    CHECK(s.sizeBytes == 0 && s.freeBytes == 0 && s.rootEntries == -1);
    CHECK(s.checkMs == kCheckLimitMs);
    CHECK(s.error == 0x107);
    CHECK(c.mounted && !c.deadlineSet);
    checkReadOnly(c);
    // Test card runs without the limit, and counts the space afterwards.
    const CardTest& t = card.test();
    CHECK(t.pass);
    CHECK(card.status().sizeBytes > 0);
    CHECK(c.outsideCalls == 0);
  }
  // Every other model card finishes well inside the limit, without giving up
  // for time.
  for (const Mode m : {Mode::Fat32, Mode::ExFat, Mode::None, Mode::ReadFail, Mode::WriteFail, Mode::Blank}) {
    FakeCard c(m);
    Card card(c, collect);
    const CardStatus& s = card.check();
    CHECK(s.checkMs < kCheckLimitMs);
    CHECK(std::strcmp(s.gaveUp, "time") != 0);
    CHECK(!c.cut);
  }
}

// A model data partition: raw bytes, and a filesystem that mounts or not.
struct FakePartition : DataPartition {
  bool present = true;
  std::vector<uint8_t> bytes = std::vector<uint8_t>(64 * 1024 + 100, 0xFF);  // not a whole number of chunks
  bool hasFs = false;     // mount() succeeds
  bool readFails = false;
  uint32_t readFailAt = 0;
  bool formatFails = false;
  int mounts = 0, formats = 0, reads = 0;
  uint32_t clock = 0;

  bool found() override { return present; }
  uint32_t size() override { return static_cast<uint32_t>(bytes.size()); }
  bool read(uint32_t off, uint8_t* out, size_t len) override {
    ++reads;
    clock += 1;
    if (readFails && off + len > readFailAt) return false;
    if (off + len > bytes.size()) return false;
    std::memcpy(out, bytes.data() + off, len);
    return true;
  }
  bool mount() override {
    ++mounts;
    return hasFs;
  }
  bool formatAndMount() override {
    ++formats;
    if (formatFails) return false;
    // A format only ever happens on erased flash.
    CHECK(std::all_of(bytes.begin(), bytes.end(), [](uint8_t b) { return b == 0xFF; }));
    bytes[0] = 0x00;
    hasFs = true;
    return true;
  }
  uint32_t nowMs() override { return clock; }
};

bool logged(const std::string& prefix) {
  for (const std::string& l : lines)
    if (l.rfind(prefix, 0) == 0) return true;
  return false;
}

void test_data_mount_policy() {
  {
    // A filesystem that mounts is used as it is: nothing read, nothing formatted.
    FakePartition p;
    p.hasFs = true;
    p.bytes[0] = 0x12;
    lines.clear();
    const DataMountResult r = mountData(p, collect);
    CHECK(r.mounted && !r.formatted && !r.scanned);
    CHECK(std::strcmp(r.reason, "none") == 0);
    CHECK(p.formats == 0 && p.reads == 0);
    CHECK(lines.empty());
    CHECK(!r.unreadable());
  }
  {
    // Erased flash: every byte read, then formatted and mounted, and logged.
    FakePartition p;
    lines.clear();
    const DataMountResult r = mountData(p, collect);
    CHECK(r.mounted && r.formatted && r.scanned);
    CHECK(std::strcmp(r.reason, "formatted_blank") == 0);
    CHECK(r.scannedBytes == p.size());
    CHECK(p.formats == 1);
    CHECK(logged("ui: storage blank_check blank=1 read_ok=1 scanned=65636 size=65636 first_data=0x0 "));
    CHECK(logged("ui: storage formatted reason=blank"));
    CHECK(!r.unreadable());
    // The next boot mounts what that made, as it is.
    lines.clear();
    const DataMountResult again = mountData(p, collect);
    CHECK(again.mounted && !again.formatted && p.formats == 1);
  }
  // One byte that is not 0xFF anywhere, even the very last, keeps it from
  // being formatted.
  for (const uint32_t at : {0u, 1u, 4095u, 4096u, 40000u, 65635u}) {
    FakePartition p;
    p.bytes[at] = 0xFE;
    lines.clear();
    const DataMountResult r = mountData(p, collect);
    CHECK(!r.mounted && !r.formatted && r.scanned);
    CHECK(std::strcmp(r.reason, "not_blank") == 0);
    CHECK(r.firstData == at);
    CHECK(p.formats == 0);
    CHECK(r.unreadable());
    char want[64];
    std::snprintf(want, sizeof(want), " first_data=0x%x ", at);
    CHECK(lines.size() == 2 && lines[0].find(want) != std::string::npos && lines[0].find(" blank=0 ") != std::string::npos);
    CHECK(lines[1] == "ui: storage not_formatted reason=not_blank");
    // It stops reading at the chunk that held the byte.
    CHECK(r.scannedBytes == std::min<uint32_t>(p.size(), (at / kBlankScanChunk + 1) * kBlankScanChunk));
  }
  {
    // A read error part way: not known to be blank, so not formatted.
    FakePartition p;
    p.readFails = true;
    p.readFailAt = 20000;
    lines.clear();
    const DataMountResult r = mountData(p, collect);
    CHECK(!r.mounted && !r.formatted);
    CHECK(std::strcmp(r.reason, "read_failed") == 0);
    CHECK(p.formats == 0 && r.unreadable());
    CHECK(logged("ui: storage blank_check blank=0 read_ok=0 "));
    CHECK(logged("ui: storage not_formatted reason=read_failed"));
  }
  {
    // No such partition in the table (an old table): nothing to read or write.
    FakePartition p;
    p.present = false;
    lines.clear();
    const DataMountResult r = mountData(p, collect);
    CHECK(!r.mounted && std::strcmp(r.reason, "no_partition") == 0);
    CHECK(p.mounts == 0 && p.reads == 0 && p.formats == 0);
    CHECK(lines.size() == 1 && lines[0] == "ui: storage not_formatted reason=no_partition");
  }
  {
    // Blank, but the format fails.
    FakePartition p;
    p.formatFails = true;
    lines.clear();
    const DataMountResult r = mountData(p, collect);
    CHECK(!r.mounted && std::strcmp(r.reason, "format_failed") == 0 && r.unreadable());
    CHECK(logged("ui: storage not_formatted reason=format_failed"));
  }
  {
    // A filesystem that once mounted and is now damaged is not blank: the
    // superblock's bytes are still there. Left alone.
    FakePartition p;
    p.hasFs = true;
    p.bytes[0] = 0x00;
    CHECK(mountData(p, collect).mounted);
    p.hasFs = false;  // damaged
    const DataMountResult r = mountData(p, collect);
    CHECK(!r.mounted && std::strcmp(r.reason, "not_blank") == 0 && p.formats == 0);
  }
}

// The folder older builds used, /x4-pro-organizer, and its move to /pxos
// at the check (Card::moveOldFolder).

// A card as an older build left it, under `root`: the store's id, the
// categories, a memo, and a snapshot.
void putOldTree(FakeCard& c, const std::string& root, const std::string& tag) {
  const auto file = [&](const std::string& p, const std::string& text) {
    c.files[root + p].assign(text.begin(), text.end());
  };
  for (const char* f : {"", "/memos", "/backups", "/backups/0001-2026-11-29"}) c.folders.insert(root + f);
  file("/store.txt", "x4-pro-organizer store\nid: 5eed0001\n");
  file("/categories.txt", "x4-pro-organizer categories\nmemos: Personal\n");
  file("/memos/00000001.txt", "id: 00000001\nrev: 1\n\n" + tag + "\n");
  file("/backups/0001-2026-11-29/snapshot.txt", "x4-pro-organizer snapshot 1\nstore: 5eed0001\n");
}

// The files under `root`, by their path below it.
std::map<std::string, std::vector<uint8_t>> filesUnder(const FakeCard& c, const std::string& root) {
  std::map<std::string, std::vector<uint8_t>> out;
  for (const auto& [p, b] : c.files)
    if (p.compare(0, root.size() + 1, root + "/") == 0) out[p.substr(root.size())] = b;
  return out;
}
size_t foldersUnder(const FakeCard& c, const std::string& root) {
  size_t n = 0;
  for (const std::string& f : c.folders)
    if (f == root || f.compare(0, root.size() + 1, root + "/") == 0) ++n;
  return n;
}

void test_old_folder() {
  const std::string oldRoot = kOldCardFolder, newRoot = kCardFolder;
  {
    // A new card: nothing to move, no line, no rename.
    FakeCard c(Mode::Fat32);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(s.mounted && std::strcmp(s.oldFolder, "none") == 0);
    CHECK(lines.size() == 1 && c.folderRenames == 0 && c.writeOps == 0);
  }
  {
    // An older build's card: everything is under /pxos afterwards, byte
    // for byte, and nothing is left under the old name.
    FakeCard c(Mode::Fat32);
    putOldTree(c, oldRoot, "mine");
    const auto before = filesUnder(c, oldRoot);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(s.mounted && std::strcmp(s.reason, "none") == 0);
    CHECK(std::strcmp(s.oldFolder, "moved") == 0);
    CHECK(filesUnder(c, newRoot) == before && before.size() == 4);
    CHECK(filesUnder(c, oldRoot).empty() && foldersUnder(c, oldRoot) == 0);
    CHECK(foldersUnder(c, newRoot) == 4);
    CHECK(c.folderRenames == 1 && c.outsideCalls == 0);
    CHECK(lines.size() == 2 && lines[1] == "ui: sd folder old=moved");
    // The next check finds nothing to move.
    lines.clear();
    CHECK(std::strcmp(card.check().oldFolder, "none") == 0 && lines.size() == 1 && c.folderRenames == 1);
    // Test card writes into the moved folder.
    CHECK(card.test().pass && c.outsideCalls == 0);
  }
  {
    // Both folders, with different files: /pxos is used, and the old
    // folder is left exactly as it was, Test card included.
    FakeCard c(Mode::Fat32);
    putOldTree(c, oldRoot, "older");
    putOldTree(c, newRoot, "newer");
    const auto oldBefore = filesUnder(c, oldRoot), newBefore = filesUnder(c, newRoot);
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(s.mounted && std::strcmp(s.oldFolder, "kept") == 0);
    CHECK(lines.size() == 2 && lines[1] == "ui: sd folder old=kept");
    CHECK(card.test().pass);
    CHECK(filesUnder(c, oldRoot) == oldBefore && filesUnder(c, newRoot) == newBefore);
    CHECK(foldersUnder(c, oldRoot) == 4 && c.folderRenames == 0 && c.writeOps == 2 && c.outsideCalls == 0);
  }
  {
    // A power cut before the rename wrote anything (modeled as the rename
    // failing): the card is left unused, so nothing makes /pxos beside the
    // old folder, and the next check moves it.
    FakeCard c(Mode::Fat32);
    putOldTree(c, oldRoot, "mine");
    const auto before = filesUnder(c, oldRoot);
    c.failWriteAt = 1;
    Card card(c, collect);
    lines.clear();
    const CardStatus& s = card.check();
    CHECK(!s.mounted && s.present && std::strcmp(s.reason, "folder_move_failed") == 0);
    CHECK(std::strcmp(s.oldFolder, "failed") == 0 && !c.mounted);
    CHECK(lines.size() == 2 && lines[0].find(" mount=fail reason=folder_move_failed ") != std::string::npos &&
          lines[1] == "ui: sd folder old=failed");
    CHECK(filesUnder(c, oldRoot) == before && foldersUnder(c, newRoot) == 0);
    // Test card checks again first: the move, then the test.
    const CardTest& t = card.test();
    CHECK(t.pass && std::strcmp(card.status().oldFolder, "moved") == 0);
    CHECK(filesUnder(c, newRoot) == before && foldersUnder(c, oldRoot) == 0);
  }
  {
    // A power cut between the rename's two writes: both names point at
    // the same folder (modeled as two identical trees). The new name is
    // used and the old one never touched, since removing anything through
    // it would remove it from /pxos too.
    FakeCard c(Mode::Fat32);
    putOldTree(c, oldRoot, "mine");
    putOldTree(c, newRoot, "mine");
    const auto before = filesUnder(c, oldRoot);
    Card card(c, collect);
    const CardStatus& s = card.check();
    CHECK(s.mounted && std::strcmp(s.oldFolder, "kept") == 0);
    CHECK(filesUnder(c, oldRoot) == before && filesUnder(c, newRoot) == before && c.writeOps == 0);
  }
  {
    // A power cut after the rename: the new folder only, as after a
    // finished move.
    FakeCard c(Mode::Fat32);
    putOldTree(c, newRoot, "mine");
    Card card(c, collect);
    lines.clear();
    CHECK(std::strcmp(card.check().oldFolder, "none") == 0 && lines.size() == 1);
  }
  {
    // A card with no file system to look in, or none at all: no look.
    FakeCard c(Mode::ExFat);
    Card card(c, collect);
    CHECK(std::strcmp(card.check().oldFolder, "none") == 0);
  }
}

int main() {
  test_paths();
  test_boot_sectors();
  test_check_each_card();
  test_card_test();
  test_power_down();
  test_formats();
  test_check_time_limit();
  test_old_folder();
  test_data_mount_policy();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
