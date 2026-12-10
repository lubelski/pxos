// Card apps' host tests (src/ui/card_apps.h), a part of test_ui.cpp: the
// apps in apps/ on a model card, the launcher with and without them, the
// card's Clock beside the native one, the counter, Expenses, and apps that
// go wrong. Invented expenses only.
#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>

namespace {

// A card with the apps in apps/ on it, and the flash they keep things in.
struct AppsCard {
  fake_card::FakeCard card;
  std::mutex lock;
  bool ready = true;
  store::MemoryFiles files;
  CardAppSource source{card, lock, [this] { return ready; }};

  explicit AppsCard(bool ours = true) {
    card.begin();
    card.mount();
    card.folders.insert("/pxos");
    if (!ours) return;
    for (const auto& e : std::filesystem::recursive_directory_iterator("apps")) {
      if (!e.is_regular_file()) continue;
      std::ifstream in(e.path(), std::ios::binary);
      std::stringstream s;
      s << in.rdbuf();
      put(e.path().parent_path().filename().string(), e.path().filename().string(), s.str());
    }
  }
  void put(const std::string& key, const std::string& file, const std::string& text) {
    card.folders.insert("/pxos/apps");
    card.folders.insert("/pxos/apps/" + key);
    card.files["/pxos/apps/" + key + "/" + file] = std::vector<uint8_t>(text.begin(), text.end());
  }
  void give(App& app) {
    app.setCardApps({&source, &files, testEnv(), nullptr});
    app.scanCardApps(1000);
  }
};

struct CardRig : MemoRig {
  AppsCard& card;
  explicit CardRig(AppsCard& c, const Settings& s = onMonday(), TestStore* st = nullptr) : MemoRig(s, st, nullptr), card(c) {
    card.give(app);
  }
  bool open(const std::string& label) {
    bool found = false;
    app.devOpenApp(label, t += 1000, found);
    return found;
  }
  bool is(const char* w) const { return where().find(w) != std::string::npos; }
  Refresh tapAt(const Rect& r) {
    CHECK(r.h > 0);
    const Point p = app.tapPoint(r);
    return tap(p.x, p.y);
  }
  // What the list's foot says, from the launcher's side: the footer's log
  // is the script's alone, so it is worked out here too.
  double total(const char* wanted) {
    double sum = 0;
    for (const RecordItem& it : app.cardRecords()->all()) {
      double n = 0;
      const std::string cat = it.category == 0 ? "Unfiled" : it.category == 1 ? "Trips" : "Office";
      if ((!wanted || cat == wanted) && fieldNumber(it.values[2], n)) sum += n;
    }
    return sum;
  }
};

// The native Clock and the script one, in two Apps taken through the same
// steps. After each, the refresh asked for and every pixel must be the same.
struct ClockPair {
  Rig native, script;
  const char* config;
  int screens = 0, differ = 0;
  FakeChip nativeChip{&native.t}, scriptChip{&script.t};
  Screen a, b;

  AppsCard card;

