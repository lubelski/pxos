// Card apps' host tests (src/ui/card_apps.h), a part of test_ui.cpp: the
// sample apps in apps/ and the broken ones in test/apps/ on a model card,
// the launcher with and without them, what a script can show and keep, and
// every way one can go wrong.
#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>

#include "../../src/dev/dev_apps.h"
#include "../../src/store/backups.h"
#include "../../src/store/card_records.h"
#include "../../src/store/compaction.h"

namespace {

// A model card that nothing but the apps' folder may be asked of: the rest
// of a card is the person's own.
struct OnlyAppsCard : fake_card::FakeCard {
  int wholeReads = 0;
  static bool ours(const char* path) {
    const bool is = std::strcmp(path, "/pxos/apps") == 0 || std::strncmp(path, "/pxos/apps/", 11) == 0;
    CHECK(is && std::strstr(path, "..") == nullptr);
    return is;
  }
  bool makeFolder(const char* p) override {
    return (std::strcmp(p, "/pxos") == 0 || ours(p)) && FakeCard::makeFolder(p);
  }
  bool writeFile(const char* p, const uint8_t* d, size_t n) override { return ours(p) && FakeCard::writeFile(p, d, n); }
  bool readFile(const char* p, uint8_t* d, size_t n) override { return ours(p) && FakeCard::readFile(p, d, n); }
  bool removeFile(const char* p) override { return ours(p) && FakeCard::removeFile(p); }
  bool listFolder(const char* p, std::vector<std::string>& n) override { return ours(p) && FakeCard::listFolder(p, n); }
  bool readWhole(const char* p, std::vector<uint8_t>& out, size_t max) override {
    ++wholeReads;
    return ours(p) && FakeCard::readWhole(p, out, max);
  }
  bool fileSize(const char* p, size_t& n) override { return ours(p) && FakeCard::fileSize(p, n); }
  bool removeFolder(const char* p) override { return ours(p) && FakeCard::removeFolder(p); }
};

// A model card, and its apps as the App sees them.
struct AppsCard : CardAppSource {
  OnlyAppsCard card;
  std::mutex lock;
  CardAt where = CardAt::In;
  bool ready = false;  // being looked at, and found already
  int failed = 0;      // readFailed()s

  AppsCard() : CardAppSource(card, lock) {
    card.begin();
    card.mount();
    card.folders.insert("/pxos");
  }
  CardAt at() const override { return where; }
  bool mounted() override { return where == CardAt::In || (where == CardAt::Checking && ready); }
  void readFailed() override { ++failed; }

  void put(const std::string& key, const char* file, const std::string& text) {
    card.folders.insert("/pxos/apps");
    card.folders.insert("/pxos/apps/" + key);
    card.files["/pxos/apps/" + key + "/" + file] = std::vector<uint8_t>(text.begin(), text.end());
  }
  // An app by that name whose script is `script`.
  void app(const std::string& key, const std::string& name, const std::string& script, const std::string& more = "") {
    put(key, "app.txt", "pxos-app: 1\nname: " + name + "\n" + more);
    put(key, "main.lua", script);
  }
  // The apps in a folder of this repository.
  void copy(const std::string& from) {
    for (const auto& e : std::filesystem::recursive_directory_iterator(from)) {
      if (!e.is_regular_file()) continue;
      std::ifstream in(e.path(), std::ios::binary);
      std::stringstream s;
      s << in.rdbuf();
      put(e.path().parent_path().filename().string(), e.path().filename().string().c_str(), s.str());
    }
  }
};

struct CardRig : MemoRig {
  AppsCard& card;
  // Their records' place in the store, whose copies and backups nothing
  // here runs.
  store::MemoryFiles files;
  storage::Card inSlot;
  store::CardCopy copy;
  store::Backups backups;
  store::QuietCompaction compaction;
  store::CardRecords records;
  explicit CardRig(AppsCard& c, const Settings& s = testDefaults(), TestStore* st = nullptr,
                   const std::string& known = "", const std::vector<uint8_t>& icons = {})
      : MemoRig(s, st, nullptr), card(c), inSlot(c.card, nullptr), copy(inSlot, nullptr), backups(copy, testEnv()),
        records(st ? &st->files : &files, testEnv(), app.categories(), copy, backups, compaction) {
    records.find();
    app.setCardRecords(&records);
    app.setCardApps(&card, known, icons);
    settle();
  }
  // The device after a deep sleep from `was`, which is asleep: the card
  // just found, and nothing drawn yet. `state` false: not what it kept of
  // where it was.
  static std::unique_ptr<CardRig> woken(const CardRig& was, TestStore* st, bool state = true,
                                        const Settings& s = testDefaults()) {
    AppsCard& c = was.card;
    const CardAt at = c.where;
    if (at == CardAt::In) c.where = CardAt::Checking, c.ready = true;
    auto r = std::make_unique<CardRig>(c, s, st, was.app.cardAppsKnown(), was.app.cardIconsKnown());
    if (state) r->app.setAppPrefs(was.app.appPrefs());
    const ResumeState rs = was.app.resumeState(was.t);
    logLines.clear();
    r->app.restore(rs, r->t, rs.clockMs);
    CHECK(!r->is("overlay=alert") && !logged("ui: alert open"));
    c.where = at;
    c.ready = false;
    return r;
  }
  // The loop's passes, until the card has been read. What they asked for.
  void relist() {
    app.relistCardApps();
    settle();
  }
  Refresh settle() {
    gApp = &app;
    Refresh r = Refresh::None;
    for (int i = 0; i < kMaxCardApps + 3; ++i) r = moreRefresh(r, app.tick(t));
    return r;
  }
  bool open(const std::string& name) {
    bool found = false;
    gApp = &app;
    app.devOpenApp(name, t += 1000, found);
    return found;
  }
  bool is(const char* w) const { return where().find(w) != std::string::npos; }
  bool onAlert() const { return at("screen=launcher page=1/1 overlay=alert"); }
  // The names on the launcher, in its order, as its category shows them.
  std::string names() {
    std::string out;
    const int n = app.focusedItem() >= 0 ? 0 : 24;
    for (int i = 0; i < n; ++i) {
      logLines.clear();
      if (tap(kCell(i % 4), 56 + i / 4 * 120 + 60) != Refresh::Fast) break;
      for (const std::string& l : logLines)
        if (l.rfind("ui: press app=", 0) == 0) out += (out.empty() ? "" : " ") + l.substr(14);
      app.sleep(t, 80);  // lets go of the icon pressed
      app.wake(t, app.clockMs(t));
    }
    return out;
  }
};

const char* const kOwnNames = "Calc Clock Datebook Drive Files Fonts Memos Prefs Reader Sync Tasks Timer";

std::string saved(TestStore& st, const std::string& key) { return CardStateBook(&st.cardStates).get(key).state; }

}  // namespace

// --- app.txt ----------------------------------------------------------------------

