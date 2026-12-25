// Host tests for snapshots on the card, Import, Restore, and Eject and Use
// card (src/store/backups.h, snapshot.h, import.h, card_copy.h), over the
// model card (fake_card.h) and memory files: the snapshot files and their
// pruning, no snapshot when nothing changed, Import of edited, new,
// headerless, dot, oversized and other-device files, Restore with its
// removals and the snapshot before it, Eject with copies waiting, Use card,
// and a card pulled partway through a snapshot, an Import and a Restore. In
// every case the model card counts any change asked for outside the
// project's folder, and the tests check that it stays 0.
//
// Build and run: scripts/host_test.sh

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/storage/card.h"
#include "../../src/store/backups.h"
#include "../../src/store/card_copy.h"
#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/store/import.h"
#include "../../src/store/record.h"
#include "../../src/store/snapshot.h"
#include "../../src/ui/clock.h"
#include "../../src/ui/settings.h"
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
int loggedCount(const char* needle) {
  int n = 0;
  for (const std::string& l : lines) n += l.find(needle) != std::string::npos ? 1 : 0;
  return n;
}

uint32_t idCount = 0;
uint32_t nextId() { return ++idCount; }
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

// 2026-11-29 15:04:05.
const int64_t kTime = ui::toSeconds({2026, 11, 29, 15, 4, 5});
constexpr uint32_t kStoreId = 0x5eed0001;
constexpr const char* kMemos = "/pxos/memos";

std::string text(const std::vector<uint8_t>& b) { return std::string(b.begin(), b.end()); }
std::vector<uint8_t> bytes(const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); }

std::string firstLine(std::string_view body) { return std::string(body.substr(0, body.find('\n'))); }
AppRules memoRules() {
  AppRules r;
  r.label = "Memos";
  r.one = "memo";
  r.many = "memos";
  r.v = 1;
  r.maxBody = 4000;
  r.title = firstLine;
  return r;
}

ui::Settings settings = ui::Settings::defaults();
std::string settingsNow() { return ui::settingsText(settings); }

// The device's store on memory files, the card copy and the backups over a
// model card, run to the end as the simulator's main loop runs them. A
// second Rig on the same files and card is the next boot.
struct Rig {
  MemoryFiles& files;
  FakeCard& fake;
  storage::Card card;
  Collection memos;
  CardCopy copy;
  Backups backups;
  Rig(MemoryFiles& f, FakeCard& c, uint32_t storeId = kStoreId)
      : files(f), fake(c), card(c, collect), memos("memos", &f, env()), copy(card, collect), backups(copy, env()) {
    memos.load();
    copy.setStoreId(storeId);
  }
  void boot() {
    card.check();
    copy.add(&memos, "Memos");
    copy.booted();
    backups.add(&memos, memoRules());
    backups.setSettings(settingsNow);
    backups.booted();
    settle();
  }
  void settle() {
    for (int i = 0; i < 40; ++i) {
      copy.service();
      backups.service();
      while (copy.work()) {
      }
    }
  }
  uint32_t put(uint32_t id, const std::string& body, bool settleAfter = true) {
    bool stored;
    const int i = memos.put(id, 1, firstLine(body), {}, body, stored);
    if (settleAfter) settle();
    return memos.at(i).id;
  }
  std::string path(uint32_t id) const { return std::string(kMemos) + "/" + cardName(id); }
  std::string cardFile(const std::string& p) const {
    const auto it = fake.files.find(p);
    return it == fake.files.end() ? std::string() : text(it->second);
  }
  void cardWrite(const std::string& name, const std::string& t) {
    fake.files[std::string(kMemos) + "/" + name] = bytes(t);
  }
  // Every live record's file is on the card and right, and no deleted
  // record's file is.
  bool matches() const {
    for (int i = 0; i < memos.count(); ++i)
      if (cardFile(path(memos.at(i).id)) != std::string(cardText(memos.at(i)))) return false;
    for (const Record& t : memos.tombstones())
      if (fake.files.count(path(t.id))) return false;
    return true;
  }
  // The snapshot folders on the card, by name.
  std::vector<std::string> snapshotFolders() const {
    std::vector<std::string> out;
    const std::string prefix = std::string(kBackupsFolder) + "/";
    for (const std::string& f : fake.folders)
      if (f.compare(0, prefix.size(), prefix) == 0 && f.find('/', prefix.size()) == std::string::npos)
        out.push_back(f.substr(prefix.size()));
    std::sort(out.begin(), out.end());
    return out;
  }
  std::string snapshotFile(const std::string& folder, const char* name) const {
    return cardFile(std::string(kBackupsFolder) + "/" + folder + "/" + name);
  }
  // Runs an op to its end.
  void run() { settle(); }
};

// The rows a restart would read: "id rev body".
std::vector<std::string> rows(const Collection& c) {
  std::vector<std::string> out;
  for (int i = 0; i < c.count(); ++i)
    out.push_back(std::to_string(c.at(i).id) + " " + std::to_string(c.at(i).rev) + " " + std::string(c.at(i).body));
  return out;
}
std::vector<std::string> reload(MemoryFiles& f) {
  Collection c("memos", &f);
  c.load();
  return rows(c);
}

// --- Formats -------------------------------------------------------------------

