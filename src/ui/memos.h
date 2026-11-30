// Memos: the text of each memo and how it is stored. Pure C++.
//
// Each memo is one record, "memo-<id as 8 hex digits>":
//   "X4MO", format version (1), id (u32), text length (u32), the text
//   (UTF-8; the keyboard types ASCII), then a CRC-32 of everything before it.
// One more record, "memos", holds the book's own state:
//   "X4MB", format version (1), the next id to give (u32), CRC-32.
// Integers are little-endian. A memo's first line is its title. There are no
// categories yet.
//
// The "memos" record's absence means a first run: the placeholder memos are
// written then as ordinary memos, which the user can edit or delete, and
// they do not come back once deleted.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "records.h"

namespace ui {

struct Memo {
  uint32_t id = 0;  // 0: not stored yet
  std::string text;
};

// The longest memo the keyboard will type, in bytes.
constexpr size_t kMemoMaxBytes = 4000;

constexpr uint8_t kMemoFormatVersion = 1;
std::string memoRecordName(uint32_t id);  // "memo-0000002a"
void encodeMemo(const Memo& m, std::vector<uint8_t>& out);
// False when the bytes are short, damaged, or of another format version.
bool decodeMemo(const uint8_t* in, size_t len, Memo& out);

// The placeholder memos a first run starts with.
int seedMemoCount();
const char* seedMemoText(int i);

// All memos, in the order they were made, kept in memory and written
// through to a RecordStore. Without a store, memos live in memory only.
class MemoBook {
 public:
  explicit MemoBook(RecordStore* store) : store_(store) {}

  struct LoadReport {
    bool storeOk = false;  // the store could be listed
    bool seeded = false;   // first run: the placeholders were written
    int loaded = 0;
    int damaged = 0;  // records skipped: bad CRC, unknown version, short
  };
  LoadReport load();

  int count() const { return static_cast<int>(memos_.size()); }
  const Memo& at(int i) const { return memos_[static_cast<size_t>(i)]; }
  int indexOf(uint32_t id) const;  // -1 when not found

  // Stores `text` as memo `id`, or as a new memo at the end when id is 0,
  // and returns its index. `stored` is false when the store refused the
  // write: the memo is then kept in memory only, so nothing typed is lost
  // before a restart.
  int save(uint32_t id, const std::string& text, bool& stored);
  // False when the store refused; the memo is gone from memory either way.
  bool remove(uint32_t id);

 private:
  bool writeBook();
  bool writeMemo(const Memo& m);

  RecordStore* store_;
  std::vector<Memo> memos_;
  uint32_t nextId_ = 1;
};

}  // namespace ui
