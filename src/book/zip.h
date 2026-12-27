// Reading a ZIP archive, as an EPUB is one (docs/reader.md): its central
// directory, and one entry at a time, stored or deflated (inflate.h), each
// checked against its CRC-32. Original code for this project. Pure C++.
//
// The archive is read through a Source, a file read at an offset: on the
// device the microSD card (card_books.h), in the host tests memory. Only
// what is asked for is read: the end of the file for the directory, then
// each entry's local header and data. Everything held grows with the
// archive (the names, the entry table, an entry's bytes) and is in bulk
// memory (store/memory.h): PSRAM on the device.
//
// Limits, so a huge or broken file fails with a reason and never takes the
// device down: kMaxEntries entries, a central directory of at most
// kMaxDirectoryBytes, and each entry's size checked against the caller's
// limit before anything is allocated for it. Not read: ZIP64 archives,
// encrypted entries, and methods other than stored (0) and deflate (8).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "../store/memory.h"

namespace book {

// A file read at an offset.
class Source {
 public:
  virtual ~Source() = default;
  virtual uint64_t size() const = 0;
  // Exactly `len` bytes from `offset`; false when they cannot be read.
  virtual bool read(uint64_t offset, uint8_t* out, size_t len) = 0;
};

// A Source over bytes in memory (the host tests).
class MemorySource : public Source {
 public:
  MemorySource(const uint8_t* data, size_t len) : data_(data), len_(len) {}
  uint64_t size() const override { return len_; }
  bool read(uint64_t offset, uint8_t* out, size_t len) override;

 private:
  const uint8_t* data_;
  size_t len_;
};

// The CRC-32 of ZIP (and PNG, and zlib's crc32), of `len` bytes.
uint32_t crc32(const uint8_t* data, size_t len, uint32_t crc = 0);

constexpr int kMaxEntries = 8192;
constexpr size_t kMaxDirectoryBytes = 1024 * 1024;

// Why a ZIP could not be read, or an entry not taken from it.
enum class ZipError : uint8_t {
  None,
  ReadFailed,   // the source did not read
  NotZip,       // no end of central directory record
  Zip64,        // a ZIP64 archive
  TooMany,      // more than kMaxEntries entries, or a directory too large
  Damaged,      // a directory or local header that does not hold together
  Missing,      // no entry of that name
  TooLarge,     // the entry is larger than the caller's limit
  Encrypted,
  Method,       // a compression method other than stored and deflate
  BadData,      // the deflate stream is damaged, or its CRC-32 does not match
  NoMemory,     // inflate's tables could not be allocated
};
const char* zipErrorName(ZipError e);  // "none", "read_failed", "not_zip", ...

struct ZipEntry {
  uint32_t nameStart = 0, nameLen = 0;  // in Zip's names
  uint16_t method = 0, flags = 0;
  uint32_t crc = 0;
  uint32_t compressedSize = 0, size = 0;
  uint32_t localOffset = 0;
};

// The bytes of entry `z` of the ZIP in `src` into `out`, when it is at most
// `maxBytes`: what Zip::extract() does, from an entry found before, over a
// Source of the same file opened again, as the cover's worker reads a
// picture in a book's text while the UI keeps the book open
// (ui/reader_pictures.h). False, with `error` when given, when it cannot be
// taken; `out` is then empty.
bool extractEntry(Source& src, const ZipEntry& z, store::Text& out, size_t maxBytes, ZipError* error = nullptr);

class Zip {
 public:
  // Reads the central directory. False, with error(), when it cannot.
  bool open(Source& src);
  ZipError error() const { return error_; }

  int count() const { return static_cast<int>(entries_.size()); }
  const ZipEntry& entry(int i) const { return entries_[static_cast<size_t>(i)]; }
  std::string_view name(int i) const;
  // The entry named exactly `name`, or -1. ZIP names are case-sensitive,
  // and so is this.
  int find(std::string_view name) const;

  // Entry `i`'s bytes into `out`, when it is at most `maxBytes`. False,
  // with error(), when it cannot be taken; `out` is then empty.
  bool extract(int i, store::Text& out, size_t maxBytes);
  // By name.
  bool extract(std::string_view name, store::Text& out, size_t maxBytes);
  // The first `want` bytes of entry `i` (fewer when it is shorter, or its
  // data runs out), unchecked: its CRC-32 covers the whole of it. For a
  // file's header, as a picture's size is read. Only what they need is
  // read from the source: `want` bytes stored, a little more deflated.
  bool extractStart(int i, store::Text& out, size_t want);

 private:
  Source* src_ = nullptr;
  store::Text names_;
  store::List<ZipEntry> entries_;
  ZipError error_ = ZipError::None;
};

}  // namespace book
