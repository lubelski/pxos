// Host tests for the device's side of sync (src/store/sync.h) and what it
// needs from the store: changes after a sequence number, writes applied
// only at the revision expected, deletions held through compaction until a
// desktop has them, the seq mark that keeps the sequence number from going
// back, and the per-desktop marks file. Then the shared format files in
// sync-tests/formats/, which the desktop's Rust tests read too: every
// sample record's hash and plain-text form, and a whole session's bytes
// both ways.
//
// Build and run: scripts/host_test.sh (from the repo's root, which the
// format files' paths are relative to).

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/store/record.h"
#include "../../src/store/sync.h"
#include "../../src/ui/clock.h"

using namespace store;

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

uint32_t idCount = 0;
uint32_t nextId() { return ++idCount; }
// 2026-11-29 22:32:05, seconds since 2000.
constexpr int64_t kTime = 849306725;
bool readClock(int64_t& s) {
  s = kTime;
  return true;
}
Env env() {
  Env e;
  e.random = nextId;
  e.clock = readClock;
  return e;
}

std::string firstLine(std::string_view body) { return std::string(body.substr(0, body.find('\n'))); }

DeviceSyncOptions options() {
  DeviceSyncOptions o;
  o.title = firstLine;
  return o;
}

std::string readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

int put(Collection& c, uint32_t id, const std::string& body, const Fields& fields = {}) {
  bool stored = false;
  const int i = c.put(id, 1, firstLine(body), fields, body, stored);
  CHECK(stored);
  return i;
}

// --- The store's part -----------------------------------------------------------

void test_changed_after() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "a");  // id 1, seq 1
  put(c, 0, "b");  // id 2, seq 2
  put(c, 0, "c");  // id 3, seq 3
  CHECK(c.seq() == 3);
  CHECK(c.changedAfter(0).size() == 3);
  CHECK(c.changedAfter(3).empty());
  put(c, 1, "a2");  // seq 4
  CHECK(c.remove(2));  // seq 5
  const auto ch = c.changedAfter(3);
  CHECK(ch.size() == 2 && ch[0]->id == 1 && !ch[0]->deleted && ch[1]->id == 2 && ch[1]->deleted && ch[1]->rev == 2);
  // The same after a restart.
  Collection again("memos", &f, env());
  again.load();
  CHECK(again.seq() == 5 && again.changedAfter(3).size() == 2);
}

void test_apply_writes() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "one");  // id 1 rev 1
  put(c, 0, "two");  // id 2 rev 1
  // At the revision expected: the next one.
  Collection::SyncWrite w = c.applySyncWrite(1, 1, 1, "one", {}, "one, from the desktop");
  CHECK(w.applied && w.rev == 2 && c.at(0).body == std::string_view("one, from the desktop"));
  // Not at it: refused, with the revision the device holds.
  w = c.applySyncWrite(1, 1, 1, "x", {}, "x");
  CHECK(!w.applied && w.rev == 2 && std::string(w.reason) == "changed");
  // A new id, expected unknown: added at revision 1, at the end.
  w = c.applySyncWrite(0x0e0e0e0e, 0, 1, "new", {}, "new");
  CHECK(w.applied && w.rev == 1 && c.count() == 3 && c.at(2).id == 0x0e0e0e0eu);
  // A known id is not "unknown".
  w = c.applySyncWrite(2, 0, 1, "x", {}, "x");
  CHECK(!w.applied && w.rev == 1);
  // A deletion at the revision expected; again is a no-op that holds.
  w = c.applySyncDelete(2, 1);
  CHECK(w.applied && w.rev == 2 && c.indexOf(2) < 0 && c.knows(2));
  w = c.applySyncDelete(2, 1);
  CHECK(w.applied && w.rev == 2);
  // A deletion of a changed record is refused.
  w = c.applySyncDelete(1, 1);
  CHECK(!w.applied && w.rev == 2);
  // An edit to a deleted record, at the deletion's revision: it comes back
  // in its place (edit wins).
  w = c.applySyncWrite(2, 2, 1, "two", {}, "two, back");
  CHECK(w.applied && w.rev == 3 && c.indexOf(2) == 1 && !c.knows(99));
  // Bad fields are refused.
  Fields bad;
  bad.push_back({Text("rev"), Text("9")});
  w = c.applySyncWrite(1, 2, 1, "x", bad, "x");
  CHECK(!w.applied && std::string(w.reason) == "fields");
  CHECK(c.flush());
  Collection again("memos", &f, env());
  again.load();
  CHECK(again.count() == 3 && again.at(1).body == std::string_view("two, back") && again.at(1).rev == 3);
}