void test_card_app_text() {
  AppText t = parseAppText(
      "\xEF\xBB\xBFpxos-app: 1\r\n# a comment\r\n\r\nname:  Word Count \r\ncategory: Utilities\r\n"
      "preference: step \"Count by:\" 1, 5 , 10\npreference: sound On, Off\n");
  CHECK(t.error.empty() && t.name == "Word Count" && t.category == "Utilities");
  CHECK(t.prefs.size() == 2 && t.prefs[0] == (CardAppPref{"step", "Count by:", {"1", "5", "10"}}));
  CHECK(t.prefs.size() == 2 && t.prefs[1] == (CardAppPref{"sound", "Sound:", {"On", "Off"}}));
  // Enough is a first line.
  CHECK(parseAppText("pxos-app: 1").error.empty());
  // What is wrong, and where. The name is read all the same.
  const struct {
    const char* text;
    int line;
    const char* says;
  } kWrong[] = {
      {"", 1, "The first line"},
      {"name: X\n", 1, "The first line"},
      {"\npxos-app: 1\nname: X\n", 1, "The first line"},
      {"pxos-app: one\nname: X\n", 1, "The first line"},
      {"pxos-app: 99999\nname: X\n", 1, "The first line"},
      {"pxos-app: 2\nname: X\nnew-thing: 5\n", 0, "This app needs a newer PxOS."},
      {"pxos-app: 1\nname: X\nfeild: amount number\n", 3, "PxOS does not know \"feild\""},
      {"pxos-app: 1\nname: X\nhello\n", 3, "PxOS does not know \"hello\""},
      {"pxos-app: 1\npreference: step 1\n", 2, "two choices or more"},
      {"pxos-app: 1\npreference: Step 1, 2\n", 2, "small letters"},
      {"pxos-app: 1\npreference: step \"Step 1, 2\n", 2, "second quote"},
      {"pxos-app: 1\npreference: a 1, 2\npreference: a 1, 2\n", 3, "same key"},
      {"pxos-app: 1\npreference: a 1,2,3,4,5,6,7,8,9\n", 2, "eight choices"},
  };
  for (const auto& w : kWrong) {
    t = parseAppText(w.text);
    CHECK(t.errorLine == w.line && t.error.find(w.says) != std::string::npos);
    CHECK(t.name == (std::strstr(w.text, "name: X") == nullptr || std::strncmp(w.text, "name", 4) == 0 ? "" : "X"));
  }
  CHECK(parseAppText("pxos-app: 1\nname: A name that goes on and on and on\n").name == "A name that goes on and");

  for (const char* k : {"counter", "bad-loop", "a1", "sixteen-letters-"}) CHECK(validCardAppKey(k));
  for (const char* k : {"", "Counter", "._counter", ".DS_Store", "a b", "../memos", "..", "x/y", "seventeen-letters"})
    CHECK(!validCardAppKey(k));

  const std::vector<CardApp> apps = {{"a", "An app", "Main"}, {"b", "B", ""}};
  CHECK(parseCardAppsText(cardAppsText(apps)) == apps);
  CHECK(parseCardAppsText("").empty() && parseCardAppsText("junk\n../x\tY\tZ\n\xFF\t\t\n").empty());
}

// --- icon.txt ---------------------------------------------------------------------

namespace {

// An icon.txt whose pixel (x, y) is black where `black` says.
template <typename F>
std::string iconText(F black, const char* eol = "\n") {
  std::string t;
  for (int y = 0; y < kIconSize; ++y) {
    for (int x = 0; x < kIconSize; ++x) t += black(x, y) ? '#' : '.';
    t += eol;
  }
  return t;
}
bool ring(int x, int y) { return x < 4 || y < 4 || x >= kIconSize - 4 || y >= kIconSize - 4; }

// Card apps' icons over three of PxOS's own, each pixel four across.
void renderIconsLarge(const std::vector<std::string>& keys, AppsCard& card, const char* name) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  s.clear(kWhite);
  int i = 0;
  for (const std::string& k : keys) {
    const IconText t = card.icon(k);
    CHECK(t.error.empty() && t.icon.size() == kIconBytes);
    drawCardIcon(s, t.icon.data(), 114 * i++, 0);
  }
  for (const AppId id : {AppId::Tasks, AppId::Datebook, AppId::Memos}) drawAppIcon(s, id, 114 * (i++ - 3), 100);
  Sheet sheet(114 * 4 * 3, 100 * 4 * 2);
  sheet.blitZoom(s, 0, 0, 114 * 3, 200, 0, 0, 4);
  CHECK(sheet.writeTo(name, RenderMode::Mono));
}

}  // namespace