void test_formats() {
  CHECK(snapshotFolderName(7, kTime) == "0007-2026-11-29");
  CHECK(snapshotFolderName(12345, kNoTime) == "12345");
  uint32_t n = 0;
  CHECK(parseSnapshotFolderName("0007-2026-11-29", n) && n == 7);
  CHECK(parseSnapshotFolderName("0012", n) && n == 12);
  CHECK(!parseSnapshotFolderName("007", n) && !parseSnapshotFolderName("0000", n) &&
        !parseSnapshotFolderName("0007-notes", n) && !parseSnapshotFolderName("old", n));

  uint32_t id = 0;
  const std::string st = storeIdText(kStoreId);
  CHECK(st == "pxos store\nid: 5eed0001\n");
  CHECK(parseStoreIdText(reinterpret_cast<const uint8_t*>(st.data()), st.size(), id) && id == kStoreId);
  CHECK(!parseStoreIdText(reinterpret_cast<const uint8_t*>("id: 5eed0001\n"), 13, id));
  // As builds before the rename to PxOS wrote it, on the card and in
  // internal flash: still read.
  const std::string oldSt = "x4-pro-organizer store\nid: 5eed0001\n";
  id = 0;
  CHECK(parseStoreIdText(reinterpret_cast<const uint8_t*>(oldSt.data()), oldSt.size(), id) && id == kStoreId);
  const std::string otherSt = "x4-pro-organizer storage\nid: 5eed0001\n";
  CHECK(!parseStoreIdText(reinterpret_cast<const uint8_t*>(otherSt.data()), otherSt.size(), id));
  CHECK(ourFileLine(reinterpret_cast<const uint8_t*>(oldSt.data()), oldSt.size()));
  CHECK(!ourFileLine(reinterpret_cast<const uint8_t*>("pxos-notes\n"), 11));

  // An app's file: records by length, a record whose length no longer
  // fits found again from the next separator.
  Record a, b;
  a.id = 0x11;
  a.rev = 2;
  a.body = "First\n--- 00000022, 5 bytes ---\nnot a separator";
  a.hash = contentHash(a.fields, a.body);
  b.id = 0x22;
  b.rev = 1;
  b.body = "Second";
  b.hash = contentHash(b.fields, b.body);
  List<Text> cards;
  cards.push_back(cardText(a));
  cards.push_back(cardText(b));
  Text file;
  snapshotAppText("memos", cards, kTime, file);
  CHECK(std::string_view(file).substr(0, 34) == "pxos snapshot: memos, 2 records\nta");
  List<CardRecord> recs;
  int damaged = -1;
  CHECK(parseSnapshotApp(reinterpret_cast<const uint8_t*>(file.data()), file.size(), recs, damaged));
  CHECK(damaged == 0 && recs.size() == 2 && recs[0].id == 0x11 && recs[0].body == a.body && recs[1].body == "Second");
  std::string edited(file);
  edited.replace(edited.find("Second"), 6, "Second, longer now");
  CHECK(parseSnapshotApp(reinterpret_cast<const uint8_t*>(edited.data()), edited.size(), recs, damaged));
  CHECK(damaged == 0 && recs.size() == 2 && recs[1].body == "Second, longer now");
  // Cut short: what is there reads, and the cut counts as damage.
  CHECK(parseSnapshotApp(reinterpret_cast<const uint8_t*>(file.data()), file.size() - 12, recs, damaged));
  CHECK(damaged == 1 && recs.size() == 2);
  // An older build's file: the same records under the old first line.
  std::string older(file);
  older.replace(0, 5, "x4-pro-organizer ");
  CHECK(parseSnapshotApp(reinterpret_cast<const uint8_t*>(older.data()), older.size(), recs, damaged));
  CHECK(damaged == 0 && recs.size() == 2 && recs[0].body == a.body && recs[1].body == "Second");

  Manifest m;
  m.number = 7;
  m.taken = kTime;
  m.store = kStoreId;
  m.state = 0x0123456789abcdefull;
  m.apps = {{"memos", 9}};
  m.settings = true;
  const std::string mt = manifestText(m);
  CHECK(mt ==
        "pxos snapshot 7\ntaken: 2026-11-29T15:04:05\nstore: 5eed0001\nstate: 0123456789abcdef\n"
        "memos: 9 records\nsettings: yes\nformat: 1\n");
  Manifest back;
  CHECK(parseManifest(reinterpret_cast<const uint8_t*>(mt.data()), mt.size(), back));
  CHECK(back.number == 7 && back.taken == kTime && back.store == kStoreId && back.state == m.state &&
        back.apps.size() == 1 && back.apps[0].records == 9 && back.settings);
  const std::string oldMt = "x4-pro-organizer " + mt.substr(5);
  Manifest oldBack;
  CHECK(parseManifest(reinterpret_cast<const uint8_t*>(oldMt.data()), oldMt.size(), oldBack));
  CHECK(oldBack.number == 7 && oldBack.store == kStoreId && oldBack.state == m.state && oldBack.settings);
  const std::string notOurs = "x4-pro-organizers snapshot 7\nstore: 5eed0001\n";
  CHECK(!parseManifest(reinterpret_cast<const uint8_t*>(notOurs.data()), notOurs.size(), oldBack));
}

void test_keep_rule() {
  // 29 November 2026 is a Sunday; the Monday after starts a week.
  CHECK(weekOf(kTime) + 1 == weekOf(kTime + 86400));
  CHECK(weekOf(kTime + 86400) == weekOf(kTime + 7 * 86400 - 1));
  // Twenty snapshots, one every two days from that Sunday: the 7 newest,
  // then the oldest of each of the 4 latest weeks before them.
  std::vector<SnapshotEntry> all;
  for (uint32_t n = 1; n <= 20; ++n) all.push_back({n, kTime + int64_t(n - 1) * 2 * 86400});
  const std::vector<bool> keep = keepSnapshots(all);
  std::vector<uint32_t> kept;
  for (size_t i = 0; i < all.size(); ++i)
    if (keep[i]) kept.push_back(all[i].number);
  CHECK((kept == std::vector<uint32_t>{2, 5, 9, 12, 14, 15, 16, 17, 18, 19, 20}));
  // No dates: the 7 newest only.
  std::vector<SnapshotEntry> undated;
  for (uint32_t n = 1; n <= 9; ++n) undated.push_back({n, kNoTime});
  const std::vector<bool> k2 = keepSnapshots(undated);
  CHECK(!k2[0] && !k2[1] && k2[2] && k2[8]);
}

void test_normalise() {
  std::string out;
  const uint8_t crlf[] = {0xEF, 0xBB, 0xBF, 'a', '\r', '\n', 'b', '\r', 'c'};
  CHECK(normaliseText(crlf, sizeof(crlf), out) && out == "a\nb\nc");
  const uint8_t latin[] = {'c', 'a', 'f', 0xE9, ' ', 0x93, 'q', 0x94};
  CHECK(normaliseText(latin, sizeof(latin), out) && out == "caf\xC3\xA9 \xE2\x80\x9Cq\xE2\x80\x9D");
  const uint8_t utf16[] = {0xFF, 0xFE, 'h', 0, 'i', 0, '\n', 0};
  CHECK(normaliseText(utf16, sizeof(utf16), out) && out == "hi\n");
  const uint8_t nul[] = {'a', 0, 'b'};
  CHECK(!normaliseText(nul, sizeof(nul), out));
  CHECK(trimEnd("a\n\n") == "a");
}

