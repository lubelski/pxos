// Host tests for the record store (src/store/): the record and card file
// formats, a collection's file (saves, loads, damage, writes that fail at
// each step, on a flash that says so only at the end, compaction,
// deletions), the card copy against a model card
// (fake_card.h): writing after a save, every catch-up case, writes that
// fail partway, the card taken out and put back; and the bench. In every
// case the model card counts any change asked for outside the project's
// folder, and the tests check that it stays 0.
//
// Build and run: scripts/host_test.sh

#include <cstdio>
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "../../src/storage/card.h"
#include "../../src/store/bench.h"
#include "../../src/store/card_copy.h"
#include "../../src/store/collection.h"
#include "../../src/store/compaction.h"
#include "../../src/store/files.h"
#include "../../src/store/flash_files.h"
#include "../../src/store/record.h"
#include "fake_card.h"

using namespace store;
using fake_card::FakeCard;
using fake_card::Mode;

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

// Ids: a counter by default; a list to replay for the collision test.
uint32_t idCount = 0;
std::vector<uint32_t> idScript;
uint32_t nextId() {
  if (!idScript.empty()) {
    const uint32_t v = idScript.front();
    idScript.erase(idScript.begin());
    return v;
  }
  return ++idCount;
}
// The clock chip: a fixed time, or none.
bool clockGood = true;
int64_t clockNow = 0;
bool readClock(int64_t& s) {
  if (!clockGood) return false;
  s = clockNow;
  return true;
}
Env env() {
  Env e;
  e.random = nextId;
  e.clock = readClock;
  e.log = collect;
  return e;
}

// 2026-11-29 22:32:05, seconds since 2000.
constexpr int64_t kTime = 849306725;

// A collection's state as a restart would read it.
struct Snapshot {
  std::vector<std::string> rows;  // "id rev body" per live record, in order
  bool operator==(const Snapshot& o) const { return rows == o.rows; }
};
Snapshot snap(const Collection& c) {
  Snapshot s;
  for (int i = 0; i < c.count(); ++i) {
    const Record& r = c.at(i);
    s.rows.push_back(std::to_string(r.id) + " " + std::to_string(r.rev) + " " + std::string(r.body));
  }
  return s;
}
Snapshot reload(Files& f) {
  Collection c("memos", &f);
  c.load();
  return snap(c);
}

std::string text(const std::vector<uint8_t>& b) { return std::string(b.begin(), b.end()); }

// --- Record and card file formats ----------------------------------------------

void test_formats() {
  char id[9];
  formatId(0x3f9a0c12, id);
  CHECK(std::string(id) == "3f9a0c12");
  uint32_t back;
  CHECK(parseId("3f9a0c12", 8, back) && back == 0x3f9a0c12);
  CHECK(!parseId("3F9A0C12", 8, back));  // lowercase only
  CHECK(!parseId("00000000", 8, back));
  CHECK(!parseId("3f9a0c1", 7, back));
  CHECK(cardName(0x2a) == "0000002a.txt" && cardName(0x2a, true) == "0000002a.tmp");
  char t[24];
  formatTime(kTime, t, sizeof(t));
  CHECK(std::string(t) == "2026-11-29T22:32:05");
  CHECK(validFieldKey("due") && validFieldKey("x-y2") && !validFieldKey("rev") && !validFieldKey("Due") &&
        !validFieldKey("") && !validFieldKey("a b"));
  CHECK(validFieldValue("one line") && !validFieldValue("two\nlines"));

  Record r;
  r.id = 0x3f9a0c12;
  r.v = 2;
  r.rev = 4;
  r.created = kTime;
  r.modified = kTime + 60;
  r.fields = {{"due", "2026-12-01"}, {"done", "no"}};
  r.body = "Buy milk\nand eggs";
  r.hash = contentHash(r.fields, r.body);
  const std::string card(cardText(r));
  char want[400];
  std::snprintf(want, sizeof(want),
                "id: 3f9a0c12\nv: 2\nrev: 4\nhash: %016llx\ncreated: 2026-11-29T22:32:05\n"
                "modified: 2026-11-29T22:33:05\ndue: 2026-12-01\ndone: no\n\nBuy milk\nand eggs",
                static_cast<unsigned long long>(r.hash));
  CHECK(card == want);
  const auto* p = reinterpret_cast<const uint8_t*>(card.data());
  CardHeader h = parseCardFile(p, card.size());
  CHECK(h.ours && h.id == r.id && h.rev == 4 && h.hash == r.hash && h.contentHash == r.hash);
  // No times: no time lines.
  r.created = r.modified = kNoTime;
  CHECK(cardText(r).find("created") == std::string::npos && cardText(r).find("modified") == std::string::npos);
  // Edited on a computer: still ours, its content no longer its hash.
  std::string edited = card;
  edited.replace(edited.find("eggs"), 4, "bread");
  h = parseCardFile(reinterpret_cast<const uint8_t*>(edited.data()), edited.size());
  CHECK(h.ours && h.hash == r.hash && h.contentHash != r.hash);
  // Not ours: a person's file, a file with no blank line, an id that is
  // not first, no hash.
  for (const char* other : {"Shopping\n\nmilk", "id: 3f9a0c12\nrev: 1\nhash: 1\n", "rev: 1\nid: 3f9a0c12\nhash: 1\n\nx",
                            "id: 3f9a0c12\nrev: 1\n\nx", "id: zzzz\nrev: 1\nhash: 1\n\nx"}) {
    CHECK(!parseCardFile(reinterpret_cast<const uint8_t*>(other), std::strlen(other)).ours);
  }
}

// --- A collection's file -------------------------------------------------------