void test_card_app_icons() {
  IconText t = parseIconText(iconText(ring));
  CHECK(t.error.empty() && t.icon.size() == kIconBytes && t.icon[0] == 0xFF && t.icon[kIconBytes - 1] == 0xFF);
  // As other editors write it, and with blank lines after it.
  CHECK(parseIconText("\xEF\xBB\xBF" + iconText(ring, " \r\n") + "\r\n\n").icon == t.icon);
  std::string plain = iconText(ring);
  plain.pop_back();
  CHECK(parseIconText(plain).icon == t.icon);
  // What is wrong, and where.
  std::string shorter = iconText(ring), odd = shorter, longer = shorter + std::string(60, '.') + "\n", fewer = shorter,
              gap = shorter, wide = shorter;
  shorter.erase(61 * 11, 1);
  odd[61 * 4 + 7] = '*';
  fewer.resize(61 * 59);
  gap.insert(61 * 30, "\n");
  wide.insert(0, "#");
  const struct {
    std::string text;
    int line;
    const char* says;
  } kWrong[] = {
      {shorter, 12, "This line is 59 long. An icon's lines are 60."},
      {wide, 1, "This line is 61 long."},
      {odd, 5, "An icon has only # and . in it."},
      {gap, 31, "This line is 0 long."},
      {longer, 0, "It has 61 lines. An icon has 60."},
      {fewer, 0, "It has 59 lines."},
      {"", 0, "It has 0 lines."},
      {"\n\n", 0, "It has 0 lines."},
      {std::string("\0\xFF\x80", 3), 1, "An icon has only"},
      {"a picture of a cat", 1, "An icon has only"},
  };
  for (const auto& w : kWrong) {
    t = parseIconText(w.text);
    CHECK(t.icon.empty() && t.errorLine == w.line && t.error.rfind(w.says, 0) == 0);
  }

  // On the launcher among PxOS's own: drawn where theirs are, a pixel a
  // mark, whichever way it is held.
  AppsCard card;
  card.app("ring", "Ring", "function view() return screen {} end", "category: Main\n");
  card.put("ring", "icon.txt", iconText([](int x, int y) { return ring(x, y) || (x == 30 && y == 10); }));
  TestStore st;
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    CardRig r(card, heldAs(o), &st);
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    s.setOrientation(o);
    r.app.draw(s, r.t);
    // The tenth, after Reader.
    const int cols = turned(o) ? 6 : 4, at = 9, w = turned(o) ? 115 : 114;
    const int x = at % cols * w + kIconX, y = lay().titleH() + at / cols * 120 + kIconY;
    bool same = true;
    for (int py = -2; py < kIconSize + 2; ++py)
      for (int px = -2; px < kIconSize + 2; ++px) {
        const bool in = px >= 0 && py >= 0 && px < kIconSize && py < kIconSize;
        const bool want = in && (ring(px, py) || (px == 30 && py == 10));
        same = same && (s.at(x + px, y + py) == kBlack) == want;
      }
    CHECK(same);
  }
  // Every one of PxOS's own icons lies in that part of its cell too.
  for (const AppId id : kApps) {
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    s.clear(kWhite);
    drawAppIcon(s, id, 0, 0);
    bool in = true;
    for (int y = 0; y < 100; ++y)
      for (int x = 0; x < 114; ++x)
        in = in && (s.at(x, y) >= 0x80 ||
                    (x >= kIconX && y >= kIconY && x < kIconX + kIconSize && y < kIconY + kIconSize));
    CHECK(in);
  }

  // Kept for the next boot, whose first draw has it, with the card not
  // read; and given back only to the app it is of.
  CardRig r(card, testDefaults(), &st);
  const std::string known = r.app.cardAppsKnown();
  const std::vector<uint8_t> icons = r.app.cardIconsKnown();
  CHECK(icons.size() == 8 + 16 + kIconBytes);
  card.where = CardAt::Checking;
  {
    const int reads = card.card.wholeReads;
    CardRig next(card, testDefaults(), &st, known, icons);
    Screen a, b;
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    r.app.draw(sa, r.t);
    next.app.draw(sb, next.t);
    CHECK(a.px == b.px && card.card.wholeReads == reads && next.app.cardApps() == r.app.cardApps());
    card.where = CardAt::In;
    CHECK(next.settle() == Refresh::None && !next.app.takeCardAppsChanged());
    // Nothing is read off the card to draw it, however often.
    const int after = card.card.wholeReads;
    for (int i = 0; i < 5; ++i) next.app.draw(sb, next.t);
    CHECK(card.card.wholeReads == after);
  }
  std::vector<CardApp> apps = {{"other", "Other", ""}, {"ring", "Ring", ""}, {"rin", "Rin", ""}};
  giveCardIcons(apps, icons);
  CHECK(apps[0].icon.empty() && apps[1].icon == r.app.cardApps()[0].icon && apps[2].icon.empty());
  // Bytes that are not icons', or not all of them: none, or those there are.
  CHECK(cardIconsBytes({{"other", "Other", ""}}).empty());
  for (size_t n : {size_t{0}, size_t{7}, size_t{8}, size_t{100}, icons.size() - 1}) {
    std::vector<CardApp> a = {{"ring", "Ring", ""}};
    giveCardIcons(a, std::vector<uint8_t>(icons.begin(), icons.begin() + static_cast<std::ptrdiff_t>(n)));
    CHECK(a[0].icon.empty());
  }
  std::vector<uint8_t> other = icons;
  other[0] ^= 1;
  giveCardIcons(apps = {{"ring", "Ring", ""}}, other);
  CHECK(apps[0].icon.empty());

  // Changed, taken off and put back: one draw each.
  card.put("ring", "icon.txt", iconText([](int x, int y) { return (x + y) % 2 == 0; }));
  r.relist();
  CHECK(r.app.takeCardAppsChanged());
  r.relist();
  CHECK(!r.app.takeCardAppsChanged());
  card.card.files.erase("/pxos/apps/ring/icon.txt");
  r.relist();
  CHECK(r.app.takeCardAppsChanged() && r.app.cardApps()[0].icon.empty() && r.app.cardIconsKnown().empty());

  // One that is wrong: the initial, a line in the log, and the app opens as
  // it would. Its About says what is wrong.
  card.put("ring", "icon.txt", shorter);
  logLines.clear();
  r.relist();
  CHECK(logged("ui: card icon app=ring wrong at=\"ring/icon.txt:12\" what=\"This line is 59 long."));
  CHECK(r.app.cardApps().size() == 1 && r.app.cardApps()[0].icon.empty());
  CHECK(r.open("Ring") && r.at("screen=card:ring page=1/1 overlay=none"));
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  CHECK(r.at("screen=card:ring page=1/1 overlay=alert"));
  renderBoth(r.app, r.t, "cards-icon-wrong");
  tapButton(r, 0);
  CHECK(r.at("screen=card:ring page=1/1 overlay=none"));
  card.put("ring", "icon.txt", std::string(kMaxCardAppFile + 1, '#'));
  r.relist();
  CHECK(logged("at=\"ring/icon.txt\" what=\"This file is larger than 16 KB.\""));
  // Right again, About is as anywhere.
  card.put("ring", "icon.txt", iconText(ring));
  r.tap(kBarMenu, kBarY);
  logLines.clear();
  tapMenu(r, 0);
  CHECK(logged("ui: alert open title=\"About\""));

  // The sample apps' among the built-in ones.
  AppsCard three;
  three.copy("apps");
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    CardRig s(three, heldAs(o));
    CHECK(s.app.cardApps().size() == 3 && !logged("ui: card icon"));
    const std::string name = o == Orientation::Upright ? "" : o == Orientation::RightEdgeUp ? "turned-" : "turned-down-";
    renderBoth(s.app, s.t, ("cards-icons-" + name + "launcher").c_str());
  }
  {
    CardRig n(three, navigatorAs());
    for (int i = 0; i < 3; ++i) nav(n, NavMove::Right);
    renderBoth(n.app, n.t, "cards-icons-focus");
    CardRig p(three);
    p.tap(kCell(2), kRow(0));
    renderBoth(p.app, p.t, "cards-icons-pressed");
  }
  renderIconsLarge({"contacts", "expenses", "counter"}, three, "cards-icons-x4");
}

// --- The launcher -----------------------------------------------------------------

