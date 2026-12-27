// Preferences' first screen, its panels and pages, and its search
// (prefs_index.h, app_preferences.cpp; docs/launcher.md, "Preferences'
// first screen"). Included by test_ui.cpp after its helpers (Rig, MemoRig,
// indexName, prefsList, prefsCtl, tapCtl, blackIn, renderBoth).

// A list of 18 names in four groups and one with no panels, which is not
// shown, for paging: each name opens one of the first screen's panels.
const char* const kLongSections[] = {"Device", "Personal", "Unused", "Connection", "Apps"};
const PrefsEntry kLongEntries[] = {
    {"Storage", 0, 6}, {"Date & Time", 0, 4}, {"General", 0, 4}, {"Power", 0, 5},   {"Light", 0, 1},
    {"Text", 1, 2},    {"Owner", 1, 3},       {"Buttons", 1, 3}, {"Formats", 1, 2}, {"Keyboard", 1, 3},
    {"Wi-Fi", 3, 0},   {"Bluetooth", 3, 0},   {"Sync", 3, 0},    {"Reader", 4, 1},  {"Memos", 4, 1},
    {"Launcher", 4, 2}, {"Clock", 4, 4},      {"Calendar", 4, 4},
};
const PrefsCatalog kLongCatalog = {kLongSections, 5, kLongEntries, 18};
// The panels' names in describe(), by number (App::PrefsPanel).
const char* const kPrefsPanelNamesForTest[] = {"wifi",    "screen",  "text",      "keyboard",
                                               "date_time", "power", "storage",   "developer",
                                               "buttons", "floating_bar", "black_border"};

// The names on each line of a layout, "|" between lines and "#" before a
// heading: "#Connection|Wi-Fi|#Display and input|...".
std::string indexLines(const PrefsCatalog& c, const PrefsIndexLayout& l) {
  std::string out;
  for (const IndexLine& line : l.lines) {
    if (!out.empty()) out += "|";
    out += line.heading ? std::string("#") + c.sections[line.section]
                        : std::string(c.entries[l.order[static_cast<size_t>(line.place)]].name);
  }
  return out;
}

// Opens Preferences from the launcher, on its first screen.
template <class R>
void openPrefsApp(R& r) {
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
}

