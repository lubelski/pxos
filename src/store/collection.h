// A collection: every record of one app (memos, later tasks, contacts,
// events), kept in one file in internal flash, which is the one
// authoritative store. Pure C++: the host tests and the simulator run it
// unchanged. docs/storage.md describes the format for people.
//
// Why one file per app: opening many small files is what is slow on the
// device's littlefs (the storage probe: 100 files took 0.8 s to scan, 500
// took 15 s, 1,000 took 57 s), so boot reads one file per app.
//
// How a save is written: it is appended. Each save adds one entry for the
// record to the end of the file (append-and-compact), so a save costs about
// one record's bytes, not the whole store's. Rewriting the file whole
// through "<name>.db.tmp" and a rename (compaction) costs the whole store
// (1.4 s for 500 records on the device), so a save does not do it: once
// the entries no longer current (older revisions, card-copy marks) outweigh
// the current ones, compaction is due (compactDue()), and the device runs
// it at a moment nobody is waiting on, before sleep or after a while idle
// (compactIfDue(), src/main.cpp). Two cases still rewrite inside a save: the
// file's first write, and a file with a torn tail. A save also rewrites
// when the dead entries pass a ceiling far above "due" (compactCeiling()),
// so a device that is never idle and never sleeps still has a file of
// bounded size. The bench (bench.h) times both ways on the device.
//
// The file ("<collection>.db"), integers little-endian:
//   header   "X4ST", format version (1), three zero bytes
//   entries, one after another, each:
//     0  "X4RE"
//     4  kind: 1 a record, 2 a deletion (tombstone), 3 a card copy made
//     5  flags: bit 0, the card copy is pending
//     6  v (u16), the app's record version
//     8  seq (u32), the store-wide sequence number of this entry
//    12  id (u32)
//    16  rev (u32)
//    20  born (u32), the seq of the record's first save: list order
//    24  created (i64), seconds since 2000-01-01, -1 for no time
//    32  modified (i64)
//    40  hash (u64), contentHash() of the fields and body
//    48  title length (u16), then 2 zero bytes
//    52  fields length (u32): "key: value\n" lines
//    56  body length (u32)
//    60  the title, the fields, the body
//     then a CRC-32 of everything from "X4RE" to here
// Loading reads the file once, in order; the entry with the highest seq for
// an id is its state, and a kind-3 entry clears the pending flag of the
// revision it names. A kind-3 entry of revision 0 (the seq mark, written by
// a rewrite that forgot the entry holding the highest seq) names no record:
// it only keeps the store's sequence number from going back. An entry that fails its CRC or its lengths is damaged:
// it is counted, skipped, and reading goes on from the next "X4RE". An entry
// cut off by the end of the file is a torn tail, left by an append that
// failed; the next save rewrites the file without it.
//
// A file that is there but cannot be used (no "X4ST", a newer format
// version, a read error) is left as it is: the collection keeps records in
// memory, and every save is refused, so nothing a person might recover is
// written over.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "files.h"
#include "memory.h"
#include "record.h"

