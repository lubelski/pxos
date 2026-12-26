#include "root_bundle.h"

#include <cstring>

namespace net {

namespace {
uint32_t le32(const uint8_t* p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
}  // namespace

bool rootBundleValid(const uint8_t* data, size_t len, int& certs) {
  certs = 0;
  if (len < 8) return false;
  const uint32_t first = le32(data);
  if (first == 0 || first % 4 != 0 || first >= len) return false;
  const uint32_t n = first / 4;
  const uint8_t* prevName = nullptr;
  size_t prevLen = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t off = le32(data + 4 * i);
    if (off + 4 > len) return false;
    const size_t nameLen = le16(data + off), keyLen = le16(data + off + 2);
    const size_t end = off + 4 + nameLen + keyLen;
    if (end > len) return false;
    // Each certificate starts where the one before ends, and the last ends the bundle.
    if (i + 1 < n ? le32(data + 4 * (i + 1)) != end : end != len) return false;
    const uint8_t* name = data + off + 4;
    if (prevName) {
      const int c = std::memcmp(prevName, name, prevLen < nameLen ? prevLen : nameLen);
      if (c > 0 || (c == 0 && prevLen > nameLen)) return false;
    }
    prevName = name;
    prevLen = nameLen;
  }
  certs = static_cast<int>(n);
  return true;
}

}  // namespace net