  ClockPair(const Settings& s, const char* name) : native(s), script(s), config(name) { card.give(script.app); }
  // Both opened by their names, as a tap on an icon would.
  void open() {
    bool one = false, two = false;
    native.app.devOpenApp("Clock", native.t += 1000, one);
    script.app.devOpenApp("SD Clock", script.t += 1000, two);
    CHECK(one && two && native.at("screen=clock") && script.at("screen=card:clock"));
  }
  void compare(const char* step) {
    for (const RenderMode m : {RenderMode::Mono, RenderMode::Gray4}) {
      Surface sa = a.surface(m), sb = b.surface(m);
      native.app.draw(sa, native.t);
      script.app.draw(sb, script.t);
      ++screens;
      if (a.px == b.px) continue;
      ++differ;
      ++failures;
      std::fprintf(stderr, "script clock differs: %s, %s, %s\n", config, step, renderModeName(m));
    }
    ++checks;
  }
  template <typename F>
  void both(const char* step, F&& f) {
    const Refresh ra = f(native), rb = f(script);
    if (ra != rb) std::fprintf(stderr, "refresh differs: %s, %s: %s, script %s\n", config, step, refreshName(ra), refreshName(rb));
    CHECK(ra == rb);
    CHECK(native.t == script.t);
    // The device draws only when it is asked for a refresh. (The native
    // face reads the clock as it is drawn, the script's view as of the last
    // event, so a draw nothing asked for could differ.)
    if (ra != Refresh::None) compare(step);
  }
  void tick(const char* step, uint32_t ms) {
    both(step, [ms](Rig& r) { return r.app.tick(r.t += ms); });
  }
  void run();
};

void ClockPair::run() {
  open();
  compare("opened");
  const auto title = [](Rig& r) {
    const Point p = r.app.tapPoint({10, 10, 20, 20});
    return r.tap(p.x, p.y);
  };
  const auto item = [](int k) { return [k](Rig& r) { return tapMenu(r, k); }; };
  const auto button = [](int k) { return [k](Rig& r) { return tapButton(r, k); }; };
  const auto face = [](Rig& r) {
    const Point p = r.app.tapPoint({200, 200, 20, 20});
    return r.tap(p.x, p.y);
  };
  const auto key = [](Key k) { return [k](Rig& r) { return r.key(k); }; };
  tick("the same minute", 10);
  tick("the next minute", 60000);
  tick("ten o'clock", 60000 * 18);
  tick("after ten", 60000);
  both("the face tapped", face);
  both("the menu", title);
  tick("a minute under the menu", 60000);
  both("the menu closed", face);
  both("the menu again", title);
  both("Set Time", item(0));
  tick("a minute under Set Time", 60000);
  both("Set Time spun", [](Rig& r) {
    // The up spinner, from where OK is.
    Rect up = r.app.overlayButtonAt(0);
    up.x += 344;
    up.y -= 250;
    const Point p = r.app.tapPoint(up);
    return r.tap(p.x, p.y);
  });
  CHECK(native.app.clockMs(native.t) == script.app.clockMs(script.t));
  both("Set Time OK", button(0));
  both("the menu 3", title);
  both("Set Date", item(1));
  both("Set Date OK", button(0));
  both("the menu 4", title);
  both("About", item(2));
  both("About done", button(0));
  // The keyboard over it (or the strip beside it), and a key.
  const bool right = native.app.orientation() == Orientation::RightEdgeUp;
  const Key keyboardKey = right ? Key::RightButton : Key::LeftButton, rotateKey = right ? Key::LeftButton : Key::RightButton;
  both("the keyboard", key(keyboardKey));
  if (native.app.orientation() != Orientation::RightEdgeDown)
    both("a key", [](Rig& r) { return turned(r.app.orientation()) ? tapSeen(r, 503, 72) : r.tap(52, 556); });
  tick("a minute over the keyboard", 60000);
  both("the menu over the keyboard", title);
  both("Set Time over the keyboard", item(0));
  both("cancelled", button(1));
  both("the keyboard closed", key(keyboardKey));
  both("turned", key(rotateKey));
  tick("a minute turned", 60000);
  both("turned back", key(native.app.orientation() == Orientation::RightEdgeUp ? Key::LeftButton : Key::RightButton));
  // The timer going off over it.
  both("a timer started", [](Rig& r) { return r.app.startTimer(30, r.t += 10, "test"); });
  tick("the timer goes off", 31000);
  both("its OK", button(0));
  // Light sleep, an hour of it.
  both("asleep", [](Rig& r) {
    r.app.sleep(r.t += 1000, 80);
    return Refresh::None;
  });
  both("awake", [](Rig& r) {
    r.t += 3600000;
    return r.app.wake(r.t, r.app.clockMs(r.t));
  });
  tick("a minute after", 60000);
  // A deep sleep's wake is a boot: the script one's is to the launcher.
  native.app.sleep(native.t, 80);
  script.app.sleep(script.t, 80);
  CHECK(native.app.resumeState(native.t).screen == 9 && script.app.resumeState(script.t).screen == 0);
}

void test_card_clock() {
  struct {
    const char* name;
    Settings s;
  } configs[] = {
      {"upright", heldAs(Orientation::Upright)},
      {"right edge up", heldAs(Orientation::RightEdgeUp)},
      {"right edge down", heldAs(Orientation::RightEdgeDown)},
      {"upright, a border", withBorder()},
      {"right edge up, a border", withBorder(heldAs(Orientation::RightEdgeUp))},
      {"upright, 5-way", navigatorAs()},
      {"right edge down, 5-way", navigatorAs(Orientation::RightEdgeDown)},
  };
  int screens = 0, differ = 0;
  for (auto& c : configs) {
    c.s.buttons[static_cast<int>(Control::LeftButton)] = ButtonAction::Keyboard;
    c.s.buttons[static_cast<int>(Control::RightButton)] = ButtonAction::Rotation;
    ClockPair p(c.s, c.name);
    p.run();
    screens += p.screens;
    differ += p.differ;
    // The clock chip without a time: the face says so, and Set Time… asks
    // for the time, then the date.
    ClockPair u(c.s, c.name);
    u.nativeChip.state = u.scriptChip.state = ChipTime::NotSet;
    u.native.app.useClockChip(&u.nativeChip, u.native.t);
    u.script.app.useClockChip(&u.scriptChip, u.script.t);
    tapButton(u.native, 1);
    tapButton(u.script, 1);
    u.open();
    u.compare("not set");
    u.tick("a minute not set", 60000);
    u.both("the menu, not set", [](Rig& r) {
      const Point q = r.app.tapPoint({10, 10, 20, 20});
      return r.tap(q.x, q.y);
    });
    u.both("Set Time, not set", [](Rig& r) { return tapMenu(r, 0); });
    u.both("the time", [](Rig& r) { return tapButton(r, 0); });
    u.both("the date", [](Rig& r) { return tapButton(r, 0); });
    u.tick("a minute now set", 60000);
    screens += u.screens;
    differ += u.differ;
  }
  // Every minute of a day and more: the refresh each time, and the screen
  // at some.
  {
    ClockPair d(testDefaults(), "a day");
    d.open();
    d.compare("a day");
    for (int i = 0; i < 1500; ++i) {
      const Refresh ra = d.native.app.tick(d.native.t += 60000), rb = d.script.app.tick(d.script.t += 60000);
      CHECK(ra == rb && ra != Refresh::None);
      if (i % 11 == 0) d.compare("a day");
    }
    screens += d.screens;
    differ += d.differ;
  }
  std::printf("  card clock: %d screens compared with the native one, %d differ\n", screens, differ);
}

}  // namespace

