#include "fat_check.h"

#include <cstring>
#include <memory>
#include <new>
#include <vector>

#include "../storage/card.h"

namespace sprobe {

namespace {

constexpr uint32_t kSector = 512;
constexpr size_t kMaxDirs = 20000;

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
         static_cast<uint32_t>(p[3]) << 24;
}

class Checker {
 public:
  Checker(SectorReadFn read, void* ctx, FatReport& r) : read_(read), ctx_(ctx), r_(r) {}

  bool rd(uint32_t lba, uint8_t* out) {
    ++r_.sectorsRead;
    return read_(ctx_, lba, out);
  }

  // Run the check; returns the result code.
  const char* run(uint32_t maxFatBytes) {
    uint8_t s[kSector];
    if (!rd(0, s)) return "read_failed";
    storage::FsType t = storage::bootSectorType(s);
    if (!storage::isFat(t)) {
      if (s[510] != 0x55 || s[511] != 0xAA) return "not_fat";
      bool found = false;
      for (int i = 0; i < 4 && !found; ++i) {
        const uint8_t* e = s + 446 + 16 * i;
        if (e[4] == 0) continue;
        if (e[4] == 0xEE) return "not_fat";
        const uint32_t lba = u32(e + 8);
        if (lba == 0) continue;
        r_.volumeLba = lba;
        found = true;
      }
      if (!found) return "not_fat";
      if (!rd(r_.volumeLba, s)) return "read_failed";
      t = storage::bootSectorType(s);
      if (!storage::isFat(t)) return "not_fat";
    }
    type_ = t;
    r_.fs = storage::fsTypeName(t);
    if (u16(s + 11) != kSector) return "sector_size";
    const uint32_t spc = s[13];
    const uint32_t reserved = u16(s + 14);
    const uint32_t fats = s[16];
    const uint32_t rootEntries = u16(s + 17);
    const uint32_t total = u16(s + 19) ? u16(s + 19) : u32(s + 32);
    fatSectors_ = u16(s + 22) ? u16(s + 22) : u32(s + 36);
    const uint32_t rootSectors = (rootEntries * 32 + kSector - 1) / kSector;
    spc_ = spc;
    fatStart_ = r_.volumeLba + reserved;
    rootStart_ = fatStart_ + fats * fatSectors_;
    rootSectors_ = rootSectors;
    dataStart_ = rootStart_ + rootSectors;
    r_.fats = static_cast<int>(fats);
    r_.clusterBytes = spc * kSector;
    r_.clusters = (total - (reserved + fats * fatSectors_ + rootSectors)) / spc;
    maxCluster_ = r_.clusters + 1;
    const uint32_t rootCluster = t == storage::FsType::Fat32 ? u32(s + 44) : 0;
    const uint32_t fsInfo = t == storage::FsType::Fat32 ? u16(s + 48) : 0;

    // The FAT bytes that hold entries 0 to maxCluster_.
    uint64_t need;
    switch (t) {
      case storage::FsType::Fat12:
        need = (static_cast<uint64_t>(maxCluster_) + 1) * 3 / 2 + 1;
        break;
      case storage::FsType::Fat16:
        need = (static_cast<uint64_t>(maxCluster_) + 1) * 2;
        break;
      default:
        need = (static_cast<uint64_t>(maxCluster_) + 1) * 4;
        break;
    }
    const uint64_t fatSectorsNeeded = (need + kSector - 1) / kSector;
    if (fatSectorsNeeded > fatSectors_) return "not_fat";  // the FAT is too small for its clusters
    const uint64_t fatBytes = fatSectorsNeeded * kSector;
    const uint64_t bitmapBytes = (static_cast<uint64_t>(maxCluster_) + 8) / 8;
    if (fatBytes + 2 * bitmapBytes > maxFatBytes) return "too_big";
    fat_.reset(new (std::nothrow) uint8_t[fatBytes]);
    ref_.reset(new (std::nothrow) uint8_t[bitmapBytes]());
    aux_.reset(new (std::nothrow) uint8_t[bitmapBytes]());
    if (!fat_ || !ref_ || !aux_) return "no_memory";

    for (uint32_t k = 0; k < fatSectorsNeeded; ++k)
      if (!rd(fatStart_ + k, fat_.get() + k * kSector)) return "read_failed";
    if (fats >= 2) {
      for (uint32_t k = 0; k < fatSectorsNeeded; ++k) {
        if (!rd(fatStart_ + fatSectors_ + k, s)) return "read_failed";
        if (std::memcmp(s, fat_.get() + k * kSector, kSector) != 0) ++r_.fatCopyDiffSectors;
      }
    }

    for (uint32_t c = 2; c <= maxCluster_; ++c) {
      const uint32_t v = entry(c);
      if (v == 0) {
        ++r_.free;
      } else if (isBad(v)) {
        ++r_.bad;
      } else {
        ++r_.used;
        if (!isEnd(v) && (v < 2 || v > maxCluster_)) ++r_.invalid;
      }
    }

    // Walk every folder from the root. 0 stands for FAT12/16's fixed root.
    std::vector<uint32_t> dirs;
    if (t == storage::FsType::Fat32) {
      if (markChain(rootCluster) > 0) dirs.push_back(rootCluster);
    } else {
      dirs.push_back(0);
    }
    while (!dirs.empty()) {
      const uint32_t d = dirs.back();
      dirs.pop_back();
      const char* err = readDir(d, dirs);
      if (err) return err;
    }

    for (uint32_t c = 2; c <= maxCluster_; ++c) {
      if (test(ref_.get(), c)) ++r_.referenced;
    }
    // Lost clusters, and the heads of their chains: aux_ marks lost clusters
    // that another lost cluster points to.
    std::memset(aux_.get(), 0, bitmapBytes);
    for (uint32_t c = 2; c <= maxCluster_; ++c) {
      if (!isLost(c)) continue;
      ++r_.lost;
      const uint32_t v = entry(c);
      if (!isEnd(v) && v >= 2 && v <= maxCluster_ && isLost(v)) set(aux_.get(), v);
    }
    for (uint32_t c = 2; c <= maxCluster_; ++c)
      if (isLost(c) && !test(aux_.get(), c)) ++r_.lostChains;

    if (fsInfo != 0 && fsInfo != 0xFFFF) {
      if (!rd(r_.volumeLba + fsInfo, s)) return "read_failed";
      if (u32(s) == 0x41615252u && u32(s + 484) == 0x61417272u) r_.fsinfoFree = u32(s + 488);
    }
    return "ok";
  }

