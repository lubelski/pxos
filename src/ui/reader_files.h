// What the Reader keeps in internal flash, in files of the store's folder
// (store/files.h, docs/reader.md): every book's place and how far into it
// that is, and every book's title and author, so that the library is listed
// with no book opened. Either file lost or damaged is a place or a slow
// listing lost, and no more. Pure C++.
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace ui {

inline constexpr const char* kReaderPlacesFile = "reader-places.bin";
inline constexpr const char* kReaderTitlesFile = "reader-titles.bin";

// How far into a book, of kReaderWhole; or not known.
inline constexpr uint16_t kReaderWhole = 10000, kReaderUnknown = 0xFFFF;

// A book begun: its key (readerBookKey()), its place (readerPlace()) and
// how far that is.
struct ReaderKept {
  uint32_t key = 0, place = 0;
  uint16_t far = kReaderUnknown;
  bool operator==(const ReaderKept&) const = default;
};

// The books begun, the one opened last first. The oldest go past kMost.
class ReaderPlaces {
 public:
  static constexpr int kMost = 500;

  int count() const { return static_cast<int>(books_.size()); }
  const ReaderKept& at(int i) const { return books_[static_cast<size_t>(i)]; }
  // A book's, or null.
  const ReaderKept* find(uint32_t key) const;
  // How many were opened since it was: count() for one that was never.
  int since(uint32_t key) const;
  // The book opened last. False when nothing changed.
  bool put(const ReaderKept& book);

  std::vector<uint8_t> encode() const;
  // False, with none, for bytes that are not whole.
  bool decode(const std::vector<uint8_t>& bytes);

 private:
  std::vector<ReaderKept> books_;
};

// A book's title, author and file's name, by its key; `read` once they were
// read from it, which a book that does not open never is.
struct ReaderTitle {
  std::string title, author, file;
  bool read = false;
};
using ReaderTitles = std::map<uint32_t, ReaderTitle>;

// Those that were read: `listed`'s, then others, up to kMostTitles.
inline constexpr size_t kMostTitles = 400, kMaxTitleBytes = 250;
std::vector<uint8_t> encodeReaderTitles(const ReaderTitles& titles, const std::vector<uint32_t>& listed);
// Adds them to `titles`. False, with none added, for bytes that are not
// whole.
bool decodeReaderTitles(const std::vector<uint8_t>& bytes, ReaderTitles& titles);

}  // namespace ui