// --- The launcher ---------------------------------------------------------------

void test_card_launcher() {
  CHECK(validCardAppKey("expenses") && validCardAppKey("bad-loop") && validCardAppKey("a1"));
  for (const char* k : {"", "Expenses", "._clock", ".DS_Store", "a b", "../memos", "thirteen-char", "x/y"})
    CHECK(!validCardAppKey(k));
  CHECK(cardAppLabel("expenses") == "SD Expenses");

  // Without a card, with a card that has no apps folder, and with an empty
  // one: the launcher as it is, pixel for pixel.
  Rig plain(onMonday());
  Screen a, b;
  Surface sa = a.surface(RenderMode::Mono);
  plain.app.draw(sa, plain.t);
  for (int k = 0; k < 3; ++k) {
    AppsCard none(false);
    if (k == 0) none.ready = false;
    if (k == 2) none.card.folders.insert("/pxos/apps");
    CardRig r(none);
    CHECK(r.app.cardAppCount() == 0);
    Surface sb = b.surface(RenderMode::Mono);
    r.app.draw(sb, r.t);
    CHECK(a.px == b.px);
  }

  // With apps: after the built-in ones, in every category. Nothing about
  // them reaches the launcher's categories.
  AppsCard card;
  card.put("not an app", "main.lua", "x");
  card.put("._clock", "main.lua", "x");
  TestStore st;
  CardRig r(card, onMonday(), &st);
  CHECK(r.app.cardAppCount() == 9);
  CHECK(!logged("not an app") && !logged("._clock"));
  renderBoth(r.app, r.t, "cards-launcher");
  for (int k = 0; k < 5; ++k) {
    r.key(Key::BottomButton);
    CHECK(r.at("screen=launcher"));
    if (k == 0) renderBoth(r.app, r.t, "cards-launcher-category");
  }
  for (const auto& [name, bytes] : st.files.files) {
    const std::string text(bytes.begin(), bytes.end());
    CHECK(text.find("expenses") == std::string::npos && text.find("SD ") == std::string::npos);
  }
  // The card taken out: they go. Put back: they are there.
  card.ready = false;
  CHECK(r.app.scanCardApps(r.t) == Refresh::Fast && r.app.cardAppCount() == 0);
  card.ready = true;
  CHECK(r.app.scanCardApps(r.t) == Refresh::Fast && r.app.cardAppCount() == 9);

  // Tapped open: the icon pressed, then the app. In All, after the eleven
  // built in: the twelfth is SD Bad-depth, so the sixteenth, by its name.
  {
    AppsCard one(false);
    one.put("counter", "main.lua", std::string(card.card.files["/pxos/apps/counter/main.lua"].begin(),
                                               card.card.files["/pxos/apps/counter/main.lua"].end()));
    CardRig t(one);
    CHECK(t.tap(kCell(3), kRow(2)) == Refresh::Fast);
    CHECK(logged("ui: press app=SD Counter"));
    renderBoth(t.app, t.t, "cards-launcher-pressed");
    CHECK(t.after() == Refresh::Fast && t.at("screen=card:counter page=1/1 overlay=none"));
    // The card out while it is open: it goes on.
    one.ready = false;
    t.app.scanCardApps(t.t);
    CHECK(tapLowerLeft(t, 1) == Refresh::Fast && t.at("screen=card:counter"));
    t.key(Key::BottomButton);
    CHECK(t.at("screen=launcher") && t.app.cardAppCount() == 0 && !t.app.scriptVm());
  }
  // A folder with nothing in it, and a field list that is not one.
  AppsCard broken(false);
  broken.card.folders.insert("/pxos/apps");
  broken.card.folders.insert("/pxos/apps/empty");
  broken.put("words", "app.txt", "this is not a field list\n");
  broken.put("big", "main.lua", std::string(kMaxCardAppFile + 1, ' '));
  CardRig e(broken);
  for (const char* name : {"SD Empty", "SD Words", "SD Big"}) {
    CHECK(e.open(name) && e.at("screen=launcher page=1/1 overlay=alert"));
    tapButton(e, 0);
    CHECK(e.at("screen=launcher page=1/1 overlay=none"));
  }
  CHECK(!e.open("SD Nothing"));
}

