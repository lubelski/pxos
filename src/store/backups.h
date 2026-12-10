// Snapshots, Import and Restore: the backup half of the card. Pure C++.
// snapshot.h has the files' format, import.h what Import makes of a
// person's files; this is when they happen and the order of their steps.
// docs/storage.md says it for people.
//
// Like the card copy, the work has two sides: the main loop decides and
// applies (service(), and each task's finish()), and the card copy's worker
// does the card I/O, as CardTasks in the copy's own queue (card_copy.h), so
// it never holds up typing or a refresh.
//
// Snapshots are taken:
//   - once per boot, once the card is up and its catch-up is done, and
//     likewise for a card put in, Use card and Test card (not a wake with
//     the same card);
//   - after every kSnapshotEverySaves saves since the last one;
//   - before every Import and Restore;
// and not when the store and the settings are just as the newest snapshot
// holds them (its manifest's state). Every snapshot job, taken or not, then
// prunes (snapshot.h, keepSnapshots) and clears away a snapshot left
// unfinished by a card pulled or a reset.
//
// Import (Preferences > Storage): scanImport() reads every file in each
// app's folder; planImport() says what they are; the person sees the
// counts; runImport() takes a snapshot, puts each record (one write per
// app), and writes the record's card file, our header and all, back over
// each file it brought in; a new file is then renamed to its record's
// name.
//
// Restore: listSnapshots() reads every snapshot's manifest; restore()
// reads the snapshot chosen, takes a snapshot of the store as it is, then
// brings its categories back (when it holds them), puts each of its
// records back as a new revision and removes the records it does not
// hold. Settings come back only when asked: the App applies
// the snapshot's settings file (outcome().settingsText).
//
// Nothing is read from a card that is another device's (CardCopy's store
// id check), nor from a snapshot another store took.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "card_copy.h"
#include "categories.h"
#include "collection.h"
#include "import.h"
#include "snapshot.h"

namespace store {

class CardRecords;

// The settings file's text, made from the device's settings now.
using SettingsTextFn = std::string (*)();

// This store's id: random, made the first time and kept in internal flash
// as "store.txt" (the same text store.txt has on the card). 0 when there
// is no storage to keep it in: then no card is claimed, and there are no
// snapshots.
uint32_t loadStoreId(Files& files, const Env& env);

// What a snapshot of these collections, settings and categories would
// hold (StateHash), and its files: every app's file, settings.txt and
// categories.txt (each only when given), and with `manifest` snapshot.txt
// last, its number 0. Backups uses them; so do the tests.
uint64_t snapshotStateOf(const std::vector<const Collection*>& apps, const std::string* settings,
                         const std::string* categories);
SnapshotFiles snapshotFilesOf(const std::vector<const Collection*>& apps, const std::string* settings,
                              const std::string* categories, uint32_t storeId, int64_t taken, bool manifest);

struct SnapshotInfo {
  uint32_t number = 0;
  int64_t taken = kNoTime;
  std::string folder;  // its name in kBackupsFolder
  std::vector<Manifest::App> apps;
  bool settings = false;
  // Records held for app `name`; -1 when it holds no file for it.
  int records(const std::string& name) const;
};

class Backups {
 public:
  Backups(CardCopy& copy, const Env& env);

  // The apps whose records are backed up, in order; the same collections
  // the card copy copies. Card apps' records come after the rest, by name,
  // whenever they are made.
  void add(Collection* c, const AppRules& rules);
  // What makes the collections of card apps that Import and Restore find
  // records of and the store has none for.
  void setCardRecords(CardRecords* c) { cardRecords_ = c; }
  int apps() const { return static_cast<int>(apps_.size()); }
  const AppRules& rules(int i) const { return apps_[static_cast<size_t>(i)].rules; }
  const std::string& appName(int i) const { return apps_[static_cast<size_t>(i)].c->name(); }
  int collectionCount(int i) const { return apps_[static_cast<size_t>(i)].c->count(); }
  void setSettings(SettingsTextFn text) { settings_ = text; }
  // Every app's categories (categories.h): kept in each snapshot as
  // categories.txt, brought back by Restore, and written to the card's
  // own /pxos/categories.txt whenever they change or a card is
  // found. Import's names not known are made through the collections'
  // card forms.
  void setCategories(Categories* c) { categories_ = c; }

  // --- The main loop ---
  // A boot: a snapshot is due once the card is up.
  void booted();
  // After CardCopy::service(), every loop: sends a snapshot when one is due.
  void service();

  // The newest snapshot on the card in use, as last read.
  enum class Newest : uint8_t { Unknown, None, Known };
  Newest newestState() const { return newestState_; }
  const SnapshotInfo& newest() const { return newest_; }

  // Import and Restore, one at a time. Listed and Scanned wait for the
  // person; Done holds the outcome until dismiss().
  enum class Op : uint8_t { None, Listing, Listed, Scanning, Scanned, Importing, Restoring, Snapshotting, Done };
  Op op() const { return op_; }
  // Reads every snapshot's manifest: Listing, then Listed (snapshots()) or
  // Done with a failure.
  void listSnapshots();
  const std::vector<SnapshotInfo>& snapshots() const { return list_; }
  // Reads every app's folder: Scanning, then Scanned (plans()) or Done.
  void scanImport();
  const std::vector<ImportPlan>& plans() const { return plans_; }
  int importChanged() const;
  int importAdded() const;
  int importSkipped() const;
  // After Scanned: Importing, then Done.
  void runImport();
  // After Listed: Restoring, then Done.
  void restore(uint32_t number, bool settings);
  // A snapshot of the store as it is, before a change the person asked
  // for that cannot be undone (Tasks' Purge): Snapshotting, then Done,
  // whose outcome names the snapshot that holds the store as it is (the
  // newest, when it already did). `reason` is the log's ("purge").
  void snapshotFirst(const char* reason);

