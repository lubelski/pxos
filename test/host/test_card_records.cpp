// Host tests for the records of card apps in the store
// (src/store/card_records.h), over the model card (fake_card.h) and memory
// files: that they are found by what is in flash, at every boot, and from
// then on are copied, snapshotted, imported, restored and sent to the Mac
// as Memos' and Tasks' are, with the app nowhere to be seen. Nothing here
// knows of an app at all: the store is never told of one.
//
// Build and run: scripts/host_test.sh

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "../../src/storage/card.h"
#include "../../src/store/backups.h"
#include "../../src/store/card_copy.h"
#include "../../src/store/card_records.h"
#include "../../src/store/categories.h"
#include "../../src/store/collection.h"
#include "../../src/store/compaction.h"
#include "../../src/store/files.h"
#include "../../src/ui/clock.h"
#include "fake_card.h"

using namespace store;
using fake_card::FakeCard;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

std::vector<std::string> lines;
void collect(const char* line) { lines.push_back(line); }
bool logged(const char* needle) {
  for (const std::string& l : lines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}

uint32_t idCount = 0;
uint32_t nextId() { return ++idCount; }
bool readClock(int64_t& s) {
  s = ui::toSeconds({2026, 12, 9, 15, 4, 5});
  return true;
}
Env env() {
  Env e;
  e.random = nextId;
  e.clock = readClock;
  e.log = collect;
  return e;
}
std::string settingsNow() { return "pxos settings\nauto-sleep: 2 minutes\n"; }

std::string text(const std::vector<uint8_t>& b) { return std::string(b.begin(), b.end()); }
std::vector<uint8_t> bytes(const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); }

constexpr uint32_t kStoreId = 0x5eed0001;

// What a device keeps: its flash, and the card in it.
struct Flash : MemoryFiles {
  bool listCut = false;  // the list ends before its last two names
  bool list(std::vector<std::string>& names) override {
    if (!MemoryFiles::list(names) || !listCut) return !listCut;
    names.resize(names.size() - 2);
    return false;
  }
};
struct Device {
  Flash files;
  FakeCard card;
};

// A boot of one, as main.cpp does it. `before`: firmware from before card
// apps had records, which knows nothing of them.
struct Boot {
  Device& d;
  storage::Card card;
  Collection memos, catStore;
  Categories cats;
  CardCopy copy;
  Backups backups;
  QuietCompaction compaction;
  std::unique_ptr<CardRecords> records;

  explicit Boot(Device& dev, bool before = false, uint32_t storeId = kStoreId)
      : d(dev), card(dev.card, collect), memos("memos", &dev.files, env()),
        catStore("categories", &dev.files, Env()), cats(&catStore, collect), copy(card, collect), backups(copy, env()) {
    lines.clear();
    card.check();
    cats.add("memos");
    cats.load();
    memos.setCardForm(cats.form(0));
    memos.load();
    copy.setStoreId(storeId);
    copy.add(&memos, "Memos");
    AppRules memoRules;
    memoRules.one = "memo";
    memoRules.many = "memos";
    backups.add(&memos, memoRules);
    if (!before) {
      records = std::make_unique<CardRecords>(&dev.files, env(), cats, copy, backups, compaction);
      records->find();
    }
    copy.booted();
    backups.setSettings(settingsNow);
    backups.setCategories(&cats);
    backups.booted();
    settle();
  }
  void settle() {
    for (int i = 0; i < 200; ++i) {
      copy.service();
      backups.service();
      while (copy.work()) {
      }
    }
  }
  Collection& app(const char* key) { return *records->open(cardRecordsName(key)); }
  // Saves a record with one field, and the category `cat` if it is not 0.
  // True when it reached flash.
  bool put(const char* key, const std::string& name, uint32_t cat = 0, uint32_t id = 0) {
    Fields f = {{Text("name"), Text(name)}};
    setCategory(f, cat);
    bool stored = false;
    app(key).put(id, 1, "", f, "", stored);
    settle();
    return stored;
  }
  void memo(const std::string& body, uint32_t id = 0) {
    bool stored;
    memos.put(id, 1, body, {}, body, stored);
    settle();
  }
  // "Ada/Work Bo": each record's name, and its category's.
  std::string names(const char* key) {
    std::string out;
    const Collection* c = records->get(cardRecordsName(key));
    if (!c) return "none";
    for (int i = 0; i < c->count(); ++i) {
      const Record& r = c->at(i);
      out += out.empty() ? "" : " ";
      for (const Field& f : r.fields)
        if (std::string_view(f.key) == "name") out += f.value;
      if (const uint32_t n = categoryOf(r.fields)) out += "/" + cats.list(cats.find(c->name())).nameOf(n);
      if (!r.body.empty()) out += "+" + std::string(r.body);
    }
    return out;
  }
  // The newest snapshot's file of that name, or "".
  std::string snapshot(const std::string& file) {
    std::string folder;
    for (const std::string& f : d.card.folders)
      if (f.rfind("/pxos/backups/", 0) == 0) folder = f;  // they sort by number
    const auto it = d.card.files.find(folder + "/" + file);
    return it == d.card.files.end() ? std::string() : text(it->second);
  }
  uint32_t newest() { return backups.newest().number; }
  bool snap() {
    backups.snapshotFirst("test");
    settle();
    return backups.outcome().ok;
  }
  bool restore(uint32_t number) {
    backups.listSnapshots();
    settle();
    backups.restore(number, false);
    settle();
    const bool ok = backups.outcome().ok && backups.outcome().stored;
    backups.dismiss();
    settle();
    return ok;
  }
  bool import() {
    backups.scanImport();
    settle();
    if (backups.op() != Backups::Op::Scanned) return false;
    backups.runImport();
    settle();
    const bool ok = backups.outcome().ok && backups.outcome().stored;
    backups.dismiss();
    return ok;
  }
  std::string cardFile(const char* key, uint32_t id) {
    const auto it = d.card.files.find("/pxos/" + cardRecordsName(key) + "/" + cardName(id));
    return it == d.card.files.end() ? std::string() : text(it->second);
  }
};

