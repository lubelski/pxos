// Host tests for record categories in the store (src/store/categories.h):
// the model (names, numbers, the limit, seeding once, rename, delete,
// Restore's replace), the card form (a number in flash, a name on the
// card) both ways, the card copy rewriting a renamed category's files with
// no new revision, categories.txt on the card and in snapshots, Import with
// known, unknown and over-limit names, Restore with categories, and a store
// from before categories. Over memory files and the model card; in every
// case the model card counts any change asked for outside the project's
// folder, and the tests check that it stays 0.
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
#include "../../src/store/categories.h"
#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/store/import.h"
#include "../../src/store/record.h"
#include "../../src/store/snapshot.h"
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
int64_t clockNow = 0;
bool readClock(int64_t& s) {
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
// The categories' own collection draws no ids from the shared counter.
Env catEnv() {
  Env e = env();
  e.random = nullptr;
  return e;
}

const int64_t kTime = ui::toSeconds({2026, 12, 1, 9, 0, 0});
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
  r.title = firstLine;
  return r;
}

void reset() {
  idCount = 0;
  clockNow = kTime;
  lines.clear();
}

Fields withCategory(uint32_t n) {
  Fields f;
  setCategory(f, n);
  return f;
}

// The launcher's categories, as src/ui/app.cpp registered them before
// Fonts: seeded with Main, System and Utilities, and each app's category
// under "app-". kAppSeedsWithFonts is a later build's, with an app more.
const std::vector<std::pair<std::string, std::string>> kAppSeeds = {
    {"calc", "Utilities"}, {"clock", "Utilities"}, {"memos", "Main"},
    {"prefs", "System"},   {"tasks", "Main"},      {"timer", "Utilities"}};
const std::vector<std::pair<std::string, std::string>> kAppSeedsWithFonts = {
    {"calc", "Utilities"}, {"clock", "Utilities"}, {"fonts", "Utilities"}, {"memos", "Main"},
    {"prefs", "System"},   {"tasks", "Main"},      {"timer", "Utilities"}};
int addLauncher(Categories& c) { return c.add("launcher", {"Main", "System", "Utilities"}, "app-", kAppSeeds); }
int addLauncherWithFonts(Categories& c) {
  return c.add("launcher", {"Main", "System", "Utilities"}, "app-", kAppSeedsWithFonts);
}

// An app a later build adds, on a device whose launcher was seeded before
// it: filed once, at the first load that finds it with no field, in the
// category its seed names when the list holds one by that name, else
// Unfiled; kept either way, so a later move sticks. Restore of a text from
// before it files it the same way.
void test_launcher_new_member() {
  reset();
  for (const char* rename : {"", "Tools"}) {
    MemoryFiles files;
    {
      // The device as the build before Fonts left it, Utilities renamed or
      // not.
      Collection c("categories", &files, catEnv());
      Categories cats(&c, collect);
      const int l = addLauncher(cats);
      cats.load();
      bool stored;
      if (*rename) CHECK(cats.rename(l, cats.list(l).findName("Utilities")->number, rename, stored) && stored);
    }
    const bool renamed = *rename != 0;
    lines.clear();
    Collection c("categories", &files, catEnv());
    Categories cats(&c, collect);
    const int l = addLauncherWithFonts(cats);
    const std::vector<uint8_t> before = files.files["categories.db"];
    CHECK(cats.load().seeded == 0);
    const uint32_t utilities = cats.list(l).findName(renamed ? "Tools" : "Utilities")->number;
    CHECK(cats.memberOf(l, "fonts") == (renamed ? kUnfiled : utilities));
    CHECK(logged(renamed ? "ui: category member new app=launcher member=fonts number=0"
                         : "ui: category member new app=launcher member=fonts number=3"));
    // The others are as they were, and the field is kept.
    CHECK(cats.memberOf(l, "calc") == utilities && cats.memberOf(l, "memos") == cats.list(l).findName("Main")->number);
    CHECK(files.files["categories.db"] != before);
    CHECK(cats.text().find(renamed ? "app-fonts: Unfiled\n" : "app-fonts: Utilities\n") != std::string::npos);
    // Filed once: the next load files nothing, and a move sticks.
    bool stored = false;
    if (!renamed) CHECK(cats.setMembers(l, {{"fonts", kUnfiled}}, stored) && stored);
    lines.clear();
    {
      Collection c2("categories", &files, catEnv());
      Categories again(&c2, collect);
      addLauncherWithFonts(again);
      again.load();
      CHECK(!logged("ui: category member new"));
      CHECK(again.memberOf(l, "fonts") == kUnfiled);
    }
    // Restore of a text from before Fonts (no app-fonts line) files it
    // by its seed's name, as a load does.
    int changed = 0;
    CHECK(cats.applyText("pxos categories\nlauncher: Main\nlauncher: System\nlauncher: Utilities\n"
                         "app-calc: Utilities\napp-clock: Utilities\napp-memos: Main\napp-prefs: System\n"
                         "app-tasks: Main\napp-timer: Utilities\n",
                         changed));
    CHECK(cats.memberOf(l, "fonts") == cats.list(l).findName("Utilities")->number);
  }
}

