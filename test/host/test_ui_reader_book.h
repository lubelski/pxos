// Reading a book (app_reader.cpp, docs/reader.md): the Reader's dialogs.
// Included by test_ui.cpp, after test_ui_reader.h.
#pragma once

namespace {

// The owner's screen, held as `o`: the 5-way Nav, and a black border.
Settings readersSettings(Orientation o = Orientation::Upright) {
  return navigatorAs(o, withBorder(Border{{8, 4, 4, 4}}));
}

// The keeper's book, open at its first page.
struct BookRig : Rig {
  explicit BookRig(ReaderCard& rc, const Settings& s = testDefaults(), const AppPrefs* prefs = nullptr) : Rig(s) {
    if (rc.card.files.empty()) rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
    app.setBooks(&rc.books);
    if (prefs) app.setAppPrefs(*prefs);
    bool found = false;
    app.devOpenApp("reader", t += 1000, found);
    if (at("screen=reader:library")) tapAt({60, 90, 1, 1});
    CHECK(found && at("screen=reader:page page="));
  }
  Refresh tapAt(const Rect& r) {
    const Point p = app.tapPoint(r);
    return tap(p.x, p.y);
  }
  // Options > Font… (0) or Preferences… (1).
  void options(int item) {
    if (where().find(" bars=hidden") != std::string::npos) tapAt({app.screenAreaRect().w / 2, 4, 1, 1});
    tapAt({4, 4, 1, 1});  // the title's tab
    const chrome::Menu m[2] = {{"Book", nullptr, 0}, {"Options", nullptr, 0}};
    const FontFamily f = app.settings().fontFamily;
    tapAt(chrome::menuTitleRect(m, 2, 1, chrome::titleRow(lay(f), fonts::family(f).bold)));
    tapMenu(*this, item);
  }
  // The pixels shown.
  std::vector<uint8_t> pixels(RenderMode mode = RenderMode::Mono) const {
    Screen sc;
    Surface s = sc.surface(mode);
    app.draw(s, t);
    return sc.px;
  }
};

// What a record from before a preference was added loads as.
void reader_old_preferences() {
  AppPrefsSpec old = kReaderPrefs;
  old.count = 2;
  const AppPrefsSpec* const olds[] = {&old};
  AppPrefs was(olds, 1);
  was.set(0, 0, 3);  // Compact
  was.set(0, 1, 0);  // Full screen Off
  std::vector<uint8_t> record;
  was.encode(0, record);
  AppPrefs now = organizerAppPrefs();
  const int reader = now.find("reader");
  CHECK(now.decode(reader, record.data(), record.size()) == AppPrefsLoad::Loaded);
  CHECK(now.get(reader, 0) == 3 && now.get(reader, 1) == 0);
  for (int i = 2; i < now.spec(reader).count; ++i) CHECK(now.get(reader, i) == now.spec(reader).prefs[i].initial);
  // And from a snapshot's settings.txt that has no word of them.
  AppPrefs text = organizerAppPrefs();
  const std::string whole = Rig().app.settingsFileText();
  const std::string lines = whole.substr(0, whole.find('\n') + 1) + "reader-font: Classic\nreader-paragraphs: Indented\n";
  CHECK(applyAppPrefsText(lines.data(), lines.size(), text));
  CHECK(text.get(reader, 0) == 1 && text.get(reader, 2) == 0 && text.get(reader, 4) == 1);
}

// Preferences… and Font…, across the foot of the area, held each way and in
// each font: each part on it and clear of the others, and what they set.
void reader_dialogs() {
  ReaderCard rc;
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    BookRig r(rc, readersSettings(o));
    const Rect area = r.app.screenAreaRect();
    const auto inArea = [&](const Rect& b) {
      CHECK(b.x >= 2 && b.y >= 0 && b.right() <= area.w - 2 && b.bottom() <= area.h - 2 && b.w > 0 && b.h > 0);
    };
    r.options(1);
    CHECK(over(r, "app_prefs"));
    int rows = 0;
    for (; r.app.overlayRowAt(rows).h > 0; ++rows) {
      inArea(r.app.overlayRowAt(rows));
      if (rows > 0) CHECK(r.app.overlayRowAt(rows).y >= r.app.overlayRowAt(rows - 1).y + kTouchMin - 8);
    }
    CHECK(rows == organizerAppPrefs().spec(organizerAppPrefs().find("reader")).rowCount);
    for (int i : {0, 1}) {
      inArea(r.app.overlayButtonAt(i));
      CHECK(r.app.overlayButtonAt(i).y >= r.app.overlayRowAt(rows - 1).bottom() - 12);
    }
    renderBoth(r.app, r.t, o == Orientation::Upright ? "reader-prefs-dialog" : o == Orientation::RightEdgeUp ? "reader-prefs-dialog-turned" : "reader-prefs-dialog-turned-left");
    // Line spacing: Open, and OK. A quarter more.
    const int line = lay().line;
    tapRow(r, 0);
    CHECK(over(r, "popup"));
    r.tapAt(r.app.popupItemRect(1));
    logLines.clear();
    tapButton(r, 0);
    CHECK(logged("line-spacing=Open"));
    r.pixels();
    CHECK(logged((" line=" + std::to_string(line + (line + 2) / 4)).c_str()));
    // Margins: Wide, then Cancel: as it was.
    r.options(1);
    tapRow(r, 1);
    r.tapAt(r.app.popupItemRect(1));
    logLines.clear();
    tapButton(r, 1);
    r.pixels();
    CHECK(!logged("ui: reader layout") && over(r, "none"));
    // Font…: a box for each, the one it is in chosen.
    r.options(0);
    CHECK(over(r, "reader_font"));
    for (int i = 0; i < fonts::kAppFontChoiceCount; ++i) {
      const Rect b = r.app.overlayRowAt(i);
      inArea(b);
      if (i > 0) CHECK(b.x >= r.app.overlayRowAt(i - 1).right() && b.y == r.app.overlayRowAt(i - 1).y);
    }
    CHECK(tapRow(r, 0) == Refresh::None);
    renderBoth(r.app, r.t, o == Orientation::Upright ? "reader-font-dialog" : "reader-font-dialog-turned");
    CHECK(tapRow(r, 2) == Refresh::Fast);
    logLines.clear();
    tapButton(r, 1);
    CHECK(logged("ui: dialog cancel name=reader_font") && !logged("ui: app prefs") && over(r, "none"));
    r.options(0);
    tapRow(r, 2);
    tapButton(r, 0);
    CHECK(logged("ui: app prefs app=reader font=Thin") && logged("ui: dialog ok name=reader_font changed=1"));
    CHECK(over(r, "none") && r.at("screen=reader:page"));
  }
}