  struct Outcome {
    bool ok = false;
    // "none"; "not_ready" (no card, or ejected); "no_card" (gone partway);
    // "other_device"; "snapshot" (none could be taken first); "read" (the
    // snapshot did not read, or is damaged); "not_found"; "other_store"
    // (a snapshot another store took).
    const char* failed = "none";
    uint32_t restored = 0;  // the snapshot put back
    // The snapshot that holds the store as it was before: the one taken
    // first, or the newest when it held the store as it was already.
    uint32_t snapshot = 0;
    bool snapshotTaken = false;
    int changed = 0, added = 0, removed = 0, unchanged = 0;
    int adopted = 0;  // Import: a person's file renamed to its record's name
    bool stored = true;  // every change reached flash
    bool settingsAsked = false;
    bool settingsFound = false;
    std::string settingsText;
    // Import and Restore: categories made for names the device did not
    // know, and records filed Unfiled since no more could be made.
    std::vector<std::string> categoriesMade;
    int categoriesUnfiled = 0;
    std::vector<std::pair<std::string, Skip>> skipped;
  };
  const Outcome& outcome() const { return outcome_; }
  // A restore from a backup a Mac sent at a sync (sync.h, step 7), in
  // memory, at once: every file is read and checked first (snapshot.txt
  // of a format this firmware reads, each app's file whole with its count,
  // every record against its hash, the whole hashing to `state`), and only
  // then is anything changed, as applyRestore does for a snapshot: the
  // categories, then each app's records in one write. Nothing is taken
  // first: the backup the same sync sent the Mac holds the store as it
  // was. Settings come back in the outcome's settingsText when asked, for
  // the App to apply. failed: "read", "state", "newer", "busy" (Import or
  // Restore in hand).
  Outcome restoreFrom(const std::vector<std::pair<std::string, Text>>& files, uint64_t state, bool settings);

  // Back to None, from Listed, Scanned or Done.
  void dismiss();
  // Bumped whenever op(), the outcome or the newest snapshot changes.
  uint32_t revision() const { return revision_; }

  // What the store and the settings hash to now (snapshot.h, StateHash).
  uint64_t state() const;
  // The store and the settings as a snapshot's files (snapshot.h), in
  // memory: every app's file, settings.txt and categories.txt. With
  // `manifest`, snapshot.txt last, its number 0 since it is no snapshot on
  // the card: the backup a sync sends a Mac (sync.h, docs/sync.md).
  SnapshotFiles snapshotFiles(uint32_t storeId, int64_t taken, bool manifest) const;

  // The tasks' ends, on the main loop (backups.cpp).
  struct SnapshotJob;
  struct ListJob;
  struct ReadJob;
  struct ScanJob;
  struct AdoptJob;
  struct CategoriesJob;
  void snapshotDone(SnapshotJob& j);
  void listDone(ListJob& j);
  void readDone(ReadJob& j);
  void scanDone(ScanJob& j);
  void adoptDone(AdoptJob& j);
  void categoriesDone(CategoriesJob& j);

 private:
  struct App {
    Collection* c;
    AppRules rules;
  };
  enum class Next : uint8_t { Nothing, Import, Restore, Finish };

  // The app of that name, a card app's made if it is not there yet; null
  // when there is none.
  App* appFor(const std::string& name);
  bool canStart(const char* what);  // ready for card work; else Done with why
  void sendSnapshot(const char* reason, Next next);
  void applyImport();
  void applyRestore();
  void applyRestoring(Outcome& outcome);
  void finishOp(bool ok, const char* failed);
  uint32_t totalChanges() const;
  void log(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));

  CardCopy& copy_;
  Env env_;
  std::vector<App> apps_;
  SettingsTextFn settings_ = nullptr;
  Categories* categories_ = nullptr;
  CardRecords* cardRecords_ = nullptr;
  // The card's categories.txt: the categories' revision and the card last
  // written for, so a change or a card found writes it again.
  bool catInFlight_ = false;
  uint32_t catRevision_ = 0;
  uint32_t catCards_ = 0;
  bool catWritten_ = false;

  bool bootDue_ = false;
  bool cardDue_ = false;
  uint32_t cardsSeen_ = 0;  // CardCopy::cardsFound() when last looked at
  uint32_t changesAtSnapshot_ = 0;
  bool waitForCard_ = false;  // a routine snapshot failed: not again until the card changes
  uint32_t failedAt_ = 0;     // the copy's revision when it failed
  int inFlight_ = 0;          // tasks of ours queued or running

  Newest newestState_ = Newest::Unknown;
  SnapshotInfo newest_;
  uint64_t newestHash_ = 0;

  Op op_ = Op::None;
  Outcome outcome_;
  std::vector<SnapshotInfo> list_;
  std::vector<ImportPlan> plans_;
  // A restore's snapshot, read and waiting for the snapshot taken first.
  struct Restoring {
    uint32_t number = 0;
    bool settings = false;
    std::vector<std::pair<std::string, List<CardRecord>>> apps;
    std::string settingsText;
    bool settingsFound = false;
    std::string categoriesText;
    bool categoriesFound = false;
  };
  Restoring restoring_;
  uint32_t revision_ = 0;
};

}  // namespace store