// The device's store with Memos and its categories, the card copy and the
// backups over a model card, as the firmware's setup() wires them. A
// second Rig on the same files and card is the next boot.
struct Rig {
  MemoryFiles& files;
  FakeCard& fake;
  storage::Card card;
  Collection memos;
  Collection cats;
  Categories categories;
  CardCopy copy;
  Backups backups;
  Categories::LoadReport loaded;
  // `launcher`: the launcher's categories too, as the organizer registers
  // them (src/ui/app.cpp).
  Rig(MemoryFiles& f, FakeCard& c, bool launcher = false)
      : files(f), fake(c), card(c, collect), memos("memos", &f, env()), cats("categories", &f, catEnv()),
        categories(&cats, collect), copy(card, collect), backups(copy, env()) {
    categories.add("memos");
    categories.add("tasks");
    if (launcher) addLauncher(categories);
    loaded = categories.load();
    memos.setCardForm(categories.form(0));
    memos.load();
    copy.setStoreId(kStoreId);
  }
  void boot() {
    card.check();
    copy.add(&memos, "Memos");
    copy.booted();
    backups.add(&memos, memoRules());
    backups.setCategories(&categories);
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
  uint32_t put(uint32_t id, const std::string& body, uint32_t category, bool settleAfter = true) {
    bool stored;
    const int i = memos.put(id, 1, firstLine(body), withCategory(category), body, stored);
    if (settleAfter) settle();
    return memos.at(i).id;
  }
  uint32_t number(const char* name) const {
    const Category* c = categories.list(0).findName(name);
    return c ? c->number : 0;
  }
  std::string path(uint32_t id) const { return std::string(kMemos) + "/" + cardName(id); }
  std::string cardFile(const std::string& p) const {
    const auto it = fake.files.find(p);
    return it == fake.files.end() ? std::string() : text(it->second);
  }
  void cardWrite(const std::string& name, const std::string& t) { fake.files[std::string(kMemos) + "/" + name] = bytes(t); }
  bool matches() const {
    for (int i = 0; i < memos.count(); ++i)
      if (cardFile(path(memos.at(i).id)) != std::string(memos.cardTextOf(memos.at(i)))) return false;
    return true;
  }
  std::string newestSnapshotFile(const char* name) const {
    std::string best;
    const std::string prefix = std::string(kBackupsFolder) + "/";
    for (const std::string& f : fake.folders)
      if (f.compare(0, prefix.size(), prefix) == 0 && f.find('/', prefix.size()) == std::string::npos && f > best)
        best = f;
    return cardFile(best + "/" + name);
  }
};

// --- The model ---------------------------------------------------------------------

void test_names() {
  CHECK(trimName("  Work  ") == "Work");
  CHECK(sameName("work", "WORK") && !sameName("Work", "Works"));
  CHECK(validCategoryName("Work") && validCategoryName("Fifteen chars!!"));
  CHECK(!validCategoryName("") && !validCategoryName(" Work") && !validCategoryName("Sixteen chars!!!"));
  CHECK(!validCategoryName("All") && !validCategoryName("unfiled") && !validCategoryName("a\tb"));
  // Characters, not bytes: 15 accented letters are a name.
  std::string accents;
  for (int i = 0; i < 15; ++i) accents += "\xC3\xA9";
  CHECK(nameLength(accents) == 15 && validCategoryName(accents));
  // The field in flash: absent for Unfiled, changed in place.
  Fields f;
  Field other;
  other.key = Text("priority");
  other.value = Text("2");
  f.push_back(other);
  CHECK(categoryOf(f) == kUnfiled);
  setCategory(f, 7);
  CHECK(categoryOf(f) == 7 && f.size() == 2 && std::string_view(f[1].key) == kCategoryNumberKey);
  setCategory(f, 3);
  CHECK(categoryOf(f) == 3 && f.size() == 2);
  setCategory(f, kUnfiled);
  CHECK(categoryOf(f) == kUnfiled && f.size() == 1);
}

void test_list() {
  CategoryList l;
  CHECK(l.add("Work") == 1 && l.add("personal") == 2 && l.add("  Errands ") == 3);
  // A to Z, ignoring case.
  CHECK(l.at(0).name == "Errands" && l.at(1).name == "personal" && l.at(2).name == "Work");
  CHECK(l.add("WORK") == 0 && l.add("Unfiled") == 0 && l.add("") == 0 && l.add("   ") == 0);
  CHECK(l.nameOf(1) == "Work" && l.nameOf(0) == "Unfiled" && l.nameOf(99) == "Unfiled");
  // A change of case alone is a rename; onto another's name is not.
  CHECK(l.rename(2, "Personal") && l.nameOf(2) == "Personal");
  CHECK(!l.rename(2, "work") && !l.rename(9, "Nine"));
  CHECK(l.remove(3) && !l.holds(3) && l.count() == 2);
  // A number is never given again.
  CHECK(l.add("Errands") == 4);
  // The limit: 15 of a person's own.
  for (int i = l.count(); i < kMaxCategories; ++i) CHECK(l.add("C" + std::to_string(i)) != 0);
  CHECK(l.full() && l.count() == kMaxCategories && l.add("One more") == 0);
  // The stored body reads back as it was.
  CategoryList back;
  CHECK(back.parse(l.body(), l.next()) && back.body() == l.body() && back.next() == l.next());
  // Restore's replace: numbers kept by name, new ones after, the rest gone.
  CategoryList r;
  r.add("Work");
  r.add("Home");
  r.replaceNames({"work", "Garden", "Garden", "Unfiled", "Sixteen chars!!!"});
  CHECK(r.count() == 2 && r.findName("Work")->number == 1 && r.findName("Work")->name == "work");
  CHECK(r.findName("Garden")->number == 3 && !r.findName("Home"));
}

void test_seeded_once() {
  reset();
  MemoryFiles files;
  {
    Collection c("categories", &files, catEnv());
    Categories cats(&c, collect);
    cats.add("memos");
    cats.add("tasks");
    const Categories::LoadReport r = cats.load();
    CHECK(r.usable && r.seeded == 2 && r.loaded == 0);
    CHECK(cats.list(0).count() == 2 && cats.list(0).at(0).name == "Personal" && cats.list(0).at(1).name == "Work");
    CHECK(cats.list(1).count() == 2);
    CHECK(logged("ui: categories load app=memos count=2 next=3 seeded=1 usable=1"));
    // A seed deleted, and another renamed.
    bool stored = false;
    CHECK(cats.remove(0, cats.list(0).findName("Personal")->number, stored) && stored);
    CHECK(cats.rename(1, cats.list(1).findName("Work")->number, "Job", stored) && stored);
  }
  // Not seeded again.
  lines.clear();
  Collection c("categories", &files, catEnv());
  Categories cats(&c, collect);
  cats.add("memos");
  cats.add("tasks");
  const Categories::LoadReport r = cats.load();
  CHECK(r.seeded == 0 && r.loaded == 2);
  CHECK(cats.list(0).count() == 1 && cats.list(0).at(0).name == "Work");
  CHECK(cats.list(1).findName("Job") && !cats.list(1).findName("Work"));
  // Every seed deleted still is not seeded again.
  bool stored;
  cats.remove(0, cats.list(0).at(0).number, stored);
  Collection c2("categories", &files, catEnv());
  Categories again(&c2, collect);
  again.add("memos");
  again.add("tasks");
  CHECK(again.load().seeded == 0 && again.list(0).count() == 0);
  // The text on the card.
  CHECK(again.text() == "pxos categories\ntasks: Job\ntasks: Personal\n");
  // A file there that cannot be read is left as it is: nothing seeded, no
  // edit saved.
  MemoryFiles bad;
  bad.files["categories.db"] = bytes("not a store file");
  Collection cb("categories", &bad, catEnv());
  Categories unreadable(&cb, collect);
  unreadable.add("memos");
  CHECK(!unreadable.load().usable && unreadable.list(0).count() == 0);
  CHECK(unreadable.add(0, "Work", stored) != 0 && !stored);
  CHECK(text(bad.files["categories.db"]) == "not a store file");
}

// The launcher's categories: seeded once with their members, each app's
// category kept on the launcher's record, Unfiled for an app with none, a
// member following Delete and Merge, the text and Restore's reading of it,
// and a store from before the launcher had categories.
void test_launcher_members() {
  reset();
  MemoryFiles files;
  {
    // A store as today's build left it: Memos' and Tasks' lists only.
    Collection c("categories", &files, catEnv());
    Categories cats(&c, collect);
    cats.add("memos");
    cats.add("tasks");
    cats.load();
    bool stored;
    cats.add(0, "Garden", stored);
  }
  const std::vector<uint8_t> before = files.files["categories.db"];
  lines.clear();
  Collection c("categories", &files, catEnv());
  Categories cats(&c, collect);
  cats.add("memos");
  cats.add("tasks");
  const int l = addLauncher(cats);
  const Categories::LoadReport r = cats.load();
  // Only the launcher is seeded; Memos keeps Garden.
  CHECK(r.seeded == 1 && r.loaded == 2 && cats.list(0).findName("Garden"));
  CHECK(logged("ui: categories load app=launcher count=3 next=4 seeded=1 usable=1"));
  CHECK(files.files["categories.db"] != before);
  CHECK(cats.hasMembers(l) && !cats.hasMembers(0));
  const CategoryList& list = cats.list(l);
  const uint32_t main = list.findName("Main")->number, system = list.findName("System")->number,
                 utilities = list.findName("Utilities")->number;
  CHECK(cats.memberOf(l, "calc") == utilities && cats.memberOf(l, "clock") == utilities &&
        cats.memberOf(l, "memos") == main && cats.memberOf(l, "prefs") == system &&
        cats.memberOf(l, "tasks") == main && cats.memberOf(l, "timer") == utilities);
  // An app a later build adds, with nothing stored: Unfiled.
  CHECK(cats.memberOf(l, "sketch") == kUnfiled);
  CHECK(cats.text() ==
        "pxos categories\nmemos: Garden\nmemos: Personal\nmemos: Work\ntasks: Personal\ntasks: Work\n"
        "launcher: Main\nlauncher: System\nlauncher: Utilities\n"
        "app-calc: Utilities\napp-clock: Utilities\napp-memos: Main\napp-prefs: System\napp-tasks: Main\n"
        "app-timer: Utilities\n");
  // Moving: Timer to Main, Clock to Unfiled, in one write.
  bool stored = false;
  const uint32_t rev = cats.revision();
  CHECK(cats.setMembers(l, {{"timer", main}, {"clock", kUnfiled}, {"calc", utilities}}, stored) && stored);
  CHECK(cats.revision() == rev + 1);
  CHECK(cats.memberOf(l, "timer") == main && cats.memberOf(l, "clock") == kUnfiled);
  CHECK(logged("ui: category member app=launcher member=timer number=1"));
  // A number not held changes nothing.
  CHECK(!cats.setMembers(l, {{"calc", 99}}, stored) && cats.memberOf(l, "calc") == utilities);
  // Nothing changed: no write.
  CHECK(cats.setMembers(l, {{"calc", utilities}}, stored) && stored && cats.revision() == rev + 1);
  CHECK(cats.text().find("app-clock: Unfiled\n") != std::string::npos);
  // Not seeded again, and the members as moved.
  {
    Collection c2("categories", &files, catEnv());
    Categories again(&c2, collect);
    again.add("memos");
    again.add("tasks");
    addLauncher(again);
    CHECK(again.load().seeded == 0);
    CHECK(again.memberOf(l, "timer") == main && again.memberOf(l, "clock") == kUnfiled &&
          again.memberOf(l, "prefs") == system);
  }
  // Delete Utilities: its apps move to Unfiled. Merge System into Main.
  CHECK(cats.moveMembers(l, utilities, kUnfiled, stored) == 1 && stored);
  CHECK(cats.remove(l, utilities, stored));
  CHECK(cats.memberOf(l, "calc") == kUnfiled);
  CHECK(cats.moveMembers(l, system, main, stored) == 1 && cats.memberOf(l, "prefs") == main);
  cats.remove(l, system, stored);
  // A number no longer held reads as Unfiled, whatever the field says.
  cats.add(l, "Games", stored);
  CHECK(cats.memberOf(l, "calc") == kUnfiled);

  // Restore's reading: names and members by name; a name the text does not
  // hold, or a member it does not name, Unfiled.
  int changed = 0;
  CHECK(cats.applyText("pxos categories\nmemos: Garden\nlauncher: Main\nlauncher: Tools\n"
                       "app-calc: Tools\napp-memos: Main\napp-timer: Nowhere\n",
                       changed));
  const uint32_t tools = cats.list(l).findName("Tools")->number;
  CHECK(cats.list(l).count() == 2 && cats.list(l).findName("Main")->number == main);
  CHECK(cats.memberOf(l, "calc") == tools && cats.memberOf(l, "memos") == main);
  CHECK(cats.memberOf(l, "timer") == kUnfiled && cats.memberOf(l, "prefs") == kUnfiled);
  // A text from before the launcher had categories leaves it as it is.
  // Such a text also has the first line from before the rename to PxOS.
  const std::string kept = cats.text();
  CHECK(cats.applyText("x4-pro-organizer categories\nmemos: Garden\nlauncher-nothing: x\n", changed));
  CHECK(!cats.applyText("x4-pro-organizer settings\nmemos: Garden\n", changed));
  CHECK(cats.list(l).count() == 2 && cats.memberOf(l, "calc") == tools);
  CHECK(cats.text().substr(cats.text().find("launcher:")) == kept.substr(kept.find("launcher:")));
  // A firmware from before the launcher's categories reads the file and
  // ignores the launcher's record: Memos' and Tasks' lists load as ever.
  Collection c3("categories", &files, catEnv());
  Categories old(&c3, collect);
  old.add("memos");
  old.add("tasks");
  CHECK(old.load().seeded == 0 && old.list(0).findName("Garden"));
  CHECK(old.text().find("launcher") == std::string::npos);
}

// --- The card form -------------------------------------------------------------------

void test_card_form() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  const uint32_t work = r.number("Work");
  const uint32_t a = r.put(0, "Meeting notes\nAgenda, owners, dates", work);
  const uint32_t b = r.put(0, "Unfiled one", kUnfiled);
  // In flash, the number; on the card, the name, after the store's lines.
  const Record& ra = r.memos.at(r.memos.indexOf(a));
  CHECK(categoryOf(ra.fields) == work);
  const std::string card = r.cardFile(r.path(a));
  CHECK(card.find("\ncategory: Work\n\nMeeting notes") != std::string::npos);
  CHECK(card.find("category-number") == std::string::npos);
  CHECK(r.cardFile(r.path(b)).find("category") == std::string::npos);
  // The file's hash line is its own content's: an unedited copy.
  const CardHeader h = parseCardFile(reinterpret_cast<const uint8_t*>(card.data()), card.size());
  CHECK(h.ours && h.hash == h.contentHash && h.hash == r.memos.cardHash(ra) && h.hash != ra.hash);
  // Back: the name its number.
  CardRecord cr;
  CHECK(parseCardRecord(reinterpret_cast<const uint8_t*>(card.data()), card.size(), cr));
  r.memos.cardForm()->fromCard(cr.fields);
  CHECK(categoryOf(cr.fields) == work && cr.fields.size() == 1);
  // A name in another case is the same category; a stored-only line a
  // person typed is dropped; Unfiled and All are none.
  Fields typed;
  Field f1, f2;
  f1.key = Text("category");
  f1.value = Text(" work ");
  f2.key = Text("category-number");
  f2.value = Text("2");
  typed.push_back(f2);
  typed.push_back(f1);
  r.memos.cardForm()->fromCard(typed);
  CHECK(typed.size() == 1 && categoryOf(typed) == work);
  Fields unfiled;
  f1.value = Text("Unfiled");
  unfiled.push_back(f1);
  r.memos.cardForm()->fromCard(unfiled);
  CHECK(unfiled.empty());
  // A name not known stays a name until resolved: made, then.
  Fields unknown;
  f1.value = Text("Garden");
  unknown.push_back(f1);
  r.memos.cardForm()->fromCard(unknown);
  CHECK(unknown.size() == 1 && std::string_view(unknown[0].key) == "category");
  CardResolve made;
  r.memos.cardForm()->resolve(unknown, made);
  CHECK(made.made.size() == 1 && made.made[0] == "Garden" && categoryOf(unknown) == r.number("Garden"));
  CHECK(r.matches());
  CHECK(fake.outsideCalls == 0);
}

