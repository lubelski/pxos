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
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string>
#include <vector>

#include "../../src/store/backups.h"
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

bool endsWith(const std::string& s, const std::string& end) {
  return s.size() >= end.size() && s.compare(s.size() - end.size(), end.size(), end) == 0;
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

// What a backup is made from in these tests: the collections, a settings
// text and a categories text, as Backups gives them on the device.
struct BackupSource {
  std::vector<const Collection*> apps;
  std::string settings, categories;
  uint32_t store = 0;
  int made = 0;  // how many times its files were made
  const Categories* cats = nullptr;  // when set, the categories text is read from it as it is now
};
uint64_t backupState(void* p) {
  auto* s = static_cast<BackupSource*>(p);
  if (s->cats) s->categories = s->cats->text();
  return snapshotStateOf(s->apps, &s->settings, &s->categories);
}
SnapshotFiles backupFiles(void* p) {
  auto* s = static_cast<BackupSource*>(p);
  ++s->made;
  if (s->cats) s->categories = s->cats->text();
  return snapshotFilesOf(s->apps, &s->settings, &s->categories, s->store, kTime, true);
}

std::string hex16(uint64_t v) {
  char h[17];
  std::snprintf(h, sizeof(h), "%016llx", static_cast<unsigned long long>(v));
  return h;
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
  // Step 6: the desktop holds no backup of this store, so the device sends
  // one (memos, settings and categories, as a snapshot's files), and the
  // desktop checks it and says it kept it.
  BackupSource src{{&c}, "pxos settings\nauto-sleep: 2 minutes\n", "", 0x5eed0001};
  src.cats = &cats;
  o.backupState = backupState;
  o.backupFiles = backupFiles;
  o.backupContext = &src;
  // Step 8: the Mac sends one of its own calendars, which the device does
  // not hold yet.
  OutsideStore outside(&f);
  o.outside = &outside;
  const DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(std::string(r.outside) == "applied" && outside.calendars().size() == 1 && outside.eventCount() == 2);
  CHECK(outside.calendars()[0].name == "Work" && r.desktopOutside == outside.state());
  CHECK(std::string(r.backup) == "saved" && r.backupFiles == 4 && r.desktopBackup == 0);
  CHECK(r.ok && r.since == 4 && r.top == 7 && r.through == 10 && r.records == 2 && r.deletions == 1);
  CHECK(r.writes == 4 && r.applied == 3 && r.refused == 0 && r.categoryWrites == 1 && r.categoryApplied == 1);
  CHECK(r.desktopVersion == 6);
  // The desktop's new name, made, and its memo filed under it; the edited
  // memo still under Home (1).
  const Category* garden = cats.list(app).findName("Garden");
  CHECK(garden && garden->number == 3);
  CHECK(categoryOf(c.at(c.indexOf(0x0e0e0e0e)).fields) == 3);
  CHECK(categoryOf(c.at(c.indexOf(1)).fields) == 1);
  const std::string expected = readFile("sync-tests/formats/session-device.txt");
  CHECK(link.output == expected);
  if (link.output != expected) {
    std::fprintf(stderr, "device sent:\n%s---\n", link.output.c_str());
    if (std::getenv("PXOS_WRITE_FORMATS")) {
      std::ofstream("sync-tests/formats/session-device.txt", std::ios::binary) << link.output;
    }
  }
  CHECK(marks.mark(0x0d0d0d0d, "memos") == 10);
  CHECK(c.indexOf(1) == 0 && c.at(0).body == std::string_view("Alpha\nedited on desktop") && c.at(0).rev == 2);
  CHECK(c.indexOf(4) < 0 && c.knows(4));
  CHECK(c.indexOf(0x0e0e0e0e) >= 0 && c.at(c.indexOf(0x0e0e0e0e)).title == std::string_view("Epsilon"));
}

// --- The backup (step 6) ----------------------------------------------------------

// A quiet session whose desktop holds a backup of state `backup`, then
// says `after` once the device's backup is in.
std::string quietDesktopWithBackup(uint64_t backup, const std::string& after) {
  return "pxos-sync 6 desktop=0d0d0d0d since=0 backup=" + hex16(backup) + " restore=0000000000000000 outside=0000000000000000\nwrites count=0\nend\nack through=1\n" +
         after;
}

void test_backup() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "a");  // seq 1
  BackupSource src{{&c}, "pxos settings\n", "pxos categories\n", 0x5eed0001};
  DeviceSyncOptions o = options();
  o.backupState = backupState;
  o.backupFiles = backupFiles;
  o.backupContext = &src;
  const uint64_t now = backupState(&src);

  // The desktop holds this state already: one line, nothing made, and no
  // answer waited for.
  SyncMarks marks(&f);
  MemorySyncLink link;
  link.input = quietDesktopWithBackup(now, "");
  DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.backup) == "unchanged" && src.made == 0 && r.desktopBackup == now);
  CHECK(link.output.size() > 0 &&
        endsWith(link.output, "backup unchanged state=" + hex16(now) + "\n" + "outside unchanged state=0000000000000000\n"));

  // Another state: every file, snapshot.txt last, then the desktop's word.
  link = MemorySyncLink();
  link.input = quietDesktopWithBackup(1, "backup saved state=" + hex16(now) + "\n");
  r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.backup) == "saved" && src.made == 1 && r.backupFiles == 4 && r.backupState == now);
  const size_t at = link.output.find("backup state=" + hex16(now) + " files=4\n");
  CHECK(at != std::string::npos);
  const std::string sent = link.output.substr(at);
  CHECK(sent.find("file name=memos.txt bytes=") != std::string::npos);
  CHECK(sent.find("file name=settings.txt bytes=14\npxos settings\n\n") != std::string::npos);
  CHECK(sent.find("file name=categories.txt bytes=") != std::string::npos);
  const size_t manifest = sent.find("file name=snapshot.txt bytes=");
  CHECK(manifest != std::string::npos && sent.find("pxos snapshot 0\n", manifest) != std::string::npos);
  CHECK(sent.find("state: " + hex16(now) + "\n") != std::string::npos);
  CHECK(endsWith(sent, "end\n" "outside unchanged state=0000000000000000\n"));
  uint32_t bytes = 0;
  for (const char* name : {"memos.txt", "settings.txt", "categories.txt", "snapshot.txt"}) {
    const size_t p = sent.find(std::string("file name=") + name + " bytes=");
    bytes += static_cast<uint32_t>(std::stoul(sent.substr(sent.find("bytes=", p) + 6)));
  }
  CHECK(r.backupBytes == bytes);

  // The desktop refuses it, closes, or says something else: the memos are
  // settled all the same.
  for (const auto& [after, want] : std::vector<std::pair<std::string, std::string>>{
           {"error reason=backup\n", "refused"},
           {"", "closed"},
           {"backup saved state=0000000000000001\n", "bad_reply"}}) {
    link = MemorySyncLink();
    link.input = quietDesktopWithBackup(1, after);
    r = runDeviceSync(c, 0x5eed0001, marks, link, o);
    CHECK(r.ok && r.backup == want);
  }

  // Cut after step 6: the first line and the first file, then nothing.
  link = MemorySyncLink();
  link.input = quietDesktopWithBackup(1, "");
  DeviceSyncOptions cut = o;
  cut.cutAfter = 6;
  r = runDeviceSync(c, 0x5eed0001, marks, link, cut);
  CHECK(r.ok && std::string(r.backup) == "cut" && r.backupFiles == 1);
  CHECK(link.output.find("file name=settings.txt") == std::string::npos);
  CHECK(link.output.find("\nend\n", link.output.find("backup state=")) == std::string::npos);

  // No backup to give: "backup none".
  link = MemorySyncLink();
  link.input = quietDesktopWithBackup(0, "");
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(r.ok && std::string(r.backup) == "none" && link.output.find("backup none\noutside unchanged state=0000000000000000\n") != std::string::npos);

  // A hello answer without backup= is not a version-4 desktop's.
  link = MemorySyncLink();
  link.input = "pxos-sync 6 desktop=0d0d0d0d since=0 backup=0000000000000000\n";
  r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(!r.ok && r.step == 1 && std::string(r.reason) == "bad_reply");

  // A change of the settings alone, or of the categories, is a new state.
  BackupSource other = src;
  other.settings = "pxos settings\nauto-sleep: 5 minutes\n";
  CHECK(backupState(&other) != now);
  other = src;
  other.categories = "pxos categories\nmemos 1 Home\n";
  CHECK(backupState(&other) != now);
}