void test_save_and_load() {
  idCount = 0;
  clockGood = true;
  clockNow = kTime;
  MemoryFiles f;
  Collection c("memos", &f, env());
  LoadReport lr = c.load();
  CHECK(lr.usable && !lr.existed && std::strcmp(lr.reason, "new") == 0);
  bool stored;
  CHECK(c.put(0, 1, "First", {}, "First\nmemo", stored) == 0 && stored);
  CHECK(c.at(0).id == 1 && c.at(0).rev == 1 && c.at(0).created == kTime && c.at(0).modified == kTime);
  CHECK(std::string(c.lastWriteMode()) == "rewrite");  // the file's first write
  clockNow += 60;
  CHECK(c.put(0, 1, "Second", {}, "Second", stored) == 1 && stored);
  CHECK(std::string(c.lastWriteMode()) == "append");
  CHECK(logged("ui: store save app=memos mode=append entries=1 "));
  // An edit moves rev and modified on, not created or the order.
  clockNow += 60;
  CHECK(c.put(1, 1, "First", {}, "First\nedited", stored) == 0 && stored);
  CHECK(c.at(0).rev == 2 && c.at(0).created == kTime && c.at(0).modified == kTime + 120);
  // The same content again writes nothing.
  const int appends = f.appends;
  CHECK(c.put(1, 1, "First", {}, "First\nedited", stored) == 0 && stored && f.appends == appends);
  // A clock with no good time: no time rather than a wrong one.
  clockGood = false;
  CHECK(c.put(0, 1, "Third", {}, "Third", stored) == 2 && stored);
  CHECK(c.at(2).created == kNoTime && c.at(2).modified == kNoTime);
  clockGood = true;

  // A restart reads the same, in the same order, every record pending its
  // card copy.
  lines.clear();
  Collection again("memos", &f, env());
  lr = again.load();
  CHECK(lr.usable && lr.existed && lr.records == 3 && lr.damaged == 0 && !lr.torn && lr.pending == 3);
  CHECK(snap(again) == snap(c));
  CHECK(again.at(0).rev == 2 && again.at(0).body == "First\nedited" && again.at(0).title == "First");
  CHECK(logged("ui: store load app=memos records=3 deleted=0 damaged=0 torn=0 pending=3 "));

  // Unknown fields survive a round trip, in their order, as they are.
  const Fields fields = {{"due", "2026-12-01"}, {"x-future", "kept: as it is"}, {"done", ""}};
  CHECK(again.put(1, 3, "T", fields, "body", stored) == 0 && stored);
  Collection third("memos", &f, env());
  third.load();
  CHECK(third.at(0).fields == fields && third.at(0).v == 3);
  CHECK(cardText(third.at(0)).find("due: 2026-12-01\nx-future: kept: as it is\ndone: \n\nbody") != std::string::npos);
  // Fields the store refuses: reserved, malformed, a line break.
  CHECK(third.put(0, 1, "x", {{"rev", "9"}}, "x", stored) == -1 && !stored);
  CHECK(third.put(0, 1, "x", {{"ok", "a\nb"}}, "x", stored) == -1);
  CHECK(third.count() == 3);
}

void test_ids() {
  // Ids are random and checked: a draw that repeats one held, or one
  // deleted and remembered, or 0, is drawn again.
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  bool stored;
  idScript = {0x11111111};
  c.put(0, 1, "a", {}, "a", stored);
  idScript = {0x22222222};
  c.put(0, 1, "b", {}, "b", stored);
  c.remove(0x22222222);
  lines.clear();
  idScript = {0x11111111, 0, 0x22222222, 0x33333333};
  c.put(0, 1, "c", {}, "c", stored);
  CHECK(c.at(1).id == 0x33333333);
  CHECK(logged("ui: store id_collision app=memos"));
  // insert() keeps given ids, and redraws taken ones.
  idScript = {0x44444444};
  std::vector<Record> in(2);
  in[0].id = 0x55555555;
  in[0].body = "kept id";
  in[1].id = 0x11111111;  // taken
  in[1].body = "new id";
  CHECK(c.insert(in));
  CHECK(c.at(2).id == 0x55555555 && c.at(3).id == 0x44444444);
}

void test_damage() {
  idCount = 0;
  MemoryFiles f;
  {
    Collection c("memos", &f, env());
    c.load();
    bool stored;
    for (const char* b : {"one", "two", "three", "four"}) c.put(0, 1, b, {}, b, stored);
  }
  // A flipped byte in the second record's body: it is skipped and counted,
  // and the others load.
  std::vector<uint8_t>& bytes = f.files["memos.db"];
  const std::string all = text(bytes);
  const size_t at = all.find("two");
  bytes[at] ^= 0x20;
  lines.clear();
  Collection c("memos", &f, env());
  LoadReport lr = c.load();
  CHECK(lr.usable && lr.damaged == 1 && lr.records == 3);
  CHECK(c.at(0).body == "one" && c.at(1).body == "three" && c.at(2).body == "four");
  CHECK(logged("damaged=1"));
  // A damaged magic: read on from the next entry.
  bytes[at] ^= 0x20;
  const size_t second = all.find("X4RE", all.find("X4RE") + 1);
  bytes[second] = 'Y';
  Collection c2("memos", &f, env());
  lr = c2.load();
  CHECK(lr.damaged == 1 && lr.records == 3);
  bytes[second] = 'X';
  // A torn tail (an append cut short): loaded up to it; the next save
  // rewrites the file without it.
  bytes.resize(bytes.size() - 5);
  Collection c3("memos", &f, env());
  lr = c3.load();
  CHECK(lr.torn && lr.damaged == 0 && lr.records == 3 && c3.at(2).body == "three");
  bool stored;
  c3.put(0, 1, "five", {}, "five", stored);
  CHECK(stored && std::string(c3.lastWriteMode()) == "rewrite");
  Collection c4("memos", &f, env());
  lr = c4.load();
  CHECK(!lr.torn && lr.damaged == 0 && lr.records == 4);

  // A file that is not ours, or of a newer format: left as it is, nothing
  // written over it, saves refused, the records in memory.
  MemoryFiles g;
  g.files["memos.db"] = {'J', 'U', 'N', 'K'};
  Collection junk("memos", &g, env());
  lr = junk.load();
  CHECK(!lr.usable && lr.existed && std::strcmp(lr.reason, "bad_header") == 0);
  CHECK(junk.put(0, 1, "x", {}, "x", stored) == 0 && !stored && junk.count() == 1);
  CHECK(g.files["memos.db"].size() == 4 && g.files.size() == 1);
  g.files["memos.db"] = {'X', '4', 'S', 'T', 9, 0, 0, 0};
  Collection newer("memos", &g, env());
  lr = newer.load();
  CHECK(!lr.usable && std::strcmp(lr.reason, "newer_version") == 0);
  // No storage at all.
  MemoryFiles none;
  none.unavailable = true;
  Collection gone("memos", &none, env());
  lr = gone.load();
  CHECK(!lr.usable && std::strcmp(lr.reason, "unavailable") == 0);
  CHECK(gone.put(0, 1, "x", {}, "x", stored) == 0 && !stored);
}