void test_rename_rewrites_card_files() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  const uint32_t work = r.number("Work");
  const uint32_t a = r.put(0, "Alpha", work);
  const uint32_t b = r.put(0, "Bravo", work);
  const uint32_t c = r.put(0, "Charlie", r.number("Personal"));
  CHECK(r.matches());
  const uint32_t revA = r.memos.at(r.memos.indexOf(a)).rev, revB = r.memos.at(r.memos.indexOf(b)).rev;
  const std::string cBefore = r.cardFile(r.path(c));
  const size_t memosBytes = files.files["memos.db"].size();
  // The rename: one change to the categories' record, none to any memo.
  bool stored = false;
  CHECK(r.categories.rename(0, work, "Job", stored) && stored);
  std::vector<uint32_t> ids = {a, b};
  r.memos.recopy(ids);
  CHECK(r.memos.pendingCount() == 2);
  lines.clear();
  r.settle();
  CHECK(r.cardFile(r.path(a)).find("\ncategory: Job\n") != std::string::npos);
  CHECK(r.cardFile(r.path(b)).find("\ncategory: Job\n") != std::string::npos);
  CHECK(r.cardFile(r.path(c)) == cBefore);
  CHECK(r.memos.at(r.memos.indexOf(a)).rev == revA && r.memos.at(r.memos.indexOf(b)).rev == revB);
  CHECK(r.matches() && r.memos.pendingCount() == 0);
  // Nothing of the memos written but the card marks, which come with the
  // next save.
  CHECK(files.files["memos.db"].size() == memosBytes);
  // A restart before the copy: the boot's catch-up finds the old name and
  // writes the file again, as a copy of another revision.
  CHECK(r.categories.rename(0, work, "Work", stored));
  lines.clear();
  {
    Rig next(files, fake);
    next.boot();
    CHECK(next.cardFile(next.path(a)).find("\ncategory: Work\n") != std::string::npos);
    CHECK(next.matches());
    CHECK(logged("replaced=2 "));
    // categories.txt follows the change.
    CHECK(next.cardFile(kCategoriesFile) == next.categories.text());
  }
  CHECK(fake.outsideCalls == 0);
}