void test_settings_text() {
  ui::Settings s = ui::Settings::defaults();
  s.autoSleepMinutes = 10;
  ui::setTextOption(s, ui::TextOption::DefaultFont, 1);
  s.keyboardLayout = ui::KeyboardLayout::Alphabetical;
  s.showLowercase = true;
  s.floatSlots = 6;
  s.buttons[static_cast<int>(ui::Control::FloatSlot6)] = ui::ButtonAction::Up;
  const std::string t = ui::settingsText(s);
  CHECK(t.find("auto-sleep: 10 minutes\n") != std::string::npos);
  CHECK(t.find("left-button: Page up\n") != std::string::npos);
  CHECK(t.find("floating-bar-slots: 6\n") != std::string::npos);
  CHECK(t.find("floating-bar-slot-5: Refresh\n") != std::string::npos);
  CHECK(t.find("floating-bar-slot-6: Up\n") != std::string::npos);
  // The home button is set nowhere, so it has no line.
  CHECK(t.find("bottom-button") == std::string::npos && t.find("home-button") == std::string::npos);
  CHECK(t.find("default-font: Thin\nkeyboard-layout: Alphabetical\n") != std::string::npos);
  // The launcher labels' spacing is the launcher's own now (launcher-spacing,
  // among the apps' lines): not a setting.
  CHECK(t.find("spacing") == std::string::npos);
  CHECK(t.find("clock") == std::string::npos);
  ui::Settings back = ui::Settings::defaults();
  back.clockSeconds = 12345;
  CHECK(ui::applySettingsText(t.data(), t.size(), back));
  ui::Settings want = s;
  want.clockSeconds = 12345;  // the clock stays as it is
  CHECK(back == want);
  // A file from before the floating bar: its device bar's lines, the
  // bottom button's and the 5-way Nav's name nothing now and are skipped,
  // so the floating bar stays as it was; an action a control does not
  // offer is skipped too.
  const std::string bar = std::string(ui::kSettingsFirstLine) +
                          "\nbar-layout: 5-way Nav\nbar-slots: 4\nbar-slot-1: Time\nbottom-button: Menu\n"
                          "nav-slot-1: Esc\nleft-button: Time\nright-button: Light\nfloating-bar-slot-2: Nothing\n";
  ui::Settings kept = ui::Settings::defaults();
  CHECK(ui::applySettingsText(bar.data(), bar.size(), kept));
  ui::Settings wantKept = ui::Settings::defaults();
  wantKept.buttons[static_cast<int>(ui::Control::RightButton)] = ui::ButtonAction::Light;
  CHECK(kept == wantKept);
  CHECK(!ui::applySettingsText("memos\n", 6, kept));
  CHECK(!ui::applySettingsText("pxos store\n", 11, kept));
  CHECK(ui::settingsFirstLine("pxos settings") && ui::settingsFirstLine("x4-pro-organizer settings\r"));
  CHECK(t.rfind("pxos settings\n", 0) == 0);
  // A file from before the Text panel lost Size, Weight and Rendering
  // (2026-12-01): those lines are skipped. Its Spacing is read, for the App
  // to move into the launcher's Display Options, and not written again.
  // Such a file also has the first line from before the rename to PxOS.
  const std::string old = std::string(ui::kOldSettingsFirstLine) +
                          "\nlabel-size: 16 px\nlabel-weight: Bold\nlabel-spacing: Wide\nlabel-rendering: Hinted\n";
  ui::Settings fromOld = ui::Settings::defaults();
  CHECK(ui::applySettingsText(old.data(), old.size(), fromOld));
  CHECK(fromOld.labels.spacing == ui::LabelSpacing::Wide);
  ui::Settings onlySpacing = ui::Settings::defaults();
  onlySpacing.labels.spacing = ui::LabelSpacing::Wide;
  CHECK(fromOld == onlySpacing);
  CHECK(ui::settingsText(fromOld).find("label-spacing") == std::string::npos);
  CHECK(ui::settingsText(fromOld).find("label-size") == std::string::npos);
  // A file from before the system font (2026-12-01) has no system-font
  // line: Classic, the only font then. One from before the default font
  // (the same day) names it system-font: it loads as the default font.
  CHECK(fromOld.fontFamily == ui::FontFamily::Classic);
  ui::Settings thin = ui::Settings::defaults();
  thin.fontFamily = ui::FontFamily::Thin;
  CHECK(ui::applySettingsText(old.data(), old.size(), thin) && thin.fontFamily == ui::FontFamily::Thin);
  const std::string sys = std::string(ui::kSettingsFirstLine) + "\nsystem-font: Compact\n";
  ui::Settings fromSys = ui::Settings::defaults();
  CHECK(ui::applySettingsText(sys.data(), sys.size(), fromSys) && fromSys.fontFamily == ui::FontFamily::Compact);
  CHECK(ui::settingsText(fromSys).find("default-font: Compact\n") != std::string::npos);
  CHECK(ui::settingsText(fromSys).find("system-font") == std::string::npos);
  // An unknown font name is left as it was.
  const std::string odd = std::string(ui::kSettingsFirstLine) + "\nsystem-font: Gothic\n";
  CHECK(ui::applySettingsText(odd.data(), odd.size(), thin) && thin.fontFamily == ui::FontFamily::Thin);
  // Compact was named Medium, then Mini, until 2026-12-01: a file from then
  // reads as Compact, and is written back as Compact.
  for (const char* old : {"Medium", "Mini"}) {
    thin.fontFamily = ui::FontFamily::Thin;
    const std::string text = std::string(ui::kSettingsFirstLine) + "\nsystem-font: " + old + "\n";
    CHECK(ui::applySettingsText(text.data(), text.size(), thin) && thin.fontFamily == ui::FontFamily::Compact);
    CHECK(ui::settingsText(thin).find("default-font: Compact\n") != std::string::npos);
    CHECK(ui::settingsText(thin).find(old) == std::string::npos);
  }
  // Block, the fourth font: written and read as "default-font: Block", and
  // a file naming each earlier font still reads as it did.
  {
    ui::Settings b = ui::Settings::defaults();
    ui::setTextOption(b, ui::TextOption::DefaultFont, 3);
    CHECK(b.fontFamily == ui::FontFamily::Block);
    const std::string bt = ui::settingsText(b);
    CHECK(bt.find("default-font: Block\n") != std::string::npos);
    ui::Settings bb = ui::Settings::defaults();
    CHECK(ui::applySettingsText(bt.data(), bt.size(), bb) && bb.fontFamily == ui::FontFamily::Block && bb == b);
    for (const char* name : {"Classic", "Thin", "Compact"}) {
      const std::string text = std::string(ui::kSettingsFirstLine) + "\ndefault-font: " + name + "\n";
      ui::Settings f = ui::Settings::defaults();
      f.fontFamily = ui::FontFamily::Block;
      CHECK(ui::applySettingsText(text.data(), text.size(), f) &&
            std::strcmp(ui::fontFamilyName(f.fontFamily), name) == 0);
    }
  }
}