void test_card_apps_launcher() {
  // Without a card, with one that has no apps folder, and with an empty
  // one: the launcher as it is, pixel for pixel, and nothing new in the
  // store.
  Screen a, b;
  TestStore plainStore;
  Rig plain(&plainStore);
  for (int k = 0; k < 3; ++k) {
    AppsCard none;
    if (k == 0) none.where = CardAt::Out;
    if (k == 2) none.card.folders.insert("/pxos/apps");
    TestStore st;
    CardRig r(none, testDefaults(), &st);
    CHECK(r.settle() == Refresh::None && r.app.cardApps().empty() && st.files.files == plainStore.files.files);
    for (const RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
      Surface sa = a.surface(m), sb = b.surface(m);
      plain.app.draw(sa, plain.t);
      r.app.draw(sb, r.t);
      CHECK(a.px == b.px);
    }
  }

  // With apps: in their places by name, in their categories, with nothing
  // to tell them apart from the built-in ones but their icons. A folder
  // that is not an app's is passed by.
  AppsCard card;
  card.copy("apps/counter");
  card.app("walks", "dog walks and more", "", "category: utilities\n");
  card.app("clock", "Clock", "", "category: Main\n");
  card.app("unfiled", "Études", "", "category: Nowhere\n");
  card.put("._counter", "main.lua", "x");
  card.put("Not-One", "main.lua", "x");
  card.put("notes", "readme.txt", "x");
  TestStore st;
  CardRig r(card, testDefaults(), &st);
  CHECK(r.app.cardApps().size() == 4);
  CHECK(!logged("Not-One") && !logged("._counter") && !logged("readme"));
  renderBoth(r.app, r.t, "cards-launcher-many");
  // One of PxOS's own comes before a card app of the same name.
  const std::string expected =
      "Calc Clock Clock Counter Datebook dog walks and more Drive Files Fonts Memos Prefs Reader Sync Tasks Timer "
      "Études";
  CHECK(r.names() == expected);
  const auto in = [&](const char* category, const char* names) {
    while (!r.is(category)) {
      if (r.key(Key::BottomButton) != Refresh::Fast) return false;
    }
    return r.names() == names;
  };
  CHECK(in("category=\"Main\"", "Clock Datebook Memos Reader Sync Tasks"));
  CHECK(in("category=\"Utilities\"", "Calc Clock Counter dog walks and more Fonts Timer"));
  CHECK(in("category=\"Unfiled\"", "Études"));
  // Which of the two Clocks is which.
  in("category=\"Main\"", "");
  r.tap(kCell(0), kRow(0));
  r.after();
  CHECK(r.onAlert() && logged("at=\"clock/main.lua\""));
  tapButton(r, 0);

  // Renaming a category keeps its apps in it, as it does the built-in
  // ones, and App > Category… moves one for good.
  bool ok;
  const uint32_t utilities = catNumber(r.app, kCatLauncher, "Utilities");
  r.app.categories().rename(kCatLauncher, utilities, "Tools", ok);
  CHECK(in("category=\"Tools\"", "Calc Clock Counter dog walks and more Fonts Timer"));
  r.app.categories().setMembers(kCatLauncher, {{"card-counter", catNumber(r.app, kCatLauncher, "Main")}}, ok);
  {
    CardRig again(card, testDefaults(), &st);
    CHECK(again.app.categories().memberOf(kCatLauncher, "card-counter") == catNumber(again.app, kCatLauncher, "Main"));
    // Its own Clock and Counter are not the card's.
    CHECK(again.app.categories().memberOf(kCatLauncher, "clock") == utilities);
  }
  {
    // The dialog lists them all, and Cancel leaves them.
    CardRig d(card);
    openAppCategory(d);
    renderBoth(d.app, d.t, "cards-app-category");
    tapButton(d, 1);
  }

  // The card out: they go, once it is known to be. While it is being
  // looked at, as at every wake, the launcher stays as it is.
  AppsCard one;
  one.copy("apps/counter");
  CardRig t(one);
  const auto withOne = "Calc Clock Counter Datebook Drive Files Fonts Memos Prefs Reader Sync Tasks Timer";
  renderBoth(t.app, t.t, "cards-launcher");
  CHECK(t.names() == withOne);
  one.where = CardAt::Checking;
  CHECK(t.settle() == Refresh::None && t.app.cardApps().size() == 1);
  one.where = CardAt::In;
  CHECK(t.settle() == Refresh::None && t.app.cardApps().size() == 1);
  one.where = CardAt::Out;
  CHECK(t.settle() == Refresh::Fast && t.app.cardApps().empty() && t.names() == kOwnNames);
  CHECK(t.app.takeCardAppsChanged() && !t.app.takeCardAppsChanged() && t.app.cardAppsKnown().empty());
  one.where = CardAt::In;
  CHECK(t.settle() == Refresh::Fast && t.app.cardApps().size() == 1);
  // Another card, and a check between: read again.
  one.where = CardAt::Checking;
  t.settle();
  one.app("zoo", "Zoo", "");
  one.where = CardAt::In;
  CHECK(t.settle() == Refresh::Fast && t.app.cardApps().size() == 2);
  // With an app open, the list changes without a draw; with the
  // launcher's menu open, not until it closes.
  t.open("Clock");
  one.where = CardAt::Out;
  CHECK(t.settle() == Refresh::None && t.app.cardApps().empty());
  t.key(Key::BottomButton);
  t.tap(kBarMenu, kBarY);
  one.where = CardAt::In;
  CHECK(t.settle() == Refresh::None && t.app.cardApps().empty());
  t.tap(kBarMenu, kBarY);
  CHECK(t.settle() == Refresh::Fast && t.app.cardApps().size() == 2);

  // At boot, as they last were, before the card is read: the first draw
  // has them, and nothing moves once it has been.
  {
    AppsCard boot;
    boot.copy("apps/counter");
    TestStore fresh;
    CardRig first(boot, testDefaults(), &fresh);
    CHECK(first.app.takeCardAppsChanged());
    const std::string known = first.app.cardAppsKnown();
    boot.where = CardAt::Checking;
    CardRig next(boot, testDefaults(), &fresh, known, first.app.cardIconsKnown());
    CHECK(next.app.cardApps() == first.app.cardApps() && !next.app.takeCardAppsChanged());
    boot.where = CardAt::In;
    CHECK(next.settle() == Refresh::None && !next.app.takeCardAppsChanged());
    // The card left out: not there from the first.
    boot.where = CardAt::Out;
    CardRig out(boot, testDefaults(), &fresh, known);
    CHECK(out.app.cardApps().empty() && out.app.takeCardAppsChanged());
  }

  // Tapped open: the icon pressed, then the app. The card out while it is
  // open: it goes on, and is gone from the launcher after.
  CHECK(t.tap(kCell(2), kRow(0)) == Refresh::Fast);
  renderBoth(t.app, t.t, "cards-launcher-pressed");
  CHECK(t.after() == Refresh::Fast && t.at("screen=card:counter page=1/1 overlay=none"));
  one.where = CardAt::Out;
  t.settle();
  CHECK(tapLowerLeft(t, 1) == Refresh::Fast && t.at("screen=card:counter"));
  CHECK(t.key(Key::BottomButton) == Refresh::Full && t.at("screen=launcher") && t.names() == kOwnNames);
  // By the 5-way navigator, and by the keyboard's letters.
  one.where = CardAt::In;
  {
    CardRig n(one, navigatorAs());
    for (int i = 0; i < 3; ++i) nav(n, NavMove::Right);
    CHECK(nav(n, NavMove::Go) == Refresh::Fast && n.at("screen=card:counter"));
  }
  // Turned.
  {
    CardRig w(one, heldAs(Orientation::RightEdgeUp));
    renderBoth(w.app, w.t, "cards-turned-launcher");
  }
  // As many as there are places for, and no more.
  AppsCard full;
  for (int i = 0; i < 30; ++i) full.app("app-" + std::to_string(10 + i), "App", "");
  CardRig f(full);
  CHECK(f.app.cardApps().size() == kMaxCardApps && f.is("page=1/2"));
}