// A write that fails at any step leaves the old file or the new one when
// the device restarts, never a mix: for each step of an append and of a
// rewrite, fail it, then read the files as a restart would.
void test_failed_writes() {
  for (int mode = 0; mode < 2; ++mode) {
    for (int step = 1; step <= 3; ++step) {
      idCount = 0;
      MemoryFiles f;
      Collection c("memos", &f, env());
      c.load();
      bool stored;
      c.put(0, 1, "a", {}, "a", stored);
      c.put(0, 1, "b", {}, "b", stored);
      const Snapshot before = reload(f);
      f.steps = 0;
      f.failAt = step;
      if (mode == 0) {
        c.put(1, 1, "a", {}, "a edited", stored);  // an append: one step
      } else {
        c.compact();  // a rewrite: the temp file, then the rename
        c.put(1, 1, "a", {}, "a edited", stored);
      }
      Collection after("memos", &f, env());
      const LoadReport lr = after.load();
      const Snapshot got = snap(after);
      f.failAt = 0;
      c.put(1, 1, "a", {}, "a edited", stored);  // whatever was not written, now
      const Snapshot now = reload(f);
      CHECK(lr.usable && lr.damaged == 0);
      CHECK(got == before || got == now);
      CHECK(now.rows.size() == 2 && now.rows[0].find("a edited") != std::string::npos);
      // A temp file left by a failed rewrite is cleared at the next load.
      Collection last("memos", &f, env());
      last.load();
      CHECK(f.files.count("memos.db.tmp") == 0);
    }
  }
  // A rewrite cut off between its two steps where rename cannot replace:
  // no file, a whole temp. The next load takes the temp up.
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  bool stored;
  c.put(0, 1, "a", {}, "a", stored);
  f.files["memos.db.tmp"] = f.files["memos.db"];
  f.files.erase("memos.db");
  Collection adopted("memos", &f, env());
  const LoadReport lr = adopted.load();
  CHECK(lr.usable && std::strcmp(lr.reason, "adopted_tmp") == 0 && adopted.count() == 1);
  CHECK(f.files.count("memos.db") == 1 && f.files.count("memos.db.tmp") == 0);
  // A part-written temp with no file is the file's first write, cut off at
  // any byte (a power cut leaves none, a full flash some): what it holds
  // whole is taken up, and the next save writes the file.
  c.put(0, 1, "b", {}, "b", stored);
  const std::vector<uint8_t> whole = f.files["memos.db"];
  const size_t one = kFileHeaderBytes + entryBytes(c.at(0));
  for (size_t n = 0; n < whole.size(); ++n) {
    MemoryFiles g;
    g.files["memos.db.tmp"] = std::vector<uint8_t>(whole.begin(), whole.begin() + static_cast<long>(n));
    Collection half("memos", &g, env());
    const LoadReport r = half.load();
    CHECK(r.usable && half.count() == (n >= one ? 1 : 0) && r.existed == (n >= kFileHeaderBytes));
    CHECK(half.put(0, 1, "c", {}, "c", stored) >= 0 && stored);
    CHECK(reload(g).rows.size() == (n >= one ? 2u : 1u) && g.files.count("memos.db.tmp") == 0);
  }
  // One that is something else, or damaged before its end: left alone, and
  // saves refused.
  for (const size_t at : {size_t{0}, size_t{4}, kFileHeaderBytes + 20}) {
    MemoryFiles g;
    g.files["memos.db.tmp"] = whole;
    g.files["memos.db.tmp"][at] ^= 0x40;
    const std::vector<uint8_t> was = g.files["memos.db.tmp"];
    Collection bad("memos", &g, env());
    CHECK(!bad.load().usable && bad.put(0, 1, "c", {}, "c", stored) >= 0 && !stored);
    CHECK(g.files["memos.db.tmp"] == was && g.files.size() == 1);
  }
}

// The device's flash, as littlefs under esp_littlefs is by their source:
// what is written gets there when the file is synced or closed, whole or
// not at all; "w" empties a file when it opens; closing after a write or a
// sync that failed says nothing; and a file whose closing fails is taken
// for an open one, which is neither renamed nor removed, until a restart.
struct ModelFlash : FlashFiles {
  enum class Fail { None, Open, Write, WriteNone, Sync, Close, Rename };
  struct Open {
    std::string name;
    std::vector<uint8_t> data;
    bool dirty, failed;
  };
  Fail fail = Fail::None;
  std::map<std::string, std::vector<uint8_t>> files;
  std::map<int, Open> opened;
  std::set<std::string> stuck;
  std::set<std::string> shut;  // there, and cannot be looked up or opened
  int last = 0, writes = 0;

