// Where apps keep their records: a flat set of named byte strings, one per
// record. The firmware stores them as files in the flash's littlefs
// partition (src/main.cpp); the host tests keep them in memory, and the
// simulator in memory or a folder. Pure C++.
//
// The pattern for an app's records (Memos is the first): one record per
// item, each starting with a 4-byte magic and a format version byte and
// ending with a CRC-32 of the rest, so a reader can reject a damaged or
// newer record and keep the others.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ui {

class RecordStore {
 public:
  virtual ~RecordStore() = default;
  // The names of every record, in no set order. False when the store cannot
  // be read at all (no flash, a failed mount).
  virtual bool list(std::vector<std::string>& names) = 0;
  virtual bool read(const std::string& name, std::vector<uint8_t>& out) = 0;
  // Replaces the record whole. After a failed write the old record is still
  // there (the device writes a new file and renames it over the old one).
  virtual bool write(const std::string& name, const uint8_t* data, size_t len) = 0;
  virtual bool remove(const std::string& name) = 0;
};

// Records in memory. `failWrites` makes every write and remove fail, as a
// full or missing flash would.
class MemoryRecordStore : public RecordStore {
 public:
  bool list(std::vector<std::string>& names) override;
  bool read(const std::string& name, std::vector<uint8_t>& out) override;
  bool write(const std::string& name, const uint8_t* data, size_t len) override;
  bool remove(const std::string& name) override;

  std::map<std::string, std::vector<uint8_t>> records;
  bool failWrites = false;
  int writes = 0;
};

// CRC-32 (IEEE 802.3), as the settings record uses.
uint32_t crc32(const uint8_t* p, size_t n);

// Little-endian fields.
void putU32(std::vector<uint8_t>& out, uint32_t v);
uint32_t getU32(const uint8_t* p);

}  // namespace ui