// --- Snapshots --------------------------------------------------------------------

void reset() {
  idCount = 0;
  clockNow = kTime;
  clockGood = true;
  settings = ui::Settings::defaults();
  lines.clear();
}

void test_snapshot_at_boot() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  {
    Rig r(files, fake);
    r.boot();
    // An empty store at its first boot: the card becomes this store's,
    // and its snapshot holds no memos.
    CHECK(logged("ui: card store id=5eed0001 card=adopted"));
    CHECK(r.cardFile(kStoreIdFile) == storeIdText(kStoreId));
    CHECK(logged("ui: snapshot reason=boot taken=1 number=1 folder=0001-2026-11-29 records=0 settings=1 "));
    r.put(0, "Grocery list\nMilk");
    r.put(0, "Book ideas");
    r.put(0, "Packing");
    // Three saves are not twenty: no snapshot yet.
    CHECK(loggedCount("ui: snapshot ") == 1);
  }
  // The next boot: changed since, so a snapshot of the three.
  lines.clear();
  clockNow += 3600;
  {
    Rig r(files, fake);
    r.boot();
    CHECK(logged("ui: card store id=5eed0001 card=ours"));
    CHECK(logged("ui: snapshot reason=boot taken=1 number=2 folder=0002-2026-11-29 records=3 settings=1 "));
    CHECK((r.snapshotFolders() == std::vector<std::string>{"0001-2026-11-29", "0002-2026-11-29"}));
    const std::string memos = r.snapshotFile("0002-2026-11-29", "memos.txt");
    CHECK(memos.rfind("pxos snapshot: memos, 3 records\ntaken: 2026-11-29T16:04:05\n\n--- 00000001, ", 0) ==
          0);
    // Each record exactly as its card file is.
    for (int i = 0; i < 3; ++i) CHECK(memos.find(std::string(cardText(r.memos.at(i)))) != std::string::npos);
    CHECK(memos.size() >= 12 && memos.compare(memos.size() - 12, 12, "--- end ---\n") == 0);
    CHECK(r.snapshotFile("0002-2026-11-29", "settings.txt") == ui::settingsText(settings));
    const std::string manifest = r.snapshotFile("0002-2026-11-29", "snapshot.txt");
    CHECK(manifest.find("memos: 3 records\nsettings: yes\n") != std::string::npos);
    CHECK(r.backups.newestState() == Backups::Newest::Known && r.backups.newest().number == 2);
    CHECK(r.matches());
  }
  // A boot with nothing changed takes none.
  lines.clear();
  {
    Rig r(files, fake);
    r.boot();
    CHECK(logged("ui: snapshot reason=boot taken=0 why=unchanged newest=2 "));
    CHECK(r.snapshotFolders().size() == 2);
    // A settings change is a change.
    settings.autoSleepMinutes = 10;
    for (int i = 0; i < kSnapshotEverySaves - 1; ++i) r.put(1, "Grocery list\nMilk " + std::to_string(i));
    CHECK(loggedCount("ui: snapshot ") == 1);
    r.put(1, "Grocery list\nMilk and eggs");
    CHECK(logged("ui: snapshot reason=saves taken=1 number=3 "));
    // Twenty saves that end where they began: nothing to take.
    lines.clear();
    for (int i = 0; i < kSnapshotEverySaves / 2; ++i) {
      r.put(2, "Book ideas, changed");
      r.put(2, "Book ideas");
    }
    r.put(1, "Grocery list\nMilk and eggs");
    CHECK(!logged("ui: snapshot reason=saves taken=1"));
  }
  // No good time: the folder has no date.
  lines.clear();
  clockGood = false;
  {
    Rig r(files, fake);
    r.boot();
    r.put(0, "No date");
  }
  {
    Rig r(files, fake);
    r.boot();
    CHECK(logged("ui: snapshot reason=boot taken=1 number=4 folder=0004 "));
    CHECK(r.snapshotFile("0004", "snapshot.txt").find("taken:") == std::string::npos);
  }
  CHECK(fake.outsideCalls == 0);
}

void test_pruning() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  // A snapshot every two days, as boots after a change would take them.
  for (int n = 2; n <= 20; ++n) {
    clockNow = kTime + int64_t(n - 1) * 2 * 86400;
    r.put(0, "Memo " + std::to_string(n));
    Rig next(files, fake);
    next.boot();
  }
  Rig last(files, fake);
  last.boot();
  std::vector<uint32_t> numbers;
  for (const std::string& f : last.snapshotFolders()) {
    uint32_t n;
    CHECK(parseSnapshotFolderName(f, n));
    numbers.push_back(n);
  }
  std::sort(numbers.begin(), numbers.end());
  // The weeks from Monday: 1 (29 Nov) is in the fifth latest, so it goes;
  // 2, 5, 9 and 12 are the oldest of theirs.
  CHECK((numbers == std::vector<uint32_t>{2, 5, 9, 12, 14, 15, 16, 17, 18, 19, 20}));
  // A person's file in a snapshot to be pruned keeps its folder; an
  // unfinished snapshot (no manifest) is cleared; another store's is left.
  const std::string keepMine = std::string(kBackupsFolder) + "/0002-2026-12-01";
  fake.files[keepMine + "/my-note.txt"] = bytes("mine");
  fake.folders.insert(std::string(kBackupsFolder) + "/0021-2026-12-30");
  fake.files[std::string(kBackupsFolder) + "/0021-2026-12-30/memos.txt"] =
      bytes("pxos snapshot: memos, 0 records\n\n--- end ---\n");
  fake.folders.insert(std::string(kBackupsFolder) + "/0030");
  Manifest other;
  other.number = 30;
  other.store = 0x0dd0dd0d;
  fake.files[std::string(kBackupsFolder) + "/0030/snapshot.txt"] = bytes(manifestText(other));
  // More snapshots, so 0002 falls out of the rule.
  for (int n = 21; n <= 24; ++n) {
    clockNow += 9 * 86400;
    last.put(0, "Later " + std::to_string(n));
    Rig next(files, fake);
    next.boot();
  }
  CHECK(fake.files.count(keepMine + "/my-note.txt") == 1);
  CHECK(fake.files.count(keepMine + "/snapshot.txt") == 0 && fake.files.count(keepMine + "/memos.txt") == 0);
  CHECK(fake.folders.count(std::string(kBackupsFolder) + "/0021-2026-12-30") == 0);
  CHECK(fake.files.count(std::string(kBackupsFolder) + "/0030/snapshot.txt") == 1);
  CHECK(fake.outsideCalls == 0);
}