bool holds(const std::string& s, const char* what) { return s.find(what) != std::string::npos; }

// --------------------------------------------------------------------------------

void test_names() {
  // No app's folder can be one of PxOS's collections, files or settings.
  for (const char* key : {"state", "memos", "tasks", "events", "categories", "launcher", "store", "settings", "snapshot",
                          "card", "apps", "backups"}) {
    const std::string n = cardRecordsName(key);
    CHECK(n == std::string("card-") + key && isCardRecords(n));
    for (const char* own : {"memos", "tasks", "events", "app-state", "categories", "store", "sync", "outside", "bench",
                            "settings", "snapshot", "apps", "backups", "books"})
      CHECK(n != own && !isCardRecords(own));
  }
  for (const char* bad : {"card-", "card-A", "card-a b", "card-../memos", "card-seventeen-letters", "cards-a", "card", ""})
    CHECK(!isCardRecords(bad));
  Device d;
  Boot b(d);
  for (const char* bad : {"memos", "app-state", "categories", "card-", "card-X", "card-../memos"})
    CHECK(b.records->open(bad) == nullptr);
  // Nor any other file there one of them.
  d.files.files["card-.db"] = d.files.files["card-X.db"] = d.files.files["card-a.txt"] = bytes("x");
  d.files.files["cardmemos.db"] = d.files.files["notes.db"] = d.files.files["outside.txt"] = bytes("x");
  Boot c(d);
  CHECK(c.backups.apps() == 1);
}

// The first record an app ever has, made in the middle of a session.
void test_first_record() {
  Device d;
  {
    Boot b(d);
    b.memo("A memo");
    CHECK(b.names("people") == "none" && !d.files.files.count("card-people.db"));
    // Made, and empty: nothing in flash, and so nothing at the next boot.
    b.app("people");
    b.settle();
    CHECK(!d.files.files.count("card-people.db"));
  }
  {
    Boot b(d);
    CHECK(b.names("people") == "none");
    CHECK(b.put("people", "Ada"));
    const uint32_t id = b.app("people").at(0).id;
    CHECK(d.files.files.count("card-people.db") == 1);
    CHECK(holds(b.cardFile("people", id), "\nname: Ada\n"));  // copied, at once
    CHECK(b.snap() && holds(b.snapshot("card-people.txt"), "name: Ada"));
    CHECK(holds(b.snapshot("snapshot.txt"), "card-people: 1 record"));
    CHECK(holds(b.snapshot("snapshot.txt"), "memos: 1 record"));
  }
  // The next boot has it, and what backs up has it from the first.
  Boot b(d);
  CHECK(b.names("people") == "Ada" && logged("ui: store load app=card-people records=1"));
  CHECK(logged("ui: card catchup app=card-people records=1 ok=1"));
  CHECK(logged("ui: snapshot reason=boot taken=0 why=unchanged"));
  // The card's files do not matter to it: none, or another's.
  d.card.files.clear();
  Boot c(d);
  CHECK(c.names("people") == "Ada" && holds(c.snapshot("card-people.txt"), "name: Ada"));
  // Nor does there being a card.
  d.card.pullOut();
  {
    Boot out(d);
    CHECK(out.names("people") == "Ada" && out.put("people", "Bo"));
    const SnapshotFiles f = out.backups.snapshotFiles(kStoreId, kNoTime, true);
    const auto file = std::find_if(f.files.begin(), f.files.end(), [](const auto& x) { return x.first == "card-people.txt"; });
    CHECK(file != f.files.end() && holds(std::string(file->second), "name: Bo"));
  }
  d.card.putBack();
  Boot e(d);
  CHECK(e.names("people") == "Ada Bo" && e.copy.waiting() == 0);
}

