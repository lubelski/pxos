#include "records.h"

namespace ui {

bool MemoryRecordStore::list(std::vector<std::string>& names) {
  names.clear();
  for (const auto& r : records) names.push_back(r.first);
  return true;
}

bool MemoryRecordStore::read(const std::string& name, std::vector<uint8_t>& out) {
  auto it = records.find(name);
  if (it == records.end()) return false;
  out = it->second;
  return true;
}

bool MemoryRecordStore::write(const std::string& name, const uint8_t* data, size_t len) {
  if (failWrites) return false;
  records[name] = std::vector<uint8_t>(data, data + len);
  ++writes;
  return true;
}

bool MemoryRecordStore::remove(const std::string& name) {
  if (failWrites) return false;
  return records.erase(name) > 0;
}

uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  return c ^ 0xFFFFFFFFu;
}

void putU32(std::vector<uint8_t>& out, uint32_t v) {
  for (int b = 0; b < 4; ++b) out.push_back(static_cast<uint8_t>(v >> (8 * b)));
}

uint32_t getU32(const uint8_t* p) {
  uint32_t v = 0;
  for (int b = 0; b < 4; ++b) v |= static_cast<uint32_t>(p[b]) << (8 * b);
  return v;
}

}  // namespace ui
