// Storage probe: a read-only check of a FAT12/16/32 volume's allocation, to
// see what a reset in the middle of a write leaves behind. Pure C++: it reads
// 512-byte sectors through a callback and never writes.
//
// It reads the whole first FAT, compares it with the second copy, walks every
// folder from the root and follows each entry's cluster chain, then reports:
//   - lost clusters: marked in use in the FAT, but in no file's or folder's
//     chain (what an interrupted write leaves when the FAT was written and the
//     folder entry was not), and how many chains they form;
//   - cross-linked clusters: in two chains at once;
//   - bad chains: a chain that runs into a free, reserved or out-of-range
//     entry before its end mark;
//   - size mismatches: a file whose chain is not the length its size needs;
//   - FAT copies that differ, and on FAT32 the free count FSINFO claims.
// It walks the whole volume, not only the probe's folder, because a lost
// cluster belongs to no folder. It reads folder entries but logs no names.
#pragma once

#include <cstdint>

#include "records.h"

namespace sprobe {

// Reads one 512-byte sector at an absolute LBA of the card. False on error.
using SectorReadFn = bool (*)(void* ctx, uint32_t lba, uint8_t* out);

struct FatReport {
  // ok, read_failed, not_fat, sector_size (not 512-byte sectors), too_big
  // (the FAT is larger than the limit given), no_memory.
  const char* result = "not_run";
  const char* fs = "none";
  uint32_t volumeLba = 0;
  uint32_t clusterBytes = 0;
  uint32_t clusters = 0;  // data clusters, numbered 2 to clusters + 1
  // FAT entries, clusters 2 and up.
  uint32_t used = 0;     // neither free nor marked bad
  uint32_t free = 0;
  uint32_t bad = 0;      // marked bad (0xFFF7 and the like)
  uint32_t invalid = 0;  // in use, but pointing at 0, 1 or past the last cluster
  // From the walk.
  uint32_t referenced = 0;  // clusters in some chain
  uint32_t lost = 0;        // used and not referenced
  uint32_t lostChains = 0;  // lost clusters that no other lost cluster points to
  uint32_t crossLinked = 0;
  uint32_t badChains = 0;
  uint32_t sizeMismatch = 0;
  uint32_t files = 0;
  uint32_t dirs = 0;  // not counting the root
  int fats = 0;
  uint32_t fatCopyDiffSectors = 0;  // sectors of the first FAT that differ in the second
  int64_t fsinfoFree = -1;          // FAT32 FSINFO's free count; -1 when not FAT32 or no valid FSINFO
  uint32_t sectorsRead = 0;
  uint32_t ms = 0;
};

// Checks the volume on the card: one that starts at sector 0, or else the
// first partition of an MBR, as the firmware's card check finds it.
// `maxFatBytes` bounds the memory it takes: the FAT itself, plus two bitmaps
// of one bit per cluster.
FatReport checkFat(SectorReadFn read, void* ctx, Env& env, uint32_t maxFatBytes = 4u << 20);
void logFatReport(const FatReport& r, Env& env);

}  // namespace sprobe