// --- The restore (step 7) -------------------------------------------------------------

struct FakeApply {
  int calls = 0;
  std::vector<std::pair<std::string, std::string>> files;
  uint64_t state = 0;
  const char* fail = nullptr;  // refuse with this
};
bool fakeApply(void* p, const std::vector<std::pair<std::string, Text>>& files, uint64_t state,
               SyncRestoreCounts& counts) {
  auto* f = static_cast<FakeApply*>(p);
  ++f->calls;
  f->state = state;
  f->files.clear();
  for (const auto& x : files) f->files.push_back({x.first, std::string(x.second)});
  if (f->fail) {
    counts.failed = f->fail;
    return false;
  }
  counts.changed = 1;
  counts.added = 2;
  counts.removed = 3;
  counts.unchanged = 4;
  counts.settings = true;
  return true;
}

void test_restore() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "a");
  BackupSource src{{&c}, "pxos settings\n", "pxos categories\n", 0x5eed0001};
  const uint64_t now = backupState(&src);
  const uint64_t offered = 0x00000000000abcdeull;
  FakeApply fake;
  DeviceSyncOptions o = options();
  o.backupState = backupState;
  o.backupFiles = backupFiles;
  o.backupContext = &src;
  o.restoreApply = fakeApply;
  o.restoreContext = &fake;
  // The Mac holds the device as it is (backup unchanged) and offers a
  // backup to restore.
  auto desktop = [&](uint64_t backup, uint64_t restore, const std::string& after) {
    return "pxos-sync 6 desktop=0d0d0d0d since=0 backup=" + hex16(backup) + " restore=" + hex16(restore) +
           " outside=0000000000000000\nwrites count=0\nend\nack through=1\n" + after;
  };
  const std::string offer = "restore offer state=" + hex16(offered) +
                            " store=5eed0002 received=1796495400 settings=yes memos=2 tasks=1 card-records=12 taken=2026-12-05T10:29:51\n";

  // Not confirmed here: the device asks what it is, and changes nothing.
  SyncMarks marks(&f);
  MemorySyncLink link;
  link.input = desktop(now, offered, offer);
  DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.restore) == "offered" && fake.calls == 0);
  CHECK(endsWith(link.output, "restore describe\n" "outside unchanged state=0000000000000000\n"));
  CHECK(r.offer.state == offered && r.offer.store == 0x5eed0002 && r.offer.received == 1796495400 && r.offer.settings);
  CHECK(r.offer.memos == 2 && r.offer.tasks == 1 && r.offer.events == -1 && r.offer.cardRecords == 12 && r.offer.taken == "2026-12-05T10:29:51");

  // Confirmed: the device asks for it, reads every file, then applies.
  const std::string files = "restore state=" + hex16(offered) +
                            " files=2\nfile name=memos.txt bytes=5\nhello\nfile name=snapshot.txt bytes=3\nabc\nend\n";
  DeviceSyncOptions want = o;
  want.restoreWant = offered;
  link = MemorySyncLink();
  link.input = desktop(now, offered, files);
  r = runDeviceSync(c, 0x5eed0001, marks, link, want);
  CHECK(r.ok && std::string(r.restore) == "applied" && fake.calls == 1 && fake.state == offered);
  CHECK(fake.files.size() == 2 && fake.files[0].first == "memos.txt" && fake.files[0].second == "hello" &&
        fake.files[1].second == "abc" && r.restoreBytes == 8);
  CHECK(link.output.find("restore want state=" + hex16(offered) + "\n") != std::string::npos);
  CHECK(endsWith(link.output, "restore applied changed=1 added=2 removed=3 unchanged=4 settings=yes\n" "outside unchanged state=0000000000000000\n"));

  // Refused here (the battery low): said so, nothing applied.
  fake.fail = "battery";
  link = MemorySyncLink();
  link.input = desktop(now, offered, files);
  r = runDeviceSync(c, 0x5eed0001, marks, link, want);
  CHECK(r.ok && std::string(r.restore) == "refused" && std::string(r.restored.failed) == "battery");
  CHECK(endsWith(link.output, "restore refused reason=battery\n" "outside unchanged state=0000000000000000\n"));
  fake.fail = nullptr;

  // Cut off mid-file, or the Mac stopping after the files (a desktop cut
  // after 7): nothing applied.
  const int before = fake.calls;
  link = MemorySyncLink();
  link.input = desktop(now, offered, files.substr(0, files.size() / 2));
  r = runDeviceSync(c, 0x5eed0001, marks, link, want);
  CHECK(r.ok && std::string(r.restore) == "closed" && fake.calls == before);
  DeviceSyncOptions cut = want;
  cut.cutAfter = 7;
  link = MemorySyncLink();
  link.input = desktop(now, offered, files);
  r = runDeviceSync(c, 0x5eed0001, marks, link, cut);
  CHECK(r.ok && std::string(r.restore) == "cut" && fake.calls == before);

  // Wanted, but the Mac does not hold the device as it is (it refused the
  // backup): not asked for, only described.
  link = MemorySyncLink();
  link.input = desktop(1, offered, "error reason=backup\n" + offer);
  r = runDeviceSync(c, 0x5eed0001, marks, link, want);
  CHECK(r.ok && std::string(r.backup) == "refused" && std::string(r.restore) == "no_backup" && fake.calls == before);
  CHECK(endsWith(link.output, "restore describe\n" "outside unchanged state=0000000000000000\n"));

  // The Mac offers another, none, or has lost it.
  DeviceSyncOptions other = o;
  other.restoreWant = 0x1234;
  link = MemorySyncLink();
  link.input = desktop(now, offered, offer);
  r = runDeviceSync(c, 0x5eed0001, marks, link, other);
  CHECK(std::string(r.restore) == "offered" && fake.calls == before);
  link = MemorySyncLink();
  link.input = desktop(now, 0, "");
  r = runDeviceSync(c, 0x5eed0001, marks, link, want);
  CHECK(r.ok && std::string(r.restore) == "withdrawn");
  link = MemorySyncLink();
  link.input = desktop(now, offered, "error reason=restore_gone\n");
  r = runDeviceSync(c, 0x5eed0001, marks, link, want);
  CHECK(r.ok && std::string(r.restore) == "gone" && fake.calls == before);
}

