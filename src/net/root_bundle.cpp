#include "root_bundle.h"

#include <cstring>

#include "../ui/clock.h"

namespace net {

namespace {
uint32_t le32(const uint8_t* p) {
  return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t>(p[3]) << 24);
}
uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }

bool sameDer(const uint8_t* p, size_t len, const Der& d) {
  return len == d.len && len > 0 && std::memcmp(p, d.p, len) == 0;
}

// True when `match(name, nameLen, key, keyLen)` is true for any root in the
// bundle. Every root is tried, so two roots of one name are each looked at;
// a bundle whose offsets run past its end matches nothing from there on.
template <typename Match>
bool anyRoot(const uint8_t* data, size_t len, Match match) {
  if (len < 8) return false;
  const uint32_t first = le32(data);
  if (first == 0 || first % 4 != 0 || first >= len) return false;
  for (uint32_t i = 0; i < first / 4; ++i) {
    const uint32_t off = le32(data + 4 * i);
    if (off < first || off > len - 4) return false;
    const size_t nameLen = le16(data + off), keyLen = le16(data + off + 2);
    if (nameLen + keyLen > len - 4 - off) return false;
    const uint8_t* name = data + off + 4;
    if (match(name, nameLen, name + nameLen, keyLen)) return true;
  }
  return false;
}

// The flags a root's own other form may carry and still stand for it.
constexpr uint32_t kRootFormFlags = kCertNotTrusted | kCertExpired | kCertFuture | kCertBadMd | kCertBadPk;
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

bool rootsVouchFor(const uint8_t* bundle, size_t bundleLen, const ChainCert& cert, int depth, uint32_t flags,
                   SignedWith signedWith, void* ctx) {
  // Signed by a root.
  if ((flags & ~kCertBadMd) == kCertNotTrusted &&
      anyRoot(bundle, bundleLen, [&](const uint8_t* name, size_t nameLen, const uint8_t* key, size_t keyLen) {
        return sameDer(name, nameLen, cert.issuer) && signedWith(ctx, key, keyLen);
      })) {
    return true;
  }
  // A root itself, in another form.
  return depth >= 1 && (flags & kCertNotTrusted) && (flags & ~kRootFormFlags) == 0 &&
         anyRoot(bundle, bundleLen, [&](const uint8_t* name, size_t nameLen, const uint8_t* key, size_t keyLen) {
           return sameDer(name, nameLen, cert.subject) && sameDer(key, keyLen, cert.publicKey);
         });
}

uint32_t certDateFlags(const CertTime& from, const CertTime& to, int64_t clockSeconds) {
  auto seconds = [](const CertTime& t) {
    return ui::toSeconds({t.year, t.month, t.day, t.hour, t.minute, t.second});
  };
  uint32_t flags = 0;
  if (seconds(to) < clockSeconds - kClockSlackSeconds) flags |= kCertExpired;
  if (seconds(from) > clockSeconds + kClockSlackSeconds) flags |= kCertFuture;
  return flags;
}

}  // namespace net