// --- What one shows, and keeps ------------------------------------------------------

void test_card_app_counter() {
  AppsCard card;
  card.copy("apps/counter");
  TestStore st;
  {
    CardRig r(card, testDefaults(), &st);
    // By its name or its folder's.
    CHECK(r.open("counter") && r.at("screen=card:counter page=1/1 overlay=none"));
    renderBoth(r.app, r.t, "cards-counter");
    for (int i = 0; i < 7; ++i) CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
    CHECK(st.cardStates.count() == 0);  // nothing is written until it is left
    // A minute that shows nothing new draws nothing; nor does a tap on
    // nothing, or a key.
    CHECK(r.app.tick(r.t += 60000) == Refresh::None && r.tap(240, 120) == Refresh::None);
    // Options > Reset, Preferences… and About.
    r.tap(kBarMenu, kBarY);
    renderBoth(r.app, r.t, "cards-counter-menu");
    tapMenu(r, 1);
    CHECK(r.is("overlay=app_prefs"));
    tapRow(r, 0);
    CHECK(r.is("overlay=popup"));
    const Point p = r.app.tapPoint(r.app.popupItemRect(2));
    r.tap(p.x, p.y);
    renderBoth(r.app, r.t, "cards-counter-prefs");
    tapButton(r, 1);  // Cancel
    tapLowerLeft(r, 1);
    r.tap(kBarMenu, kBarY);
    tapMenu(r, 1);
    tapRow(r, 0);
    const Point q = r.app.tapPoint(r.app.popupItemRect(1));
    r.tap(q.x, q.y);
    tapButton(r, 0);  // OK: 5, kept at once
    CHECK(st.cardStates.count() == 1 && logged("ui: card state saved app=counter"));
    for (int i = 0; i < 10; ++i) tapLowerLeft(r, 1);
    tapLowerLeft(r, 0);
    renderBoth(r.app, r.t, "cards-counter-53");
    CHECK(r.key(Key::BottomButton) == Refresh::Full && saved(st, "counter") == "n = 53");
    r.app.tick(r.t += 60000);
  }
  // In another App, where it was. Asleep, it is saved, and goes on after:
  // a wake is to it, from a light sleep or a deep one.
  CardRig r(card, testDefaults(), &st);
  r.open("Counter");
  tapLowerLeft(r, 1);
  r.app.sleep(r.t += 1000, 80);
  CHECK(saved(st, "counter") == "n = 58");
  {
    const auto deep = CardRig::woken(r, &st);
    CHECK(deep->at("screen=card:counter page=1/1 overlay=none"));
    renderBoth(deep->app, deep->t, "cards-counter-woken");
    // The card read again after changes nothing on the screen, and Home
    // is the launcher.
    CHECK(deep->settle() == Refresh::None && tapLowerLeft(*deep, 1) == Refresh::Fast);
    deep->key(Key::BottomButton);
    CHECK(deep->at("screen=launcher page=1/1 overlay=none") && saved(st, "counter") == "n = 63");
  }
  CHECK(r.app.wake(r.t += 1000, r.app.clockMs(r.t)) == Refresh::Full && r.at("screen=card:counter"));
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);
  r.tap(kBarMenu, kBarY);
  CHECK(tapMenu(r, 0) == Refresh::Fast);  // Reset
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 2);
  CHECK(r.is("overlay=alert"));
  tapButton(r, 0);
  CHECK(r.at("screen=card:counter page=1/1 overlay=none"));
  // Straight to another app, and to itself.
  CHECK(r.open("Counter") && saved(st, "counter") == "n = 0" && r.at("screen=card:counter"));
  r.open("Clock");
  CHECK(r.at("screen=clock") && logged("ui: card app=counter closed"));
  // It has no more to keep: nothing is written.
  const uint32_t changes = st.cardStates.changes();
  r.open("Counter");
  r.key(Key::BottomButton);
  CHECK(st.cardStates.changes() == changes);
  // The app gone from the card, what it kept is still the device's.
  card.remove("counter");
  CardRig g(card, testDefaults(), &st);
  CHECK(g.app.cardApps().empty() && st.cardStates.count() == 1);
  CHECK(g.app.cardStates().forget("counter") && !g.app.cardStates().forget("counter") && st.cardStates.count() == 0);
  // Its preferences are nobody else's.
  for (const auto& l : {r.app.settingsFileText()}) CHECK(l.find("counter") == std::string::npos);

  // Held each way, and with the keyboard open under it.
  card.copy("apps/counter");
  for (const auto& [o, name] : {std::pair{Orientation::RightEdgeUp, "cards-turned-counter"},
                                std::pair{Orientation::RightEdgeDown, "cards-turned-down-counter"}}) {
    CardRig w(card, heldAs(o));
    w.open("Counter");
    renderBoth(w.app, w.t, name);
    CHECK(tapLowerLeft(w, 1) == Refresh::Fast);
  }
  CardRig k(card);
  k.open("Counter");
  k.tap(kBarKeyboard, kBarY);
  renderBoth(k.app, k.t, "cards-counter-keyboard");
  CHECK(tapLowerLeft(k, 1) == Refresh::Fast);
}

// What is kept, as text: each kind of value, there and back.
void test_card_app_state() {
  const auto keeps = [](const std::string& script, const std::string& before = "") {
    TestStore st;
    if (!before.empty()) CardStateBook(&st.cardStates).save("x", {{}, before});
    AppsCard card;
    card.app("x", "X", script + "\nfunction view() return screen { text 'x' } end");
    CardRig r(card, testDefaults(), &st);
    r.open("X");
    if (!r.at("screen=card:x")) return std::string("failed");
    r.key(Key::BottomButton);
    return saved(st, "x");
  };
  CHECK(keeps("") == "" && keeps("state.n = 1") == "n = 1");
  CHECK(keeps("state.yes, state.no = true, false") == "no = false\nyes = true");
  CHECK(keeps("state.b, state.a, state.C = -5, 0.1, 2.0") == "C = 2.0\na = 0.1\nb = -5");
  CHECK(keeps("state.big, state.f = math.maxinteger, 1e300") == "big = 9223372036854775807\nf = 1e+300");
  CHECK(keeps("state.t = 'Ada \"L\" \\\\ caf\\u{e9}\\n\\tx'") == "t = \"Ada \\\"L\\\" \\\\ caf\xC3\xA9\\n\\tx\"");
  // Read and kept again, the same.
  for (const char* s : {"n = 1", "no = false\nyes = true", "C = 2.0\na = 0.1\nb = -5",
                        "big = 9223372036854775807\nf = 1e+300", "t = \"Ada \\\"L\\\" \\\\ caf\xC3\xA9\\n\\tx\"", "t = \"\""})
    CHECK(keeps("", s) == s);
  CHECK(keeps("assert(math.type(state.i) == 'integer' and math.type(state.f) == 'float')", "f = 2.0\ni = 2") != "failed");
  // Changed on a computer, and read in: what is not an entry is passed by.
  CHECK(keeps("", "junk\n\nn = 12\n = 5\nempty = \na b = 1\n") == "n = 12");
  // What cannot be kept ends the app, and what it kept before stays.
  for (const char* bad : {"state.t = {}", "state.f = print or view or math.abs", "state[1] = 5", "state['a b'] = 1",
                          "state.x = 0/0", "state.x = math.huge", "state.x = '\\xFF'", "state.x = '\\0'",
                          "state.x = string.rep('x', 4000)", "state = 5", "state = nil",
                          "for i = 1, 400 do state['n' .. i] = 12345 end"})
    CHECK(keeps(bad, "n = 1") == "failed");
}

