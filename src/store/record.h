// A record in the store, and its plain-text copy on the card. Pure C++.
//
// Every app keeps its items (memos now; tasks, contacts and events later)
// as records in a collection (collection.h). The store does not know what
// a memo is: an app gives each record a title for lists, its own fields
// (`key: value`, one line each) and a body. The store adds the rest:
//
//   id        8 lowercase hex digits, random, checked against every id the
//             collection holds or has deleted (never 0, never reused)
//   v         the app's record version, so a later app can read older ones
//   rev       goes up by one on every save; a deletion is one more rev
//   hash      a content hash of the app's fields and the body (contentHash)
//   created   when the record was first saved, from the clock chip
//   modified  when it was last saved, from the clock chip
//
// Times are seconds since 2000-01-01 in the clock chip's local time, or
// kNoTime when the chip did not answer or said its time was not good: a
// record then carries no time rather than a wrong one. Order never comes
// from times: lists keep the order records were made in (`born`, a
// store-wide sequence number), so a wrong clock reorders nothing.
//
// The card copy (cardText) is one file per record, readable in any text
// editor:
//
//   id: 3f9a0c12
//   v: 1
//   rev: 4
//   hash: 9e1f20c4b7a85d36
//   created: 2026-11-29T22:32:05
//   modified: 2026-11-29T22:40:11
//   <the app's fields, one "key: value" line each>
//   <a blank line>
//   <the body, exactly as stored>
//
// created and modified are left out when there is no time.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "memory.h"

namespace store {

constexpr int64_t kNoTime = -1;

// A record's text lives in PSRAM on the device (memory.h): Text, Fields.
struct Field {
  Text key, value;
  bool operator==(const Field& o) const { return key == o.key && value == o.value; }
};
using Fields = List<Field>;

struct Record {
  uint32_t id = 0;
  uint16_t v = 1;
  uint32_t rev = 0;
  uint64_t hash = 0;
  int64_t created = kNoTime;
  int64_t modified = kNoTime;
  uint32_t born = 0;  // the store-wide sequence number of its first save: list order
  uint32_t seq = 0;   // the store-wide sequence number of its last change
  Text title;
  Fields fields;  // the app's, in its order, unknown ones kept as they are
  Text body;
  bool deleted = false;     // a tombstone: kept until the card copy is removed
  bool cardPending = true;  // the card does not hold this revision yet
};

// The store's own header keys. An app's field may not use them.
bool reservedKey(std::string_view key);
// An app field's key: 1 to 32 of a-z, 0-9 and '-', not reserved.
bool validFieldKey(std::string_view key);
// A field's value is one line: no CR or LF, at most 1000 bytes.
bool validFieldValue(std::string_view value);

// 64-bit FNV-1a of the fields as "key: value\n" lines, a "\n", then the
// body. The same bytes the card file holds after its store lines, so a
// file edited on a computer shows up as a hash that no longer matches.
uint64_t contentHash(const Fields& fields, std::string_view body);

// "3f9a0c12". `out` holds 9 bytes.
void formatId(uint32_t id, char out[9]);
// Exactly 8 lowercase hex digits, not all zero.
bool parseId(const char* s, size_t n, uint32_t& id);
// "2026-11-29T22:32:05".
void formatTime(int64_t seconds, char* out, size_t len);

// The card file's bytes for a live record.
Text cardText(const Record& r);
// The file name on the card: "3f9a0c12.txt", or ".tmp" while it is written.
std::string cardName(uint32_t id, bool temp = false);

// What the start of a file on the card says about itself. `ours` means it
// begins with an "id: " line naming `id` and has rev and hash lines before
// its blank line: a file this store wrote. Anything else is left alone.
struct CardHeader {
  bool ours = false;
  // The first line is "id: " and 8 hex digits (`id`), whatever follows: a
  // temp file of ours cut off partway still has it.
  bool idLine = false;
  uint32_t id = 0;
  uint32_t rev = 0;
  uint64_t hash = 0;
  // The hash of the file's own fields and body, as contentHash computes
  // it. Differs from `hash` when the file was changed after it was written.
  uint64_t contentHash = 0;
};
CardHeader parseCardFile(const uint8_t* p, size_t n);

// A whole card file read back as a record, for Import and Restore: the
// header's id, v, rev and hash, the app's fields (the header lines that
// are not the store's own, in order), the body, and the hash of the
// file's own fields and body. False when the file does not begin with our
// header (parseCardFile's `ours`) or an app field line is not valid
// (validFieldKey, validFieldValue).
struct CardRecord {
  uint32_t id = 0;
  uint16_t v = 1;
  uint32_t rev = 0;
  uint64_t hash = 0;
  uint64_t contentHash = 0;
  Fields fields;
  Text body;
};
bool parseCardRecord(const uint8_t* p, size_t n, CardRecord& out);

// A record to put back into a collection, from Import or Restore
// (Collection::putBack). `id` 0: a new id.
struct Incoming {
  uint32_t id = 0;
  uint16_t v = 1;
  Text title;
  Fields fields;
  Text body;
};

}  // namespace store