  void restart() {
    fail = Fail::None;
    stuck.clear();
  }
  bool list(std::vector<std::string>&) override { return false; }
  bool read(const std::string& name, std::vector<uint8_t>& out) override {
    if (!files.count(name) || shut.count(name)) return false;
    out = files[name];
    return true;
  }
  bool rename(const std::string& from, const std::string& to) override {
    if (fail == Fail::Rename || !files.count(from) || stuck.count(from) || stuck.count(to)) return false;
    files[to] = files[from];
    files.erase(from);
    return true;
  }
  bool remove(const std::string& name) override { return !stuck.count(name) && files.erase(name) > 0; }

 protected:
  int lookUp(const std::string& name) override { return shut.count(name) ? EIO : files.count(name) ? 0 : ENOENT; }
  int openToWrite(const std::string& name, bool append) override {
    if (fail == Fail::Open) return -1;
    if (!append) files[name].clear();
    opened[++last] = Open{name, files[name], false, false};
    return last;
  }
  long write(int file, const uint8_t* data, size_t len) override {
    Open& o = opened.at(file);
    // In pieces, as POSIX allows.
    const size_t n = std::min<size_t>(len, 100);
    if ((fail == Fail::Write || fail == Fail::WriteNone) && (len <= 100 || fail == Fail::WriteNone)) {
      o.failed = true;
      return fail == Fail::Write ? -1 : 0;
    }
    o.data.insert(o.data.end(), data, data + n);
    o.dirty = true;
    ++writes;
    return static_cast<long>(n);
  }
  bool sync(int file) override {
    Open& o = opened.at(file);
    if (fail == Fail::Sync) o.failed = true;
    if (o.failed) return false;
    if (o.dirty) files[o.name] = o.data;
    o.dirty = false;
    return true;
  }
  bool close(int file) override {
    const Open o = opened.at(file);
    opened.erase(file);
    if (o.failed) return true;
    if (fail == Fail::Close) {
      stuck.insert(o.name);
      return false;
    }
    if (o.dirty) files[o.name] = o.data;
    return true;
  }
};

// A flash that is full, or fails some other way, at any of the calls a
// write is made of: the save says so, and what was there is there.
void test_flash_errors() {
  using Fail = ModelFlash::Fail;
  constexpr const char* kDb = "memos.db";
  constexpr const char* kTmp = "memos.db.tmp";
  bool stored;
  const std::string longer(250, 'x');
  for (const Fail fail : {Fail::Open, Fail::Write, Fail::WriteNone, Fail::Sync, Fail::Close}) {
    const bool close = fail == Fail::Close;
    // An append.
    idCount = 0;
    ModelFlash f;
    Collection c("memos", &f, env());
    c.load();
    c.put(0, 1, "a", {}, longer, stored);
    CHECK(stored && f.writes > 2);
    c.put(0, 1, "b", {}, "b", stored);
    const std::vector<uint8_t> was = f.files[kDb];
    f.fail = fail;
    c.put(2, 1, "b", {}, "b edited", stored);
    CHECK(!stored && c.unsaved(2) && f.opened.empty());
    CHECK(close || f.files[kDb] == was);
    CHECK(reload(f).rows.size() == 2);
    // The next save is a rewrite, which fails as well: the file stays, and
    // the temp does not.
    const std::vector<uint8_t> then = f.files[kDb];
    c.put(2, 1, "b", {}, "b edited twice", stored);
    CHECK(!stored && c.unsaved(2) && f.files[kDb] == then);
    CHECK(close || f.files.count(kTmp) == 0);
    // Room again: everything that was not saved is.
    f.restart();
    c.put(0, 1, "c", {}, "c", stored);
    CHECK(stored && !c.unsaved(2) && f.files.count(kTmp) == 0);
    Snapshot now = reload(f);
    CHECK(now.rows.size() == 3 && now.rows[1] == "2 3 b edited twice" && now == snap(c));

    // A rewrite of a file that is whole.
    const std::vector<uint8_t> good = f.files[kDb];
    f.fail = fail;
    CHECK(!c.compact() && f.files[kDb] == good && f.opened.empty());
    CHECK(close || f.files.count(kTmp) == 0);
    CHECK(!c.compact() && f.files[kDb] == good);
    f.restart();
    Collection after("memos", &f, env());
    const LoadReport r = after.load();
    CHECK(r.usable && r.damaged == 0 && !r.torn && snap(after) == now && f.files.count(kTmp) == 0);
    CHECK(after.compact() && reload(f) == now);

    // A first save, with no file yet: the next boot's saves work.
    idCount = 0;
    ModelFlash g;
    Collection first("memos", &g, env());
    first.load();
    g.fail = fail;
    first.put(0, 1, "a", {}, "a", stored);
    CHECK(!stored && g.files.count(kDb) == 0);
    g.restart();
    Collection boot("memos", &g, env());
    CHECK(boot.load().usable);
    boot.put(0, 1, "b", {}, "b", stored);
    CHECK(stored && reload(g) == snap(boot));
    // Nor is this one's lost, if there was no boot between.
    first.put(0, 1, "b", {}, "b", stored);
    CHECK(stored && reload(g).rows.size() == 2);
  }
  // A temp that is whole and will not be renamed: the file it was to
  // replace stays.
  idCount = 0;
  ModelFlash f;
  Collection c("memos", &f, env());
  c.load();
  c.put(0, 1, "a", {}, "a", stored);
  const std::vector<uint8_t> was = f.files[kDb];
  f.fail = Fail::Rename;
  CHECK(!c.compact() && f.files[kDb] == was);
  f.restart();
  CHECK(c.compact() && f.files.count(kTmp) == 0);
  // With none to replace, it is what there is: the next boot takes it up.
  idCount = 0;
  ModelFlash g;
  Collection first("memos", &g, env());
  first.load();
  g.fail = Fail::Rename;
  first.put(0, 1, "a", {}, "a", stored);
  CHECK(!stored && g.files.size() == 1);
  g.restart();
  Collection boot("memos", &g, env());
  CHECK(std::strcmp(boot.load().reason, "adopted_tmp") == 0 && boot.count() == 1);
}