void test_two_apps() {
  Device d;
  uint64_t state = 0;
  {
    Boot b(d);
    // Opened in one order in the session, and found in another at the boot.
    b.put("walks", "Rex");
    b.put("people", "Ada");
    b.put("walks", "Fido");
    b.memo("A memo");
    CHECK(b.names("people") == "Ada" && b.names("walks") == "Rex Fido");
    state = b.backups.state();
    CHECK(b.snap());
  }
  Boot b(d);
  CHECK(b.names("people") == "Ada" && b.names("walks") == "Rex Fido" && b.memos.count() == 1);
  CHECK(b.backups.state() == state && logged("why=unchanged"));
  // Deleted from one, the other's stay. One emptied keeps its file.
  b.app("walks").remove(b.app("walks").at(0).id);
  b.app("people").remove(b.app("people").at(0).id);
  b.settle();
  Boot c(d);
  CHECK(c.names("people") == "" && c.names("walks") == "Fido");
  CHECK(c.copy.waiting() == 0 && c.cardFile("people", 2) == "");
  // A rewrite due is made with the others', before sleep.
  const uint32_t id = c.app("walks").at(0).id;
  for (int i = 0; i < 300; ++i) c.put("walks", "Fido " + std::to_string(i), 0, id);
  CHECK(c.app("walks").compactDue() && c.compaction.now("sleep") == 1 && !c.app("walks").compactDue());
  CHECK(Boot(d).names("walks") == "Fido 299");
}

// The list of what is in flash cut short: what it told is there, and the
// rest is when its app is opened.
void test_list_cut() {
  Device d;
  {
    Boot b(d);
    b.put("people", "Ada");
    b.put("walks", "Rex");
  }
  d.files.listCut = true;
  Boot b(d);
  CHECK(logged("ui: card records list=failed"));
  CHECK(b.names("people") == "Ada" && b.names("walks") == "none");
  CHECK(b.app("walks").count() == 1 && b.names("walks") == "Rex");
}

// A category's number is in flash and its name on the card, app or no app.
void test_categories() {
  Device d;
  {
    Boot b(d);
    const int cat = b.cats.join("card-people");
    CHECK(cat == b.cats.join("card-people"));
    b.cats.seed(cat, {"Home", "Work"});
    b.cats.seed(cat, {"Other"});  // only once
    CHECK(b.cats.list(cat).count() == 2 && b.cats.list(b.cats.find("memos")).count() == 2);
    const uint32_t work = b.cats.list(cat).findName("Work")->number;
    b.put("people", "Ada", work);
    CHECK(holds(b.cardFile("people", b.app("people").at(0).id), "\ncategory: Work\n"));
  }
  Boot b(d);
  CHECK(b.names("people") == "Ada/Work");
  CHECK(holds(b.cats.text(), "\ncard-people: Home\ncard-people: Work\n"));
  // As many apps as there are places for on the launcher, and more.
  for (int i = 0; i < 40; ++i) {
    const std::string key = "app" + std::to_string(i);
    const int cat = b.cats.join("card-" + key);
    b.cats.seed(cat, {"C" + key});
    b.put(key.c_str(), key, b.cats.list(cat).at(0).number);
  }
  CHECK(b.names("people") == "Ada/Work" && b.names("app7") == "app7/Capp7");
  CHECK(b.snap());
  const uint32_t n = b.newest();
  const uint64_t state = b.backups.state();
  Boot c(d);
  CHECK(c.backups.state() == state);
  for (int i = 0; i < 40; ++i) {
    const std::string key = "app" + std::to_string(i);
    CHECK(c.names(key.c_str()) == key + "/C" + key);
    c.app(key.c_str()).remove(c.app(key.c_str()).at(0).id);
  }
  CHECK(c.restore(n) && c.names("app39") == "app39/Capp39" && c.backups.state() == state);
}

