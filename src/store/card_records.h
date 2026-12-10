// The records of card apps (docs/card-apps.md): a collection for each app
// that has any, named "card-" and the app's folder, so that no app's can be
// one of PxOS's own. Pure C++.
//
// They outlive the app. Which there are is told by the store's files in
// flash and never by the card: find() makes them all at boot, before
// anything that backs up or copies, whether the app is on the card, the
// card is in, or the app's app.txt can be read. From then on they have what
// Memos and Tasks have: the text copy on the card, snapshots, Import and
// Restore, the Mac's backup, and compaction. Records go only when a person
// deletes them, or restores a snapshot from before them.
//
// A collection not yet in flash is made when an app's first record is
// saved, or when Import or Restore brings records of it in (open()).
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "collection.h"

namespace store {

class Backups;
class CardCopy;
class Categories;
class QuietCompaction;

// An app's folder on the card: 1 to 16 of a-z, 0-9 and '-'.
bool validCardAppKey(std::string_view key);
// "card-contacts", for the app in folder "contacts".
std::string cardRecordsName(std::string_view key);
// True for a collection's name that cardRecordsName() gives.
bool isCardRecords(std::string_view name);

class CardRecords {
 public:
  CardRecords(Files* files, const Env& env, Categories& categories, CardCopy& copy, Backups& backups,
              QuietCompaction& compaction);
  ~CardRecords();

  // At boot, before the card copy's and the backups': makes every one that
  // is in flash.
  void find();
  // The collection of that name, made if there is none. Null for a name
  // that is not a card app's.
  Collection* open(std::string_view name);
  // Null when there is none.
  Collection* get(std::string_view name) const;
  // Writes what each holds only in memory.
  void flush();

 private:
  Files* files_;
  Env env_;
  Categories& categories_;
  CardCopy& copy_;
  Backups& backups_;
  QuietCompaction& compaction_;
  std::vector<std::unique_ptr<Collection>> all_;
};

}  // namespace store
