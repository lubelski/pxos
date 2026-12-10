#include "card.h"

#include "card_folders.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <vector>

namespace storage {

namespace {

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
         static_cast<uint32_t>(p[3]) << 24;
}
bool hasSignature(const uint8_t* s) { return s[510] == 0x55 && s[511] == 0xAA; }

// What the card holds, from sector 0: a volume that starts there (a card
// formatted without a partition table), or else the first partition of an
// MBR, whose boot sector is read through the driver. `readFailed` is set
// when that read fails.
FsType volumeType(const uint8_t* s0, CardDriver& d, bool& readFailed) {
  readFailed = false;
  const FsType own = bootSectorType(s0);
  if (own != FsType::Unknown) return own;
  if (!hasSignature(s0)) return FsType::None;
  for (int i = 0; i < 4; ++i) {
    const uint8_t* e = s0 + 446 + 16 * i;
    const uint8_t type = e[4];
    if (type == 0) continue;
    if (type == 0xEE) return FsType::Gpt;  // a protective MBR in front of a GPT
    const uint32_t lba = u32(e + 8);
    if (lba == 0) continue;
    uint8_t vbr[kSectorBytes];
    if (!d.readSector(lba, vbr)) {
      readFailed = true;
      return FsType::Unknown;
    }
    return bootSectorType(vbr);
  }
  return FsType::None;  // a partition table with no partitions
}

// The test file's bytes: xorshift32, so no two runs write the same file and
// a stale copy cannot pass for a good read.
void fillPattern(std::vector<uint8_t>& out, uint32_t seed) {
  uint32_t x = seed ? seed : 0x2545F491u;
  for (size_t i = 0; i < out.size(); i += 4) {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    for (size_t k = 0; k < 4 && i + k < out.size(); ++k) out[i + k] = static_cast<uint8_t>(x >> (8 * k));
  }
}

uint32_t kbps(uint32_t bytes, uint32_t ms) {
  if (ms == 0) return 0;
  return static_cast<uint32_t>(static_cast<uint64_t>(bytes) * 1000 / (static_cast<uint64_t>(ms) * 1024));
}

}  // namespace

bool insideCardFolder(const char* path) {
  if (!path) return false;
  const size_t n = std::strlen(kCardFolder);
  if (std::strncmp(path, kCardFolder, n) != 0) return false;
  if (path[n] != '\0' && path[n] != '/') return false;
  return std::strstr(path, "..") == nullptr;
}