// --- categories.txt and snapshots --------------------------------------------------------

void test_categories_file() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  CHECK(r.cardFile(kCategoriesFile) ==
        "pxos categories\nmemos: Personal\nmemos: Work\ntasks: Personal\ntasks: Work\n");
  CHECK(logged("ui: card categories written=1 ok=1"));
  // In the boot's snapshot, beside the records, and named in its manifest.
  CHECK(r.newestSnapshotFile(kCategoriesName) == r.categories.text());
  CHECK(r.newestSnapshotFile(kManifestName).find("\ncategories: yes\n") != std::string::npos);
  // A change writes it again; the same names do not.
  lines.clear();
  bool stored;
  r.categories.add(0, "Garden", stored);
  r.settle();
  CHECK(r.cardFile(kCategoriesFile).find("memos: Garden\nmemos: Personal\n") != std::string::npos);
  CHECK(logged("ui: card categories written=1"));
  // A category alone changes the store's state: the next snapshot due
  // holds it.
  const uint64_t before = r.backups.state();
  r.categories.add(0, "Hobbies", stored);
  CHECK(r.backups.state() != before);
  // A file at its name that is not ours is left alone.
  fake.files[kCategoriesFile] = bytes("My own list\n");
  lines.clear();
  r.categories.add(0, "Music", stored);
  r.settle();
  CHECK(r.cardFile(kCategoriesFile) == "My own list\n");
  CHECK(logged("ui: card categories written=0 ok=1 foreign=1"));
  CHECK(fake.outsideCalls == 0);
}

