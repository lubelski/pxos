// Whether the card's FAT volume was closed cleanly (fat_volume.h).

#include "fat_volume.h"

namespace drive {

namespace {

uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t* p) { return le16(p) | static_cast<uint32_t>(le16(p + 2)) << 16; }

bool signed55AA(const uint8_t* s) { return s[510] == 0x55 && s[511] == 0xAA; }

// A FAT boot sector's BIOS parameter block, as far as it is sane.
bool bootSector(const uint8_t* s) {
  if (!signed55AA(s)) return false;
  if (!(s[0] == 0xEB || s[0] == 0xE9)) return false;
  const uint16_t bytesPerSector = le16(s + 11);
  const uint8_t perCluster = s[13];
  const uint16_t reserved = le16(s + 14);
  const uint8_t fats = s[16];
  return bytesPerSector == 512 && perCluster != 0 && (perCluster & (perCluster - 1)) == 0 && reserved != 0 &&
         (fats == 1 || fats == 2);
}

}  // namespace

FatState fatVolumeState(const SectorRead& read, uint8_t* s) {
  if (!read(0, s)) return FatState::Unknown;
  uint32_t base = 0;
  if (!bootSector(s)) {
    if (!signed55AA(s)) return FatState::NotFat;
    // An MBR: the first partition of a FAT type. exFAT and NTFS (0x07) and
    // a GPT's protective entry (0xEE) are not FAT.
    bool found = false;
    for (int i = 0; i < 4 && !found; ++i) {
      const uint8_t* e = s + 446 + 16 * i;
      const uint8_t type = e[4];
      if (type == 0x01 || type == 0x04 || type == 0x06 || type == 0x0B || type == 0x0C || type == 0x0E) {
        base = le32(e + 8);
        found = base != 0;
      }
    }
    if (!found) return FatState::NotFat;
    if (!read(base, s)) return FatState::Unknown;
    if (!bootSector(s)) return FatState::NotFat;
  }
  const uint16_t reserved = le16(s + 14);
  const uint8_t fats = s[16];
  const uint16_t rootEntries = le16(s + 17);
  const uint32_t total = le16(s + 19) != 0 ? le16(s + 19) : le32(s + 32);
  const uint32_t fatSize = le16(s + 22) != 0 ? le16(s + 22) : le32(s + 36);
  if (fatSize == 0 || total == 0) return FatState::NotFat;
  const uint32_t rootSectors = (static_cast<uint32_t>(rootEntries) * 32 + 511) / 512;
  const uint32_t meta = reserved + fats * fatSize + rootSectors;
  if (meta >= total) return FatState::NotFat;
  const uint32_t clusters = (total - meta) / s[13];
  // The FAT type is by cluster count alone (Microsoft's FAT specification).
  if (clusters < 4085) return FatState::NotFat;  // FAT12: no clean bit
  const bool fat32 = clusters >= 65525;
  const bool bootDirty = (s[fat32 ? 0x41 : 0x25] & 1) != 0;
  if (!read(base + reserved, s)) return FatState::Unknown;
  const bool fatClean = fat32 ? (le32(s + 4) & 0x08000000u) != 0 : (le16(s + 2) & 0x8000u) != 0;
  return fatClean && !bootDirty ? FatState::Clean : FatState::Dirty;
}

}  // namespace drive