// The page, as its preferences set it.
void reader_page_preferences() {
  ReaderCard rc;
  const struct {
    int pref;
    const char* name;
  } kSet[] = {{2, "reader-open-lines"}, {3, "reader-wide-margins"}, {4, "reader-indented"}};
  for (const auto& k : kSet) {
    BookRig r(rc, readersSettings());
    const std::vector<uint8_t> as = r.pixels();
    setReaderPref(r, k.pref, 1);
    CHECK(r.pixels() != as);
    r.key(Key::RightButton);
    renderBoth(r.app, r.t, k.name);
    setReaderPref(r, k.pref, 0);
    r.key(Key::LeftButton);
    CHECK(r.pixels() == as);
  }
  // Wide margins are 32 px, at each side alone; turned, inside the upright
  // page's width.
  logLines.clear();
  BookRig w(rc, testDefaults());
  setReaderPref(w, 3, 1);
  w.pixels();
  CHECK(logged(" w=416 h=768 "));
  BookRig t(rc, heldAs(Orientation::RightEdgeUp));
  setReaderPref(t, 3, 1);
  t.pixels();
  CHECK(logged(" w=416 h=448 "));
}

// The design's book: fourteen chapters of all lengths.
epub_builder::BookSpec yearBook() {
  static const char* const kNames[] = {"Opening", "The Boat", "Spring", "The Lamp and the Log", "Summer", "Visitors", "Autumn",
                                       "Storms", "The Glass Falling", "Winter", "A Loaf for the Boatman", "The Long Night",
                                       "Thaw", "Closing"};
  static const int kLengths[] = {4, 12, 11, 18, 13, 12, 13, 9, 14, 8, 10, 16, 7, 3};
  epub_builder::BookSpec b;
  b.title = "The Keeper's Year";
  b.author = "Ines Calder";
  for (int i = 0; i < 14; ++i) {
    std::string body = std::string("<h1>") + kNames[i] + "</h1>";
    for (int k = 0; k < kLengths[i]; ++k) body += "<p>" + keeperParagraph(i + k) + "</p>";
    b.chapters.push_back({kNames[i], body});
  }
  return b;
}