// --- The counter ------------------------------------------------------------------

void test_card_counter() {
  AppsCard card;
  {
    CardRig r(card);
    CHECK(r.open("SD Counter") && r.at("screen=card:counter page=1/1 overlay=none"));
    // It costs flash nothing until there is something to keep.
    CHECK(card.files.files.empty());
    Point p = {};
    CHECK(r.app.cardAppTap(p));
    for (int i = 0; i < 100; ++i) CHECK(r.tap(p.x, p.y) == Refresh::Fast);
    renderBoth(r.app, r.t, "cards-counter");
    CHECK(r.app.scriptVm()->peakBytes() < 64 * 1024);
    CHECK(r.key(Key::BottomButton) == Refresh::Full);
    CHECK(!r.app.scriptVm() && card.files.files.size() == 1 && card.files.exists("counter.state"));
    // A minute, a tap and a refresh with none open.
    r.app.tick(r.t += 60000);
  }
  // In another App, where it was. Asleep, it is saved and goes on.
  CardRig r(card);
  r.open("SD Counter");
  tapLowerLeft(r, 1);
  r.app.sleep(r.t += 1000, 80);
  std::vector<uint8_t> state;
  CHECK(card.files.read("counter.state", state) && std::string(state.begin(), state.end()) == "n1:n3:101");
  r.app.wake(r.t += 1000, r.app.clockMs(r.t));
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);
  // Options > Reset, and About under it.
  r.tap(kBarMenu, kBarY);
  renderBoth(r.app, r.t, "cards-counter-menu");
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 1);
  CHECK(r.is("overlay=alert"));
  tapButton(r, 0);
  // Straight to another card app: the counter is closed on the way.
  CHECK(r.open("SD Clock") && r.at("screen=card:clock") && logged("ui: card app=counter closed"));
  CHECK(card.files.read("counter.state", state) && std::string(state.begin(), state.end()) == "n1:n1:0");
}

// --- Expenses -----------------------------------------------------------------------