 private:
  static bool test(const uint8_t* bm, uint32_t c) { return (bm[c >> 3] >> (c & 7)) & 1; }
  static void set(uint8_t* bm, uint32_t c) { bm[c >> 3] = static_cast<uint8_t>(bm[c >> 3] | (1u << (c & 7))); }

  uint32_t entry(uint32_t c) const {
    const uint8_t* f = fat_.get();
    switch (type_) {
      case storage::FsType::Fat12: {
        const uint32_t off = c + c / 2;
        const uint32_t v = static_cast<uint32_t>(f[off]) | static_cast<uint32_t>(f[off + 1]) << 8;
        return (c & 1) ? v >> 4 : v & 0xFFF;
      }
      case storage::FsType::Fat16:
        return u16(f + c * 2);
      default:
        return u32(f + c * 4) & 0x0FFFFFFFu;
    }
  }
  uint32_t badMark() const {
    return type_ == storage::FsType::Fat12 ? 0xFF7u : type_ == storage::FsType::Fat16 ? 0xFFF7u : 0x0FFFFFF7u;
  }
  bool isBad(uint32_t v) const { return v == badMark(); }
  bool isEnd(uint32_t v) const { return v > badMark(); }
  bool isLost(uint32_t c) const {
    const uint32_t v = entry(c);
    return v != 0 && !isBad(v) && !test(ref_.get(), c);
  }

  // Marks a chain as referenced. Returns its length in clusters.
  uint32_t markChain(uint32_t start) {
    if (start == 0) return 0;
    if (start < 2 || start > maxCluster_) {
      ++r_.badChains;
      return 0;
    }
    uint32_t c = start, n = 0;
    for (;;) {
      if (test(ref_.get(), c)) {
        ++r_.crossLinked;
        return n;
      }
      set(ref_.get(), c);
      ++n;
      const uint32_t v = entry(c);
      if (isEnd(v)) return n;
      // A link to a cluster out of range, free or marked bad ends the chain
      // early; the cluster it points at is not counted as part of it.
      if (v < 2 || v > maxCluster_ || n > r_.clusters || entry(v) == 0 || isBad(entry(v))) {
        ++r_.badChains;
        return n;
      }
      c = v;
    }
  }