// A file that is there and cannot be opened, for now or for good, is not
// taken for one that is missing, whose first save would replace it.
void test_file_that_does_not_open() {
  for (const char* name : {"memos.db", "memos.db.tmp"}) {
    idCount = 0;
    ModelFlash f;
    bool stored;
    {
      Collection c("memos", &f, env());
      c.load();
      c.put(0, 1, "a", {}, "a", stored);
    }
    if (std::strcmp(name, "memos.db") != 0) CHECK(f.rename("memos.db", name));
    const auto was = f.files;
    f.shut.insert(name);
    Collection c("memos", &f, env());
    const LoadReport r = c.load();
    CHECK(!r.usable && r.existed && c.count() == 0);
    CHECK(c.put(0, 1, "b", {}, "b", stored) >= 0 && !stored);
    CHECK(!c.flush() && !c.compact() && !c.create() && f.files == was);
    // The next boot, when it opens.
    f.shut.clear();
    Collection next("memos", &f, env());
    CHECK(next.load().usable && next.count() == 1 && next.at(0).body == "a");
  }
}

void test_compaction_and_deletes() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  bool stored;
  const std::string big(1000, 'x');
  c.put(0, 1, "keep", {}, "keep", stored);
  c.put(0, 1, "edit", {}, big, stored);
  // Editing one record many times: its old entries pile up until they
  // outweigh the current ones. Compaction is then due, but no save does
  // it: every save stays an append, and the rewrite waits for a quiet
  // moment (compactIfDue: before sleep, or idle).
  CHECK(!c.compactDue() && !c.compactIfDue("idle"));
  int rewrites = 0;
  for (int i = 0; i < 40; ++i) {
    c.put(2, 1, "edit", {}, big + std::to_string(i), stored);
    CHECK(stored);
    rewrites += std::string(c.lastWriteMode()) == "rewrite" ? 1 : 0;
  }
  CHECK(rewrites == 0 && c.compactDue());
  CHECK(c.deadBytes() > kCompactMinDeadBytes && c.deadBytes() > c.liveBytes());
  // A restart sees it due too.
  {
    Collection restarted("memos", &f, env());
    restarted.load();
    CHECK(restarted.compactDue() && restarted.deadBytes() == c.deadBytes());
  }
  lines.clear();
  CHECK(c.compactIfDue("idle"));
  CHECK(logged("ui: store save app=memos mode=rewrite why=idle records=2 "));
  CHECK(!c.compactDue() && !c.compactIfDue("idle") && c.deadBytes() == 0);
  CHECK(c.fileBytes() == kFileHeaderBytes + c.liveBytes());
  CHECK(reload(f) == snap(c));
  // A device that is never quiet: the dead entries grow until they pass
  // the ceiling, far above due, and that save rewrites the file itself.
  lines.clear();
  rewrites = 0;
  int saves = 0;
  while (rewrites == 0 && saves < 1000) {
    c.put(2, 1, "edit", {}, big + "/" + std::to_string(saves++), stored);
    CHECK(stored);
    rewrites += std::string(c.lastWriteMode()) == "rewrite" ? 1 : 0;
  }
  CHECK(rewrites == 1 && logged("mode=rewrite why=ceiling "));
  CHECK(saves > 100 && c.deadBytes() == 0);
  CHECK(reload(f) == snap(c));
  // A deletion is a tombstone until its card copy is removed; a rewrite
  // then forgets it.
  CHECK(c.remove(1));
  CHECK(c.count() == 1 && c.tombstones().size() == 1 && c.pendingCount() == 2);
  Collection again("memos", &f, env());
  LoadReport lr = again.load();
  CHECK(lr.records == 1 && lr.deleted == 1 && again.knows(1) && again.indexOf(1) < 0);
  again.cardRemoved(1, again.tombstones()[0].rev);
  again.cardCopied(2, again.at(0).rev);
  CHECK(again.pendingCount() == 0);
  // The marks reach flash with the next write.
  CHECK(again.flush());
  Collection third("memos", &f, env());
  lr = third.load();
  CHECK(lr.pending == 0 && lr.deleted == 1);
  CHECK(third.compact());
  Collection fourth("memos", &f, env());
  lr = fourth.load();
  CHECK(lr.deleted == 0 && lr.records == 1 && !fourth.knows(1));
  // A mark for an older revision does not clear a newer one.
  fourth.put(2, 1, "edit", {}, "newer", stored);
  fourth.cardCopied(2, 1);
  CHECK(fourth.pendingCount() == 1);
  // A record written while flash refused stays unsaved, is not copied to
  // the card, and goes to flash with the next write that works.
  f.failAll = true;
  fourth.put(0, 1, "late", {}, "late", stored);
  CHECK(!stored && fourth.unsaved(fourth.at(1).id));
  f.failAll = false;
  fourth.put(0, 1, "later", {}, "later", stored);
  CHECK(stored && reload(f).rows.size() == 3);
}

// When compaction runs: before sleep, or after a minute untouched, once per
// quiet spell; never inside a save.
void test_quiet_compaction() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  bool stored;
  const std::string big(1000, 'x');
  c.put(0, 1, "keep", {}, "keep", stored);
  c.put(0, 1, "edit", {}, big, stored);
  const uint32_t edit = c.at(1).id;
  auto edits = [&](int n) {
    for (int i = 0; i < n; ++i) c.put(edit, 1, "edit", {}, big + std::to_string(i), stored);
  };
  edits(40);
  CHECK(c.compactDue());
  QuietCompaction q;
  q.add(&c);
  q.activity(1000);
  // Not yet a minute; busy; then a minute untouched.
  CHECK(q.idle(1000 + QuietCompaction::kIdleMs - 1, false) == 0 && c.compactDue());
  CHECK(q.idle(1000 + QuietCompaction::kIdleMs, true) == 0 && c.compactDue());
  lines.clear();
  CHECK(q.idle(1000 + QuietCompaction::kIdleMs, false) == 1 && !c.compactDue());
  CHECK(logged("mode=rewrite why=idle "));
  CHECK(reload(f) == snap(c));
  // Due again in the same quiet spell (no touch since): not tried twice.
  edits(40);
  CHECK(c.compactDue() && q.idle(1000 + 2 * QuietCompaction::kIdleMs, false) == 0);
  // A touch starts a new spell.
  q.activity(200000);
  CHECK(q.idle(199999, false) == 0);  // read before the touch: not idle
  CHECK(q.idle(200000 + QuietCompaction::kIdleMs, false) == 1 && !c.compactDue());
  // Sleep compacts whatever is due, at once.
  edits(40);
  lines.clear();
  CHECK(q.now("sleep") == 1 && logged("mode=rewrite why=sleep ") && !c.compactDue());
  CHECK(q.now("sleep") == 0);
  CHECK(reload(f) == snap(c));
}