// --- Import -------------------------------------------------------------------------

void test_import() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  const uint32_t a = r.put(0, "Grocery list\nMilk");
  r.put(0, "Book ideas");
  r.put(0, "Packing");
  const uint32_t d = r.put(0, "Deleted here");
  CHECK(r.memos.remove(d));
  r.settle();
  CHECK(r.matches());
  // On a computer: a's file edited, b's left, a deleted memo's file put
  // back and edited, a copy of b's under another name with another id,
  // and new files of every kind.
  r.copy.pause();
  r.fake.putBack();
  std::string ea = r.cardFile(r.path(a));
  ea.replace(ea.find("Milk"), 4, "Milk\r\nBread");
  r.cardWrite(cardName(a), ea + "\n");
  Record dead;
  dead.id = d;
  dead.rev = 1;
  dead.body = "Deleted here";
  dead.hash = contentHash(dead.fields, dead.body);
  r.cardWrite(cardName(d), std::string(cardText(dead)) + ", but wanted back");
  Record copied;
  copied.id = 0x0c0ffee0;
  copied.rev = 3;
  copied.body = "From another folder";
  copied.hash = contentHash(copied.fields, copied.body);
  r.cardWrite("old memo.txt", std::string(cardText(copied)));
  r.cardWrite("shopping.txt", "\xEF\xBB\xBFShopping\r\nApples\r\n");
  r.cardWrite("Caf\xC3\xA9.TXT", "Caf\xE9 au lait");
  r.cardWrite("._shopping.txt", std::string("\0\x05\x16\x07", 4));
  r.cardWrite(".DS_Store", std::string("\0\0\0\1Bud1", 8));
  r.cardWrite("photo.jpg", "\xFF\xD8\xFF");
  r.cardWrite("huge.txt", std::string(kImportReadMax + 1, 'x'));
  r.cardWrite("long.txt", std::string(4001, 'y'));
  r.cardWrite("binary.txt", std::string("ab\0cd", 5));
  r.cardWrite("empty.txt", "\n\n");
  r.cardWrite("cut.txt", "id: 0badc0de\nrev: 1\n");
  r.fake.folders.insert(std::string(kMemos) + "/old");
  // Back in the device, and a boot: the catch-up leaves the person's edits.
  lines.clear();
  Rig next(files, fake);
  next.boot();
  CHECK(next.cardFile(next.path(a)) == ea + "\n");
  CHECK(next.cardFile(next.path(d)).find("but wanted back") != std::string::npos);
  CHECK(logged("edited=2 "));

  lines.clear();
  next.backups.scanImport();
  CHECK(next.backups.op() == Backups::Op::Scanning);
  next.run();
  CHECK(next.backups.op() == Backups::Op::Scanned);
  CHECK(next.backups.importChanged() == 1 && next.backups.importAdded() == 4);
  const ImportPlan& p = next.backups.plans()[0];
  CHECK(p.skippedBy(Skip::NotTxt) == 2);  // photo.jpg, and the folder "old"
  CHECK(p.skippedBy(Skip::TooLarge) == 2 && p.skippedBy(Skip::NotText) == 1 && p.skippedBy(Skip::Empty) == 1 &&
        p.skippedBy(Skip::DamagedHeader) == 1);
  CHECK(logged("ui: import skipped app=memos reason=too_large"));
  CHECK(!logged("DS_Store") && !logged("._shopping"));
  // Nothing has changed yet.
  CHECK(next.memos.count() == 3);

  const size_t snapshotsBefore = next.snapshotFolders().size();
  lines.clear();
  next.backups.runImport();
  next.run();
  CHECK(next.backups.op() == Backups::Op::Done && next.backups.outcome().ok);
  const Backups::Outcome& o = next.backups.outcome();
  CHECK(o.changed == 1 && o.added == 4 && o.skipped.size() == 7);
  // The boot's snapshot holds the memos as they were: none is taken.
  CHECK(o.snapshot == next.backups.newest().number && !o.snapshotTaken);
  CHECK(next.snapshotFolders().size() == snapshotsBefore);
  CHECK(logged("ui: snapshot reason=import taken=0 why=unchanged "));
  // a: a new revision, line endings normalised, the line break the editor
  // added at the end dropped.
  const int ia = next.memos.indexOf(a);
  CHECK(ia >= 0 && next.memos.at(ia).body == "Grocery list\nMilk\nBread" && next.memos.at(ia).rev == 2);
  // d: back, with its id.
  const int id = next.memos.indexOf(d);
  CHECK(id >= 0 && next.memos.at(id).body == "Deleted here, but wanted back");
  // The copy keeps its id; the new files get new ones.
  CHECK(next.memos.indexOf(0x0c0ffee0) >= 0);
  CHECK(next.memos.count() == 7);
  bool sawShopping = false, sawCafe = false;
  for (int i = 0; i < next.memos.count(); ++i) {
    const Record& rec = next.memos.at(i);
    if (rec.body == "Shopping\nApples") {
      sawShopping = true;
      // Our header written back, under the record's name.
      CHECK(next.cardFile(next.path(rec.id)) == std::string(cardText(rec)));
    }
    if (rec.body == "Caf\xC3\xA9 au lait") sawCafe = true;
  }
  CHECK(sawShopping && sawCafe);
  CHECK(o.adopted == 3);
  CHECK(next.fake.files.count(std::string(kMemos) + "/shopping.txt") == 0);
  CHECK(next.fake.files.count(std::string(kMemos) + "/old memo.txt") == 0);
  // What it skipped, and the dot files, are where they were.
  for (const char* f : {"._shopping.txt", ".DS_Store", "photo.jpg", "huge.txt", "long.txt", "binary.txt", "empty.txt",
                        "cut.txt"})
    CHECK(next.fake.files.count(std::string(kMemos) + "/" + f) == 1);
  next.backups.dismiss();
  next.settle();
  CHECK(next.matches() && next.memos.pendingCount() == 0);
  // The store is whole after a restart.
  CHECK(reload(files) == rows(next.memos));
  // Importing again finds nothing.
  next.backups.scanImport();
  next.run();
  CHECK(next.backups.importChanged() + next.backups.importAdded() == 0);
  next.backups.dismiss();
  CHECK(fake.outsideCalls == 0);
}