void test_prefs_first_screen() {
  using O = Orientation;
  const PrefsCatalog& c = organizerPrefsCatalog();
  const std::string eight =
      "#Connection|Wi-Fi|#Display and input|Screen|Text|Keyboard and Buttons|#System|Date and Time|Power|Storage|"
      "Developer";
  // Upright: three groups and the eight panels, a row each across the
  // area, in the table's order, under the search field; 56 px a row in
  // every font (kIndexRowMinH), 32 px a heading at Classic's line.
  {
    const PrefsIndexLayout l = prefsList();
    CHECK(indexLines(c, l) == eight);
    CHECK(l.pages() == 1 && l.nameLeft == 24 && l.headingLeft == 16 && l.right == 444 && l.cellsRight == 480);
    CHECK(l.rowH() >= 56 && l.lineTop(1) == l.lineTop(0) + l.headingH() && l.lineTop(2) == l.lineTop(1) + l.rowH());
    const Rect wifi = l.rowRect(1);
    CHECK(wifi.x == 0 && wifi.w == 480 && wifi.h == l.rowH() && wifi.y == prefsListTop() + l.firstGap() + l.headingH());
    CHECK(l.entryAt(0, 10, wifi.y) == 0 && l.entryAt(0, 479, wifi.bottom() - 1) == 0);
    CHECK(l.entryAt(0, 100, l.lineTop(0) + 4) == -1);  // a heading takes no tap
    CHECK(l.entryAt(0, 100, l.lineTop(10) + 4) == 7);  // Developer, last
    CHECK(l.entryAt(0, 100, l.lineTop(10) + l.rowH() + 4) == -1);
    CHECK(l.lineOfEntry(3) == 5 && l.lineOfEntry(7) == 10);
  }
  // Turned, the same rows across the area, on two pages: System starts the
  // second with its heading. Beside the keyboard strip the same.
  {
    const PrefsIndexLayout t = prefsList(800, 480);
    CHECK(indexLines(c, t) == eight && t.right == 800 - 36);
    // System starts the second page; at Compact's line, its last row.
    CHECK(t.pages() == 2 && t.pageStarts[1] == (lay().line < 33 ? 8 : 6));
    CHECK(t.cellsRight == 800 - 28);  // short of the scroll bar
    const PrefsIndexLayout s = prefsList(548, 480);
    CHECK(s.pages() == 2 && s.pageStarts[1] == t.pageStarts[1]);
  }
  // The panel picker lists them in the first screen's order.
  {
    const std::vector<int> order = prefsIndexOrder(c);
    CHECK(order.size() == 8);
    for (size_t i = 0; i < order.size(); ++i) CHECK(order[i] == static_cast<int>(i));
  }
  // 18 names: two pages upright, three above the keyboard, each stopping at
  // its last whole line, a heading that would end a page starting the next.
  {
    const PrefsIndexLayout l = prefsList(480, 800, kLongCatalog);
    CHECK(indexLines(kLongCatalog, l) ==
          "#Device|Storage|Date & Time|General|Power|Light|#Personal|Text|Owner|Buttons|Formats|Keyboard|#Connection|"
          "Wi-Fi|Bluetooth|Sync|#Apps|Reader|Memos|Launcher|Clock|Calendar");
    CHECK(l.pages() >= 2 && l.cellsRight == 452);
    for (int p = 0; p < l.pages(); ++p) {
      const int last = l.pageEnd(p) - 1;
      CHECK(l.lineTop(last) + l.height(l.lines[static_cast<size_t>(last)]) <= 800);
      CHECK(!l.lines[static_cast<size_t>(last)].heading);
    }
  }
  // Search's matching: where a word starts, ignoring case.
  CHECK(prefsWordStarts("Auto-sleep", "sleep") && prefsWordStarts("Sleep screen", "sleep"));
  CHECK(prefsWordStarts("Sleep screen", "sleep scr") && !prefsWordStarts("Sleep screen", "leep"));
  CHECK(prefsWordStarts("Wi-Fi", "fi") && prefsWordStarts("Wi-Fi", "wi-f") && !prefsWordStarts("Wi-Fi", "x"));
  CHECK(!prefsWordStarts("Battery", ""));

  // The App: Preferences opens on its first screen, with no picker and no
  // Done. A card in, as the simulator has, so Storage reads Ready and the
  // render equals the simulator's (sim_test.sh).
  TestStore store;
  TestStorage st(fake_card::Mode::Fat32, &store);
  Rig r(&store, &st);
  st.boot();
  openPrefsApp(r);
  CHECK(r.at("screen=prefs:index page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "prefs-index");
  const Rect titleRight = {300, 4, 170, lay().titleBandH() - 6};
  CHECK(blackIn(r.app, r.t, titleRight) == 0);
  CHECK(r.tap(81, 756) == Refresh::None);  // where a panel's Done is
  CHECK(r.tap(420, 26) == Refresh::Fast && r.menuOpen());  // the title row's menu
  r.menuTap();
  // Each row opens its panel, "Preferences" kept in the tab and the
  // panel's name at the right of the title row, a picker of panels; Done
  // goes back.
  for (int i = 0; i < c.count; ++i) {
    CHECK(r.panel(c.entries[i].name) == Refresh::Fast);
    const std::string want = std::string("screen=prefs:") + kPrefsPanelNamesForTest[c.entries[i].panel] + " ";
    CHECK(r.at(want.c_str()));
    CHECK(blackIn(r.app, r.t, titleRight) > 0);
    CHECK(r.tap(420, 26) == Refresh::Fast);  // the name opens the panels' list
    CHECK(r.where().find(" overlay=popup") != std::string::npos);
    CHECK(r.tap(4, 400) != Refresh::None);  // a tap outside it closes it
    CHECK(r.at(want.c_str()));
    CHECK(r.where().find(" overlay=none") != std::string::npos);
    std::string name = std::string("prefs-panel-") + kPrefsPanelNamesForTest[c.entries[i].panel];
    for (char& ch : name)
      if (ch == '_') ch = '-';
    renderBoth(r.app, r.t, name.c_str());
    CHECK(r.tap(81, 756) == Refresh::Fast);  // Done
    CHECK(r.at("screen=prefs:index page=1/1 overlay=none"));
  }
  CHECK(logged("ui: prefs panel=screen from=index"));
  CHECK(logged("ui: prefs done panel=screen"));
  // The pages a panel's row opens, each with Done back to the panel, where
  // the row is; the picker on a page lists the panels, its panel chosen.
  for (const PrefsPageRow& p : kPrefsPageRows) {
    CHECK(r.panel(p.page) == Refresh::Fast);
    std::string want = "screen=prefs:";
    want += p.page[0] == 'S' ? "buttons" : p.page[0] == 'F' ? "floating_bar" : "black_border";
    CHECK(r.at((want + " ").c_str()));
    CHECK(logged("from=row"));
    CHECK(r.tap(420, 26) == Refresh::Fast);
    CHECK(r.where().find(" overlay=popup") != std::string::npos);
    r.tap(4, 400);
    CHECK(r.tap(81, 756) == Refresh::Fast);  // Done: the panel, the row in view
    const Rect row = r.app.prefsControlAt(p.control);
    // Above the action bar's rule: Done's row, 44 px, 8 px from the foot,
    // the rule 8 px above it.
    CHECK(row.y >= lay().titleH() && row.bottom() <= 800 - 8 - 44 - 8 - 2);
    CHECK(r.tap(81, 756) == Refresh::Fast);
    CHECK(r.at("screen=prefs:index"));
  }
  // Rows keep their height whatever they show: the Screen panel's Black
  // border reads Off, then 12 px, then Custom, its row where it was.
  {
    CHECK(r.panel("Black Border") == Refresh::Fast);
    for (int e = 0; e < 4; ++e) {
      const Point box = prefsCtl(e);
      CHECK(r.tap(box.x, box.y) == Refresh::Fast);
      const Point item = r.app.screenPoint(r.app.popupItemRect(e == 3 ? 1 : 3));  // 12 px, or 4 px for the last
      CHECK(r.tap(item.x, item.y) != Refresh::None);
    }
    CHECK(r.tap(81, 756) == Refresh::Fast);
    CHECK(r.at("screen=prefs:screen page="));
    renderBoth(r.app, r.t, "prefs-screen-page2");
  }

  // The keyboard over the first screen: the search field holds the cursor,
  // the list pages above the keyboard.
  {
    Rig k;
    openPrefsApp(k);
    CHECK(k.keyboardTap() == Refresh::Fast);
    CHECK(k.at("screen=prefs:index page=1/"));
    CHECK(k.where().find("kb=letters") != std::string::npos);
    renderBoth(k.app, k.t, "prefs-index-keyboard");
    // A row opens its panel above the keyboard, Done above the keyboard.
    CHECK(k.panel("Keyboard and Buttons") == Refresh::Fast);
    CHECK(k.at("screen=prefs:keyboard"));
    renderBoth(k.app, k.t, "prefs-keyboard-panel-keyboard");
    CHECK(k.tap(81, 476 + 26) == Refresh::Fast);  // Done, 56 px above the rule
    CHECK(k.at("screen=prefs:index"));
  }

  // Turned, in Dark, and in each font (host_test.sh --family).
  {
    Rig t(heldAs(O::RightEdgeUp));
    tapSeen(t, kTurnedAppX(AppId::Prefs), kTurnedAppY(AppId::Prefs));
    t.after();
    CHECK(t.at("screen=prefs:index page=1/") && t.where().find(" overlay=none held=right_edge_up") != std::string::npos);
    renderBoth(t.app, t.t, "turned-prefs-index");
    const PrefsIndexLayout tl = prefsList(800, 480);
    if (tl.pages() == 2) {
      CHECK(t.downKey() == Refresh::Fast);
      CHECK(t.at("screen=prefs:index page=2/2"));
      renderBoth(t.app, t.t, "turned-prefs-index-page2");
    }
    const Rect power = tl.rowRect(tl.lineOfEntry(5));
    CHECK(tapSeen(t, power.x + 60, power.y + power.h / 2) == Refresh::Fast);
    CHECK(t.at("screen=prefs:power"));
    renderBoth(t.app, t.t, "turned-prefs-power");
    Settings dark = Settings::defaults();
    dark.appearance = Appearance::Dark;
    Rig d(dark);
    openPrefsApp(d);
    renderBoth(d.app, d.t, "dark-prefs-index");
  }
  // 18 names: every name opens its entry's panel from the page showing it.
  {
    Rig l;
    l.app.setPrefsCatalog(kLongCatalog);
    openPrefsApp(l);
    const PrefsIndexLayout full = prefsList(480, 800, kLongCatalog);
    CHECK(l.at(("screen=prefs:index page=1/" + std::to_string(full.pages())).c_str()));
    renderBoth(l.app, l.t, "prefs-index-18");
    for (int e = 0; e < kLongCatalog.count; ++e) {
      const int line = full.lineOfEntry(e);
      for (int pg = 0; pg < full.pageOfLine(line); ++pg) l.downKey();
      const Rect row = full.rowRect(line);
      CHECK(l.tap(row.x + 60, row.y + row.h / 2) == Refresh::Fast);
      const std::string want = std::string("screen=prefs:") + kPrefsPanelNamesForTest[kLongEntries[e].panel] + " ";
      CHECK(l.at(want.c_str()));
      CHECK(l.tap(81, 756) == Refresh::Fast);
    }
  }
}

void test_prefs_search() {
  MemoRig r;
  r.showEach = false;
  openPrefsApp(r);
  // A tap on the field opens the keyboard, letters, with no search yet.
  CHECK(r.tap(prefsSearchAt().x, prefsSearchAt().y) == Refresh::Fast);
  CHECK(r.at("screen=prefs:index"));
  CHECK(r.where().find("kb=letters") != std::string::npos);
  CHECK(logged("ui: keyboard open why=prefs_search"));
  // "sleep": the sleep screen and the sleep time, under their panels; each
  // key a fast refresh, as in every other field; what is typed never
  // logged.
  logLines.clear();
  CHECK(r.type("sleep") == Refresh::Fast);
  CHECK(r.at("screen=prefs:search page=1/1"));
  CHECK(logged("ui: prefs search results=2"));
  for (const std::string& l : logLines) CHECK(l.find("sleep") == std::string::npos);
  renderBoth(r.app, r.t, "prefs-search-sleep");
  // A result opens its panel with the setting in view and marked; the next
  // touch takes the mark away and moves nothing.
  {
    const int firstRow = prefsListTop() + lay().px(kIndexFirstGap) + lay().px(kIndexHeadingH) + 28;
    CHECK(r.tap(200, firstRow) == Refresh::Fast);
    CHECK(r.at("screen=prefs:screen page=1/"));
    CHECK(r.where().find("kb=off") != std::string::npos || r.where().find("kb=") == std::string::npos);
    CHECK(logged("ui: prefs panel=screen from=search"));
    renderBoth(r.app, r.t, "prefs-search-found");
    Screen marked, after;
    Surface m = marked.surface(RenderMode::Mono);
    r.app.draw(m, r.t);
    CHECK(r.tap(4, 400) == Refresh::Fast);  // nothing there: the mark goes
    Surface a = after.surface(RenderMode::Mono);
    r.app.draw(a, r.t);
    CHECK(marked.px != after.px);
    CHECK(r.tap(4, 400) == Refresh::None);  // and stays gone
    // Done: back to the results.
    CHECK(r.tap(81, 756) == Refresh::Fast);
    CHECK(r.at("screen=prefs:search"));
  }
  // "brightness" finds the frontlight's switch and its brightness; "font"
  // Text's default font; a word that matches nothing says so.
  const auto search = [&](const char* text) {
    // Empty the field with its ×.
    const Rect clear = {444 - lay().tapH(56), lay().titleH() + lay().px(8), lay().tapH(56), lay().tapH(56)};
    r.tap(clear.x + clear.w / 2, clear.y + clear.h / 2);
    CHECK(r.at("screen=prefs:index"));
    if (r.where().find("kb=letters") == std::string::npos) r.tap(prefsSearchAt().x, prefsSearchAt().y);
    logLines.clear();
    r.type(text);
  };
  search("brightness");
  CHECK(logged("ui: prefs search results=2"));
  search("font");
  CHECK(logged("ui: prefs search results=1"));
  search("zzz");
  CHECK(logged("ui: prefs search results=0"));
  CHECK(r.at("screen=prefs:search"));
  renderBoth(r.app, r.t, "prefs-search-none");
  // Clearing the field returns the first screen.
  const Rect clear = {444 - lay().tapH(56), lay().titleH() + lay().px(8), lay().tapH(56), lay().tapH(56)};
  CHECK(r.tap(clear.x + clear.w / 2, clear.y + clear.h / 2) == Refresh::Fast);
  CHECK(r.at("screen=prefs:index"));
  CHECK(logged("ui: prefs search clear"));
  // Typing with the keyboard opened by the Keyboard control searches too;
  // Return closes the keyboard and keeps the results.
  {
    MemoRig k;
    k.showEach = false;
    openPrefsApp(k);
    k.keyboardTap();
    k.type("dark");
    CHECK(k.at("screen=prefs:search"));
    CHECK(k.tap(kReturn.x, kReturn.y + kKbShift) == Refresh::Fast);
    CHECK(k.at("screen=prefs:search") && k.where().find("kb=letters") == std::string::npos);
    renderBoth(k.app, k.t, "prefs-search-dark");
  }
}

void test_prefs_resume() {
  // The sleep record and the app's state keep the panel as its number
  // plus 9; a record from before the eight panels holds 0 to 8, and wakes
  // on the panel that holds what that one held.
  Rig r;
  openPrefsApp(r);
  r.panel("Keyboard and Buttons");
  ResumeState rs = r.app.resumeState(r.t);
  CHECK(rs.screen == 3 && !rs.prefsIndex && rs.prefsPanel == 9 + 3);
  {
    Rig n;
    n.app.restore(rs, n.t, rs.clockMs);
    CHECK(n.at("screen=prefs:keyboard"));
  }
  r.tap(81, 756);
  rs = r.app.resumeState(r.t);
  CHECK(rs.prefsIndex && rs.prefsPanel == 9 + 3);
  {
    Rig n;
    n.app.restore(rs, n.t, rs.clockMs);
    CHECK(n.at("screen=prefs:index page=1/1"));
  }
  // The nine old numbers: General, Buttons, Text, Storage, Keyboard, Light,
  // Wi-Fi, Display, Floating Bar.
  const char* const old[] = {"date_time", "buttons", "text", "storage", "keyboard", "screen", "wifi", "screen",
                             "floating_bar"};
  for (int i = 0; i < 9; ++i) {
    ResumeState o = rs;
    o.prefsIndex = false;
    o.prefsPanel = static_cast<uint8_t>(i);
    Rig n;
    n.app.restore(o, n.t, o.clockMs);
    CHECK(n.at((std::string("screen=prefs:") + old[i] + " ").c_str()));
  }
  // Every panel and page round trips.
  for (int i = 0; i < 11; ++i) {
    ResumeState o = rs;
    o.prefsIndex = false;
    o.prefsPanel = static_cast<uint8_t>(9 + i);
    Rig n;
    n.app.restore(o, n.t, o.clockMs);
    CHECK(n.at((std::string("screen=prefs:") + kPrefsPanelNamesForTest[i] + " ").c_str()));
    CHECK(n.app.resumeState(n.t).prefsPanel == 9 + i);
  }
}