// --- The card copy -------------------------------------------------------------

constexpr const char* kFolder = "/pxos/memos";

struct CopyRig {
  FakeCard fake;
  storage::Card card;
  MemoryFiles files;
  Collection memos;
  CardCopy copy;
  CopyRig(Mode m = Mode::Fat32) : fake(m), card(fake, collect), memos("memos", &files, env()), copy(card, collect) {
    idCount = 0;
    clockNow = kTime;
    clockGood = true;
  }
  void boot(bool check = true) {
    memos.load();
    if (check) card.check();
    copy.add(&memos, "Memos");
    copy.booted();
    settle();
  }
  void settle() {
    for (int i = 0; i < 10; ++i) {
      copy.service();
      while (copy.work()) {
      }
    }
  }
  int put(uint32_t id, const std::string& body) {
    bool stored;
    const int i = memos.put(id, 1, body.substr(0, body.find('\n')), {}, body, stored);
    settle();
    return i;
  }
  std::string path(uint32_t id, bool temp = false) const { return std::string(kFolder) + "/" + cardName(id, temp); }
  bool onCard(uint32_t id) const { return fake.files.count(path(id)) > 0; }
  std::string cardFile(uint32_t id) const {
    const auto it = fake.files.find(path(id));
    return it == fake.files.end() ? std::string() : text(it->second);
  }
  // Every live record's file is on the card and right, and no deleted
  // record's file is.
  bool matches() const {
    for (int i = 0; i < memos.count(); ++i)
      if (cardFile(memos.at(i).id) != std::string(cardText(memos.at(i)))) return false;
    for (const Record& t : memos.tombstones())
      if (onCard(t.id)) return false;
    return true;
  }
};

void test_copy_after_save() {
  CopyRig r;
  r.boot();
  r.put(0, "Milk\nand eggs");
  CHECK(r.onCard(1) && r.matches() && r.memos.pendingCount() == 0);
  CHECK(r.fake.folders.count(kFolder) == 1);
  CHECK(r.fake.files.count(r.path(1, true)) == 0);  // no temp left
  CHECK(logged("ui: card copy app=memos id=00000001 rev=1 written=1 verified=1 pending=0 "));
  // An edit rewrites the file.
  r.put(1, "Milk\nand bread");
  CHECK(r.matches() && r.cardFile(1).find("rev: 2") != std::string::npos);
  // A delete removes it.
  CHECK(r.memos.remove(1));
  r.settle();
  CHECK(!r.onCard(1) && r.memos.pendingCount() == 0);
  // The marks of what was copied reach flash with the next save; a
  // restart before that finds them pending, and the catch-up marks them.
  r.put(0, "Second");
  Collection again("memos", &r.files, env());
  CHECK(again.load().pending == 1);  // only Second's own mark is still in memory
  CHECK(r.fake.outsideCalls == 0);
}

void test_card_out_and_back() {
  CopyRig r;
  r.boot();
  r.put(0, "One");
  // Taken out: saves and a delete wait, the card is checked in the
  // background after each save and found gone.
  r.fake.pullOut();
  r.put(0, "Two");
  r.put(1, "One edited");
  CHECK(r.memos.pendingCount() == 2);
  CHECK(!r.copy.cardStatus().mounted);
  r.memos.remove(2);
  r.settle();
  CHECK(r.memos.pendingCount() == 2);  // One's edit, Two's deletion
  // Put back: the next save's check finds it, and the catch-up writes
  // everything waiting.
  r.fake.putBack();
  r.put(0, "Three");
  CHECK(r.copy.cardStatus().mounted);
  CHECK(r.matches() && r.memos.pendingCount() == 0);
  CHECK(r.cardFile(1).find("One edited") != std::string::npos);
  // Taken out partway through a job: what was written stays, the rest
  // waits; nothing is torn.
  r.fake.pullAtWrite = r.fake.writeOps + 2;
  r.put(1, "One again");
  CHECK(r.memos.pendingCount() == 1);
  r.fake.putBack();
  // Test card finds it and catches up.
  {
    std::lock_guard<std::mutex> g(r.copy.lock());
    r.card.test();
  }
  r.copy.tested();
  r.settle();
  CHECK(r.matches() && r.memos.pendingCount() == 0);
  CHECK(r.fake.outsideCalls == 0);
}

void test_write_fails() {
  CopyRig r;
  r.boot();
  // A write that fails partway leaves half a temp file, never a torn
  // record file: the old one is still there and right for its rev.
  r.put(0, "Original");
  const std::string old = r.cardFile(1);
  r.fake.failWriteAt = r.fake.writeOps + 1;  // the temp's write
  r.put(1, "Changed");
  CHECK(r.memos.pendingCount() == 1 && r.cardFile(1) == old);
  CHECK(r.fake.files.count(r.path(1, true)) == 1);
  // Test card's catch-up: the half temp is ours and wrong: written again.
  r.fake.failWriteAt = 0;
  r.card.test();
  r.copy.tested();
  r.settle();
  CHECK(r.matches() && r.fake.files.count(r.path(1, true)) == 0);
  // A card that keeps refusing writes: the job stops after the second
  // failure, its records wait, and nothing is retried until a trigger.
  r.fake.mode = Mode::WriteFail;
  lines.clear();
  r.put(0, "A");
  r.put(0, "B");
  CHECK(r.memos.pendingCount() == 2);
  const size_t n = lines.size();
  r.settle();
  CHECK(lines.size() == n);  // nothing more tried
  r.fake.mode = Mode::Fat32;
  r.put(0, "C");
  CHECK(r.matches() && r.memos.pendingCount() == 0);
}