void test_hold_and_seq_mark() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "a");  // seq 1
  put(c, 0, "b");  // seq 2
  CHECK(c.remove(2));  // seq 3
  // The card file is gone: before sync, the next rewrite forgets it.
  c.cardRemoved(2, 2);
  // A desktop has seen up to 2: the deletion (seq 3) is held.
  c.holdDeletionsAfter(2);
  CHECK(c.compact());
  {
    Collection r("memos", &f, env());
    LoadReport lr = r.load();
    CHECK(lr.deleted == 1 && r.knows(2) && r.seq() == 3);
    CHECK(r.changedAfter(2).size() == 1);
  }
  // Once it has acknowledged 3, the rewrite forgets it, and the seq mark
  // keeps the sequence number at 3: the next save takes 4, not 3 again.
  c.holdDeletionsAfter(3);
  CHECK(c.compact());
  Collection r("memos", &f, env());
  LoadReport lr = r.load();
  CHECK(lr.deleted == 0 && !r.knows(2) && r.seq() == 3 && lr.pending == 1);
  put(r, 0, "c");
  CHECK(r.seq() == 4 && r.changedAfter(3).size() == 1);
  // Nothing held: as before sync.
  CHECK(r.heldAfter() == Collection::kHoldNothing);
}

void test_marks() {
  MemoryFiles f;
  SyncMarks m(&f);
  CHECK(m.load());
  CHECK(m.mark(0x0d0d0d0d, "memos") == 0 && m.holdFor("memos") == Collection::kHoldNothing);
  CHECK(m.set(0x0d0d0d0d, "memos", 17));
  CHECK(m.set(0x0e0e0e0e, "memos", 9));
  CHECK(m.set(0x0d0d0d0d, "memos", 18));
  const std::string t(f.files["sync.txt"].begin(), f.files["sync.txt"].end());
  CHECK(t == "pxos sync\ndesktop: 0d0d0d0d memos 18\ndesktop: 0e0e0e0e memos 9\n");
  SyncMarks again(&f);
  CHECK(again.load() && again.mark(0x0d0d0d0d, "memos") == 18 && again.holdFor("memos") == 9);
  const std::string junk = "not ours\n";
  f.files["sync.txt"].assign(junk.begin(), junk.end());
  CHECK(!again.load() && again.mark(0x0d0d0d0d, "memos") == 0);
}

// --- The shared format files --------------------------------------------------------

// The created and modified lines of a card file, which parseCardRecord
// leaves out (they are the store's), as seconds.
int64_t timeLine(const std::string& text, const char* key) {
  const std::string k = std::string("\n") + key + ": ";
  const size_t at = text.find(k);
  const size_t blank = text.find("\n\n");
  if (at == std::string::npos || at > blank) return kNoTime;
  ui::DateTime t{};
  if (std::sscanf(text.c_str() + at + k.size(), "%d-%d-%dT%d:%d:%d", &t.year, &t.month, &t.day, &t.hour, &t.minute,
                  &t.second) != 6)
    return kNoTime;
  return ui::toSeconds(t);
}

void test_record_format_files() {
  int n = 0;
  for (const auto& e : std::filesystem::directory_iterator("sync-tests/formats/records")) {
    if (e.path().extension() != ".txt") continue;
    ++n;
    const std::string text = readFile(e.path().string());
    CardRecord cr;
    const bool ok = parseCardRecord(reinterpret_cast<const uint8_t*>(text.data()), text.size(), cr);
    CHECK(ok);
    if (!ok) continue;
    // The hash the file names is the hash of its fields and body.
    CHECK(cr.hash == cr.contentHash);
    CHECK(cr.hash == contentHash(cr.fields, cr.body));
    // And the store writes the same bytes for that record.
    Record r;
    r.id = cr.id;
    r.v = cr.v;
    r.rev = cr.rev;
    r.hash = cr.hash;
    r.created = timeLine(text, "created");
    r.modified = timeLine(text, "modified");
    r.fields = cr.fields;
    r.body = cr.body;
    const Text out = cardText(r);
    const bool same = std::string_view(out) == text;
    CHECK(same);
    if (!same) std::fprintf(stderr, "  %s\n", e.path().string().c_str());
  }
  CHECK(n >= 8);
}