namespace store {

using LogFn = void (*)(const char* line);
// The clock chip: seconds since 2000-01-01, false when it has no good time.
using ClockFn = bool (*)(int64_t& seconds);
using RandomFn = uint32_t (*)();
using MsFn = uint32_t (*)();
// Logs free memory at a named moment ("bench_start", ...): the bench's
// heap lines. The device's logs a "ui: heap" line; the tests record it.
using HeapFn = void (*)(const char* when);

// What a collection needs from the device. Any of them may be null: no
// clock means no times, no random source a fixed pseudo-random sequence,
// no ms clock zero timings, no log silence.
struct Env {
  ClockFn clock = nullptr;
  RandomFn random = nullptr;
  MsFn nowMs = nullptr;
  LogFn log = nullptr;
};

constexpr uint8_t kStoreFormatVersion = 1;
constexpr size_t kFileHeaderBytes = 8;
constexpr size_t kEntryHeaderBytes = 60;
constexpr size_t kEntryOverheadBytes = kEntryHeaderBytes + 4;
// Compaction is due once the entries no longer current are more than the
// current ones and at least this many bytes.
constexpr size_t kCompactMinDeadBytes = 16 * 1024;
// A save rewrites the file itself only past the ceiling: entries no longer
// current more than kCompactCeilingFactor times the current ones, and at
// least kCompactCeilingMinBytes. Compaction at a quiet moment keeps the
// file far below it; it is there for a device that never gets one.
constexpr size_t kCompactCeilingFactor = 4;
constexpr size_t kCompactCeilingMinBytes = 256 * 1024;
inline size_t compactCeiling(size_t liveBytes) {
  const size_t f = kCompactCeilingFactor * liveBytes;
  return f > kCompactCeilingMinBytes ? f : kCompactCeilingMinBytes;
}

struct LoadReport {
  // False: the file is there and was left as it is (`reason`); saves are
  // refused. Memory-only collections are always usable.
  bool usable = true;
  bool existed = false;  // the file was there: not a first run
  // "none"; "new" (no file yet); "adopted_tmp" (a whole "<name>.db.tmp"
  // with no "<name>.db", from a rewrite cut off between its two steps);
  // "cut_tmp" (part of one, from the file's first write: nothing was saved
  // before it, so the whole entries it holds are taken up and saving goes
  // on); "unavailable" (no storage); "read_failed"; "bad_header";
  // "newer_version"; "tmp_damaged".
  const char* reason = "none";
  int records = 0;
  int deleted = 0;  // tombstones whose card copy is not removed yet
  int damaged = 0;  // entries skipped
  bool torn = false;
  int pending = 0;  // card copies waiting
  uint32_t bytes = 0;
  uint32_t ms = 0;
};

// What resolving a card file's fields made (CardForm::resolve): for
// categories, the ones made for names the device did not know, and the
// records filed Unfiled for want of room.
struct CardResolve {
  std::vector<std::string> made;
  int unfiled = 0;
};

// How an app's fields in flash differ from its card file's: a category's
// number in flash, its name on the card (categories.h). A collection
// without one keeps the same fields in both places.
class CardForm {
 public:
  virtual ~CardForm() = default;
  // The card file's fields for a record's stored ones.
  virtual void toCard(const Fields& stored, Fields& out) const = 0;
  // A card file's fields in the stored form, as far as can be without
  // changing anything: names known become numbers; a line the card never
  // holds (a stored-only key a person typed) is dropped; a name not known
  // is left as it is, for resolve().
  virtual void fromCard(Fields& fields) const = 0;
  // After fromCard(), when the record is put (Import, Restore): what is
  // left unknown is made, or filed as nothing (Unfiled) when it cannot be.
  virtual void resolve(Fields& fields, CardResolve& r) = 0;
};

class Collection {
 public:
  // `files` null: records in memory only, every save succeeds.
  Collection(const char* name, Files* files, const Env& env = Env());

  const std::string& name() const { return name_; }
  const std::string& fileName() const { return fileName_; }
  Files* files() const { return files_; }

  // Reads the file. Logs "ui: store load app=... records=... damaged=...
  // ms=...".
  LoadReport load();
  bool usable() const { return usable_; }
  bool existed() const { return existed_; }
  // Writes an empty collection's file when there is none, so the next boot
  // is not a first run.
  bool create();

  // The card form (above): null, the default, for none. `f` must outlive
  // the collection's use.
  void setCardForm(CardForm* f) { form_ = f; }
  CardForm* cardForm() const { return form_; }
  // A record as its card file holds it: its fields in the card's form,
  // their content hash, and the file's bytes (record.h, cardText). The
  // card copy, snapshots and Import's write-back use these, never the
  // stored fields.
  Fields cardFields(const Record& r) const;
  uint64_t cardHash(const Record& r) const;
  Text cardTextOf(const Record& r) const;
  // The card form of these records changed with no new revision (a
  // category renamed): their copies wait again, so the card copy rewrites
  // their files. In memory only: after a restart the next full catch-up
  // finds the files' hashes no longer the store's and rewrites them.
  void recopy(const std::vector<uint32_t>& ids);