void test_card_app_parts() {
  AppsCard card;
  card.app("parts", "Parts", R"(
local n = 0
function view()
  local now = clock()
  return screen {
    menus = { { "Edit", { "One", function() n = 1 end } }, { "Options", { "A rather long name for an item", function() n = 2 end } } },
    text "Words that run on for long enough that they have to be wrapped at the edge of the screen, twice over.",
    big { now and now.time or "none", unit = now and now.ampm, caption = now and now.date },
    text { "After " .. n },
    buttons { { "One", function() n = n + 1 end }, { "Two", function() n = 20 end }, { "Three", function() end },
              { "A long button", function() n = 4 end } },
  }
end
)");
  CardRig r(card);
  CHECK(r.open("Parts") && r.at("screen=card:parts"));
  renderBoth(r.app, r.t, "cards-parts");
  // Its buttons are in two rows, all of them on the screen and tapped
  // where they are.
  for (int i = 0; i < 4; ++i) {
    const Rect b = r.app.lowerLeftButtonAt(i);
    CHECK(b.x >= 0 && b.right() <= kScreenW && b.h >= kTouchMin);
    for (int k = 0; k < i; ++k) {
      const Rect c = r.app.lowerLeftButtonAt(k);
      CHECK(c.right() <= b.x || b.right() <= c.x || c.bottom() <= b.y || b.bottom() <= c.y);
    }
  }
  CHECK(r.app.lowerLeftButtonAt(4).h == 0);
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast && tapLowerLeft(r, 3) == Refresh::Fast && tapLowerLeft(r, 3) == Refresh::None);
  // Its menus, and Options' own items after its.
  r.tap(kBarMenu, kBarY);
  CHECK(tapMenu(r, 0) == Refresh::Fast && logged("ui: menu item=\"One\""));
  // A minute of the clock, and the hour.
  CHECK(r.app.tick(r.t += 60000) == Refresh::Fast && r.app.tick(r.t) == Refresh::None);
  CHECK(r.app.tick(r.t += 60000 * 18) == Refresh::Full);
  // Over it, a menu holds still.
  r.tap(kBarMenu, kBarY);
  CHECK(r.app.tick(r.t += 60000) == Refresh::None);
  r.tap(kBarMenu, kBarY);
  {
    CardRig w(card, heldAs(Orientation::RightEdgeUp));
    w.open("Parts");
    renderBoth(w.app, w.t, "cards-turned-parts");
  }
  // The clock in numbers, and not at all.
  card.app("time", "Time", R"(
function view()
  local t = clock()
  if not t then return screen { text "The clock is not set." } end
  return screen { big(t.year .. "." .. t.month .. "." .. t.day .. "." .. t.hour .. "." .. t.minute .. "." .. t.weekday) }
end
)");
  CardRig c(card);
  CHECK(c.open("Time") && c.at("screen=card:time"));
  FakeChip chip{&c.t};
  chip.state = ChipTime::NotSet;
  c.app.useClockChip(&chip, c.t);
  tapButton(c, 1);
  CHECK(c.at("screen=card:time page=1/1 overlay=none"));
  renderBoth(c.app, c.t, "cards-words");
}

// --- Apps that go wrong ---------------------------------------------------------------

namespace {

// Opens `script` as an app, taps its first button if `tap`, and expects an
// alert that says `what`, at `where`. Each is drawn, turned and upright.
bool endsInAlert(const std::string& script, const char* where, const char* what, bool tap = false) {
  AppsCard card;
  card.app("broken", "Broken", script);
  CardRig r(card);
  r.open("Broken");
  if (tap) {
    CHECK(r.at("screen=card:broken"));
    tapLowerLeft(r, 0);
  }
  bool said = false;
  for (const std::string& l : logLines)
    said = said || (l.find(std::string("at=\"") + where) != std::string::npos &&
                    l.find(std::string("what=\"") + what) != std::string::npos);
  const bool ok = said && r.onAlert() && logged("ui: card app=broken closed why=failed");
  if (!ok)
    for (const std::string& l : logLines)
      if (l.find("card app=broken") != std::string::npos) std::fprintf(stderr, "  %s\n", l.c_str());
  return ok;
}

}  // namespace

