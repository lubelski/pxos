// Snapshots on the card: what their folders and files are called, what
// the files hold, and which snapshots are kept. Pure C++; backups.h does
// the I/O and decides when. docs/storage.md describes the format for
// people.
//
// On the card, beside the card copy's folders:
//
//   /pxos/store.txt               this device's store id
//   /pxos/backups/0007-2026-11-30/
//       memos.txt      every memo, one after another (one file per app)
//       settings.txt   Preferences, one "key: value" line each
//       categories.txt every app's categories (categories.h)
//       snapshot.txt   written last: a snapshot without it is not whole
//
// The number orders snapshots; the date, from the clock chip, is left off
// when the chip has no good time. Every file a snapshot holds, and
// store.txt, begins with a line that starts "pxos ": that is how a file
// is known to be ours. Files written before the project was renamed PxOS
// (builds until 2026-12-01) begin "x4-pro-organizer " instead, and are
// read as ours too (kOldLinePrefix). Nothing else on the card is ever removed
// when snapshots are pruned.
//
// An app's file:
//
//   pxos snapshot: memos, 2 records
//   taken: 2026-11-30T10:00:00
//
//   --- 3f9a0c12, 120 bytes ---
//   <the record's card file, exactly, 120 bytes>
//   --- 0000000a, 61 bytes ---
//   <...>
//   --- end ---
//
// Each record is its card file (record.h) as the card copy writes it,
// with a separator line before it that names its id and its length, and a
// line break after it. The length is what reading goes by; a record whose
// length no longer fits (the file was edited on a computer) is found again
// from the next separator line.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "memory.h"
#include "record.h"

namespace store {

constexpr const char* kBackupsFolder = "/pxos/backups";
constexpr const char* kStoreIdFile = "/pxos/store.txt";
constexpr const char* kManifestName = "snapshot.txt";
constexpr const char* kSettingsName = "settings.txt";
// The first line of every file of ours that is not a record's card file.
constexpr const char* kOurLinePrefix = "pxos ";
// The same, as builds before the rename to PxOS wrote it: on the card in
// older snapshots, and in internal flash in store.txt. Read, never written.
constexpr const char* kOldLinePrefix = "x4-pro-organizer ";

// What is kept: the 7 newest snapshots, and the oldest one of each of the
// 4 latest weeks before them (keepSnapshots).
constexpr int kKeepNewest = 7;
constexpr int kKeepWeekly = 4;
// The format of a snapshot's files, said in snapshot.txt's "format:" line
// (absent: 1). Restore refuses a snapshot or a backup of a later format
// whole rather than read part of it: a firmware that changes a file in a
// way older ones would misread raises it. Older formats are read as they
// always were (settings.txt's old words among them).
constexpr int kSnapshotFormat = 1;
// After this many saves since the last snapshot, another is taken.
constexpr int kSnapshotEverySaves = 20;

// "0007-2026-11-30", or "0007" when `taken` is kNoTime.
std::string snapshotFolderName(uint32_t number, int64_t taken);
// A folder name of that form: at least 4 digits, not 0, then optionally
// "-YYYY-MM-DD". False for anything else.
bool parseSnapshotFolderName(std::string_view name, uint32_t& number);

// The length of the prefix the bytes begin with, kOurLinePrefix or
// kOldLinePrefix; 0 for neither.
size_t ourLinePrefixLength(const uint8_t* p, size_t n);
// True when the bytes begin with kOurLinePrefix or kOldLinePrefix: a file
// of ours.
bool ourFileLine(const uint8_t* p, size_t n);

// store.txt: "pxos store\nid: 1a2b3c4d\n"; read with either prefix.
std::string storeIdText(uint32_t id);
bool parseStoreIdText(const uint8_t* p, size_t n, uint32_t& id);

// One app's file in a snapshot, from its records' card files (cardText),
// in list order.
void snapshotAppText(const std::string& app, const List<Text>& cards, int64_t taken, Text& out);
// The records of one app's file. `damaged`: records that did not read
// (their card file did not parse, or a separator was not found where it
// should be). False when the file is not one of ours at all.
bool parseSnapshotApp(const uint8_t* p, size_t n, List<CardRecord>& out, int& damaged);

// snapshot.txt, written last.
struct Manifest {
  uint32_t number = 0;
  int64_t taken = -1;  // kNoTime
  uint32_t store = 0;  // the store id of the device that took it
  uint64_t state = 0;  // stateHash() of what it holds
  struct App {
    std::string name;
    int records = 0;
  };
  std::vector<App> apps;
  bool settings = false;
  bool categories = false;  // it holds categories.txt (categories.h)
  int format = 1;           // kSnapshotFormat when written
};
std::string manifestText(const Manifest& m);

// A whole snapshot's files in memory, before they are written: each app's
// file, settings.txt, categories.txt, then snapshot.txt when it is made
// for a backup sent to a Mac (sync.h). `state` is what they hold
// (StateHash), the same number the manifest carries.
struct SnapshotFiles {
  uint64_t state = 0;
  std::vector<std::pair<std::string, Text>> files;
  std::vector<Manifest::App> apps;
  bool settings = false;
  bool categories = false;
};
bool parseManifest(const uint8_t* p, size_t n, Manifest& out);

// A whole snapshot as the pruning rule sees it.
struct SnapshotEntry {
  uint32_t number = 0;
  int64_t taken = -1;  // kNoTime: no date
};
// Which to keep, by index: the kKeepNewest highest numbers; then, of the
// others, the oldest of each calendar week (Monday to Sunday, by its date),
// for the kKeepWeekly latest weeks that hold one. A snapshot with no date
// counts among the newest but is never kept for its week. The weeks are
// fixed in the calendar, so pruning again after every snapshot keeps the
// same ones a single pruning at the end would.
std::vector<bool> keepSnapshots(const std::vector<SnapshotEntry>& all);
// The calendar week (from Monday) holding `seconds`, as a number that
// grows by one a week.
int64_t weekOf(int64_t seconds);

// What the store holds, as one number: every app's live records (id and
// content hash, in id order) and the settings file. Two equal numbers mean
// a snapshot would hold the same: no new one is taken.
class StateHash {
 public:
  void app(std::string_view name);
  void record(uint32_t id, uint64_t hash);
  void text(std::string_view s);
  uint64_t value() const { return h_; }

 private:
  void bytes(const void* p, size_t n);
  uint64_t h_ = 0xcbf29ce484222325ull;
};

}  // namespace store