bool cardFolderPath(const char* path) {
  if (!path || path[0] != '/' || std::strlen(path) > kMaxFolderPath) return false;
  if (std::strpbrk(path, ":\\")) return false;
  if (path[1] == '\0') return true;
  for (const char* p = path + 1;;) {
    const size_t n = std::strcspn(p, "/");
    if (n == 0 || (n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return false;
    p += n;
    if (*p++ == '\0') return true;
  }
}

const char* fsTypeName(FsType t) {
  switch (t) {
    case FsType::Unknown:
      return "unknown";
    case FsType::None:
      return "none";
    case FsType::Fat12:
      return "FAT12";
    case FsType::Fat16:
      return "FAT16";
    case FsType::Fat32:
      return "FAT32";
    case FsType::ExFat:
      return "exFAT";
    case FsType::Ntfs:
      return "NTFS";
    case FsType::Gpt:
      return "GPT";
  }
  return "unknown";
}

FsType bootSectorType(const uint8_t s[kSectorBytes]) {
  if (!hasSignature(s)) return FsType::Unknown;
  if (std::memcmp(s + 3, "EXFAT   ", 8) == 0) return FsType::ExFat;
  if (std::memcmp(s + 3, "NTFS    ", 8) == 0) return FsType::Ntfs;
  if (s[0] != 0xEB && s[0] != 0xE9) return FsType::Unknown;  // no jump: not a boot sector
  const uint32_t bps = u16(s + 11);
  if (bps != 512 && bps != 1024 && bps != 2048 && bps != 4096) return FsType::Unknown;
  const uint32_t spc = s[13];
  if (spc == 0 || (spc & (spc - 1)) != 0) return FsType::Unknown;
  const uint32_t reserved = u16(s + 14);
  const uint32_t fats = s[16];
  if (reserved == 0 || fats == 0 || fats > 2) return FsType::Unknown;
  const uint32_t rootEntries = u16(s + 17);
  const uint32_t fatSize = u16(s + 22) ? u16(s + 22) : u32(s + 36);
  const uint32_t total = u16(s + 19) ? u16(s + 19) : u32(s + 32);
  if (fatSize == 0 || total == 0) return FsType::Unknown;
  const uint64_t meta = reserved + static_cast<uint64_t>(fats) * fatSize + (rootEntries * 32 + bps - 1) / bps;
  if (meta >= total) return FsType::Unknown;
  const uint64_t clusters = (total - meta) / spc;
  if (clusters < 4085) return FsType::Fat12;
  if (clusters < 65525) return FsType::Fat16;
  return FsType::Fat32;
}

uint32_t CardTest::writeKBps() const { return kbps(bytes, writeMs); }
uint32_t CardTest::readKBps() const { return kbps(bytes, readMs); }

const CardStatus& Card::check() {
  d_.end();
  CardStatus s;
  s.checked = true;
  const uint32_t t0 = d_.nowMs();
  // Every driver call from here on gives up at the limit.
  d_.setDeadline(t0 + kCheckLimitMs);
  const auto elapsed = [&] { return d_.nowMs() - t0; };
  bool outOfTime = false;
  uint8_t sector[kSectorBytes];
  if (!d_.begin()) {
    s.reason = "host_failed";
  } else {
    // Retry the whole sequence, power cycle included, until sector 0 reads:
    // a card that answered can still fail its first block read.
    bool answered = false, read = false;
    for (int a = 0; a < kMountAttempts && !read; ++a) {
      if (a > 0 && elapsed() + kAttemptMinMs > kCheckLimitMs) {
        outOfTime = true;
        break;
      }
      ++s.attempts;
      d_.powerCycle();
      if (!d_.initCard()) continue;
      answered = true;
      read = d_.readSector(0, sector);
    }
    if (!read && !outOfTime) s.gaveUp = "attempts";
    s.present = answered;
    if (answered) s.cardBytes = d_.cardBytes();  // from the CSD, read by initCard
    if (!answered) {
      s.reason = "no_card";
    } else if (!read) {
      s.reason = "read_failed";
    } else {
      bool readFailed;
      s.fs = volumeType(sector, d_, readFailed);
      if (readFailed) {
        s.reason = "read_failed";
      } else if (s.fs == FsType::None) {
        s.reason = "no_filesystem";
      } else if (s.fs == FsType::ExFat) {
        s.reason = "exfat_unsupported";
      } else if (s.fs == FsType::Ntfs) {
        s.reason = "ntfs_unsupported";
      } else if (s.fs == FsType::Gpt) {
        s.reason = "gpt_unsupported";
      } else {
        // FAT, or a partition this code does not recognize: the FAT driver
        // decides. Mounting only reads.
        const FsType mounted = d_.mount();
        if (mounted == FsType::Unknown) {
          s.reason = s.fs == FsType::Unknown ? "unknown_filesystem" : "mount_failed";
        } else {
          s.mounted = true;
          s.fs = mounted;
          s.reason = "none";
          if (!d_.space(s.sizeBytes, s.freeBytes)) s.sizeBytes = s.freeBytes = 0;
          s.rootEntries = d_.rootEntries();
        }
      }
    }
  }
  // Whatever stopped first, a check that reached the limit gave up there:
  // the driver failed every call from then on.
  if (outOfTime || elapsed() >= kCheckLimitMs) s.gaveUp = "time";
  d_.clearDeadline();
  // After the deadline: a check that ran out of time still mounted the
  // card, and the old folder has to be looked for before anything uses it.
  if (s.mounted) moveOldFolder(s);
  s.error = d_.lastError();
  if (!s.mounted) d_.end();
  s.checkMs = elapsed();
  status_ = s;
  char line[200];
  formatStatusLine(status_, line, sizeof(line));
  log(line);
  if (std::strcmp(status_.oldFolder, "none") != 0) {
    std::snprintf(line, sizeof(line), "ui: sd folder old=%s", status_.oldFolder);
    log(line);
  }
  return status_;
}

// The folder older builds used, on a card check() has just mounted. One of
// four cards:
//   - no kOldCardFolder (a new card, or one already moved): nothing to do.
//   - kOldCardFolder only: renamed kCardFolder. FatFs's rename writes the
//     new root entry, pointing at the folder's existing clusters, then
//     marks the old entry deleted; no file is copied or rewritten. A power
//     cut before the first write leaves the old folder only, and the next
//     check renames it; after the second, the new folder only. Between the
//     two (when the entries are in different sectors of the root folder)
//     both names point at the same clusters: the next case.
//   - both: kCardFolder is used, and kOldCardFolder is left exactly as it
//     is, never written, renamed or removed. It may be the same folder
//     under a second name (the cut above), where removing anything through
//     it would remove it from kCardFolder too; or files an older build
//     wrote after this one moved the folder (a rollback to the other app
//     slot), which a person can compare and move on a computer.
//   - a look or the rename that fails: the card is treated as not mounted
//     (folder_move_failed), so nothing writes a new kCardFolder beside the
//     old one; the next check tries again.
void Card::moveOldFolder(CardStatus& s) {
  bool oldThere = false, newThere = false;
  const bool looked =
      d_.rootFolderThere(kOldCardFolder, oldThere) && (!oldThere || d_.rootFolderThere(kCardFolder, newThere));
  if (looked && !oldThere) return;
  if (looked && newThere) {
    s.oldFolder = "kept";
  } else if (looked && d_.renameOldFolder()) {
    s.oldFolder = "moved";
  } else {
    s.oldFolder = "failed";
    s.mounted = false;
    s.reason = "folder_move_failed";
    s.sizeBytes = s.freeBytes = 0;
  }
}

void Card::powerDown() {
  d_.end();
  char line[48];
  std::snprintf(line, sizeof(line), "ui: sd off was_mounted=%d", status_.mounted ? 1 : 0);
  status_ = CardStatus{};
  log(line);
}

const CardTest& Card::test() {
  CardTest t;
  t.ran = true;
  t.bytes = kTestBytes;
  ++runs_;
  if (!status_.mounted) check();
  if (!status_.mounted) {
    t.reason = status_.present ? "not_mounted" : "no_card";
  } else {
    std::vector<uint8_t> out(kTestBytes), in(kTestBytes);
    fillPattern(out, 0x9E3779B9u * runs_ ^ d_.nowMs());
    t.reason = "none";
    bool ioFailed = false;
    if (!d_.makeFolder(kCardFolder)) {
      t.reason = "folder";
      ioFailed = true;
    } else {
      const uint32_t w0 = d_.nowMs();
      const bool wrote = d_.writeFile(kTestFile, out.data(), out.size());
      t.writeMs = d_.nowMs() - w0;
      if (!wrote) {
        t.reason = "write";
        ioFailed = true;
      } else {
        const uint32_t r0 = d_.nowMs();
        const bool read = d_.readFile(kTestFile, in.data(), in.size());
        t.readMs = d_.nowMs() - r0;
        if (!read) {
          t.reason = "read";
          ioFailed = true;
        } else if (in != out) {
          t.reason = "compare";
        }
      }
      // Delete whatever this test may have made, even after a failure. A
      // failed write may have left no file, so only a test that wrote
      // counts a failed delete.
      const bool removed = d_.removeFile(kTestFile);
      if (wrote && !removed && std::strcmp(t.reason, "none") == 0) t.reason = "delete";
    }
    t.pass = std::strcmp(t.reason, "none") == 0;
    if (ioFailed) {
      check();  // the card may have been taken out
    } else {
      uint64_t total, free;
      if (d_.space(total, free)) {
        status_.sizeBytes = total;
        status_.freeBytes = free;
      }
    }
  }
  test_ = t;
  char line[200];
  formatTestLine(test_, line, sizeof(line));
  log(line);
  return test_;
}

void formatStatusLine(const CardStatus& s, char* out, size_t len) {
  std::snprintf(out, len,
                "ui: sd present=%d mount=%s reason=%s fs=%s size_mb=%" PRIu64 " free_mb=%" PRIu64
                " root_entries=%d mount_ms=%" PRIu32 " card_mb=%" PRIu64 " attempts=%d err=0x%x gave_up=%s",
                s.present ? 1 : 0, s.mounted ? "ok" : "fail", s.reason, fsTypeName(s.fs), s.sizeBytes >> 20,
                s.freeBytes >> 20, s.rootEntries, s.checkMs, s.cardBytes >> 20, s.attempts,
                static_cast<unsigned>(s.error), s.gaveUp);
}

void formatTestLine(const CardTest& t, char* out, size_t len) {
  std::snprintf(out, len,
                "ui: sd test pass=%d reason=%s bytes=%" PRIu32 " write_ms=%" PRIu32 " read_ms=%" PRIu32
                " write_kbps=%" PRIu32 " read_kbps=%" PRIu32,
                t.pass ? 1 : 0, t.reason, t.bytes, t.writeMs, t.readMs, t.writeKBps(), t.readKBps());
}

void formatBytes(uint64_t bytes, char* out, size_t len) {
  constexpr uint64_t kK = 1024, kM = kK * 1024, kG = kM * 1024;
  if (bytes >= kG) {
    const uint64_t tenths = bytes * 10 / kG;
    std::snprintf(out, len, "%" PRIu64 ".%" PRIu64 " GB", tenths / 10, tenths % 10);
  } else if (bytes >= kM) {
    std::snprintf(out, len, "%" PRIu64 " MB", bytes / kM);
  } else if (bytes >= kK) {
    std::snprintf(out, len, "%" PRIu64 " KB", bytes / kK);
  } else {
    std::snprintf(out, len, "%" PRIu64 " bytes", bytes);
  }
}

void formatSpeed(uint32_t kbps, char* out, size_t len) {
  if (kbps >= 1024) {
    const uint32_t tenths = kbps * 10 / 1024;
    std::snprintf(out, len, "%" PRIu32 ".%" PRIu32 " MB/s", tenths / 10, tenths % 10);
  } else {
    std::snprintf(out, len, "%" PRIu32 " KB/s", kbps);
  }
}

}  // namespace storage
