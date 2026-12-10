// Script apps' host tests (src/ui/app_script.cpp, src/ui/script_vm.cpp), a
// part of test_ui.cpp: the script Clock beside the native one, the counter,
// and scripts that go wrong.
#pragma once

#include <chrono>

namespace {

// apps/<key>/main.lua; the tests run from the repository's root.
std::string appSource(const char* key) {
  const std::string path = std::string("apps/") + key + "/main.lua";
  std::FILE* f = std::fopen(path.c_str(), "rb");
  CHECK(f != nullptr);
  std::string s;
  char buf[4096];
  for (size_t n; f && (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) s.append(buf, n);
  if (f) std::fclose(f);
  return s;
}

// The native Clock and the script one, in two Apps taken through the same
// steps. After each, the refresh asked for and every pixel must be the same.
struct ClockPair {
  Rig native, script;
  const char* config;
  int screens = 0, differ = 0;
  FakeChip nativeChip{&native.t}, scriptChip{&script.t};
  Screen a, b;

  ClockPair(const Settings& s, const char* name) : native(s), script(s), config(name) {
    script.app.addScriptApp("clock", appSource("clock"));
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
  // Opened: the native one from the launcher or, turned, by its name; the
  // script by its key.
  bool found = false;
  native.app.devOpenApp("Clock", native.t += 1000, found);
  script.app.openScriptApp("clock", script.t += 1000);
  CHECK(found && native.at("screen=clock") && script.at("screen=script:clock"));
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
  // Deep sleep: a new App from the sleep record.
  native.app.sleep(native.t, 80);
  script.app.sleep(script.t, 80);
  {
    const ResumeState sa = native.app.resumeState(native.t), sb = script.app.resumeState(script.t);
    ClockPair woken(native.app.settings(), config);
    woken.script.app.setScriptOpenAtSleep(script.app.scriptOpenAtSleep());
    woken.native.app.restore(sa, woken.native.t, sa.clockMs + 7200000);
    woken.script.app.restore(sb, woken.script.t, sb.clockMs + 7200000);
    CHECK(woken.native.at("screen=clock") && woken.script.at("screen=script:clock"));
    woken.compare("after a deep sleep");
    woken.tick("a minute after a deep sleep", 60000);
    woken.both("home", key(Key::BottomButton));
    CHECK(woken.script.at("screen=launcher"));
    screens += woken.screens;
    differ += woken.differ;
  }
}

void test_script_clock() {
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
    bool found;
    u.native.app.devOpenApp("Clock", u.native.t += 1000, found);
    u.script.app.openScriptApp("clock", u.script.t += 1000);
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
    bool found;
    d.native.app.devOpenApp("Clock", d.native.t += 1000, found);
    d.script.app.openScriptApp("clock", d.script.t += 1000);
    d.compare("a day");
    for (int i = 0; i < 1500; ++i) {
      const Refresh ra = d.native.app.tick(d.native.t += 60000), rb = d.script.app.tick(d.script.t += 60000);
      CHECK(ra == rb && ra != Refresh::None);
      if (i % 11 == 0) d.compare("a day");
    }
    screens += d.screens;
    differ += d.differ;
  }
  std::printf("  script clock: %d screens compared with the native one, %d differ\n", screens, differ);

  Rig r;
  r.app.addScriptApp("clock", appSource("clock"));
  CHECK(r.app.openScriptApp("clock", r.t) == Refresh::Fast);
  renderBoth(r.app, r.t, "script-clock");
}

void test_script_counter() {
  Rig r;
  r.app.addScriptApp("counter", appSource("counter"));
  CHECK(r.app.openScriptApp("counter", r.t) == Refresh::Fast);
  CHECK(r.at("screen=script:counter page=1/1 overlay=none"));
  CHECK(r.app.scriptVm()->peakBytes() < 64 * 1024);
  renderBoth(r.app, r.t, "script-counter-0");
  for (int i = 0; i < 12; ++i) CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
  renderBoth(r.app, r.t, "script-counter");
  // A minute changes nothing it shows.
  CHECK(r.app.tick(r.t += 60000) == Refresh::None);
  // Options > Preferences…, made from its `prefs`: Step, 5.
  r.tap(kBarMenu, kBarY);
  renderBoth(r.app, r.t, "script-counter-menu");
  CHECK(tapMenu(r, 1) == Refresh::Fast);
  CHECK(r.at("screen=script:counter page=1/1 overlay=app_prefs"));
  renderBoth(r.app, r.t, "script-counter-prefs");
  tapRow(r, 0);
  const Point five = r.app.tapPoint(r.app.popupItemRect(1));
  r.tap(five.x, five.y);
  tapButton(r, 0);
  CHECK(logged("ui: app prefs app=counter step=5 why=ok"));
  CHECK(r.app.settingsFileText().find("counter-step: 5") != std::string::npos);
  for (int i = 0; i < 3; ++i) tapLowerLeft(r, 0);  // 12 - 15
  renderBoth(r.app, r.t, "script-counter-negative");
  // Home keeps its state; opened again, and in another App, it is there.
  r.key(Key::BottomButton);
  CHECK(r.at("screen=launcher"));
  CHECK(r.app.scriptVm() == nullptr);
  std::string key, state;
  CHECK(r.app.takeScriptState(key, state) && key == "counter" && state == "n1:n2:-3");
  CHECK(!r.app.takeScriptState(key, state));
  r.app.openScriptApp("counter", r.t += 1000);
  tapLowerLeft(r, 1);
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(r.app.takeScriptState(key, state) && state == "n1:n1:2");
  {
    Rig w;
    w.app.addScriptApp("counter", appSource("counter"), state);
    AppPrefs p = w.app.appPrefs();
    p.set(p.find("counter"), 0, 2);
    w.app.setAppPrefs(p);
    w.app.openScriptApp("counter", w.t);
    tapLowerLeft(w, 1);  // 2 + 10
    w.app.sleep(w.t, 80);
    CHECK(w.app.takeScriptState(key, state) && state == "n1:n2:12");
    w.app.wake(w.t + 1000, w.app.clockMs(w.t));
    // Options > Reset.
    w.tap(kBarMenu, kBarY);
    CHECK(tapMenu(w, 0) == Refresh::Fast);
    w.key(Key::BottomButton);
    CHECK(w.app.takeScriptState(key, state) && state == "n1:n1:0");
  }
  // A number too wide for the large figures takes the medium ones.
  {
    Rig w;
    w.app.addScriptApp("counter", appSource("counter"), "n1:n9:-12345678");
    w.app.openScriptApp("counter", w.t);
    renderBoth(w.app, w.t, "script-counter-wide");
  }
  // Turned, and above the keyboard.
  {
    Rig w(heldAs(Orientation::RightEdgeUp));
    w.app.addScriptApp("counter", appSource("counter"), "n1:n2:42");
    w.app.openScriptApp("counter", w.t);
    CHECK(tapLowerLeft(w, 1) == Refresh::Fast);
    renderBoth(w.app, w.t, "script-turned-counter");
  }
  r.app.openScriptApp("counter", r.t += 1000);
  r.tap(kBarKeyboard, kBarY);
  CHECK(tapLowerLeft(r, 1) == Refresh::Fast);
  renderBoth(r.app, r.t, "script-counter-keyboard");
}

// A third app, to see what one more needs: Dice, with nothing added to the
// firmware for it.
constexpr const char* kDice = R"(name = "Dice"
prefs = { { key = "sides", label = "Sides:", choices = { "6", "20", "100" } } }

local function roll() state.n = math.random(1, math.tointeger(pref.sides)) end

function view()
  return screen { big { state.n or "−", caption = "1 to " .. pref.sides }, buttons { { "Roll", roll } } }
end
)";

void test_script_dice() {
  Rig r;
  r.app.addScriptApp("dice", kDice);
  CHECK(r.app.openScriptApp("dice", r.t) == Refresh::Fast);
  for (int i = 0; i < 20; ++i) tapLowerLeft(r, 0);
  renderBoth(r.app, r.t, "script-dice");
  r.key(Key::BottomButton);
  std::string key, state;
  CHECK(r.app.takeScriptState(key, state) && key == "dice" && state.rfind("n1:n1:", 0) == 0);
}

// A script that goes wrong ends in an alert on the launcher that names
// where; nothing else of the App is touched.
struct Broken {
  Rig r;
  // Opens `source` and, unless that fails, taps its first button.
  explicit Broken(const std::string& source, bool tap = false) {
    r.app.addScriptApp("broken", source);
    const Refresh opened = r.app.openScriptApp("broken", r.t += 1000);
    if (tap) {
      CHECK(opened == Refresh::Fast && r.at("screen=script:broken"));
      CHECK(tapLowerLeft(r, 0) == Refresh::Full);
    } else {
      CHECK(opened == Refresh::Full);
    }
    CHECK(r.at("screen=launcher page=1/1 overlay=alert"));
    CHECK(r.app.scriptVm() == nullptr);
  }
  bool said(const char* at, const char* what) const {
    return logged((std::string("ui: script error app=broken at=") + at + " what=\"" + what).c_str());
  }
};

void test_script_errors() {
  const std::string show = "function view() return screen { big { '0' }, buttons { { 'Go', go } } } end\n";
  // A runtime error in a handler.
  {
    Broken b("name = 'Broken'\nfunction go()\n  local n = state.count + 1\nend\n" + show, true);
    CHECK(b.said("broken/main.lua:3", "attempt to perform arithmetic on a nil value (field 'count')"));
    renderBoth(b.r.app, b.r.t, "script-error");
    // Done, and the launcher is as it was.
    tapButton(b.r, 0);
    CHECK(b.r.at("screen=launcher page=1/1 overlay=none"));
    b.r.tap(kCell(1), kRow(0));
    b.r.after();
    CHECK(b.r.at("screen=clock"));
  }
  // One that never ends: in a handler, as it loads, and in view().
  {
    const auto start = std::chrono::steady_clock::now();
    Broken b("function go()\n  while true do\n  end\nend\n" + show, true);
    CHECK(b.said("broken/main.lua:2", "It ran for too long") || b.said("broken/main.lua:3", "It ran for too long"));
    renderBoth(b.r.app, b.r.t, "script-endless");
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    CHECK(ms < 5000);
  }
  CHECK(Broken("local n = 0\nwhile true do n = n + 1 end\n" + show).said("broken/main.lua:2", "It ran"));
  CHECK(Broken("function view()\n  for i = 1, math.huge do end\nend\n").said("broken/main.lua:2", "It ran"));
  // A mistake the compiler finds, and things the parts refuse, at the line
  // of the part.
  CHECK(Broken("function view()\n  retrun 1\nend\n").said("broken/main.lua:2", "syntax error"));
  CHECK(Broken("function view()\n  return screen {\n    big { '1', units = 'am' } }\nend").said("broken/main.lua:3", "big has no 'units'"));
  CHECK(Broken("function view() return screen { buttons { { 'Go', nil } } } end").said("broken/main.lua:1", "buttons takes"));
  CHECK(Broken("function view() return screen { 'hello' } end").said("broken/main.lua:1", "screen holds"));
  // No line to name.
  CHECK(Broken("name = 'x'").said("broken/main.lua", "there is no view()"));
  CHECK(Broken("function view() return 5 end").said("broken/main.lua", "view() did not return a screen"));
  // Parts made by hand, or changed after they were checked.
  Broken("function view() return { part = 'screen', menus = { 1 } } end");
  Broken("function view() local s = screen { big { '1' } } s[1] = 5 s.menus = { { 'A', 'x' } } return s end");
  // All the memory, and calls without end. Neither names a line.
  CHECK(Broken("local t = {}\nfor i = 1, 1e6 do t[i] = ('x'):rep(1000) .. i end\n" + show).said("broken/main.lua", "not enough memory"));
  CHECK(Broken("local function f() return 1 + f() end\nf()\n" + show).said("broken/main.lua", ""));
  // What a script is not given.
  for (const char* n : {"io", "os", "require", "package", "debug", "load", "loadfile", "dofile", "pcall", "setmetatable",
                        "coroutine", "collectgarbage"}) {
    Broken b(std::string(n) + ".x = 1");
    CHECK(logged((std::string("attempt to index a nil value (global '") + n).c_str()));
  }
  // An error as a minute passes.
  {
    Rig r;
    r.app.addScriptApp("late", "local n = 0\nfunction minute() n = n + 1\n  if n == 2 then error('two') end end\n"
                               "function view() return screen { big { n } } end");
    r.app.openScriptApp("late", r.t);
    CHECK(r.app.tick(r.t += 60000) == Refresh::Fast);
    CHECK(r.app.tick(r.t += 60000) == Refresh::Full);
    CHECK(logged("ui: script error app=late at=late/main.lua:3 what=\"two\""));
    CHECK(r.at("screen=launcher page=1/1 overlay=alert"));
  }
}

}  // namespace