// Contents: a line as long as each entry's part of the book, and a ball
// where reading is.
void reader_contents() {
  ReaderCard rc;
  rc.add("year.epub", epub_builder::makeEpub(yearBook()));
  const auto open = [](BookRig& r) {
    readerMenu(r);
    tapMenu(r, 1);
    CHECK(r.at("screen=reader:contents"));
  };
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    BookRig r(rc, readersSettings(o));
    open(r);
    renderBoth(r.app, r.t, o == Orientation::Upright ? "reader-contents-lines" : "reader-contents-lines-turned");
    // The ball is on the first entry's line, at its start, with a white
    // ring round it.
    const Rect a = r.app.screenAreaRect();
    const LineLayout l = lay();
    const int y = a.y + l.listTop() + l.rowH() / 2 - 1, right = a.right() - 32;
    const auto black = [&](int x, int yy) { return toneAt(r.app, r.t, x, yy) == kBlack; };
    int x = right - 1;
    while (x > a.x && black(x, y)) --x;
    const int ball0 = x - 8;
    CHECK(right - ball0 > 30 && right - ball0 < 50);  // the line: 4 or so of 18, of 160
    for (const int d : {-5, 0, 5}) CHECK(black(ball0 + d, y) && black(ball0, y + d));
    for (const int d : {-8, 8}) CHECK(!black(ball0 + d, y) && !black(ball0, y + d));
    // The fourth's is the longest, and its name keeps clear of it.
    const int y4 = y + 3 * l.rowH();
    CHECK(black(right - 160, y4) && !black(right - 161, y4) && black(right - 1, y4 + 1) && !black(right - 1, y4 + 2));
    for (int xx = right - 176; xx < right - 160; ++xx)
      for (int yy = y4 - 10; yy < y4 + 10; ++yy) CHECK(!black(xx, yy));
    // Up the list and down it, and into a chapter.
    r.tapAt({100, l.listTop() + 2 * l.rowH() + 20, 1, 1});
    CHECK(logged("ui: reader goto spine=3/14 why=contents"));
    r.key(turned(o) ? Key::LeftButton : Key::RightButton);
    open(r);
    // Somewhere in the third's line now.
    const int y3 = y + 2 * l.rowH();
    int ball = 0;
    for (int xx = right - 120; xx < right; ++xx)
      if (black(xx, y3 - 4)) ++ball;
    CHECK(ball > 4 && !black(right - 40, y - 4));
  }
  {
    // Part way into a chapter in the middle, for a picture of it.
    BookRig r(rc, readersSettings());
    open(r);
    const LineLayout l = lay();
    r.tapAt({100, l.listTop() + 6 * l.rowH() + 20, 1, 1});
    r.key(Key::RightButton);
    open(r);
    renderBoth(r.app, r.t, "reader-contents-ball");
  }
  // Entries that share a chapter: one line for them, and one ball.
  epub_builder::BookSpec shared = tidesBook();
  shared.entries = {{"High Water", 0}, {"Springs", 0}, {"Neaps", 0}, {"Low Water", 1}};
  ReaderCard sc;
  sc.add("shared.epub", epub_builder::makeEpub(shared));
  BookRig s(sc, readersSettings());
  open(s);
  CHECK(s.at("screen=reader:contents page=1/1"));
  const Rect a = s.app.screenAreaRect();
  const LineLayout l = lay();
  for (int row = 0; row < 4; ++row) {
    const int y = a.y + l.listTop() + row * l.rowH() + l.rowH() / 2 - 1;
    CHECK((toneAt(s.app, s.t, a.right() - 33, y) == kBlack) == (row == 0 || row == 3));
  }
  renderBoth(s.app, s.t, "reader-contents-shared");
}