// Every catch-up case, from a card whose files were left in each state.
void test_catch_up() {
  CopyRig r;
  r.boot();
  for (const char* b : {"one", "two", "three", "four", "five", "six"}) r.put(0, b);
  CHECK(r.matches());
  // Now take the card away and change what is on it, as a cut-off write,
  // a lost file, an older copy, a person's edit and a person's own files
  // would.
  r.copy.pause();
  r.fake.putBack();
  const std::string one = r.cardFile(1);
  // 1: missing, with a whole temp of the right bytes (cut off between
  //    the delete and the rename): the temp is finished.
  r.fake.files[r.path(1, true)] = r.fake.files[r.path(1)];
  r.fake.files.erase(r.path(1));
  // 2: missing altogether: written.
  r.fake.files.erase(r.path(2));
  // 3: an older revision: rewritten.
  Record older = r.memos.at(2);
  bool stored;
  r.memos.put(3, 1, "three", {}, "three, newer", stored);
  const std::string olderText(cardText(older));
  r.fake.files[r.path(3)].assign(olderText.begin(), olderText.end());
  // 4: this revision, edited on a computer: left alone, counted.
  std::string edited = r.cardFile(4);
  edited += " (edited on a computer)";
  r.fake.files[r.path(4)].assign(edited.begin(), edited.end());
  // 5: a temp of ours left beside the right file: removed.
  r.fake.files[r.path(5, true)] = r.fake.files[r.path(5)];
  // 6: deleted while the card was out: its file is still there.
  r.memos.remove(6);
  // A person's files, and a file named like a record the store does not
  // know: left alone.
  const std::string mine = "Shopping\n\nmilk";
  r.fake.files[std::string(kFolder) + "/notes.txt"].assign(mine.begin(), mine.end());
  r.fake.files[std::string(kFolder) + "/0badf00d.txt"].assign(one.begin(), one.end());
  // A file at a record's name that is not ours: left alone, the record waits.
  r.memos.put(0, 1, "seven", {}, "seven", stored);
  r.fake.files[r.path(7)].assign(mine.begin(), mine.end());

  // The card comes back after a restart: a full catch-up.
  lines.clear();
  r.copy.resume();
  r.card.check();
  r.copy.tested();
  r.settle();
  CHECK(logged("ui: card catchup app=memos records=7 ok=1 written=1 replaced=1 finished=1 verified=3 removed=2 "
               "edited=1 left=2 foreign=1 failed=1 pending=1 mounted=1 "));
  CHECK(!r.fake.files.count(r.path(1, true)) && r.cardFile(1) == std::string(cardText(r.memos.at(0))));
  CHECK(r.cardFile(2) == std::string(cardText(r.memos.at(1))));
  CHECK(r.cardFile(3).find("three, newer") != std::string::npos);
  CHECK(r.cardFile(4) == edited);
  CHECK(!r.fake.files.count(r.path(5, true)) && r.onCard(5) && !r.onCard(6));
  CHECK(text(r.fake.files[std::string(kFolder) + "/notes.txt"]) == mine);
  CHECK(r.fake.files.count(std::string(kFolder) + "/0badf00d.txt") == 1);
  CHECK(text(r.fake.files[r.path(7)]) == mine);
  // Only seven waits: its name is taken by a file that is not ours.
  CHECK(r.memos.pendingCount() == 1 && r.memos.at(5).id == 7 && r.memos.at(5).cardPending);
  CHECK(r.memos.tombstones().size() == 1 && !r.memos.tombstones()[0].cardPending);
  // A second catch-up finds everything right.
  lines.clear();
  r.card.test();
  r.copy.tested();
  r.settle();
  CHECK(logged("ui: card catchup app=memos records=6 ok=4 written=0 replaced=0 finished=0 verified=0 removed=0 "
               "edited=1 left=2 foreign=1 "));
  CHECK(r.fake.outsideCalls == 0);
}

// A catch-up of more records than one batch: sent a batch at a time,
// logged once.
void test_batches() {
  CopyRig r;
  r.memos.load();
  std::vector<Record> recs(60);
  for (size_t i = 0; i < recs.size(); ++i) recs[i].body = "Record " + std::to_string(i);
  CHECK(r.memos.insert(recs));
  lines.clear();
  r.boot();
  int catchups = 0;
  for (const std::string& l : lines) catchups += l.rfind("ui: card catchup ", 0) == 0 ? 1 : 0;
  CHECK(catchups == 1);
  CHECK(logged("ui: card catchup app=memos records=60 ok=0 written=60 replaced=0 finished=0 verified=60 "));
  CHECK(r.matches() && r.memos.pendingCount() == 0 && r.fake.files.size() == 60);
  // Taken out during the second batch: the round stops there.
  r.copy.pause();
  r.copy.resume();
  r.fake.pullAtWrite = r.fake.writeOps + 30 * 3;  // three writes a file: into the second batch
  for (int i = 0; i < r.memos.count(); ++i) r.fake.files.erase(r.path(r.memos.at(i).id));
  lines.clear();
  r.fake.putBack();
  r.card.check();
  r.copy.tested();
  r.settle();
  CHECK(logged("mounted=0 "));
  // The file that failed waits again; the ones not reached keep their
  // state until the next catch-up, when the card is back.
  CHECK(r.memos.pendingCount() >= 1);
  r.fake.putBack();
  r.card.check();
  r.copy.tested();
  r.settle();
  CHECK(r.matches() && r.memos.pendingCount() == 0);
  CHECK(r.fake.outsideCalls == 0);
}