  // Reads one folder's entries: each file's chain is checked against its
  // size, each subfolder's chain marked and queued. Returns an error code,
  // or nullptr.
  const char* readDir(uint32_t first, std::vector<uint32_t>& dirs) {
    uint8_t s[kSector];
    uint32_t cluster = first, steps = 0;
    uint32_t sector = first == 0 ? rootStart_ : dataStart_ + (first - 2) * spc_;
    uint32_t left = first == 0 ? rootSectors_ : spc_;
    for (;;) {
      if (left == 0) {
        if (first == 0) return nullptr;  // end of the fixed root
        const uint32_t v = entry(cluster);
        if (isEnd(v) || v < 2 || v > maxCluster_ || ++steps > r_.clusters) return nullptr;
        cluster = v;
        sector = dataStart_ + (cluster - 2) * spc_;
        left = spc_;
      }
      if (!rd(sector, s)) return "read_failed";
      ++sector;
      --left;
      for (int j = 0; j < 16; ++j) {
        const uint8_t* e = s + 32 * j;
        if (e[0] == 0x00) return nullptr;  // no more entries in this folder
        if (e[0] == 0xE5) continue;        // deleted
        const uint8_t attr = e[11];
        if (attr == 0x0F) continue;   // a long-name part
        if (attr & 0x08) continue;    // the volume label
        if (e[0] == '.') continue;    // "." and ".."
        const uint32_t start =
            u16(e + 26) | (type_ == storage::FsType::Fat32 ? static_cast<uint32_t>(u16(e + 20)) << 16 : 0u);
        const uint32_t size = u32(e + 28);
        const uint32_t crossBefore = r_.crossLinked, badBefore = r_.badChains;
        const uint32_t n = markChain(start);
        if (attr & 0x10) {
          ++r_.dirs;
          if (n > 0 && r_.crossLinked == crossBefore && r_.badChains == badBefore && dirs.size() < kMaxDirs)
            dirs.push_back(start);
        } else {
          ++r_.files;
          const uint32_t want = (size + r_.clusterBytes - 1) / r_.clusterBytes;
          if (start == 0 ? size != 0 : n != want) ++r_.sizeMismatch;
        }
      }
    }
  }

  SectorReadFn read_;
  void* ctx_;
  FatReport& r_;
  storage::FsType type_ = storage::FsType::None;
  uint32_t spc_ = 0, fatSectors_ = 0, fatStart_ = 0, rootStart_ = 0, rootSectors_ = 0, dataStart_ = 0;
  uint32_t maxCluster_ = 0;
  std::unique_ptr<uint8_t[]> fat_, ref_, aux_;
};

}  // namespace

FatReport checkFat(SectorReadFn read, void* ctx, Env& env, uint32_t maxFatBytes) {
  FatReport r;
  const uint64_t t0 = env.nowUs();
  Checker c(read, ctx, r);
  r.result = c.run(maxFatBytes);
  r.ms = static_cast<uint32_t>((env.nowUs() - t0) / 1000);
  return r;
}

void logFatReport(const FatReport& r, Env& env) {
  logf(env,
       "sprobe: fat check result=%s fs=%s volume_lba=%lu cluster_bytes=%lu clusters=%lu used=%lu free=%lu bad=%lu "
       "invalid=%lu referenced=%lu lost=%lu lost_chains=%lu cross_linked=%lu bad_chains=%lu size_mismatch=%lu "
       "files=%lu dirs=%lu fats=%d fat_copy_diff_sectors=%lu fsinfo_free=%lld sectors_read=%lu ms=%lu",
       r.result, r.fs, static_cast<unsigned long>(r.volumeLba), static_cast<unsigned long>(r.clusterBytes),
       static_cast<unsigned long>(r.clusters), static_cast<unsigned long>(r.used), static_cast<unsigned long>(r.free),
       static_cast<unsigned long>(r.bad), static_cast<unsigned long>(r.invalid),
       static_cast<unsigned long>(r.referenced), static_cast<unsigned long>(r.lost),
       static_cast<unsigned long>(r.lostChains), static_cast<unsigned long>(r.crossLinked),
       static_cast<unsigned long>(r.badChains), static_cast<unsigned long>(r.sizeMismatch),
       static_cast<unsigned long>(r.files), static_cast<unsigned long>(r.dirs), r.fats,
       static_cast<unsigned long>(r.fatCopyDiffSectors), static_cast<long long>(r.fsinfoFree),
       static_cast<unsigned long>(r.sectorsRead), static_cast<unsigned long>(r.ms));
}

}  // namespace sprobe
