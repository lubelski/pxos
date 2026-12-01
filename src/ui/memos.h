// Memos: the text of each memo and how it is stored. Pure C++.
//
// The old format, read only to move memos into the record store: each memo
// was one file, "memo-<id as 8 hex digits>":
//   "X4MO", format version (1), id (u32), text length (u32), the text
//   (UTF-8; the keyboard types ASCII), then a CRC-32 of everything before it.
// One more record, "memos", holds the book's own state:
//   "X4MB", format version (1), the next id to give (u32), CRC-32.
// Integers are little-endian. A memo's first line is its title.
//
// A first run is one with no collection file and no old memo files: the
// placeholder memos are written then as ordinary memos, which the user can
// edit or delete, and they do not come back once deleted.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "../store/categories.h"
#include "../store/collection.h"
#include "../store/import.h"
#include "app_prefs.h"
#include "records.h"

namespace ui {

struct Memo {
  uint32_t id = 0;  // 0: not stored yet
  std::string text;
  uint32_t category = 0;  // store::kUnfiled, or a number in Memos' categories (store/categories.h)
};

// The list showing every memo: not a category (store/categories.h).
constexpr uint32_t kAllCategories = 0xFFFFFFFFu;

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

// Memos' own preferences (app_prefs.h), Memos > Options > Preferences…:
//   Font: the memo text's size, and the list's with it (docs/memos.md).
//   Sort by: the list's order. Created is the order the memos were made
//     (the store's, and the only order before this preference); Title is
//     by the first line, A to Z, ignoring case; Last edited puts the memo
//     saved last first, by the store's sequence of changes, never by the
//     clock, so a wrong clock reorders nothing.
// Font is Palm's four styles (docs/fonts.md). Until 2026-12-01 it was
// Small, Medium and Large, three sizes of Inter, stored as 0, 1 and 2 in
// version 1 of the record: version 2 is these, and a version 1 record
// loads Small and Medium as Standard and Large as Large
// (upgradeFontPref()), and so does a settings.txt naming them.
enum class MemoFont : uint8_t { Standard, Bold, Large, LargeBold };
enum class MemoSort : uint8_t { Created, Title, LastEdited };
constexpr int kMemoFontCount = 4;
constexpr int kMemoSortCount = 3;
enum MemosPref : int { kMemosPrefFont = 0, kMemosPrefSortBy = 1 };
extern const AppPrefsSpec kMemosPrefs;
// The Font choices' names, Memos' and Tasks' alike: "Standard", "Bold",
// "Large", "Large Bold".
extern const char* const kFontStyleNames[kMemoFontCount];
// The old Font words settings.txt may hold: "Small" and "Medium" are
// Standard, "Large" is Large (the same word).
extern const AppPrefAlias kOldFontWords[2];
// Brings a version 1 record of Memos' or Tasks' preferences to version 2:
// its Font (the first value) Small (0) or Medium (1) to Standard, Large (2)
// to Large. The other values keep their meaning.
bool upgradeFontPref(uint8_t fromVersion, uint32_t* values, int count);

// All memos, in the order Sort by asks for (Created until told): the "memos" collection of the
// record store (src/store/collection.h), each memo one record whose body is
// its text and whose title is its first line. Its one field of its own is
// its category's number, "category-number" (store/categories.h), absent
// when it is Unfiled; any other field a file brought in is kept as it is.
// Its record version is kMemoRecordVersion.
//
// The list shows the memos of one category, or all of them
// (setFilter): count(), at() and indexOf() are places in it.
//
// Without a collection, memos live in memory only.
//
// Moving the old memos in: until this build, each memo was its own file
// (the format above, in the folder `legacy`). On the first load that finds
// any, every memo that decodes is added to the collection with its old id,
// in its old order, in one write; the collection is then read back from
// flash, and only the old files whose memo reads back the same are
// removed, with the old book record. A file that does not decode is left
// where it is and counted. Doing it again after a cut-off run adds nothing
// twice: a memo whose id the collection knows is not added again.
constexpr uint16_t kMemoRecordVersion = 1;

class MemoBook {
 public:
  MemoBook(store::Collection* memos, RecordStore* legacy = nullptr, store::LogFn log = nullptr);