void test_restore() {
  Device d;
  uint32_t before, with, after;
  {
    // A snapshot from before the app had records, one while it did, and
    // one from after they were deleted.
    Boot b(d);
    b.memo("First");
    CHECK(b.snap());
    before = b.newest();
    b.cats.seed(b.cats.join("card-people"), {"Work"});
    b.put("people", "Ada", 1);
    b.put("people", "Bo");
    b.memo("Second");
    CHECK(b.snap());
    with = b.newest();
    for (int i = 0; i < 2; ++i) b.app("people").remove(b.app("people").at(0).id);
    CHECK(b.snap());
    after = b.newest();
    CHECK(before < with && with < after && holds(b.snapshot("snapshot.txt"), "card-people: 0 records"));
  }
  // Back from being deleted, with their ids and categories.
  Boot b(d);
  CHECK(b.restore(with) && b.names("people") == "Ada/Work Bo" && b.memos.count() == 2);
  CHECK(Boot(d).names("people") == "Ada/Work Bo");
  // From before there were any: they stay, in their categories, as Tasks'
  // do for a snapshot from before Tasks, and the memos go back.
  CHECK(b.restore(before) && b.names("people") == "Ada/Work Bo" && b.memos.count() == 1);
  CHECK(Boot(d).names("people") == "Ada/Work Bo");
  // From when they had been deleted: deleted, and in the snapshot taken first.
  CHECK(b.restore(after) && b.names("people") == "");
  const uint32_t undo = b.newest();
  CHECK(b.restore(with) && b.names("people") == "Ada/Work Bo");
  CHECK(undo > after);
  {
    // Not in flash at all (as after firmware that has lost them): made by
    // the Restore, and kept.
    Device e = d;
    e.files.files.erase("card-people.db");
    Boot c(e);
    CHECK(c.names("people") == "none");
    CHECK(c.restore(with) && c.names("people") == "Ada/Work Bo");
    const uint32_t first = c.newest();
    Boot c2(e);
    CHECK(c2.names("people") == "Ada/Work Bo");
    // Undone by the snapshot taken first, which says there were none.
    CHECK(c2.restore(first) && c2.names("people") == "");
  }
  {
    // A card pulled out before it could be read: nothing changes.
    Device e = d;
    Boot c(e);
    c.backups.listSnapshots();
    c.settle();
    c.backups.restore(after, false);
    c.copy.service();
    e.card.pullOut();
    c.settle();
    CHECK(!c.backups.outcome().ok && c.names("people") == "Ada/Work Bo");
  }
  {
    // A power cut at each write of one: what was there, or what was
    // restored, and everything saved after it.
    for (int step = 1; step <= 4; ++step) {
      Device e = d;
      Boot c(e);
      c.backups.listSnapshots();
      c.settle();
      e.files.steps = 0;
      e.files.failAt = step;
      c.backups.restore(after, false);
      c.settle();
      e.files.failAt = 0;
      Boot next(e);
      const std::string n = next.names("people");
      CHECK(n == "Ada/Work Bo" || n == "");
      CHECK(next.put("people", "Cy") && Boot(e).names("people") == (n.empty() ? "Cy" : n + " Cy"));
    }
  }
}

