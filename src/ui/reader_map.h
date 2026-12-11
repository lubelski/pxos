// A book by the size of its chapters (docs/reader.md): how far into it a
// place is, and how long each entry of its contents is. How many pages a
// book has is not known without setting every chapter, so a chapter is as
// long as its XHTML, which the ZIP's directory gives. Pure C++.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace ui {

struct ReaderMap {
  // Where each chapter starts, in bytes, and where the last one ends.
  std::vector<uint64_t> start = {0};

  // The next chapter, of `bytes`: no chapter is nothing at all.
  void add(uint32_t bytes) { start.push_back(start.back() + std::max<uint32_t>(bytes, 1)); }
  int chapters() const { return static_cast<int>(start.size()) - 1; }
  uint64_t total() const { return start.back(); }
  // Byte `offset` of chapter `i`'s text, which is `textLen` long.
  uint64_t at(int i, uint32_t offset, size_t textLen) const {
    if (i < 0 || i >= chapters()) return 0;
    const uint64_t from = start[static_cast<size_t>(i)], size = start[static_cast<size_t>(i) + 1] - from;
    return textLen == 0 ? from : std::min(from + size * std::min<uint64_t>(offset, textLen) / textLen, from + size - 1);
  }
  // The chapter that `at` is in.
  int chapterAt(uint64_t at) const {
    const auto it = std::upper_bound(start.begin(), start.end(), at);
    return std::clamp(static_cast<int>(it - start.begin()) - 1, 0, std::max(0, chapters() - 1));
  }
  // at()'s byte of its text.
  uint32_t offsetAt(uint64_t at, size_t textLen) const {
    const size_t i = static_cast<size_t>(chapterAt(at));
    const uint64_t size = start[i + 1] - start[i];
    return static_cast<uint32_t>(std::min<uint64_t>((at - std::min(at, start[i])) * textLen / size, textLen));
  }
};

// A row of Contents: an entry of the book's, by its number, or a chapter of
// a book that has none.
struct ReaderContentsRow {
  int spine = 0, depth = 0;
  // Its part of the book, in the map's bytes: from its chapter to the next
  // one that has an entry. Of several entries in a chapter the first has
  // it, and the others' are empty.
  uint64_t from = 0, to = 0;
};

inline void sizeContents(std::vector<ReaderContentsRow>& rows, const ReaderMap& map) {
  std::vector<int> spines;
  for (const ReaderContentsRow& r : rows) spines.push_back(r.spine);
  std::sort(spines.begin(), spines.end());
  std::vector<bool> seen(static_cast<size_t>(std::max(0, map.chapters())), false);
  for (ReaderContentsRow& r : rows) {
    r.from = r.to = 0;
    if (r.spine < 0 || r.spine >= map.chapters() || seen[static_cast<size_t>(r.spine)]) continue;
    seen[static_cast<size_t>(r.spine)] = true;
    const auto next = std::upper_bound(spines.begin(), spines.end(), r.spine);
    const int end = next == spines.end() ? map.chapters() : std::min(*next, map.chapters());
    r.from = map.start[static_cast<size_t>(r.spine)];
    r.to = map.start[static_cast<size_t>(end)];
  }
}

// The row that chapter `spine` is under: the first of those that start in
// the last chapter at or before it, or -1 when it comes before them all.
inline int contentsRowOf(const std::vector<ReaderContentsRow>& rows, int spine) {
  int at = -1;
  for (size_t i = 0; i < rows.size(); ++i)
    if (rows[i].spine <= spine && (at < 0 || rows[i].spine > rows[static_cast<size_t>(at)].spine))
      at = static_cast<int>(i);
  return at;
}

}  // namespace ui