// The launcher's lines on the card and in a snapshot; Restore puts them
// back, and a snapshot from before them leaves the launcher as it is.
void test_launcher_on_card() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake, true);
  r.boot();
  const std::string card = r.cardFile(kCategoriesFile);
  CHECK(card.find("\nlauncher: Main\nlauncher: System\nlauncher: Utilities\napp-calc: Utilities\n") != std::string::npos);
  CHECK(r.newestSnapshotFile(kCategoriesName) == r.categories.text());
  const uint32_t main = r.categories.list(2).findName("Main")->number;
  // A move writes the card's file again.
  bool stored;
  r.categories.setMembers(2, {{"timer", main}}, stored);
  r.settle();
  CHECK(r.cardFile(kCategoriesFile).find("app-timer: Main\n") != std::string::npos);
  clockNow += 86400;
  r.backups.snapshotFirst("test");
  r.settle();
  const uint32_t taken = r.backups.outcome().snapshot;
  CHECK(taken > 0);
  r.backups.dismiss();
  // Since: Timer back to Utilities, Main renamed Daily.
  r.categories.setMembers(2, {{"timer", r.categories.list(2).findName("Utilities")->number}}, stored);
  r.categories.rename(2, main, "Daily", stored);
  r.settle();
  r.backups.restore(taken, false);
  r.settle();
  CHECK(r.backups.outcome().ok);
  CHECK(r.categories.list(2).findName("Main") && !r.categories.list(2).findName("Daily"));
  CHECK(r.categories.memberOf(2, "timer") == r.categories.list(2).findName("Main")->number);
  CHECK(r.categories.memberOf(2, "memos") == r.categories.list(2).findName("Main")->number);
  r.backups.dismiss();
  r.settle();
  CHECK(fake.outsideCalls == 0);
}