// --- The session's edges ------------------------------------------------------------

// A desktop reply as text: the hello answer, no writes, and the ack.
std::string quietDesktop(uint32_t since, uint32_t through) {
  return "pxos-sync 6 desktop=0d0d0d0d since=" + std::to_string(since) +
         " backup=0000000000000000 restore=0000000000000000 outside=0000000000000000\nwrites count=0\nend\nack through=" +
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
  link.input = "pxos-sync 6 desktop=0d0d0d0d since=2 backup=0000000000000000 restore=0000000000000000 outside=0000000000000000\n";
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
  link.input = "pxos-sync 6 desktop=0d0d0d0d since=2 backup=0000000000000000 restore=0000000000000000 outside=0000000000000000\nwrites count=2\nwrite bytes=" + std::to_string(bad.size()) +
               "\n" + bad + "\nwrite bytes=" + std::to_string(big.size()) + "\n" + big + "\nend\nack through=3\n";
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(r.ok && r.refused == 2 && r.applied == 0);
  CHECK(link.output.find("refused id=00000002 rev=1 reason=damaged\n") != std::string::npos);
  CHECK(link.output.find("refused id=00000002 rev=1 reason=too_large\n") != std::string::npos);
}

// --- Outside calendars (step 8) ------------------------------------------------------------