  int count() const { return static_cast<int>(live_.size()); }
  const Record& at(int i) const { return live_[static_cast<size_t>(i)]; }
  int indexOf(uint32_t id) const;  // -1 when not found
  const List<Record>& tombstones() const { return gone_; }
  // True for an id held now or deleted and still remembered.
  bool knows(uint32_t id) const;

  // Saves a record: `id` 0, or one the collection does not hold, makes a
  // new one with a new random id. Returns its index, or -1 for fields the
  // store refuses (a reserved or malformed key, a value with a line
  // break). The record changes in memory whatever happens; `stored` says
  // whether it reached flash. Saving the same content again writes
  // nothing.
  int put(uint32_t id, uint16_t v, std::string_view title, const Fields& fields, std::string_view body, bool& stored);
  // Adds records that are not in the collection yet, keeping their ids, v,
  // times and order (born is given in the order of `recs`), in one write.
  // An id of 0, or one already known, gets a new random id. With `stamp`,
  // a record with no times gets the clock's now. For moving old records in
  // (their times are not known: none) and for a first run's placeholders.
  bool insert(std::vector<Record> recs, bool stamp = false);
  // Deletes a record. Its id stays, as a tombstone, until its card copy is
  // removed. False when the deletion did not reach flash.
  bool remove(uint32_t id);
  // Puts records back, for Restore and Import, in one write. Each of `in`
  // becomes a new revision of its id, unless it holds what the record
  // holds now: a record deleted since comes back with its id, its place
  // in the list and one more revision than its deletion; an id the
  // collection never knew is added with it, at the end; id 0 gets a new
  // one. Then each live id in `drop` is deleted. `ids`, when given, gets
  // each of `in`'s ids, in order (0 for one refused: fields the store
  // does not take, or a body over its limit).
  struct PutBack {
    int changed = 0, added = 0, unchanged = 0, removed = 0, refused = 0;
    bool stored = true;  // all of it reached flash
  };
  PutBack putBack(const std::vector<Incoming>& in, const std::vector<uint32_t>& drop,
                  std::vector<uint32_t>* ids = nullptr);

  // True while the record's current state is in memory only.
  bool unsaved(uint32_t id) const;
  // Live records and tombstones whose card copy is waiting.
  int pendingCount() const;
  // The card holds `rev` of record `id` now, or no longer holds deleted
  // record `id`. Kept in memory and written with the next save (flush()):
  // if the device restarts first, the next catch-up finds the card file
  // right and marks it again.
  void cardCopied(uint32_t id, uint32_t rev);
  void cardRemoved(uint32_t id, uint32_t rev);
  // A catch-up found the card's copy of `rev` missing or wrong and could
  // not put it right: waiting again (in memory; the next boot's catch-up
  // finds it again).
  void cardMissing(uint32_t id, uint32_t rev);

  // Writes what is only in memory (changes and card-copy marks): appended,
  // or the file rewritten when it must be (its first write, a torn tail,
  // the ceiling). True when all of it is on flash.
  bool flush();
  // Rewrites the file whole now.
  bool compact();
  // Bytes in the file that are no longer current: older revisions,
  // deletions already copied, card marks.
  size_t deadBytes() const;
  // True when the dead entries outweigh the current ones (and are at least
  // kCompactMinDeadBytes): time to compact at the next quiet moment.
  bool compactDue() const;
  // Compacts when it is due, logging `why` ("sleep", "idle", "restart").
  // False when it was not due or the rewrite failed.
  bool compactIfDue(const char* why);