void test_other_device() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  // A card another store set up, with its own memo.
  fake.folders.insert(storage::kCardFolder);
  fake.folders.insert(kMemos);
  fake.files[kStoreIdFile] = bytes(storeIdText(0x0dd0dd0d));
  fake.files[std::string(kMemos) + "/theirs.txt"] = bytes("Their memo");
  Rig r(files, fake);
  r.boot();
  CHECK(logged("ui: card store id=5eed0001 card=other_device"));
  CHECK(r.copy.otherDevice());
  r.put(0, "Mine");
  // Nothing of this store goes on it, and nothing comes from it.
  CHECK(fake.files.size() == 2 && r.snapshotFolders().empty());
  CHECK(r.memos.pendingCount() == 1);
  r.backups.scanImport();
  r.run();
  CHECK(r.backups.op() == Backups::Op::Done && !r.backups.outcome().ok &&
        std::strcmp(r.backups.outcome().failed, "other_device") == 0);
  r.backups.dismiss();
  r.backups.listSnapshots();
  r.run();
  CHECK(std::strcmp(r.backups.outcome().failed, "other_device") == 0);
  CHECK(r.memos.count() == 1 && fake.files.size() == 2);
  CHECK(fake.outsideCalls == 0);
}

// --- Restore ------------------------------------------------------------------------

void test_restore() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  uint32_t a, b, c;
  {
    Rig r(files, fake);
    r.boot();
    a = r.put(0, "Alpha");
    b = r.put(0, "Bravo");
    c = r.put(0, "Charlie");
  }
  settings.showLowercase = true;
  clockNow += 86400;
  Rig r(files, fake);
  r.boot();  // snapshot 2: Alpha, Bravo, Charlie, lowercase on
  CHECK(r.backups.newest().number == 2);
  settings.showLowercase = false;
  r.put(a, "Alpha, edited");
  CHECK(r.memos.remove(b));
  const uint32_t d = r.put(0, "Delta, made since");
  r.settle();

  r.backups.listSnapshots();
  r.run();
  CHECK(r.backups.op() == Backups::Op::Listed);
  CHECK(r.backups.snapshots().size() == 2 && r.backups.snapshots()[0].number == 2 &&
        r.backups.snapshots()[0].records("memos") == 3 && r.backups.snapshots()[1].number == 1);
  lines.clear();
  r.backups.restore(2, false);
  r.run();
  const Backups::Outcome& o = r.backups.outcome();
  CHECK(r.backups.op() == Backups::Op::Done && o.ok);
  // A snapshot of the store as it was, first: it holds Delta.
  CHECK(o.snapshot == 3 && o.snapshotTaken && logged("ui: snapshot reason=restore taken=1 number=3 "));
  CHECK(r.snapshotFile("0003-2026-11-30", "memos.txt").find("Delta, made since") != std::string::npos);
  CHECK(o.changed == 1 && o.added == 1 && o.removed == 1 && o.unchanged == 1);
  CHECK(r.memos.count() == 3);
  CHECK(r.memos.at(r.memos.indexOf(a)).body == "Alpha" && r.memos.at(r.memos.indexOf(a)).rev == 3);
  // Bravo is back with its id and in its place, one revision past its deletion.
  CHECK(r.memos.indexOf(b) == 1 && r.memos.at(1).rev == 3);
  CHECK(r.memos.indexOf(c) == 2 && r.memos.at(2).rev == 1);
  CHECK(r.memos.indexOf(d) < 0);
  // Settings only when asked.
  CHECK(o.settingsAsked == false && o.settingsText.empty());
  r.backups.dismiss();
  r.settle();
  CHECK(r.matches() && r.memos.pendingCount() == 0);
  CHECK(reload(files) == rows(r.memos));
  // With the settings: the snapshot's file comes back for the App to apply.
  r.backups.listSnapshots();
  r.run();
  r.backups.restore(2, true);
  r.run();
  CHECK(r.backups.outcome().ok && r.backups.outcome().settingsFound);
  CHECK(r.backups.outcome().snapshot == 4 && r.backups.outcome().snapshotTaken);
  ui::Settings back = ui::Settings::defaults();
  const std::string& st = r.backups.outcome().settingsText;
  CHECK(ui::applySettingsText(st.data(), st.size(), back) && back.showLowercase);
  r.backups.dismiss();
  // A snapshot that is not there.
  r.backups.restore(99, false);
  r.run();
  CHECK(std::strcmp(r.backups.outcome().failed, "not_found") == 0 && r.memos.count() == 3);
  r.backups.dismiss();
  CHECK(fake.outsideCalls == 0);
}