// An event's card text as the Mac sends it (outside.rs): placeholder data.
Text outsideEvent(uint32_t id, const std::string& start, const std::string& end, const std::string& title,
                  const std::string& location = "") {
  Fields fields;
  fields.push_back({Text("start"), Text(start)});
  fields.push_back({Text("end"), Text(end)});
  if (!location.empty()) fields.push_back({Text("location"), Text(location)});
  char head[80];
  std::snprintf(head, sizeof(head), "id: %08lx\nv: 1\nrev: 1\nhash: %016llx\n", static_cast<unsigned long>(id),
                static_cast<unsigned long long>(contentHash(fields, title)));
  Text t(head);
  for (const Field& f : fields) {
    t += f.key;
    t += ": ";
    t += f.value;
    t += "\n";
  }
  t += "\n";
  t += title;
  return t;
}

OutsideCalendar outsideCalendar(uint32_t id, const std::string& name, std::vector<Text> events) {
  OutsideCalendar c;
  c.id = id;
  c.name = name;
  c.events = std::move(events);
  c.state = outsideCalendarState(c);
  return c;
}

// The Mac's step 8 answer: each calendar whole, or "same" for those listed.
std::string outsideAnswer(const std::vector<OutsideCalendar>& cals, const std::vector<uint32_t>& same = {},
                          uint64_t total = 1) {
  if (total == 1) total = outsideState(cals);
  std::string out = "outside state=" + hex16(total) + " count=" + std::to_string(cals.size()) + "\n";
  for (const OutsideCalendar& c : cals) {
    char id[9];
    formatId(c.id, id);
    if (std::find(same.begin(), same.end(), c.id) != same.end()) {
      out += std::string("calendar same id=") + id + "\n";
      continue;
    }
    out += std::string("calendar id=") + id + " state=" + hex16(c.state) + " events=" + std::to_string(c.events.size()) +
           " name=" + c.name + "\n";
    for (const Text& e : c.events) {
      out += "event bytes=" + std::to_string(e.size()) + "\n";
      out.append(e.data(), e.size());
      out += "\n";
    }
  }
  return out + "end\n";
}