void test_import() {
  // Files made and changed on a computer, for an app with records, one with
  // none, and one that is not a card app's.
  Device d;
  uint32_t id;
  {
    Boot b(d);
    b.cats.seed(b.cats.join("card-people"), {"Work"});
    b.put("people", "Ada");
    id = b.app("people").at(0).id;
  }
  const std::string folder = "/pxos/card-people/";
  std::string f = text(d.card.files[folder + cardName(id)]);
  f.replace(f.find("Ada"), 3, "Ada Example");
  d.card.files[folder + cardName(id)] = bytes(f);
  d.card.files[folder + "bo.txt"] = bytes("\xEF\xBB\xBFname: Bo\r\ncategory: work\r\ncategory-number: 7\r\nmobile:\r\n\r\nMet in: May\r\n");
  d.card.files[folder + "note.txt"] = bytes("Remember: the milk\nand so on");
  d.card.folders.insert("/pxos/card-walks");
  d.card.files["/pxos/card-walks/rex.txt"] = bytes("name: Rex\ncategory: Long");
  d.card.files["/pxos/card-walks/._rex.txt"] = bytes("junk");
  d.card.folders.insert("/pxos/card-empty");
  d.card.folders.insert("/pxos/mine");
  d.card.files["/pxos/mine/x.txt"] = bytes("name: X");
  {
    Boot b(d);
    CHECK(b.import());
    CHECK(b.names("people") == "Ada Example Bo/Work+Met in: May +Remember: the milk\nand so on");
    CHECK(b.names("walks") == "Rex/Long" && b.names("empty") == "none");
    CHECK(b.backups.apps() == 3);
    // Each file is its record's now.
    for (const char* key : {"people", "walks"})
      for (int i = 0; i < b.app(key).count(); ++i)
        CHECK(b.cardFile(key, b.app(key).at(i).id) == std::string(b.app(key).cardTextOf(b.app(key).at(i))));
    CHECK(!d.card.files.count("/pxos/card-walks/rex.txt") && d.card.files.count("/pxos/card-walks/._rex.txt"));
    CHECK(!holds(b.cardFile("people", b.app("people").at(1).id), "number"));
    // Nothing more to bring in.
    b.backups.scanImport();
    b.settle();
    CHECK(b.backups.importChanged() + b.backups.importAdded() == 0);
  }
  CHECK(Boot(d).names("walks") == "Rex/Long");
  // Looked at and not imported: nothing is made of it.
  d.card.folders.insert("/pxos/card-new");
  d.card.files["/pxos/card-new/a.txt"] = bytes("name: A");
  {
    Boot b(d);
    b.backups.scanImport();
    b.settle();
    CHECK(b.backups.importAdded() == 1);
    b.backups.dismiss();
    b.settle();
    CHECK(b.put("people", "Cy"));
  }
  CHECK(!d.files.files.count("card-new.db") && Boot(d).names("new") == "none");
}

// An app that gets its first record between Import's reading of the card
// and its bringing the files in, in a place before others with files there.
void test_import_and_a_new_app() {
  Device d;
  {
    Boot b(d);
    b.put("people", "Ada");
    b.put("walks", "Rex");
  }
  const auto file = [&](const char* name, const char* text) { d.card.files[std::string("/pxos/") + name] = bytes(text); };
  file("card-people/bo.txt", "name: Bo");
  file("card-walks/fido.txt", "name: Fido");
  d.card.folders.insert("/pxos/card-zoo");
  file("card-zoo/zed.txt", "name: Zed");
  file("memos/new.txt", "A memo");
  Boot b(d);
  b.backups.scanImport();
  b.settle();
  CHECK(b.backups.op() == Backups::Op::Scanned && b.backups.importAdded() == 4);
  // Asked for, and the snapshot it takes first not yet written.
  b.backups.runImport();
  CHECK(b.backups.op() == Backups::Op::Importing);
  bool stored = false;
  b.app("aaa").put(0, 1, "", {{Text("name"), Text("First")}}, "", stored);
  CHECK(stored && b.backups.appName(1) == "card-aaa");
  b.settle();
  CHECK(b.backups.outcome().ok && b.backups.outcome().added == 4);
  CHECK(b.names("aaa") == "First" && b.names("people") == "Ada Bo" && b.names("walks") == "Rex Fido");
  CHECK(b.names("zoo") == "Zed" && b.memos.count() == 1);
  Boot next(d);
  CHECK(next.names("aaa") == "First" && next.names("people") == "Ada Bo" && next.names("walks") == "Rex Fido");
  CHECK(next.names("zoo") == "Zed" && next.copy.waiting() == 0);
}