  // Sync with a desktop (sync.h). The store's sequence number: every save
  // and deletion takes the next one, and it never goes back, even when
  // compaction forgets the entry that held the highest (rewrite() keeps
  // it in a seq mark).
  uint32_t seq() const { return seq_; }
  // Every live record and remembered deletion whose last change is after
  // `seq`, in the order of their changes. The pointers last until the next
  // change to the collection.
  std::vector<const Record*> changedAfter(uint32_t seq) const;
  // Deletions changed after `seq` are kept through compaction even when
  // their card file is gone: a desktop has not had them yet. kHoldNothing
  // (the default) holds none, as before sync.
  static constexpr uint32_t kHoldNothing = 0xFFFFFFFFu;
  void holdDeletionsAfter(uint32_t seq) { hold_ = seq; }
  uint32_t heldAfter() const { return hold_; }
  // A desktop's write, applied only when the record is still at the
  // revision the desktop expects to replace: `expectRev` 0 for an id the
  // collection must not know. A live record at that revision gets the next
  // one; a deletion at that revision comes back, with its id and place, at
  // the next one; an unknown id is added with it at revision 1. In memory:
  // the caller flushes once for a session's writes. `rev` is the record's
  // revision after, or its current one (0: unknown) when refused.
  struct SyncWrite {
    bool applied = false;
    uint32_t rev = 0;
    const char* reason = "none";  // "changed", "fields", "too_large"
  };
  SyncWrite applySyncWrite(uint32_t id, uint32_t expectRev, uint16_t v, std::string_view title, const Fields& fields,
                           std::string_view body);
  // A desktop's deletion, at the revision it expects to replace. A record
  // deleted already, or unknown, counts as applied.
  SyncWrite applySyncDelete(uint32_t id, uint32_t expectRev);

  // Bumped by every put, insert and remove: how the card copy learns there
  // is something new to copy.
  uint32_t changes() const { return changes_; }
  size_t fileBytes() const { return fileBytes_; }
  size_t liveBytes() const { return liveBytes_; }
  // The last write: "append" or "rewrite", its bytes and ms.
  const char* lastWriteMode() const { return lastMode_; }
  uint32_t lastWriteBytes() const { return lastBytes_; }
  uint32_t lastWriteMs() const { return lastMs_; }

 private:
  uint32_t newId();
  uint32_t nowMs() const { return env_.nowMs ? env_.nowMs() : 0; }
  void log(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));
  void markDirty(uint32_t id);
  Record* findAny(uint32_t id);
  // Rewrite keeps a deletion while its card file is waiting to be removed,
  // or while a desktop has not had it (hold_).
  bool keepDeletion(const Record& t) const;
  bool rewrite(const char* why);
  bool writeFresh();

  std::string name_, fileName_;
  Files* files_;
  CardForm* form_ = nullptr;
  Env env_;
  uint32_t rng_ = 0x9E3779B9u;  // the fallback random source

  bool usable_ = true;
  bool existed_ = false;
  bool onFlash_ = false;  // the file exists with a good header
  bool needsRewrite_ = false;
  // What grows with the records is in bulk memory (memory.h): PSRAM on
  // the device.
  List<Record> live_;  // in born order
  List<Record> gone_;  // tombstones
  List<uint32_t> dirty_;
  List<std::pair<uint32_t, uint32_t>> marks_;  // card copies made, not yet on flash
  Map<uint32_t, size_t> entrySize_;            // the current entry's bytes on flash, by id
  uint32_t seq_ = 0;
  uint32_t hold_ = kHoldNothing;
  uint32_t changes_ = 0;
  size_t fileBytes_ = 0;
  size_t liveBytes_ = 0;
  const char* lastMode_ = "none";
  uint32_t lastBytes_ = 0, lastMs_ = 0;
};

// One entry's bytes (exposed for the tests). Kinds as above.
enum class EntryKind : uint8_t { Record = 1, Tombstone = 2, CardDone = 3 };
void encodeEntry(EntryKind kind, const Record& r, uint32_t seq, std::vector<uint8_t>& out);
size_t entryBytes(const Record& r);

}  // namespace store
