#include "zip.h"

#include <algorithm>
#include <cstring>

#include "inflate.h"

namespace book {

bool MemorySource::read(uint64_t offset, uint8_t* out, size_t len) {
  if (offset > len_ || len > len_ - offset) return false;
  std::memcpy(out, data_ + offset, len);
  return true;
}

namespace {
// Made by the compiler, so it is in flash and never half made while two
// tasks (the UI's and a cover's worker) read books at once.
struct CrcTable {
  uint32_t v[256] = {};
  constexpr CrcTable() {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      v[i] = c;
    }
  }
};
constexpr CrcTable kCrcTable;
}  // namespace

uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc) {
  crc = ~crc;
  for (size_t i = 0; i < len; ++i) crc = kCrcTable.v[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

const char* zipErrorName(ZipError e) {
  switch (e) {
    case ZipError::None:
      return "none";
    case ZipError::ReadFailed:
      return "read_failed";
    case ZipError::NotZip:
      return "not_zip";
    case ZipError::Zip64:
      return "zip64";
    case ZipError::TooMany:
      return "too_many";
    case ZipError::Damaged:
      return "damaged";
    case ZipError::Missing:
      return "missing";
    case ZipError::TooLarge:
      return "too_large";
    case ZipError::Encrypted:
      return "encrypted";
    case ZipError::Method:
      return "method";
    case ZipError::BadData:
      return "bad_data";
    case ZipError::NoMemory:
      return "no_memory";
  }
  return "?";
}

namespace {

constexpr uint32_t kEndSig = 0x06054b50, kDirSig = 0x02014b50, kLocalSig = 0x04034b50;
constexpr size_t kEndBytes = 22, kDirBytes = 46, kLocalBytes = 30;
// The end record sits in the last 22 bytes, after a comment of up to 64 KB.
constexpr size_t kEndSearch = kEndBytes + 0xFFFF;

uint16_t u16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
uint32_t u32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
         static_cast<uint32_t>(p[3]) << 24;
}

}  // namespace

bool Zip::open(Source& src) {
  src_ = &src;
  names_.clear();
  entries_.clear();
  error_ = ZipError::None;
  const uint64_t size = src.size();
  if (size < kEndBytes) {
    error_ = ZipError::NotZip;
    return false;
  }
  // The end of central directory record: the last one in the file. Most
  // archives have no comment after it, so the last 1 KB is read first,
  // and the whole 64 KB a comment may take only when it is not there.
  store::Text buf;
  uint8_t* b = nullptr;
  long at = -1;
  size_t tail = 0;
  for (const size_t want : {size_t{1024}, kEndSearch}) {
    if (tail >= size) break;
    tail = static_cast<size_t>(std::min<uint64_t>(size, want));
    buf.resize(tail);
    b = reinterpret_cast<uint8_t*>(buf.data());
    if (!src.read(size - tail, b, tail)) {
      error_ = ZipError::ReadFailed;
      return false;
    }
    for (long i = static_cast<long>(tail - kEndBytes); i >= 0; --i)
      if (u32(b + i) == kEndSig) {
        at = i;
        break;
      }
    if (at >= 0) break;
  }
  if (at < 0) {
    error_ = ZipError::NotZip;
    return false;
  }
  const uint8_t* e = b + at;
  const uint16_t total = u16(e + 10);
  const uint32_t dirSize = u32(e + 12), dirOffset = u32(e + 16);
  if (total == 0xFFFF || dirSize == 0xFFFFFFFFu || dirOffset == 0xFFFFFFFFu) {
    error_ = ZipError::Zip64;
    return false;
  }
  if (total > kMaxEntries || dirSize > kMaxDirectoryBytes) {
    error_ = ZipError::TooMany;
    return false;
  }
  if (static_cast<uint64_t>(dirOffset) + dirSize > size) {
    error_ = ZipError::Damaged;
    return false;
  }
  buf.resize(dirSize);
  b = reinterpret_cast<uint8_t*>(buf.data());
  if (dirSize && !src.read(dirOffset, b, dirSize)) {
    error_ = ZipError::ReadFailed;
    return false;
  }
  entries_.reserve(total);
  size_t p = 0;
  for (int i = 0; i < total; ++i) {
    if (dirSize - p < kDirBytes || u32(b + p) != kDirSig) {
      error_ = ZipError::Damaged;
      entries_.clear();
      return false;
    }
    const uint8_t* d = b + p;
    ZipEntry z;
    z.flags = u16(d + 8);
    z.method = u16(d + 10);
    z.crc = u32(d + 16);
    z.compressedSize = u32(d + 20);
    z.size = u32(d + 24);
    const size_t nameLen = u16(d + 28), extraLen = u16(d + 30), commentLen = u16(d + 32);
    z.localOffset = u32(d + 42);
    if (dirSize - p - kDirBytes < nameLen + extraLen + commentLen) {
      error_ = ZipError::Damaged;
      entries_.clear();
      return false;
    }
    if (z.compressedSize == 0xFFFFFFFFu || z.size == 0xFFFFFFFFu || z.localOffset == 0xFFFFFFFFu) {
      error_ = ZipError::Zip64;
      entries_.clear();
      return false;
    }
    z.nameStart = static_cast<uint32_t>(names_.size());
    z.nameLen = static_cast<uint32_t>(nameLen);
    names_.append(reinterpret_cast<const char*>(d + kDirBytes), nameLen);
    entries_.push_back(z);
    p += kDirBytes + nameLen + extraLen + commentLen;
  }
  return true;
}

std::string_view Zip::name(int i) const {
  const ZipEntry& z = entry(i);
  return std::string_view(names_.data() + z.nameStart, z.nameLen);
}

int Zip::find(std::string_view name) const {
  for (int i = 0; i < count(); ++i)
    if (this->name(i) == name) return i;
  return -1;
}

bool Zip::extract(std::string_view name, store::Text& out, size_t maxBytes) {
  const int i = find(name);
  if (i < 0) {
    out.clear();
    error_ = ZipError::Missing;
    return false;
  }
  return extract(i, out, maxBytes);
}

bool Zip::extract(int i, store::Text& out, size_t maxBytes) {
  return extractEntry(*src_, entry(i), out, maxBytes, &error_);
}

bool extractEntry(Source& src, const ZipEntry& z, store::Text& out, size_t maxBytes, ZipError* error) {
  out.clear();
  if (error) *error = ZipError::None;
  auto fail = [&](ZipError e) {
    out.clear();
    out.shrink_to_fit();
    if (error) *error = e;
    return false;
  };
  if (z.flags & 1) return fail(ZipError::Encrypted);
  if (z.method != 0 && z.method != 8) return fail(ZipError::Method);
  if (z.size > maxBytes) return fail(ZipError::TooLarge);
  // A stored entry's sizes agree; a deflated one is never more than a
  // little larger than its data (stored blocks), so a compressed size far
  // past it is damage, not a book.
  if (z.method == 0 && z.compressedSize != z.size) return fail(ZipError::Damaged);
  if (z.method == 8 && z.compressedSize > z.size + z.size / 8 + 1024) return fail(ZipError::Damaged);
  uint8_t local[kLocalBytes];
  if (!src.read(z.localOffset, local, kLocalBytes)) return fail(ZipError::ReadFailed);
  if (u32(local) != kLocalSig) return fail(ZipError::Damaged);
  const uint64_t dataAt = static_cast<uint64_t>(z.localOffset) + kLocalBytes + u16(local + 26) + u16(local + 28);
  if (dataAt + z.compressedSize > src.size()) return fail(ZipError::Damaged);
  out.resize(z.size);
  uint8_t* o = reinterpret_cast<uint8_t*>(out.data());
  if (z.method == 0) {
    if (z.size && !src.read(dataAt, o, z.size)) return fail(ZipError::ReadFailed);
  } else {
    store::Text packed;
    packed.resize(z.compressedSize);
    uint8_t* in = reinterpret_cast<uint8_t*>(packed.data());
    if (z.compressedSize && !src.read(dataAt, in, z.compressedSize)) return fail(ZipError::ReadFailed);
    size_t produced = 0;
    const InflateResult res = inflate(in, z.compressedSize, o, z.size, produced);
    if (res == InflateResult::NoMemory) return fail(ZipError::NoMemory);
    if (res != InflateResult::Ok) return fail(ZipError::BadData);
  }
  if (crc32(o, z.size) != z.crc) return fail(ZipError::BadData);
  return true;
}

bool Zip::extractStart(int i, store::Text& out, size_t want) {
  out.clear();
  error_ = ZipError::None;
  const ZipEntry& z = entry(i);
  auto fail = [&](ZipError e) {
    out.clear();
    error_ = e;
    return false;
  };
  if (z.flags & 1) return fail(ZipError::Encrypted);
  if (z.method != 0 && z.method != 8) return fail(ZipError::Method);
  uint8_t local[kLocalBytes];
  if (!src_->read(z.localOffset, local, kLocalBytes)) return fail(ZipError::ReadFailed);
  if (u32(local) != kLocalSig) return fail(ZipError::Damaged);
  const uint64_t dataAt = static_cast<uint64_t>(z.localOffset) + kLocalBytes + u16(local + 26) + u16(local + 28);
  if (dataAt + z.compressedSize > src_->size()) return fail(ZipError::Damaged);
  const size_t n = std::min<size_t>(want, z.size);
  out.resize(n);
  uint8_t* o = reinterpret_cast<uint8_t*>(out.data());
  if (z.method == 0) {
    if (n && !src_->read(dataAt, o, n)) return fail(ZipError::ReadFailed);
    return true;
  }
  // Deflated: enough packed bytes for `n` of its own, even stored as they
  // are (a JPEG's, which do not shrink), and the bytes made before the
  // packed ones ran out or `out` filled are good.
  const size_t packedLen = std::min<size_t>(z.compressedSize, n + n / 8 + 1024);
  store::Text packed;
  packed.resize(packedLen);
  uint8_t* in = reinterpret_cast<uint8_t*>(packed.data());
  if (packedLen && !src_->read(dataAt, in, packedLen)) return fail(ZipError::ReadFailed);
  size_t produced = 0;
  if (inflate(in, packedLen, o, n, produced) == InflateResult::NoMemory) return fail(ZipError::NoMemory);
  out.resize(produced);
  return true;
}

}  // namespace book