void test_card_expenses() {
  AppsCard card;
  char text[40];
  {
    CardRig r(card);
    CHECK(r.open("SD Expenses") && r.at("screen=card:expenses page=1/1 overlay=none"));
    CHECK(r.app.fillCardApp(12) == 12);
    renderBoth(r.app, r.t, "cards-expenses");
    // The total is the script's, of what is showing: compared with one
    // worked out here, by drawing the same list with that text.
    const auto says = [&](const char* category) {
      std::snprintf(text, sizeof(text), "Total %.2f", r.total(category));
      return r.app.cardFoot() == text;
    };
    CHECK(says(nullptr));
    // Each category from the title row's picker: All, Office, Trips,
    // Unfiled, and no Edit Categories….
    const auto pick = [&](int item) {
      r.tap(450, 26);
      CHECK(r.is("overlay=popup"));
      const Point p = r.app.tapPoint(r.app.popupItemRect(item));
      r.tap(p.x, p.y);
      CHECK(r.is("overlay=none"));
    };
    pick(2);
    CHECK(r.app.cardShowing() == "Trips" && says("Trips") && r.is("category=\"Trips\""));
    renderBoth(r.app, r.t, "cards-expenses-trips");
    pick(1);
    CHECK(r.app.cardShowing() == "Office" && says("Office"));
    pick(3);
    CHECK(r.app.cardShowing() == "Unfiled" && says("Unfiled"));
    pick(0);
    CHECK(says(nullptr));
    // A box ticked in the list, a hundred times, is where it was.
    Point p = {};
    CHECK(r.app.cardAppTap(p));
    const store::Text was = r.app.cardRecords()->all()[static_cast<size_t>(r.app.cardRecords()->list(true, 0)[0])].values[5];
    for (int i = 0; i < 100; ++i) CHECK(r.tap(p.x, p.y) == Refresh::Fast);
    CHECK(r.app.cardRecords()->all()[static_cast<size_t>(r.app.cardRecords()->list(true, 0)[0])].values[5] == was);
    // A new one: the form, the keyboard on its first typed field, which is
    // the amount.
    tapLowerLeft(r, 0);
    CHECK(r.is("screen=card:expenses:edit") && r.is("kb=numbers"));
    for (const char c : std::string("25")) r.press(keyOf(c));
    renderBoth(r.app, r.t, "cards-expenses-new");
    const double before = r.total(nullptr);
    tapLowerLeft(r, 0);
    CHECK(r.at("screen=card:expenses page=1/"));
    CHECK(r.total(nullptr) == before + 25 && says(nullptr));
    // Its form, a choice and the date.
    r.tapAt(r.app.recordListRowAt(0));
    CHECK(r.is("screen=card:expenses:edit"));
    renderBoth(r.app, r.t, "cards-expenses-edit");
    r.tapAt(r.app.recordFieldAt(1));
    CHECK(r.is("overlay=popup"));
    const Point q = r.app.tapPoint(r.app.popupItemRect(3));
    r.tap(q.x, q.y);
    r.tapAt(r.app.recordFieldAt(0));
    const Point d = r.app.tapPoint(r.app.popupItemRect(1));
    r.tap(d.x, d.y);
    CHECK(r.is("overlay=set_date"));
    tapButton(r, 0);
    CHECK(r.is("overlay=none"));
    // Deleted.
    const int n = r.app.cardRecords()->count();
    tapLowerLeft(r, 1);
    CHECK(r.is("overlay=confirm_delete"));
    tapButton(r, 0);
    CHECK(r.at("screen=card:expenses page=1/") && r.app.cardRecords()->count() == n - 1 && says(nullptr));
    // Left in the middle of a form, by Home: saved.
    r.tapAt(r.app.recordListRowAt(1));
    r.tapAt(r.app.recordFieldAt(5));
    r.key(Key::BottomButton);
    CHECK(r.at("screen=launcher") && !r.app.cardRecords() && !r.app.scriptVm());
    CHECK(card.files.files.size() == 1 && card.files.exists("expenses.db"));
  }
  // Again, in another App: they are all there.
  CardRig r(card);
  r.open("SD Expenses");
  CHECK(r.app.cardRecords()->count() == 12);
  // Asleep in the form.
  r.tapAt(r.app.recordListRowAt(0));
  r.app.sleep(r.t += 1000, 80);
  CHECK(r.app.resumeState(r.t).screen == 0);
  r.app.wake(r.t += 1000, r.app.clockMs(r.t));
  CHECK(r.is("screen=card:expenses:edit"));
  r.key(Key::BottomButton);
  // Turned, and from a list with no script: no foot.
  {
    card.card.files.erase("/pxos/apps/expenses/main.lua");
    CardRig w(card, heldAs(Orientation::RightEdgeUp));
    w.open("SD Expenses");
    CHECK(w.at("screen=card:expenses page=1/") && w.app.cardFoot().empty());
    renderBoth(w.app, w.t, "cards-turned-expenses");
  }
  // A footer that goes wrong closes the app, with an alert.
  card.put("expenses", "main.lua", "function footer() for r in records() do if r.amount > 0 then return r.x.y end end return '' end");
  CardRig w(card);
  w.open("SD Expenses");
  CHECK(w.at("screen=launcher page=1/1 overlay=alert") && !w.app.cardRecords());
  CHECK(card.files.exists("expenses.db"));
  // What it is given is a copy, and is all it is given.
  card.put("expenses", "main.lua", R"(
function footer()
  local n = 0
  for r in records() do
    n = n + 1
    assert(type(r.date) == "string" and type(r.claimed) == "boolean" and math.type(r.amount) == "float", "types")
    assert(r.id == nil and r.category == nil)
    r.amount = 0
  end
  for r in records() do assert(r.amount ~= 0) end
  return "Count " .. n
end
)");
  CardRig c(card);
  c.open("SD Expenses");
  CHECK(c.at("screen=card:expenses") && c.app.cardFoot() == "Count 12");
  // A card app's records are nobody else's.
  card.put("nosy", "main.lua", "function view() for r in records() do end end");
  card.give(c.app);
  c.open("SD Nosy");
  CHECK(c.is("overlay=alert") && logged("this app has no records"));
}