// A restore from a backup a Mac sent (sync's step 7): the files in memory,
// every one checked before anything changes.
void test_restore_from_mac() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  const uint32_t a = r.put(0, "Alpha");
  const uint32_t b = r.put(0, "Bravo");
  settings.showLowercase = true;
  // The backup, as the device made it then (snapshotFiles, snapshot.txt
  // last): Alpha and Bravo, lowercase on.
  const SnapshotFiles made = r.backups.snapshotFiles(kStoreId, kTime, true);
  std::vector<std::pair<std::string, Text>> backup;
  for (const auto& f : made.files) backup.push_back({f.first, f.second});
  settings.showLowercase = false;
  r.put(a, "Alpha, edited");
  CHECK(r.memos.remove(b));
  const uint32_t c = r.put(0, "Charlie, made since");
  const std::vector<std::string> before = rows(r.memos);
  auto with = [&](const std::string& name, const std::string& t) {
    auto out = backup;
    for (auto& f : out)
      if (f.first == name) f.second = Text(t);
    return out;
  };
  auto fileOf = [&](const std::string& name) {
    for (const auto& f : backup)
      if (f.first == name) return std::string(f.second);
    return std::string();
  };

  // Refused whole, nothing changed: a manifest of a newer format, a state
  // that is not the one offered, a record changed under its hash, a file
  // missing, a count that does not match.
  std::string manifest = fileOf(kManifestName);
  const std::string newer = manifest.substr(0, manifest.find("format: ")) + "format: 2\n";
  std::string memosFile = fileOf("memos.txt");
  std::string bent = memosFile;
  bent.replace(bent.find("Bravo"), 5, "Brava");
  std::string fewer = manifest;
  fewer.replace(fewer.find("memos: 2 records"), 16, "memos: 3 records");
  auto missing = backup;
  missing.erase(missing.begin());
  struct Case {
    std::vector<std::pair<std::string, Text>> files;
    uint64_t state;
    const char* failed;
  } cases[] = {
      {with(kManifestName, newer), made.state, "newer"},
      {backup, made.state ^ 1, "state"},
      {with("memos.txt", bent), made.state, "read"},
      {missing, made.state, "read"},
      {with(kManifestName, fewer), made.state, "read"},
  };
  for (const Case& k : cases) {
    const Backups::Outcome o = r.backups.restoreFrom(k.files, k.state, true);
    CHECK(!o.ok && std::strcmp(o.failed, k.failed) == 0);
    CHECK(rows(r.memos) == before);
  }
  // Whole: the records come back as Restore snapshot puts them back, in
  // one write, and the settings text for the App when asked.
  const Backups::Outcome o = r.backups.restoreFrom(backup, made.state, true);
  CHECK(o.ok && o.changed == 1 && o.added == 1 && o.removed == 1);
  CHECK(r.memos.at(r.memos.indexOf(a)).body == "Alpha" && r.memos.indexOf(b) >= 0 && r.memos.indexOf(c) < 0);
  CHECK(o.settingsText == fileOf(kSettingsName));
  ui::Settings back = ui::Settings::defaults();
  CHECK(ui::applySettingsText(o.settingsText.data(), o.settingsText.size(), back) && back.showLowercase);
  CHECK(reload(files) == rows(r.memos));
  // Without the settings.
  CHECK(r.backups.restoreFrom(backup, made.state, false).settingsText.empty());
  // A backup from before the format line (an older one) reads as format 1.
  const std::string old = manifest.substr(0, manifest.find("format: "));
  CHECK(r.backups.restoreFrom(with(kManifestName, old), made.state, false).ok);
  // A card snapshot of a newer format is refused by Restore snapshot too.
  r.settle();
  const std::string folder = r.backups.newest().folder;
  const std::string mp = std::string(kBackupsFolder) + "/" + folder + "/" + kManifestName;
  std::string m = text(fake.files[mp]);
  fake.files[mp] = bytes(m.substr(0, m.find("format: ")) + "format: 9\n");
  r.backups.listSnapshots();
  r.run();
  r.backups.restore(r.backups.newest().number, false);
  r.run();
  CHECK(std::strcmp(r.backups.outcome().failed, "newer") == 0);
  r.backups.dismiss();
}

// --- Eject and Use card ---------------------------------------------------------------

void test_eject_and_use_card() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  // Sixty memos while the card is ejected... first, with it in.
  for (int i = 0; i < 60; ++i) {
    bool stored;
    r.memos.put(0, 1, "m", {}, "memo " + std::to_string(i), stored);
  }
  // The copy starts: one batch of 24 goes.
  r.copy.service();
  CHECK(r.copy.work());
  r.copy.service();  // its results in
  CHECK(r.memos.pendingCount() == 60 - static_cast<int>(kCopyBatch));
  // Eject now, with the round's other batches still to send.
  lines.clear();
  r.copy.eject();
  CHECK(r.copy.ejected() && !fake.mounted && !fake.started);
  CHECK(logged("ui: sd off was_mounted=1"));
  CHECK(logged("ui: card eject waiting=36 flushed=1"));
  // The marks of the 24 copied are on flash.
  {
    Collection again("memos", &files, env());
    CHECK(again.load().pending == 36);
  }
  // Nothing touches the card while ejected: not a save, not a sleep and
  // wake, not a snapshot.
  const int begins = fake.begins;
  r.put(0, "Typed while ejected");
  r.copy.pause();
  r.copy.resume();
  r.copy.woke();
  r.settle();
  CHECK(fake.begins == begins && r.copy.ejected() && !r.copy.checking());
  // A task sent before the eject waits for Use card.
  r.backups.scanImport();
  CHECK(r.backups.op() == Backups::Op::Done && std::strcmp(r.backups.outcome().failed, "not_ready") == 0);
  r.backups.dismiss();
  // Use card: checked, and a full catch-up writes what waited.
  lines.clear();
  r.copy.useCard();
  CHECK(r.copy.checking());
  r.settle();
  CHECK(!r.copy.ejected() && r.copy.mounted() && !r.copy.checking());
  CHECK(logged("ui: card use") && logged("ui: card catchup app=memos records=61 "));
  CHECK(r.matches() && r.memos.pendingCount() == 0);
  // Eject, then Test card: the card is in use again.
  r.copy.eject();
  r.card.test();
  r.copy.tested();
  r.settle();
  CHECK(!r.copy.ejected() && r.copy.mounted());
  CHECK(fake.outsideCalls == 0);
}

// A snapshot task in the queue when the copy pauses waits, and runs whole
// after resume.
void test_task_waits_for_resume() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  r.put(0, "One");
  r.backups.listSnapshots();
  r.copy.pause();
  r.settle();
  // Asleep, whether the card is in is not known, and not until it has been
  // looked at after the wake.
  CHECK(r.backups.op() == Backups::Op::Listing && r.copy.checking() && !r.copy.mounted());
  r.copy.resume();
  r.copy.woke();
  CHECK(r.copy.checking());
  r.settle();
  CHECK(r.backups.op() == Backups::Op::Listed && r.backups.snapshots().size() == 1);
  CHECK(!r.copy.checking() && r.copy.mounted());
  CHECK(fake.outsideCalls == 0);
}

// --- A card pulled partway --------------------------------------------------------