// A whole session: the device's store as below, the desktop's bytes from
// session-desktop.txt, and the device's bytes must be session-device.txt.
// The desktop's Rust tests run the other half against the same two files.
void test_session_files() {
  idCount = 0;
  MemoryFiles f;
  // Memos' categories, as the firmware has them: Personal (1) and Work
  // (2), seeded; the memos' card form names them.
  Collection catStore("categories", &f);
  catStore.load();
  Categories cats(&catStore);
  const int app = cats.add("memos");
  cats.load();
  CHECK(cats.list(app).findName("Personal")->number == 1 && cats.list(app).findName("Work")->number == 2);
  Collection c("memos", &f, env());
  c.load();
  c.setCardForm(cats.form(app));
  Fields personal;
  personal.push_back({Text("category-number"), Text("1")});
  put(c, 0, "Alpha\none", personal);  // 00000001, seq 1
  put(c, 0, "Beta");        // 00000002, seq 2
  put(c, 0, "Gamma");       // 00000003, seq 3
  put(c, 0, "Phi");         // 00000004, seq 4
  SyncMarks marks(&f);
  CHECK(marks.set(0x0d0d0d0d, "memos", 4));
  put(c, 2, "Beta\nedited on the device");  // seq 5
  CHECK(c.remove(3));                         // seq 6
  Fields cat;
  cat.push_back({Text("category-number"), Text("2")});
  put(c, 0, "Delta", cat);  // 00000005, seq 7
  // Renamed on the device: no memo changes for it.
  bool stored = false;
  CHECK(cats.rename(app, 1, "Home", stored) && stored);
  MemorySyncLink link;
  link.input = readFile("sync-tests/formats/session-desktop.txt");
  CHECK(!link.input.empty());
  DeviceSyncOptions o = options();
  o.categories = &cats;
  o.categoryApp = app;
  o.firmware = "b58 0dde9f2";
  const DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && r.since == 4 && r.top == 7 && r.through == 10 && r.records == 2 && r.deletions == 1);
  CHECK(r.writes == 4 && r.applied == 3 && r.refused == 0 && r.categoryWrites == 1 && r.categoryApplied == 1);
  CHECK(r.desktopVersion == 2);
  // The desktop's new name, made, and its memo filed under it; the edited
  // memo still under Home (1).
  const Category* garden = cats.list(app).findName("Garden");
  CHECK(garden && garden->number == 3);
  CHECK(categoryOf(c.at(c.indexOf(0x0e0e0e0e)).fields) == 3);
  CHECK(categoryOf(c.at(c.indexOf(1)).fields) == 1);
  const std::string expected = readFile("sync-tests/formats/session-device.txt");
  CHECK(link.output == expected);
  if (link.output != expected) std::fprintf(stderr, "device sent:\n%s---\n", link.output.c_str());
  CHECK(marks.mark(0x0d0d0d0d, "memos") == 10);
  CHECK(c.indexOf(1) == 0 && c.at(0).body == std::string_view("Alpha\nedited on desktop") && c.at(0).rev == 2);
  CHECK(c.indexOf(4) < 0 && c.knows(4));
  CHECK(c.indexOf(0x0e0e0e0e) >= 0 && c.at(c.indexOf(0x0e0e0e0e)).title == std::string_view("Epsilon"));
}

// --- The session's edges ------------------------------------------------------------

// A desktop reply as text: the hello answer, no writes, and the ack.
std::string quietDesktop(uint32_t since, uint32_t through) {
  return "pxos-sync 2 desktop=0d0d0d0d since=" + std::to_string(since) + "\nwrites count=0\nend\nack through=" +
         std::to_string(through) + "\n";
}