  struct LoadReport {
    bool storeOk = false;  // the collection can be written
    bool seeded = false;   // first run: the placeholders were written
    int loaded = 0;
    int damaged = 0;  // store entries skipped (store/collection.h)
    // Moving the old memo files in.
    int legacyFound = 0;     // old memo files that decoded
    int legacyDamaged = 0;   // old memo files that did not, left in place
    int legacyMoved = 0;     // added to the collection now
    int legacyVerified = 0;  // read back from flash the same
    int legacyRemoved = 0;   // old files removed (the book record included)
  };
  LoadReport load();

  // The list's order. Indexes below are places in it.
  void setOrder(MemoSort s);
  MemoSort order() const { return sort_; }

  // The category the list shows, or kAllCategories (the default).
  void setFilter(uint32_t category);
  uint32_t filter() const { return filter_; }

  // The list as it shows: its memos, in order.
  int count() const;
  Memo at(int i) const;
  int indexOf(uint32_t id) const;  // -1 when not in the list showing
  // Every memo, whatever the list shows.
  int total() const { return memos_->count(); }
  bool find(uint32_t id, Memo& out) const;
  // Memos in `category` (kAllCategories: all), and the place of memo `id`
  // among them in the list's order (-1 when it is not one of them).
  int countIn(uint32_t category) const;
  int placeIn(uint32_t id, uint32_t category) const;

  // Stores `text` as memo `id`, or as a new memo when id is 0, in
  // `category`, and returns its id (0 when the store refused its fields).
  // `stored` is false when the store refused the write: the memo is then
  // kept in memory only, so nothing typed is lost before a restart.
  uint32_t put(uint32_t id, const std::string& text, uint32_t category, bool& stored);
  // As put(), keeping the memo's category (Unfiled for a new one); returns
  // its place in the list showing, -1 when it is not in it.
  int save(uint32_t id, const std::string& text, bool& stored);
  // Moves memo `id` to `category`, as stored now.
  bool setCategory(uint32_t id, uint32_t category, bool& stored);
  // Every memo in `from` to `to`, in one write (a category deleted or
  // merged). Returns how many.
  int moveCategory(uint32_t from, uint32_t to, bool& stored);
  // Category `n` was renamed: the card files of its memos are written
  // again (store::Collection::recopy).
  void recopyCategory(uint32_t n);
  // False when the store refused; the memo is gone from memory either way.
  bool remove(uint32_t id);

  const store::Collection& collection() const { return *memos_; }

 private:
  void migrate(LoadReport& r);

  // The collection's indexes in the list's order, every memo, made again
  // when the collection or the order has changed since (any put, insert or
  // remove bumps its changes(), Import and Restore included); and those of
  // the category the list shows.
  const std::vector<int>& places() const;
  const std::vector<int>& shown() const;

  store::Collection own_;  // used when no collection is given: memory only
  store::Collection* memos_;
  MemoSort sort_ = MemoSort::Created;
  uint32_t filter_ = kAllCategories;
  mutable std::vector<int> places_;
  mutable bool placesValid_ = false;
  mutable uint32_t placesChanges_ = 0;
  mutable int placesCount_ = -1;
  mutable std::vector<int> shown_;
  mutable bool shownValid_ = false;
  RecordStore* legacy_;
  store::LogFn log_;
};

// A memo's title: its first line.
std::string memoTitle(std::string_view text);

// What the record store's snapshots, Import and Restore need to know of
// Memos (store/import.h): its names, its record version, the longest memo
// (kMemoMaxBytes) and its titles.
store::AppRules memoRules();

}  // namespace ui