void test_card_pulled() {
  // Mid-snapshot.
  {
    reset();
    MemoryFiles files;
    FakeCard fake;
    {
      Rig r(files, fake);
      r.boot();
      r.put(0, "One");
      r.put(0, "Two");
    }
    const std::vector<std::string> before = reload(files);
    lines.clear();
    fake.pullAtWrite = fake.writeOps + 2;  // the snapshot's second file
    {
      Rig r(files, fake);
      r.boot();
      CHECK(logged("ui: snapshot reason=boot taken=0 failed=no_card"));
      CHECK(reload(files) == before);
      // An unfinished folder is left on the card.
      CHECK(r.snapshotFolders().size() == 2);
    }
    fake.pullAtWrite = 0;
    fake.putBack();
    lines.clear();
    Rig r(files, fake);
    r.boot();
    CHECK(r.matches());
    CHECK(logged("ui: snapshot reason=boot taken=1 number=3 "));
    CHECK((r.snapshotFolders() == std::vector<std::string>{"0001-2026-11-29", "0003-2026-11-29"}));
    CHECK(fake.outsideCalls == 0);
  }
  // Mid-import: the store has the records; the next boot's catch-up writes
  // their files.
  {
    reset();
    MemoryFiles files;
    FakeCard fake;
    Rig r(files, fake);
    r.boot();
    r.put(0, "One");
    r.cardWrite("new.txt", "Brand new");
    r.backups.scanImport();
    r.run();
    CHECK(r.backups.importAdded() == 1);
    // Out during the snapshot first: nothing is changed.
    fake.pullAtWrite = fake.writeOps + 1;
    r.backups.runImport();
    r.run();
    CHECK(!r.backups.outcome().ok && std::strcmp(r.backups.outcome().failed, "snapshot") == 0);
    CHECK(r.memos.count() == 1);
    r.backups.dismiss();
    fake.pullAtWrite = 0;
    fake.putBack();
    r.card.test();
    r.copy.tested();
    r.settle();
    // Test card found the card again, and its snapshot holds the store
    // as it is: the import takes none, and its first write is the
    // write-back. Out then: the store has the memo.
    CHECK(logged("ui: snapshot reason=card taken=1 "));
    r.backups.scanImport();
    r.run();
    lines.clear();
    fake.pullAtWrite = fake.writeOps + 1;
    r.backups.runImport();
    r.run();
    CHECK(logged("ui: snapshot reason=import taken=0 why=unchanged "));
    CHECK(r.backups.outcome().ok && r.backups.outcome().added == 1 && r.backups.outcome().adopted == 0);
    CHECK(r.memos.count() == 2);
    r.backups.dismiss();
    const std::vector<std::string> stored = reload(files);
    CHECK(stored == rows(r.memos));
    fake.pullAtWrite = 0;
    fake.putBack();
    Rig next(files, fake);
    next.boot();
    CHECK(next.matches() && next.memos.pendingCount() == 0);
    CHECK(fake.outsideCalls == 0);
  }
  // Mid-restore: out while reading the snapshot or taking the one before,
  // nothing is changed; out after, the next boot's catch-up repairs it.
  {
    reset();
    MemoryFiles files;
    FakeCard fake;
    {
      Rig r(files, fake);
      r.boot();
      r.put(0, "One");
    }
    Rig r(files, fake);
    r.boot();  // snapshot 2 holds One
    r.put(1, "One, edited");
    r.put(0, "Two");
    const std::vector<std::string> before = reload(files);
    r.backups.listSnapshots();
    r.run();
    fake.pullAtWrite = fake.writeOps + 1;  // the snapshot before
    r.backups.restore(2, false);
    r.run();
    CHECK(!r.backups.outcome().ok && reload(files) == before);
    r.backups.dismiss();
    fake.pullAtWrite = 0;
    fake.putBack();
    r.card.test();
    r.copy.tested();
    r.settle();
    r.backups.listSnapshots();
    r.run();
    r.backups.restore(2, false);
    // Out right after it is applied, before the card copy writes.
    r.copy.service();
    r.backups.service();
    while (r.copy.work()) {
    }
    r.copy.service();  // read: the snapshot before it is sent
    while (r.copy.work()) {
    }
    r.copy.service();  // taken: applied
    CHECK(r.backups.op() == Backups::Op::Done && r.backups.outcome().ok);
    fake.pullOut();
    r.settle();
    CHECK(r.memos.count() == 1 && r.memos.pendingCount() > 0);
    CHECK(reload(files) == rows(r.memos));
    r.backups.dismiss();
    fake.putBack();
    Rig next(files, fake);
    next.boot();
    CHECK(next.matches() && next.memos.pendingCount() == 0);
    CHECK(fake.outsideCalls == 0);
  }
}

// The card copy leaves a person's edit alone, even of an older revision,
// and even after a save, for Import to find.
void test_copy_keeps_edits() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  const uint32_t a = r.put(0, "Alpha");
  r.copy.pause();
  r.fake.putBack();
  std::string edited = r.cardFile(r.path(a)) + " on the computer";
  r.cardWrite(cardName(a), edited);
  bool stored;
  r.memos.put(a, 1, "Alpha", {}, "Alpha on the device", stored);  // while the card was out
  r.copy.resume();
  r.card.check();
  r.copy.tested();
  r.settle();
  CHECK(r.cardFile(r.path(a)) == edited && r.memos.pendingCount() == 1);
  r.put(a, "Alpha on the device, again");
  CHECK(r.cardFile(r.path(a)) == edited);
  CHECK(logged("edited=1"));
  // Import brings it in; the device's version is in the snapshot first.
  r.backups.scanImport();
  r.run();
  CHECK(r.backups.importChanged() == 1);
  r.backups.runImport();
  r.run();
  r.backups.dismiss();
  r.settle();
  CHECK(r.memos.at(0).body == "Alpha on the computer" && r.matches() && r.memos.pendingCount() == 0);
  CHECK(fake.outsideCalls == 0);
}

}  // namespace

int main() {
  test_formats();
  test_keep_rule();
  test_normalise();
  test_settings_text();
  test_snapshot_at_boot();
  test_pruning();
  test_import();
  test_other_device();
  test_restore();
  test_restore_from_mac();
  test_eject_and_use_card();
  test_task_waits_for_resume();
  test_card_pulled();
  test_copy_keeps_edits();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