void test_session_edges() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "a");
  put(c, 0, "b");
  SyncMarks marks(&f);
  // A first session: everything, from 0.
  MemorySyncLink link;
  link.input = quietDesktop(0, 2);
  DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(r.ok && r.since == 0 && r.records == 2 && r.through == 2 && marks.mark(0x0d0d0d0d, "memos") == 2);
  CHECK(c.heldAfter() == 2);
  // Right after: nothing to send.
  link = MemorySyncLink();
  link.input = quietDesktop(2, 2);
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(r.ok && r.records == 0 && r.deletions == 0);
  CHECK(link.output.find("changes since=2 top=2 count=0\ncategories count=0\nend\n") != std::string::npos);
  // A desktop that lost its state says since=0: everything again, though
  // the device's own mark is 2.
  link = MemorySyncLink();
  link.input = quietDesktop(0, 2);
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(r.ok && r.since == 0 && r.records == 2);
  // Cut after each step: the mark does not move.
  put(c, 1, "a2");  // seq 3
  for (int cut = 1; cut <= 4; ++cut) {
    link = MemorySyncLink();
    link.input = quietDesktop(2, 3);
    DeviceSyncOptions o = options();
    o.cutAfter = cut;
    r = runDeviceSync(c, 0x5eed0001, marks, link, o);
    CHECK(!r.ok && r.step == cut && std::string(r.reason) == "cut" && marks.mark(0x0d0d0d0d, "memos") == 2);
  }
  // The desktop closing early, or answering with an error.
  link = MemorySyncLink();
  link.input = "pxos-sync 2 desktop=0d0d0d0d since=2\n";
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(!r.ok && r.step == 3 && std::string(r.reason) == "closed");
  link = MemorySyncLink();
  link.input = "error reason=busy\n";
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(!r.ok && r.step == 1 && std::string(r.reason) == "error");
  // An ack for something else is not taken.
  link = MemorySyncLink();
  link.input = quietDesktop(2, 99);
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(!r.ok && r.step == 5 && marks.mark(0x0d0d0d0d, "memos") == 2);
  // A write whose hash does not match its text is refused as damaged; a
  // body over the app's limit as too large.
  const std::string bad = "id: 00000002\nv: 1\nrev: 1\nhash: 0000000000000001\n\nb2";
  const std::string big = "id: 00000002\nv: 1\nrev: 1\nhash: " + [] {
    char h[17];
    Fields none;
    std::snprintf(h, sizeof(h), "%016llx", static_cast<unsigned long long>(contentHash(none, std::string(5000, 'x'))));
    return std::string(h);
  }() + "\n\n" + std::string(5000, 'x');
  link = MemorySyncLink();
  link.input = "pxos-sync 2 desktop=0d0d0d0d since=2\nwrites count=2\nwrite bytes=" + std::to_string(bad.size()) +
               "\n" + bad + "\nwrite bytes=" + std::to_string(big.size()) + "\n" + big + "\nend\nack through=3\n";
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(r.ok && r.refused == 2 && r.applied == 0);
  CHECK(link.output.find("refused id=00000002 rev=1 reason=damaged\n") != std::string::npos);
  CHECK(link.output.find("refused id=00000002 rev=1 reason=too_large\n") != std::string::npos);
}

// Versions: a desktop of another sync version, said in its error or its
// reply, ends the session before anything changes; so does a desktop from
// before versions were checked, which closes on a hello it does not know.
void test_versions() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "a");
  SyncMarks marks(&f);
  for (const char* reply : {"error reason=version sync=3\n", "pxos-sync 1 desktop=0d0d0d0d since=0\n",
                            "pxos-sync 3 desktop=0d0d0d0d since=0\n", ""}) {
    MemorySyncLink link;
    link.input = reply;
    const DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, options());
    CHECK(!r.ok && r.step == 1);
    CHECK(link.output == "pxos-sync 2 hello store=5eed0001 app=memos firmware=-\n");
    if (*reply) {
      CHECK(std::string(r.reason) == "version" && (r.desktopVersion == 3 || r.desktopVersion == 1));
    } else {
      CHECK(std::string(r.reason) == "closed");
    }
  }
  CHECK(c.seq() == 1 && marks.mark(0x0d0d0d0d, "memos") == 0 && !f.files.count("sync.txt"));
}

}  // namespace

int main() {
  test_changed_after();
  test_apply_writes();
  test_hold_and_seq_mark();
  test_marks();
  test_record_format_files();
  test_session_files();
  test_session_edges();
  test_versions();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