void test_card_apps_gone_wrong() {
  // The broken ones a device is tried with, and an app that is not all
  // there. After each, another app opens.
  AppsCard card;
  card.copy("apps/counter");
  card.copy("test/apps");
  card.put("words", "main.lua", "x = 1");
  card.put("newer", "app.txt", "pxos-app: 2\nname: Newer\nfield: amount number\n");
  card.app("half", "Half", "");
  card.card.files.erase("/pxos/apps/half/main.lua");
  card.app("large", "Large", std::string(kMaxCardAppFile + 1, ' '));
  card.app("wordy", "Wordy", "error('This goes on ' .. string.rep('and on ', 60))");
  const struct {
    const char *name, *where, *what;
  } kBroken[] = {
      {"Bad error", "bad-error/main.lua:2", "attempt to perform arithmetic on a nil value (global 'nothing')"},
      {"Bad loop", "bad-loop/main.lua:4", "It ran for too long, and was stopped."},
      {"Bad match", "bad-match/main.lua:4", "It ran for too long, and was stopped."},
      {"Bad memory", "bad-memory/main.lua", "It ran out of memory."},
      {"Bad depth", "bad-depth/main.lua", "error in error handling"},
      {"Bad stuck", "bad-stuck/main.lua:3", ""},
      {"Words", "words/app.txt", "This file is not on the card."},
      {"Newer", "newer/app.txt", "This app needs a newer PxOS."},
      {"Half", "half/main.lua", "This file is not on the card."},
      {"Large", "large/main.lua", "This file is larger than 16 KB."},
      {"Wordy", "wordy/main.lua:1", "This goes on and on"},
  };
  for (const auto& b : kBroken) {
    for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
      Settings s = heldAs(o);
      s.developerMode = std::strcmp(b.name, "Bad stuck") == 0 && o == Orientation::Upright;
      CardRig r(card, s);
      const auto start = std::chrono::steady_clock::now();
      CHECK(r.open(b.name));
      if (r.at("screen=card:")) tapLowerLeft(r, 0);
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
      CHECK(r.at("screen=launcher page=1/") && r.is("overlay=alert") && ms < 3000);
      CHECK(logged((std::string("at=\"") + b.where).c_str()) &&
            (logged((std::string("what=\"") + b.what).c_str()) || std::strcmp(b.name, "Bad depth") == 0));
      // "bad-error/main.lua:2" is drawn in cards-bad-error.
      const std::string key(b.where, std::strchr(b.where, '/') - b.where);
      renderBoth(r.app, r.t, ((o == Orientation::Upright ? "cards-" : "cards-turned-") + key).c_str());
      // The alert holds all it says, and its button is on the screen.
      CHECK(r.app.overlayButtonAt(0).y > 0 && r.app.overlayButtonAt(0).bottom() < (turned(o) ? 480 : 720));
      tapButton(r, 0);
      CHECK(r.is("overlay=none"));
      CHECK(r.open("Counter") && r.at("screen=card:counter") && tapLowerLeft(r, 1) == Refresh::Fast);
    }
  }
  // The card out just as one is opened.
  {
    AppsCard out;
    out.copy("apps/counter");
    CardRig r(out);
    out.where = CardAt::Out;
    r.open("Counter");
    CHECK(r.onAlert() && logged("The card can't be read.") && out.failed == 1);
    tapButton(r, 0);
    CHECK(r.settle() == Refresh::Fast && r.app.cardApps().empty());
  }
  // One that fails while it is on the screen, not by a tap: the clock
  // moving on, and the wake from a light sleep.
  for (const bool sleep : {false, true}) {
    AppsCard late;
    late.app("late", "Late", "local n = 0 function view() n = n + 1 if n > 1 then error('late') end return screen {} end");
    CardRig r(late);
    CHECK(r.open("Late") && r.at("screen=card:late"));
    if (sleep) {
      r.app.sleep(r.t += 1000, 80);
      CHECK(r.app.wake(r.t += 1000, r.app.clockMs(r.t)) == Refresh::Full);
    } else {
      CHECK(r.app.tick(r.t += 60000) == Refresh::Full);
    }
    CHECK(r.onAlert());
  }
  // What an app had before it failed is kept.
  {
    TestStore st;
    AppsCard c;
    c.app("x", "X", "function view() return screen { buttons { { 'Go', function() state.n = (state.n or 0) + 1 "
                    "if state.n > 2 then error('three') end end } } } end");
    CardRig r(c, testDefaults(), &st);
    r.open("X");
    for (int i = 0; i < 3; ++i) tapLowerLeft(r, 0);
    CHECK(r.onAlert() && saved(st, "x") == "n = 2");
  }
  // A store that does not take it says so.
  {
    TestStore st;
    AppsCard c;
    c.copy("apps/counter");
    CardRig r(c, testDefaults(), &st);
    r.open("Counter");
    st.files.failAll = true;
    r.key(Key::BottomButton);
    CHECK(r.onAlert() && logged("ui: card state saved app=counter bytes=5 ok=0"));
  }

  const std::string show = "function view() return screen { big { '0' }, buttons { { 'Go', go } } } end\n";
  CHECK(endsInAlert("function go()\n  local n = state.count + 1\nend\n" + show, "broken/main.lua:2",
                    "attempt to perform arithmetic on a nil value (field 'count')", true));
  CHECK(endsInAlert("function go()\n  while true do end\nend\n" + show, "broken/main.lua:2", "It ran for too long", true));
  CHECK(endsInAlert("while true do end\n" + show, "broken/main.lua:1", "It ran for too long"));
  CHECK(endsInAlert("function view()\n  retrun 1\nend\n", "broken/main.lua:2", "syntax error"));
  CHECK(endsInAlert("\x1bLua", "broken/main.lua", "attempt to load a binary chunk"));
  CHECK(endsInAlert("", "broken/main.lua", "there is no view()"));
  CHECK(endsInAlert("function view() return 5 end", "broken/main.lua", "view() did not return a screen"));
  // A part given what it does not take says at which line.
  const struct {
    const char *part, *what;
  } kParts[] = {
      {"big { 1, units = 'x' }", "big has no 'units'"},
      {"big {}", "big takes a value to show"},
      {"big { 1, unit = {} }", "big's 'unit' is not text"},
      {"big(nil)", "big takes a table"},
      {"text {}", "text takes the words to show"},
      {"text { 'x', font = 'y' }", "text has no 'font'"},
      {"buttons { 'Go' }", "buttons takes { \"Label\", function } for each"},
      {"buttons { { 'Go' } }", "buttons takes { \"Label\", function } for each"},
      {"screen { title = 'x' }", "screen has no 'title'"},
      {"screen { big(1), big(2) }", "screen holds one big and one buttons at most"},
      {"screen { 5 }", "screen holds big, text and buttons parts"},
      {"screen { menus = { 'Options' } }", "a menu is {"},
      {"screen { menus = { { 'Options', { 'Go' } } } }", "a menu takes"},
  };
  for (const auto& p : kParts)
    CHECK(endsInAlert(std::string("function view()\n  return screen { ") + p.part + " }\nend", "broken/main.lua:2", p.what));
  // Loops in C, each of which would run for minutes to years.
  for (const char* loop : {
           "string.find(string.rep('a', 60), string.rep('a-', 25) .. 'b')",
           "string.match(string.rep('a', 60), string.rep('a*', 25) .. 'b')",
           "string.gsub(string.rep('a', 60), string.rep('a-', 25) .. 'b', '')",
           "for _ in string.gmatch(string.rep('a', 60), string.rep('a?', 40) .. string.rep('a', 60) .. 'b') do end",
           "local t = {} for i = 1, 8000 do t[i] = i end while true do table.insert(t, 1, 0) table.remove(t, 1) end",
           "local a, t = string.rep('x', 60000), {} for i = 1, 4000 do t[i] = i % 2 == 0 and a .. 'a' or a .. 'b' end table.sort(t)",
           "while true do string.find(string.rep('a', 50000), string.rep('a', 20000) .. 'b', 1, true) end",
       }) {
    const auto start = std::chrono::steady_clock::now();
    CHECK(endsInAlert(std::string(loop) + "\n" + show, "broken/main.lua", "It ran "));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (ms > 6000) std::fprintf(stderr, "%.0f ms: %s\n", ms, loop);
    CHECK(ms < 6000);
  }
  // Nothing, as often as you like, is nothing at once.
  {
    AppsCard fine;
    fine.app("fine", "Fine", "local s = string.rep('', math.maxinteger)\nfunction view() return screen { big { #s } } end");
    CardRig r(fine);
    r.open("Fine");
    CHECK(r.at("screen=card:fine"));
  }
  // Deep: C called from Lua called from C, calls in calls, brackets in
  // brackets, and repeats in a pattern.
  CHECK(endsInAlert("local function f(s) return (s:gsub('.', f)) end f('x')\n" + show, "broken/main.lua", "C stack overflow"));
  CHECK(endsInAlert("local function f() return 1 + f() end f()\n" + show, "broken/main.lua", ""));
  CHECK(endsInAlert("x = " + std::string(500, '(') + "1" + std::string(500, ')') + "\n" + show, "broken/main.lua", "C stack overflow"));
  CHECK(endsInAlert("x = " + std::string(500, '{') + std::string(500, '}') + "\n" + show, "broken/main.lua", "C stack overflow"));
  CHECK(endsInAlert("string.find(string.rep('a', 300), string.rep('a?', 200))\n" + show, "broken/main.lua:1", "pattern too complex"));
  // Memory: its own, and the shell's through what it shows.
  CHECK(endsInAlert("local s = string.rep('x', 1e9)\n" + show, "broken/main.lua", ""));
  CHECK(endsInAlert("function view() local b = {} for i = 1, 2000 do b[i] = { 'Go', view } end return screen { buttons(b) } end",
                    "broken/main.lua", "more than 6 buttons"));
  CHECK(endsInAlert("function view() local s = {} for i = 1, 20 do s[i] = text 'x' end return screen(s) end",
                    "broken/main.lua", "more than 8 parts"));
  CHECK(endsInAlert("function view() return screen { big { string.rep('x', 1000) } } end", "broken/main.lua", "text of 1000 bytes"));
  CHECK(endsInAlert("error(42)\n" + show, "broken/main.lua", "It failed, and did not say why."));
  CHECK(endsInAlert("error({})\n" + show, "broken/main.lua", "It failed, and did not say why."));
  // What a script is not given.
  for (const char* n : {"io", "os", "require", "package", "debug", "load", "loadfile", "dofile", "pcall", "xpcall",
                        "setmetatable", "getmetatable", "coroutine", "collectgarbage", "print", "stuck", "system"})
    CHECK(endsInAlert(std::string(n) + ".x = 1\n" + show, "broken/main.lua:1",
                      (std::string("attempt to index a nil value (global '") + n).c_str()));
  // A part changed after it is made, out from under the shell.
  for (const char* change : {"p.menus = 5", "p[1] = 5", "p[1] = nil", "p[1][1] = 5", "p[1][1] = { 'Go' }", "p.part = 'big'",
                             "for k in next, p do p[k] = nil end"}) {
    AppsCard c;
    c.app("sly", "Sly", std::string("local p\nfunction view() p = screen { buttons { { 'Go', function() end } } } return p end\n"
                                    "function change() ") + change + " end\nlocal v = view\n"
                        "function view() local s = v() p[1][1][2] = function() " + change + " end return s end");
    CardRig r(c);
    r.open("Sly");
    tapLowerLeft(r, 0);
    tapLowerLeft(r, 0);
    CHECK(r.at("screen=card:sly") || r.onAlert());
  }
  // Nothing to show, menus with nothing in them, and text that is not
  // text: shown, and the menu opens.
  for (const char* odd : {"function view() return screen {} end", "function view() return screen { menus = { { 'X' } } } end",
                          "function view() return screen { menus = { { '\\x80' } }, text '\\xFF\\n\\xC3', big { '\\xF0\\x9F', caption = '\\xE2' } } end"}) {
    AppsCard c;
    c.app("odd", "\xF0", odd);
    CardRig r(c);
    r.open("odd");
    CHECK(r.at("screen=card:odd"));
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    r.app.draw(s, r.t);
    r.tap(kBarMenu, kBarY);
    r.app.draw(s, r.t);
    tapMenu(r, 0);
    r.app.draw(s, r.t);
  }
  // Counter with bytes changed at random: none brings the App down.
  std::mt19937 rnd(7);
  AppsCard good;
  good.copy("apps/counter");
  for (int k = 0; k < 300; ++k) {
    AppsCard c;
    for (const char* file : {"main.lua", "app.txt"}) {
      const auto& bytes = good.card.files[std::string("/pxos/apps/counter/") + file];
      std::string t(bytes.begin(), bytes.end());
      for (int n = 1 + static_cast<int>(rnd() % 4); n > 0; --n) t[rnd() % t.size()] = static_cast<char>(rnd());
      c.put("counter", file, t);
    }
    CardRig r(c);
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    r.app.draw(s, r.t);
    r.open("counter");
    r.app.draw(s, r.t);
    if (r.at("screen=card:")) tapLowerLeft(r, 0);
    r.app.draw(s, r.t);
    r.key(Key::BottomButton);
  }
}