// The side keys: where a touch is on one, held each way, and that one is
// what turns a page; a tap anywhere else shows the bars or hides them.
void reader_side_keys() {
  ReaderCard rc;
  rc.add("year.epub", epub_builder::makeEpub(yearBook()));
  const auto bars = [](const Rig& r) { return r.where().find(" bars=shown") != std::string::npos; };
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    BookRig r(rc, readersSettings(o));
    const int w = turned(o) ? 800 : 480, h = turned(o) ? 480 : 800;
    r.tapAt({r.app.screenAreaRect().w / 2, 40, 1, 1});
    // Into the fourth chapter, the longest, at its second page.
    while (!logged("ui: reader chapter spine=4/14")) r.key(turned(o) && o == Orientation::RightEdgeUp ? Key::LeftButton : Key::RightButton);
    // On the side the device bar is not at, when it shows.
    const int beside = o == Orientation::RightEdgeDown ? w - 30 : 30;
    const auto on = [&] { return tapSeen(r, beside, h * 64 / 100) == Refresh::Fast; };
    CHECK(on() && readerPageNo(r) == 2 && !bars(r));
    // Every place on the screen: back, on, or the bars, and back to where
    // it was. The keys are 60 px in from the screen's edge, and as far down
    // it as the design's, 8 px past their ends.
    const int top = turned(o) ? 4 : 8, P = turned(o) ? h - 2 * top : 788;
    const int backTop = top + 270 * P / 788, backEnd = backTop + 100 * P / 788;
    const int nextTop = top + 402 * P / 788, nextEnd = nextTop + 218 * P / 788;
    const int middle = (backEnd + nextTop) / 2;
    struct {
      int y, does;
    } const kPlaces[] = {{top + 2, 0},      {backTop - 9, 0}, {backTop - 8, -1}, {backTop + 20, -1}, {middle - 1, -1},
                         {middle + 1, +1}, {nextEnd - 1, +1}, {nextEnd + 7, +1}, {nextEnd + 9, 0},  {h - 6, 0}};
    for (const auto& k : kPlaces)
      for (const int x : {0, 30, 59, 61, w / 2, w - 62, w - 60, w - 1}) {
        const bool side = x < 60 || x >= w - 60;
        const int does = side ? k.does : 0;
        logLines.clear();
        CHECK(tapSeen(r, x, k.y) == Refresh::Fast);
        const bool ok = does == 0 ? bars(r) && readerPageNo(r) == 2 : !bars(r) && readerPageNo(r) == 2 + does && logged("from=side_key");
        CHECK(ok);
        if (!ok) std::fprintf(stderr, "  at %d,%d held %s: %s\n", x, k.y, orientationLogName(o), r.where().c_str());
        // Back as it was.
        if (does == 0) {
          if (bars(r)) tapSeen(r, w / 2, h / 2);
        } else {
          r.key((does > 0) == (o == Orientation::RightEdgeUp) ? Key::RightButton : Key::LeftButton);
        }
        CHECK(!bars(r) && readerPageNo(r) == 2);
      }
    // A key pressed while the bars show turns the page, and hides them.
    tapSeen(r, w / 2, h / 2);
    CHECK(bars(r) && on() && !bars(r) && readerPageNo(r) == 3);
    // Contents has none, nor has the library.
    const std::vector<uint8_t> shown = r.pixels();
    setReaderPref(r, 5, 2);
    CHECK(r.pixels() != shown);
    // Off: the page as it was, and its left third and the rest turn it.
    CHECK(tapSeen(r, w / 2, h / 2) == Refresh::Fast && readerPageNo(r) == 4 && !bars(r));
    CHECK(tapSeen(r, 100, h / 2) == Refresh::Fast && readerPageNo(r) == 3 && !bars(r));
    CHECK(tapSeen(r, w / 2, h - 20) == Refresh::Fast && bars(r));
    tapSeen(r, w / 2, h / 2);
    for (const int look : {0, 1}) {
      setReaderPref(r, 5, static_cast<uint32_t>(look));
      // The text is where it was: no more than the margins differ.
      std::vector<uint8_t> with = r.pixels(), plain;
      setReaderPref(r, 5, 2);
      plain = r.pixels();
      int outside = 0, inside = 0;
      for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
          if (with[static_cast<size_t>(y * w + x)] != plain[static_cast<size_t>(y * w + x)]) ++(x < 16 + 4 || x >= w - 16 - 4 ? inside : outside);
      CHECK(outside == 0 && inside > 200);
      setReaderPref(r, 5, static_cast<uint32_t>(look));
      const char* const kNames[3][2] = {{"reader-keys-edge", "reader-keys-outline"},
                                        {"reader-keys-edge-turned", "reader-keys-outline-turned"},
                                        {"reader-keys-edge-left", "reader-keys-outline-left"}};
      renderBoth(r.app, r.t, kNames[static_cast<int>(o)][look]);
    }
  }
  // Full screen Off: beside the page, between the title row and the bar.
  BookRig off(rc, readersSettings());
  setReaderPref(off, 1, 0);
  renderBoth(off.app, off.t, "reader-keys-full-screen-off");
  logLines.clear();
  CHECK(tapSeen(off, 470, 500) == Refresh::Fast && logged("from=side_key"));
}

void test_reader_book() {
  reader_old_preferences();
  reader_dialogs();
  reader_page_preferences();
  reader_contents();
  reader_side_keys();
}

}  // namespace