std::string desktopWithOutside(uint64_t outside, const std::string& after) {
  return "pxos-sync 6 desktop=0d0d0d0d since=0 backup=0000000000000000 restore=0000000000000000 outside=" +
         hex16(outside) + "\nwrites count=0\nend\nack through=1\n" + after;
}

void test_outside() {
  idCount = 0;
  MemoryFiles f;
  Collection c("memos", &f, env());
  c.load();
  put(c, 0, "a");
  SyncMarks marks(&f);
  OutsideStore outside(&f);
  CHECK(outside.load().ok && outside.state() == 0 && outsideState({}) == 0);
  DeviceSyncOptions o = options();
  o.outside = &outside;
  const OutsideCalendar work = outsideCalendar(0x1a2b3c4d, "Work",
                                               {outsideEvent(0x11, "2026-12-08 09:30", "2026-12-08 09:45", "Standup", "Room 4"),
                                                outsideEvent(0x12, "2026-12-10", "2026-12-11", "Offsite")});
  const OutsideCalendar home =
      outsideCalendar(0x2b3c4d5e, "Home and family", {outsideEvent(0x21, "2026-12-09 19:00", "2026-12-09 21:00", "Dinner")});
  const std::vector<OutsideCalendar> both = {work, home};

  // None held: the device says so, takes both and keeps them in flash.
  MemorySyncLink link;
  link.input = desktopWithOutside(outsideState(both), outsideAnswer(both));
  DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.outside) == "applied" && r.outsideCalendars == 2 && r.outsideEvents == 3 && r.outsideSent == 2);
  CHECK(link.output.find("outside have state=0000000000000000 count=0\nend\n") != std::string::npos);
  CHECK(link.output.substr(link.output.size() - 37) == "outside applied calendars=2 events=3\n");
  CHECK(outside.state() == outsideState(both) && outside.eventCount() == 3 && outside.calendars()[1].name == "Home and family");
  CHECK(f.files.count(kOutsideFile));
  {
    OutsideStore again(&f);
    const OutsideStore::LoadReport lr = again.load();
    CHECK(lr.ok && lr.calendars == 2 && lr.events == 3 && again.state() == outside.state());
  }

  // The same again: one line, nothing read.
  link = MemorySyncLink();
  link.input = desktopWithOutside(outsideState(both), "");
  r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.outside) == "unchanged");
  CHECK(link.output.substr(link.output.size() - 41) == "outside unchanged state=" + hex16(outsideState(both)) + "\n");

  // Home changed, Work held as it is: Work goes as one line.
  const OutsideCalendar home2 =
      outsideCalendar(0x2b3c4d5e, "Home and family", {outsideEvent(0x22, "2026-12-12", "2026-12-12", "Market")});
  const std::vector<OutsideCalendar> next = {work, home2};
  link = MemorySyncLink();
  link.input = desktopWithOutside(outsideState(next), outsideAnswer(next, {work.id}));
  const uint32_t gen = outside.generation();
  r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.outside) == "applied" && r.outsideSent == 1 && r.outsideEvents == 3);
  CHECK(outside.state() == outsideState(next) && outside.generation() != gen);

  // A title changed without its hash, or a whole that does not hash to
  // what the Mac named: refused, and what is held stays.
  OutsideCalendar damaged = home;
  damaged.events[0] = outsideEvent(0x21, "2026-12-09 19:00", "2026-12-09 21:00", "Dinner");
  damaged.events[0].replace(damaged.events[0].size() - 6, 6, "Dinnex");
  damaged.state = outsideCalendarState(damaged);
  for (const std::string& answer : {outsideAnswer({work, damaged}, {work.id}), outsideAnswer(both, {}, 0x1234)}) {
    link = MemorySyncLink();
    link.input = desktopWithOutside(0x77, answer);
    r = runDeviceSync(c, 0x5eed0001, marks, link, o);
    CHECK(r.ok && std::string(r.outside) == "refused" && outside.state() == outsideState(next));
  }
  CHECK(std::string(r.outsideWhy) == "state");
  // "same" for a calendar the device does not hold.
  link = MemorySyncLink();
  link.input = desktopWithOutside(0x77, "outside state=0000000000000077 count=1\ncalendar same id=0badcafe\nend\n");
  r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.outside) == "refused" && std::string(r.outsideWhy) == "state");
  CHECK(outside.state() == outsideState(next));

  // Cut after reading: nothing kept.
  link = MemorySyncLink();
  link.input = desktopWithOutside(outsideState(both), outsideAnswer(both));
  o.cutAfter = 8;
  r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  o.cutAfter = 0;
  CHECK(std::string(r.outside) == "cut" && outside.state() == outsideState(next));

  // The Mac has none now: they go, and so does the file.
  link = MemorySyncLink();
  link.input = desktopWithOutside(0, outsideAnswer({}));
  r = runDeviceSync(c, 0x5eed0001, marks, link, o);
  CHECK(r.ok && std::string(r.outside) == "applied" && outside.calendars().empty() && outside.state() == 0);
  CHECK(!f.files.count(kOutsideFile));

  // Without a store for them, the device holds none and takes none.
  link = MemorySyncLink();
  link.input = desktopWithOutside(outsideState(both), outsideAnswer(both));
  r = runDeviceSync(c, 0x5eed0001, marks, link, options());
  CHECK(r.ok && std::string(r.outside) == "refused" && std::string(r.outsideWhy) == "unavailable");

  // A file that does not read is left as it is and not shown.
  f.files[kOutsideFile] = {'x', '\n'};
  OutsideStore broken(&f);
  CHECK(!broken.load().ok && broken.calendars().empty() && f.files.count(kOutsideFile));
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
  for (const char* reply : {"error reason=version sync=7\n", "pxos-sync 4 desktop=0d0d0d0d since=0\n",
                            "pxos-sync 7 desktop=0d0d0d0d since=0\n", ""}) {
    MemorySyncLink link;
    link.input = reply;
    const DeviceSyncReport r = runDeviceSync(c, 0x5eed0001, marks, link, options());
    CHECK(!r.ok && r.step == 1);
    CHECK(link.output == "pxos-sync 6 hello store=5eed0001 app=memos firmware=-\n");
    if (*reply) {
      CHECK(std::string(r.reason) == "version" && (r.desktopVersion == 7 || r.desktopVersion == 4));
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
  test_backup();
  test_restore();
  test_outside();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