// --- Apps that go wrong ---------------------------------------------------------------

namespace {
// Opens `source` as an app, taps its first button if `tap`, and expects an
// alert that says `what`, at `where`.
bool endsInAlert(const std::string& source, const char* where, const char* what, bool tap = false) {
  AppsCard card(false);
  card.put("broken", "main.lua", source);
  CardRig r(card);
  r.open("SD Broken");
  if (tap) {
    CHECK(r.at("screen=card:broken"));
    tapLowerLeft(r, 0);
  }
  const bool ok = r.at("screen=launcher page=1/1 overlay=alert") && !r.app.scriptVm() &&
                  logged((std::string("at=\"") + where + "\" what=\"" + what).c_str());
  if (!ok) dumpLog("card app=broken");
  return ok;
}
}  // namespace

void test_card_bad_apps() {
  // The ones made for the device's self-test.
  for (const char* key : {"Bad-error", "Bad-loop", "Bad-memory", "Bad-match", "Bad-depth", "Bad-stuck"}) {
    AppsCard card;
    CardRig r(card);
    const auto start = std::chrono::steady_clock::now();
    CHECK(r.open(std::string("SD ") + key));
    Point p = {};
    if (r.app.cardAppTap(p)) r.tap(p.x, p.y);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    CHECK(r.at("screen=launcher page=1/1 overlay=alert") && ms < 3000);
    renderBoth(r.app, r.t, (std::string("cards-") + key).c_str());
    // Done, and all is as it was: another app opens.
    tapButton(r, 0);
    CHECK(r.at("screen=launcher page=1/1 overlay=none"));
    CHECK(r.open("SD Clock") && r.at("screen=card:clock"));
  }

  const std::string show = "function view() return screen { big { '0' }, buttons { { 'Go', go } } } end\n";
  CHECK(endsInAlert("function go()\n  local n = state.count + 1\nend\n" + show, "broken/main.lua:2",
                    "attempt to perform arithmetic on a nil value (field 'count')", true));
  CHECK(endsInAlert("function go()\n  while true do end\nend\n" + show, "broken/main.lua:2", "It ran for too long", true));
  CHECK(endsInAlert("while true do end\n" + show, "broken/main.lua:1", "It ran for too long"));
  CHECK(endsInAlert("function view()\n  retrun 1\nend\n", "broken/main.lua:2", "syntax error"));
  CHECK(endsInAlert("", "broken/main.lua", "there is no view()"));
  CHECK(endsInAlert("function view() return 5 end", "broken/main.lua", "view() did not return a screen"));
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
    CHECK(endsInAlert(std::string(loop) + "\n" + show, "broken/main.lua:1", "It ran for too long") ||
          endsInAlert(std::string(loop) + "\n" + show, "broken/main.lua", "not enough memory"));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (ms > 6000) std::fprintf(stderr, "%.0f ms: %s\n", ms, loop);
    CHECK(ms < 6000);
  }
  // Nothing, as often as you like, is nothing at once.
  {
    AppsCard card(false);
    card.put("fine", "main.lua", "local s = string.rep('', math.maxinteger)\nfunction view() return screen { big { #s } } end");
    CardRig r(card);
    r.open("SD Fine");
    CHECK(r.at("screen=card:fine"));
  }
  // Deep: C called from Lua called from C, calls in calls, brackets in
  // brackets, and repeats in a pattern.
  CHECK(endsInAlert("local function f(s) return (s:gsub('.', f)) end f('x')\n" + show, "broken/main.lua", "C stack overflow"));
  CHECK(endsInAlert("local function f() return 1 + f() end f()\n" + show, "broken/main.lua", ""));
  CHECK(endsInAlert("x = " + std::string(500, '(') + "1" + std::string(500, ')') + "\n" + show, "broken/main.lua", "C stack overflow"));
  CHECK(endsInAlert("x = " + std::string(500, '{') + std::string(500, '}') + "\n" + show, "broken/main.lua", "C stack overflow"));
  CHECK(endsInAlert("string.find(string.rep('a', 300), string.rep('a?', 200))\n" + show, "broken/main.lua:1", "pattern too complex"));
  // Memory: its own, and the shell's through what it shows or keeps.
  CHECK(endsInAlert("local s = string.rep('x', 1e9)\n" + show, "broken/main.lua:1", "") ||
        endsInAlert("local s = string.rep('x', 1e9)\n" + show, "broken/main.lua", ""));
  CHECK(endsInAlert("function view() local b = {} for i = 1, 2000 do b[i] = { 'Go', view } end return screen { buttons(b) } end",
                    "broken/main.lua", "more than 8 buttons"));
  CHECK(endsInAlert("function view() return screen { big { string.rep('x', 1000) } } end", "broken/main.lua", "text of 1000 bytes"));
  CHECK(endsInAlert("error(42)\n" + show, "broken/main.lua", "It failed."));
  CHECK(endsInAlert("error({})\n" + show, "broken/main.lua", "It failed."));
  CHECK(endsInAlert("error(string.rep('long ', 1000))\n" + show, "broken/main.lua:1", "long long"));
  // What a script is not given.
  for (const char* n : {"io", "os", "require", "package", "debug", "load", "loadfile", "dofile", "pcall", "xpcall",
                        "setmetatable", "getmetatable", "coroutine", "collectgarbage", "print"})
    CHECK(endsInAlert(std::string(n) + ".x = 1\n" + show, "broken/main.lua:1",
                      (std::string("attempt to index a nil value (global '") + n).c_str()));
  // A script with nothing to show, menus with nothing in them, and text
  // that is not text: shown, and the menu opens.
  for (const char* odd : {"function view() return screen {} end", "name = '' function view() return screen { menus = { { 'X' } } } end",
                          "function view() return screen { title = '\\xFF\\xC3', menus = { { '\\x80' } }, big { '\\xF0\\x9F', caption = '\\xE2' } } end"}) {
    AppsCard card(false);
    card.put("odd", "main.lua", odd);
    CardRig r(card);
    r.open("SD Odd");
    CHECK(r.at("screen=card:odd"));
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    r.app.draw(s, r.t);
    r.tap(kBarMenu, kBarY);
    r.app.draw(s, r.t);
    tapMenu(r, 0);
    r.app.draw(s, r.t);
  }
  // The apps here with bytes changed at random: none brings the App down.
  std::mt19937 rnd(7);
  const AppsCard good;
  for (int k = 0; k < 300; ++k) {
    AppsCard card(false);
    for (const char* key : {"counter", "expenses"})
      for (const char* file : {"main.lua", "app.txt"}) {
        const auto it = good.card.files.find(std::string("/pxos/apps/") + key + "/" + file);
        if (it == good.card.files.end()) continue;
        std::string t(it->second.begin(), it->second.end());
        for (int n = 1 + static_cast<int>(rnd() % 4); n > 0; --n) t[rnd() % t.size()] = static_cast<char>(rnd());
        card.put(key, file, t);
      }
    CardRig r(card);
    for (const char* label : {"SD Counter", "SD Expenses"}) {
      r.open(label);
      r.app.fillCardApp(3);
      Screen sc;
      Surface s = sc.surface(RenderMode::Mono);
      r.app.draw(s, r.t);
      Point p = {};
      if (r.app.cardAppTap(p)) r.tap(p.x, p.y);
      tapLowerLeft(r, 0);
      r.app.draw(s, r.t);
      r.key(Key::BottomButton);
    }
  }
}