// `dev apps put` and `remove`: an app's two files, whole, and nothing else.
void test_card_apps_over_serial() {
  AppsCard card;
  dev::AppFiles files(card);
  std::string a;
  bool changed;
  const auto run = [&](const char* line) { return files.run(line, a, changed); };
  CHECK(run("put counter main.lua start") && a == "ui: dev apps put app=counter file=main.lua so_far=0 ok=1" && !changed);
  CHECK(run("put counter main.lua 6869") && run("put counter main.lua 0a"));
  CHECK(run("put counter main.lua end") && changed &&
        a == "ui: dev apps put app=counter file=main.lua bytes=3 crc32=" + [] {
          char hex[16];
          std::snprintf(hex, sizeof(hex), "%08x", ui::crc32(reinterpret_cast<const uint8_t*>("hi\n"), 3));
          return std::string(hex);
        }() + " written=1");
  std::string text;
  CHECK(card.read("counter", "main.lua", text) == CardRead::Read && text == "hi\n");
  // Out of order, not hex, another file, or not an app's: refused.
  CHECK(run("put counter main.lua end") && !changed && a.find("written=0") != std::string::npos);
  run("put counter main.lua start");
  CHECK(run("put counter main.lua 6") && a.find("ok=0") != std::string::npos);
  CHECK(run("put counter main.lua end") && !changed);
  for (const char* line : {"put ../memos main.lua start", "put counter other.txt start", "put counter ../x start",
                           "put Counter main.lua start"})
    CHECK(run(line) && a.find("ok=0") != std::string::npos);
  for (const char* line : {"", "put", "put counter", "put counter main.lua", "put counter main.lua start now", "remove",
                           "remove a b", "erase counter"})
    CHECK(!run(line));
  CHECK(card.card.folders.size() == 3 && card.card.files.size() == 1);
  // Removed: its two files, and the folder if nothing else is in it.
  CHECK(run("remove counter") && changed && card.card.files.empty());
  CHECK(run("remove ..") && !changed && run("remove /pxos/memos") && !changed);
}