// Another device's card, in this one.
void test_other_card() {
  Device d;
  {
    Boot b(d);
    b.put("people", "Ada");
  }
  Device other;
  {
    Boot b(other, false, 0x0a0a0a0a);
    b.put("people", "Bo");
    b.put("walks", "Rex");
    CHECK(b.snap());
  }
  std::swap(d.card.files, other.card.files);
  std::swap(d.card.folders, other.card.folders);
  const auto was = d.card.files;
  {
    Boot b(d);
    CHECK(b.names("people") == "Ada" && b.names("walks") == "none");
    CHECK(b.put("people", "Cy"));
    CHECK(d.card.files == was);  // not a byte of it changed
    CHECK(b.copy.waiting() > 0);
    CHECK(!b.import() && std::strcmp(b.backups.outcome().failed, "other_device") == 0);
    CHECK(!b.restore(1) && b.names("people") == "Ada Cy");
  }
  // Its own back: what waited is copied.
  std::swap(d.card.files, other.card.files);
  std::swap(d.card.folders, other.card.folders);
  Boot b(d);
  CHECK(b.names("people") == "Ada Cy" && b.copy.waiting() == 0);
  // Taken on as this one's (its store.txt removed by a person): its
  // records come in by Import.
  other.card.files.erase("/pxos/store.txt");
  std::swap(d.card.files, other.card.files);
  std::swap(d.card.folders, other.card.folders);
  Boot c(d);
  CHECK(c.import() && holds(c.names("people"), "Ada Cy") && c.names("walks") == "Rex");
}

// A flash that takes no more, and a power cut, in an app's first save and
// in ones after.
void test_full_flash_and_power_cuts() {
  for (const bool first : {true, false}) {
    for (int step = 1; step <= 3; ++step) {
      Device d;
      if (!first) CHECK(Boot(d).put("people", "Ada"));
      {
        Boot b(d);
        d.files.steps = 0;
        d.files.failAt = step;
        b.put("people", "Bo");
      }
      d.files.failAt = 0;
      // As the power cut left it: usable, and saving goes on.
      Boot b(d);
      const std::string had = b.names("people");
      CHECK(first ? had == "none" || had == "Bo" || had == "" : had == "Ada" || had == "Ada Bo");
      CHECK(b.put("people", "Cy"));
      CHECK(b.snap() && holds(b.snapshot("card-people.txt"), "name: Cy"));
      const std::string now = Boot(d).names("people");
      CHECK(now == (had == "none" || had.empty() ? "Cy" : had + " Cy"));
    }
  }
  // A power cut in littlefs leaves a file whole, or as it was made: empty.
  {
    Device d;
    d.files.files["card-people.db.tmp"] = {};
    Boot b(d);
    CHECK(b.names("people") == "" && b.put("people", "Ada") && Boot(d).names("people") == "Ada");
    CHECK(!d.files.files.count("card-people.db.tmp"));
  }
  // Full: each save says it was not kept, what is there stays, and once
  // there is room the rest is written.
  Device d;
  CHECK(Boot(d).put("walks", "Rex"));
  Boot b(d);
  d.files.failAll = true;
  CHECK(!b.put("people", "Ada") && !b.put("people", "Bo") && !b.put("walks", "Fido"));
  CHECK(b.names("people") == "Ada Bo");
  {
    Device cut;
    cut.files = d.files;  // the device restarted now
    cut.files.failAll = false;
    Boot c(cut);
    CHECK(c.names("walks") == "Rex" && (c.names("people") == "none" || c.names("people") == ""));
    CHECK(c.put("people", "Cy") && Boot(cut).names("people") == "Cy");
  }
  // The card copies the store and is never ahead of it.
  CHECK(b.cardFile("people", b.app("people").at(0).id).empty());
  d.files.failAll = false;
  b.records->flush();
  b.settle();
  CHECK(Boot(d).names("people") == "Ada Bo" && Boot(d).names("walks") == "Rex Fido");
  // A file that is there and cannot be read is left as it is.
  d.files.files["card-people.db"][0] ^= 0x40;
  const auto was = d.files.files["card-people.db"];
  Boot e(d);
  CHECK(!e.app("people").usable() && !e.put("people", "Cy") && d.files.files["card-people.db"] == was);
  CHECK(e.names("walks") == "Rex Fido");
}