// The card may be another each time it is looked at or loses its power, and
// not when it is only used.
void test_card_looks() {
  CopyRig r;
  r.boot();
  uint32_t was = r.copy.cardLooks();
  const auto changed = [&] {
    const uint32_t now = r.copy.cardLooks();
    return std::exchange(was, now) != now;
  };
  CHECK(was != 0);
  r.put(0, "One");
  r.settle();
  CHECK(r.memos.pendingCount() == 0 && !changed());
  r.copy.pause();
  CHECK(changed());
  r.copy.resume();
  r.copy.woke();
  r.settle();
  CHECK(r.copy.cardStatus().mounted && changed());
  r.copy.recheck();
  r.settle();
  CHECK(changed());
  // Taken out: found at the next use.
  r.fake.pullOut();
  r.put(1, "Two");
  r.settle();
  CHECK(!r.copy.cardStatus().mounted && changed());
  r.fake.putBack();
  r.copy.woke();
  r.settle();
  CHECK(r.copy.cardStatus().mounted && changed());
  r.copy.eject();
  CHECK(changed());
  r.copy.useCard();
  r.settle();
  CHECK(r.copy.cardStatus().mounted && changed() && !changed());
}

void test_pause_and_wake() {
  CopyRig r;
  r.boot();
  r.put(0, "One");
  // Sleep: the card is powered down; a save made before it waits.
  r.copy.pause();
  CHECK(!r.copy.cardStatus().checked);
  bool stored;
  r.memos.put(1, 1, "One", {}, "One, before sleep", stored);
  r.settle();
  CHECK(r.memos.pendingCount() == 1);
  // The wake: the card is checked in the background and what waits is
  // written, without a full catch-up.
  lines.clear();
  r.copy.resume();
  r.copy.woke();
  r.settle();
  CHECK(r.copy.cardStatus().mounted && r.matches() && r.memos.pendingCount() == 0);
  CHECK(logged("ui: sd present=1 mount=ok"));
  CHECK(!logged("ui: card catchup"));
  // A deep-sleep wake is a boot with no check: the card copy checks it.
  CopyRig d;
  d.boot(false);
  CHECK(!d.copy.cardStatus().checked);
  d.copy.woke();
  d.settle();
  CHECK(d.copy.cardStatus().mounted);
  // No card at boot: nothing is tried until a save.
  CopyRig none(Mode::None);
  none.boot();
  lines.clear();
  none.settle();
  CHECK(lines.empty());
  none.put(0, "x");
  CHECK(logged("ui: sd present=0") && none.memos.pendingCount() == 1);
}

// --- The bench -----------------------------------------------------------------

std::vector<std::string> heapSteps;
void heapStep(const char* when) { heapSteps.push_back(when); }

void test_bench() {
  CopyRig r;
  r.boot();
  r.put(0, "A memo the bench must not touch");
  const std::vector<uint8_t> memosBefore = r.files.files["memos.db"];
  const auto cardBefore = r.fake.files;
  lines.clear();
  heapSteps.clear();
  r.copy.setHeapProbe(heapStep);
  Env e = env();
  const BenchReport b = runBench(r.files, 100, e, &r.copy, heapStep);
  // The store part's heap lines come from the main loop; the card part's
  // from the worker, after it.
  CHECK((heapSteps == std::vector<std::string>{"bench_start", "bench_saves", "bench_done"}));
  r.settle();
  CHECK((heapSteps ==
         std::vector<std::string>{"bench_start", "bench_saves", "bench_done", "bench_card", "bench_end"}));
  CHECK(b.ran && b.n == 100 && b.loaded == 100 && b.removed);
  CHECK(logged("ui: bench start n=100 app=bench"));
  CHECK(logged("ui: bench save n=100 failed=0 rewrites=1 "));
  CHECK(logged("ui: bench rewrite n=100 ok=1 "));
  CHECK(logged("ui: bench load n=100 records=100 damaged=0 "));
  CHECK(logged("ui: bench card n=100 written=100 verified=100 failed=0 "));
  CHECK(logged("ui: bench card cleanup removed=100 left=0 folder_removed=1 "));
  CHECK(logged("ui: bench done n=100 store_removed=1"));
  // The memos are as they were, in flash and on the card.
  CHECK(r.files.files["memos.db"] == memosBefore && r.files.files.size() == 1);
  CHECK(r.fake.files == cardBefore && r.fake.folders.count("/pxos/bench") == 0);
  // With no card part, the bench ends with the store part; with no card
  // in, when the card part finds none.
  heapSteps.clear();
  CHECK(runBench(r.files, 5, e, nullptr, heapStep).ran);
  CHECK((heapSteps == std::vector<std::string>{"bench_start", "bench_saves", "bench_done", "bench_end"}));
  CopyRig none(Mode::None);
  none.boot();
  none.copy.setHeapProbe(heapStep);
  heapSteps.clear();
  runBench(none.files, 5, e, &none.copy, heapStep);
  none.settle();
  CHECK(logged("ui: bench card skipped reason=no_card"));
  CHECK((heapSteps == std::vector<std::string>{"bench_start", "bench_saves", "bench_done", "bench_end"}));
  CHECK(runBench(r.files, 0, e, nullptr).ran == false);
  CHECK(runBench(r.files, kBenchMax + 1, e, nullptr).ran == false);
  CHECK(r.fake.outsideCalls == 0);
}

}  // namespace

int main() {
  test_formats();
  test_save_and_load();
  test_ids();
  test_damage();
  test_failed_writes();
  test_flash_errors();
  test_file_that_does_not_open();
  test_compaction_and_deletes();
  test_quiet_compaction();
  test_copy_after_save();
  test_card_out_and_back();
  test_write_fails();
  test_catch_up();
  test_batches();
  test_card_looks();
  test_pause_and_wake();
  test_bench();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