// --- Import ----------------------------------------------------------------------------

void test_import_names() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  const uint32_t a = r.put(0, "Alpha", kUnfiled);
  // Thirteen more, so one room is left.
  bool stored;
  for (int i = 0; i < 12; ++i) r.categories.add(0, "Cat " + std::to_string(i + 1), stored);
  CHECK(r.categories.list(0).count() == 14);
  r.settle();
  // On a computer: Alpha filed under Work by hand, and three new files
  // naming Garden (unknown), Travel (unknown, no room by then) and
  // personal (known, in another case).
  std::string ea = r.cardFile(r.path(a));
  ea.insert(ea.find("\n\nAlpha"), "\ncategory: Work");
  r.cardWrite(cardName(a), ea);
  Record g;
  g.id = 0x0a0a0a01;
  g.rev = 1;
  Field f;
  f.key = Text("category");
  f.value = Text("Garden");
  g.fields.push_back(f);
  g.body = "Seeds to buy";
  g.hash = contentHash(g.fields, g.body);
  r.cardWrite(cardName(g.id), std::string(cardText(g)));
  Record t = g;
  t.id = 0x0a0a0a02;
  t.fields[0].value = Text("Travel");
  t.body = "Passport";
  t.hash = contentHash(t.fields, t.body);
  r.cardWrite(cardName(t.id), std::string(cardText(t)));
  Record p = g;
  p.id = 0x0a0a0a03;
  p.fields[0].value = Text("personal");
  p.body = "Dentist";
  p.hash = contentHash(p.fields, p.body);
  r.cardWrite(cardName(p.id), std::string(cardText(p)));

  r.backups.scanImport();
  r.settle();
  CHECK(r.backups.op() == Backups::Op::Scanned);
  CHECK(r.backups.importChanged() == 1 && r.backups.importAdded() == 3);
  // Nothing made until the person says yes.
  CHECK(r.categories.list(0).count() == 14);
  lines.clear();
  r.backups.runImport();
  r.settle();
  const Backups::Outcome& o = r.backups.outcome();
  CHECK(o.ok && o.changed == 1 && o.added == 3);
  CHECK(o.categoriesMade.size() == 1 && o.categoriesMade[0] == "Garden" && o.categoriesUnfiled == 1);
  CHECK(logged("ui: categories unfiled app=memos name=\"Travel\" reason=full"));
  CHECK(r.categories.list(0).count() == kMaxCategories);
  const auto catOf = [&](uint32_t id) { return categoryOf(r.memos.at(r.memos.indexOf(id)).fields); };
  CHECK(catOf(a) == r.number("Work") && catOf(g.id) == r.number("Garden") && catOf(t.id) == kUnfiled &&
        catOf(p.id) == r.number("Personal"));
  // The write-back: each file now says what the store holds, by name.
  r.backups.dismiss();
  r.settle();
  CHECK(r.cardFile(r.path(t.id)).find("category") == std::string::npos);
  CHECK(r.cardFile(r.path(p.id)).find("\ncategory: Personal\n") != std::string::npos);
  CHECK(r.matches());
  CHECK(fake.outsideCalls == 0);
}