// Firmware from before this, over what this keeps, and this again.
void test_firmware_from_before() {
  Device d;
  {
    Boot b(d);
    b.cats.seed(b.cats.join("card-people"), {"Work"});
    b.put("people", "Ada", 1);
    b.put("people", "Bo");
    CHECK(b.snap());
  }
  const auto flash = d.files.files;
  const std::string file = text(d.card.files["/pxos/card-people/" + cardName(1)]);
  {
    // It saves, renames a category, imports, restores, and fills its
    // snapshots and the Mac's with none of them.
    Boot old(d, true);
    CHECK(old.backups.apps() == 1);
    for (int i = 0; i < 12; ++i) {
      old.memo("Memo " + std::to_string(i));
      CHECK(old.snap());
    }
    CHECK(old.import() && old.restore(old.newest() - 1));
    bool stored;
    old.cats.rename(0, 1, "Family", stored);
    CHECK(!holds(old.snapshot("snapshot.txt"), "card-people"));
    old.catStore.compact();
  }
  CHECK(d.files.files["card-people.db"] == flash.at("card-people.db"));
  CHECK(text(d.card.files["/pxos/card-people/" + cardName(1)]) == file);
  Boot b(d);
  CHECK(b.names("people") == "Ada/Work Bo" && b.cats.list(0).findName("Family"));
  CHECK(holds(b.snapshot("card-people.txt"), "name: Ada"));  // the boot's, since the newest had none
}

// The backup a sync sends the Mac, and a restore from it (sync.h).
void test_mac() {
  Device d;
  SnapshotFiles sent;
  {
    Boot b(d);
    b.cats.seed(b.cats.join("card-people"), {"Work"});
    b.put("people", "Ada", 1);
    b.put("walks", "Rex");
    b.memo("A memo");
    sent = b.backups.snapshotFiles(kStoreId, kNoTime, true);
    CHECK(sent.state == b.backups.state());
  }
  // Onto a device with nothing, and onto this one with them deleted.
  Device bare;
  {
    Boot b(bare, false, 0x0a0a0a0a);
    CHECK(b.backups.restoreFrom(sent.files, sent.state, false).ok);
    CHECK(b.names("people") == "Ada/Work" && b.names("walks") == "Rex" && b.memos.count() == 1);
    b.settle();
  }
  CHECK(Boot(bare, false, 0x0a0a0a0a).names("people") == "Ada/Work");
  {
    Boot b(d);
    b.app("people").remove(b.app("people").at(0).id);
    CHECK(b.backups.restoreFrom(sent.files, sent.state, false).ok && b.names("people") == "Ada/Work");
    // One from before them leaves them, names and all.
    Device was;
    Boot w(was);
    w.memo("Only this");
    const SnapshotFiles old = w.backups.snapshotFiles(kStoreId, kNoTime, true);
    CHECK(b.backups.restoreFrom(old.files, old.state, false).ok);
    CHECK(b.names("people") == "Ada/Work" && b.names("walks") == "Rex" && b.memos.count() == 1);
    // One damaged on the way makes nothing.
    SnapshotFiles bad = sent;
    for (auto& f : bad.files)
      if (f.first == "card-people.txt") f.second[f.second.find("Ada")] = 'X';
    Device none;
    Boot n(none);
    CHECK(!n.backups.restoreFrom(bad.files, bad.state, false).ok && n.names("people") == "none" && n.backups.apps() == 1);
  }
}

void test_many() {
  Device d;
  {
    Boot b(d);
    std::vector<Record> recs;
    for (int i = 0; i < 500; ++i) {
      Record r;
      r.fields = {{Text("name"), Text("Person " + std::to_string(i))}, {Text("mobile"), Text("555-0100")}};
      r.body = std::string(200, 'x');
      recs.push_back(std::move(r));
    }
    CHECK(b.app("people").insert(std::move(recs)));
    b.settle();
    CHECK(b.copy.waiting() == 0 && b.snap());
  }
  Boot b(d);
  CHECK(b.app("people").count() == 500 && logged("ui: card catchup app=card-people records=500 ok=500"));
  const uint32_t n = b.newest();
  std::vector<uint32_t> all;
  for (int i = 0; i < 500; ++i) all.push_back(b.app("people").at(i).id);
  CHECK(b.app("people").putBack({}, all).stored && b.app("people").count() == 0);
  CHECK(b.restore(n) && b.app("people").count() == 500 && b.copy.waiting() == 0);
  CHECK(Boot(d).app("people").count() == 500);
}

}  // namespace

int main() {
  test_names();
  test_first_record();
  test_two_apps();
  test_list_cut();
  test_categories();
  test_restore();
  test_import();
  test_import_and_a_new_app();
  test_other_card();
  test_full_flash_and_power_cuts();
  test_firmware_from_before();
  test_mac();
  test_many();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
