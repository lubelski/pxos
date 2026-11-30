// Host tests for the microSD card's checks (src/storage/card.cpp) against a
// model card (fake_card.h): telling file systems apart from their boot
// sectors, what a check finds in each kind of slot, Test card, the log
// lines, and the two rules for the owner's card: nothing is formatted
// (CardDriver has no call for it) and nothing is written outside the
// project's folder (counted by the model, and checked in every case here).
//
// Build and run: scripts/host_test.sh

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/storage/card.h"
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
  CHECK(insideCardFolder("/x4-pro-organizer"));
  CHECK(insideCardFolder("/x4-pro-organizer/card-test.bin"));
  CHECK(insideCardFolder(kTestFile));
  CHECK(!insideCardFolder(nullptr));
  CHECK(!insideCardFolder(""));
  CHECK(!insideCardFolder("/"));
  CHECK(!insideCardFolder("/DCIM/photo.jpg"));
  CHECK(!insideCardFolder("/x4-pro-organizer-old/file"));
  CHECK(!insideCardFolder("/x4-pro-organizerx"));
  CHECK(!insideCardFolder("/x4-pro-organizer/../DCIM"));
  CHECK(!insideCardFolder("/x4-pro-organizer/.."));
  CHECK(!insideCardFolder("x4-pro-organizer/file"));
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
          "card_mb=30436 attempts=1 err=0x0");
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
    CHECK(!c.removeFile("/x4-pro-organizer/../notes.txt"));
    CHECK(c.outsideCalls == 3 && c.files.empty() && c.folders.empty());
  }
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

int main() {
  test_paths();
  test_boot_sectors();
  test_check_each_card();
  test_card_test();
  test_formats();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