// --- Restore ---------------------------------------------------------------------------

void test_restore_categories() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  Rig r(files, fake);
  r.boot();
  const uint32_t work = r.number("Work"), personal = r.number("Personal");
  bool stored;
  const uint32_t garden = r.categories.add(0, "Garden", stored);
  const uint32_t a = r.put(0, "Alpha", work);
  const uint32_t b = r.put(0, "Bravo", garden);
  clockNow += 86400;
  r.backups.snapshotFirst("test");
  r.settle();
  const uint32_t taken = r.backups.outcome().snapshot;
  CHECK(taken > 0);
  r.backups.dismiss();
  // Since: Work renamed Job, Garden deleted (Bravo to Unfiled), Travel made.
  r.categories.rename(0, work, "Job", stored);
  r.put(b, "Bravo", kUnfiled);
  r.categories.remove(0, garden, stored);
  r.categories.add(0, "Travel", stored);
  r.settle();
  lines.clear();
  r.backups.restore(taken, false);
  r.settle();
  CHECK(r.backups.outcome().ok);
  CHECK(logged("categories=yes changed=1"));
  // The snapshot's names, matched by name: Personal keeps its number;
  // Work (Job since) and Garden come back with new ones; Job and Travel
  // are gone. The records follow their names.
  const CategoryList& l = r.categories.list(0);
  CHECK(l.count() == 3 && l.findName("Personal")->number == personal && l.findName("Work"));
  CHECK(l.findName("Work")->number != work && !l.findName("Job"));
  CHECK(l.findName("Garden") && l.findName("Garden")->number != garden && !l.findName("Travel"));
  CHECK(categoryOf(r.memos.at(r.memos.indexOf(a)).fields) == l.findName("Work")->number);
  CHECK(categoryOf(r.memos.at(r.memos.indexOf(b)).fields) == l.findName("Garden")->number);
  r.backups.dismiss();
  r.settle();
  CHECK(r.matches());
  CHECK(fake.outsideCalls == 0);
}

// A store from before categories: its records load unchanged, read as
// Unfiled, and their card files stay as they were; a snapshot from then
// has no categories.txt and Restore leaves the categories alone.
void test_store_from_before() {
  reset();
  MemoryFiles files;
  FakeCard fake;
  uint32_t a, b;
  std::string fileA;
  {
    // The build before: no categories collection, no card form.
    storage::Card card(fake, collect);
    Collection memos("memos", &files, env());
    memos.load();
    CardCopy copy(card, collect);
    Backups backups(copy, env());
    copy.setStoreId(kStoreId);
    card.check();
    bool stored;
    a = memos.at(memos.put(0, 1, "Alpha", {}, "Alpha", stored)).id;
    b = memos.at(memos.put(0, 1, "Bravo", {}, "Bravo", stored)).id;
    copy.add(&memos, "Memos");
    copy.booted();
    backups.add(&memos, memoRules());
    backups.booted();
    for (int i = 0; i < 40; ++i) {
      copy.service();
      backups.service();
      while (copy.work()) {
      }
    }
    fileA = text(fake.files[std::string(kMemos) + "/" + cardName(a)]);
  }
  const std::vector<uint8_t> memosDb = files.files["memos.db"];
  lines.clear();
  Rig r(files, fake);
  CHECK(r.loaded.seeded == 2);
  CHECK(r.memos.count() == 2 && categoryOf(r.memos.at(0).fields) == kUnfiled);
  CHECK(r.memos.at(r.memos.indexOf(a)).rev == 1);
  r.boot();
  // Every file was right already: none written again.
  CHECK(r.cardFile(r.path(a)) == fileA && logged("ok=2 written=0 replaced=0"));
  // The memos' file is not written by loading or by the catch-up.
  CHECK(files.files["memos.db"] == memosDb);
  // The old snapshot: no categories.txt. Restoring it leaves the
  // categories as they are, and the memos Unfiled.
  bool stored;
  r.categories.add(0, "Garden", stored);
  r.put(b, "Bravo", r.number("Garden"));
  r.backups.restore(1, false);
  r.settle();
  CHECK(r.backups.outcome().ok && !logged("categories=yes"));
  CHECK(r.categories.list(0).findName("Garden"));
  CHECK(categoryOf(r.memos.at(r.memos.indexOf(b)).fields) == kUnfiled);
  CHECK(fake.outsideCalls == 0);
}

}  // namespace

int main() {
  test_names();
  test_list();
  test_seeded_once();
  test_launcher_members();
  test_launcher_new_member();
  test_launcher_on_card();
  test_card_form();
  test_rename_rewrites_card_files();
  test_categories_file();
  test_import_names();
  test_restore_categories();
  test_store_from_before();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
