// Reading a book (app_reader.cpp, docs/reader.md): the Reader's dialogs.
// Included by test_ui.cpp, after test_ui_reader.h.
#pragma once

namespace {

// The owner's screen, held as `o`: a black border.
Settings readersSettings(Orientation o = Orientation::Upright) { return heldAs(o, withBorder(Border{{8, 4, 4, 4}})); }

// The keeper's book, open at its first page.
struct BookRig : Rig {
  explicit BookRig(ReaderCard& rc, const Settings& s = testDefaults(), const AppPrefs* prefs = nullptr,
                   store::Files* files = nullptr)
      : Rig(s) {
    if (rc.card.files.empty()) rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
    app.setBooks(&rc.books);
    app.setReaderFiles(files);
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
  // Opens a book of the library by its key, from whatever page it is on.
  bool openBook(uint32_t key) {
    for (int k = 0; k < 20 && pageOf(*this).first > 1; ++k) this->key(Key::LeftButton);
    for (int page = 0; page < 20; ++page) {
      for (int i = 0; app.readerBookAt(i) != 0; ++i)
        if (app.readerBookAt(i) == key) {
          tapAt(app.readerBookRect(i));
          return at("screen=reader:page");
        }
      if (this->key(Key::RightButton) == Refresh::None) return false;
    }
    return false;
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
  // Version 1's Side keys, Edge, Outline or Off, and Show keys: On, On and
  // Off, and Show keys in no dialog and no settings.txt.
  std::vector<AppPref> v1(kReaderPrefs.prefs, kReaderPrefs.prefs + kReaderPrefs.count);
  static const char* const kLooks[] = {"Edge", "Outline", "Off"};
  v1[5].choices = kLooks;
  v1[5].count = 3;
  v1[6].retired = false;
  AppPrefsSpec one = kReaderPrefs;
  one.version = 1;
  one.prefs = v1.data();
  for (const uint32_t look : {0u, 1u, 2u}) {
    const AppPrefsSpec* const ones[] = {&one};
    AppPrefs before(ones, 1);
    CHECK(before.set(0, 5, look) || look == 0);
    before.set(0, 6, 1);
    before.set(0, 3, 1);
    before.encode(0, record);
    AppPrefs after = organizerAppPrefs();
    CHECK(after.decode(reader, record.data(), record.size()) == AppPrefsLoad::Loaded);
    CHECK(after.get(reader, 5) == (look == 2 ? 1u : 0u) && after.get(reader, 3) == 1);
    const std::string txt = after.spec(reader).count ? appPrefsText(after) : "";
    CHECK(txt.find(look == 2 ? "reader-side-keys: Off\n" : "reader-side-keys: On\n") != std::string::npos);
    CHECK(txt.find("show-keys") == std::string::npos);
    // And the words an older snapshot has.
    AppPrefs words = organizerAppPrefs();
    const std::string line = whole.substr(0, whole.find('\n') + 1) + "reader-side-keys: " + kLooks[look] + "\n";
    CHECK(applyAppPrefsText(line.data(), line.size(), words) && words.get(reader, 5) == (look == 2 ? 1u : 0u));
  }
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
  // Wide margins are 36 px, at each side alone; turned too, with a gutter
  // as wide as both.
  logLines.clear();
  BookRig w(rc, testDefaults());
  setReaderPref(w, 3, 1);
  w.pixels();
  CHECK(logged(" w=408 h=768 "));
  BookRig t(rc, heldAs(Orientation::RightEdgeUp));
  setReaderPref(t, 3, 1);
  t.pixels();
  CHECK(logged(" w=728 h=448 line=") && logged(" columns=2 column=328 gutter=72"));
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
    const Key onward = o == Orientation::RightEdgeUp ? Key::LeftButton : Key::RightButton;
    const Key backward = o == Orientation::RightEdgeUp ? Key::RightButton : Key::LeftButton;
    while (!logged("ui: reader chapter spine=4/14")) r.key(onward);
    CHECK(tapSeen(r, w - 30, h / 2) == Refresh::Fast && readerPageNo(r) == 2 && !bars(r));
    // Every place on the screen: the left 60 px back, the right 60 on, from
    // its top to its foot, and between them the bars; and back to where it
    // was.
    for (const int y : {1, 20, h / 2, h - 30, h - 1})
      for (const int x : {0, 30, 59, 61, w / 2, w - 62, w - 60, w - 1}) {
        const int does = x < 60 ? -1 : x >= w - 60 ? +1 : 0;
        logLines.clear();
        CHECK(tapSeen(r, x, y) == Refresh::Fast);
        const bool ok = does == 0 ? bars(r) && readerPageNo(r) == 2 : !bars(r) && readerPageNo(r) == 2 + does && logged("from=side_key");
        CHECK(ok);
        if (!ok) std::fprintf(stderr, "  at %d,%d held %s: %s\n", x, y, orientationLogName(o), r.where().c_str());
        // Back as it was.
        if (does == 0) {
          if (bars(r)) tapSeen(r, w / 2, h / 2);
        } else {
          r.key(does > 0 ? backward : onward);
        }
        CHECK(!bars(r) && readerPageNo(r) == 2);
      }
    // The bars showing, the strip and the title row take theirs first: the
    // title row opens the menu bar. A tap beside the strip turns the page
    // and hides them.
    tapSeen(r, w / 2, h / 2);
    const Rect a = r.app.screenAreaRect(), strip = r.app.readerStripAt(0);
    const bool atRight = o == Orientation::RightEdgeDown;
    const int beside = atRight ? w - 5 : 5;
    // (At the right the strip has the book's line, whose end takes a tap.)
    CHECK(bars(r) && (atRight || tapSeen(r, beside, a.y + strip.y - 6) == Refresh::None));
    CHECK(tapSeen(r, w / 2 + 60, a.y + 20) == Refresh::Fast && over(r, "menu"));
    CHECK(r.menuTap() == Refresh::Fast && over(r, "none"));
    CHECK(bars(r) && readerPageNo(r) == 2);
    CHECK(tapSeen(r, beside, a.y + strip.y - 30) == Refresh::Fast && !bars(r) && readerPageNo(r) == (atRight ? 3 : 1));
    for (int i = 0; i < 2 && readerPageNo(r) < 3; ++i) r.key(onward);
    // Never drawn, with the bars or without: the page is as with them Off.
    for (const bool shown : {false, true}) {
      if (bars(r) != shown) tapSeen(r, w / 2, h / 2);
      const std::vector<uint8_t> on = r.pixels();
      setReaderPref(r, 5, 1);
      CHECK(bars(r) == shown && r.pixels() == on);
      setReaderPref(r, 5, 0);
    }
    renderBoth(r.app, r.t, o == Orientation::Upright ? "reader-keys-bars" : o == Orientation::RightEdgeUp ? "reader-keys-bars-turned" : "reader-keys-bars-left");
    tapSeen(r, w / 2, h / 2);
    // Off: its left third and the rest turn it.
    setReaderPref(r, 5, 1);
    CHECK(tapSeen(r, w / 2, h / 2) == Refresh::Fast && readerPageNo(r) == 4 && !bars(r));
    CHECK(tapSeen(r, 100, h / 2) == Refresh::Fast && readerPageNo(r) == 3 && !bars(r));
    CHECK(tapSeen(r, w / 2, h - 20) == Refresh::Fast && bars(r));
    tapSeen(r, w / 2, h / 2);
  }
  // Full screen Off: as full screen.
  BookRig off(rc, readersSettings());
  setReaderPref(off, 1, 0);
  logLines.clear();
  CHECK(tapSeen(off, 470, 500) == Refresh::Fast && logged("from=side_key"));
}

// A finger on the book's line, in its pixels, and what the firmware draws
// for it.
struct LineFinger {
  BookRig& r;
  Rect line = r.app.readerStripAt(2);
  Screen kept{};
  uint32_t downAt = 0;
  explicit LineFinger(BookRig& rig) : r(rig) { draw(); }
  Point at(int px, int up) const { return r.app.tapPoint({line.x + px, line.y - up, 1, 1}); }
  Refresh down(int px) {
    const Point p = at(px, 0);
    downAt = r.t += 1000;
    return r.app.tap(p.x, p.y, r.t);
  }
  void move(int px, int up = 0) {
    const Point p = at(px, up);
    r.app.move(p.x, p.y, r.t += 10);
  }
  Refresh step(uint32_t ms = kScrollSpeedMs) { return r.app.scrollStep(r.t += ms); }
  Refresh lift(int px, int up = 0) {
    const Point p = at(px, up);
    r.t += 10;
    return r.app.release(p.x, p.y, r.t - downAt, r.t);
  }
  // Down at `from`, and on to `to`, with the handle shown there.
  void drag(int from, int to) {
    CHECK(down(from) == Refresh::None && step(0) == Refresh::None);
    move(from + (to > from ? 13 : -13));
    move(to);
    CHECK(step(0) == Refresh::None && step(kScrollShowMs) == Refresh::Fast);
    CHECK(draw().h < r.app.screenAreaRect().h + 100);
  }
  // What it draws leaves on the screen all that a whole draw would.
  Rect draw() {
    Surface k = kept.surface(RenderMode::Mono);
    const Rect d = r.app.draw(k, r.t, true);
    const std::vector<uint8_t> whole = r.pixels();
    int wrong = 0, at = -1;
    for (int i = 0; i < static_cast<int>(whole.size()); ++i)
      if (kept.px[static_cast<size_t>(i)] != whole[static_cast<size_t>(i)]) at = i, ++wrong;
    CHECK(wrong == 0);
    if (wrong) std::fprintf(stderr, "  %d differ, the last at %d,%d, drew %d,%d %dx%d: %s\n", wrong, at % k.width(), at / k.width(), d.x, d.y, d.w, d.h, r.where().c_str());
    return d;
  }
  // The handle's pixel, from the pixels shown: the middle of the 13 that
  // are black 10 px above the line.
  int handle() const {
    const Point zero = r.app.screenPoint({line.x, line.y - 10, 0, 0});
    for (int px = -6; px < line.w + 6; ++px)
      if (toneAt(r.app, r.t, zero.x + px, zero.y) == kBlack) return px + 6;
    return -1;
  }
  // Whether the ring is drawn at pixel `px`.
  bool ring(int px) const {
    const Point zero = r.app.screenPoint({line.x + px, line.y, 0, 0});
    return toneAt(r.app, r.t, zero.x, zero.y - 6) == kBlack && toneAt(r.app, r.t, zero.x, zero.y - 3) == kWhite;
  }
};

bool barsShown(const Rig& r) { return r.where().find(" bars=shown") != std::string::npos; }
void showBars(BookRig& r) {
  if (!barsShown(r)) r.tapAt({r.app.screenAreaRect().w / 2, r.app.screenAreaRect().h / 2, 1, 1});
  CHECK(barsShown(r));
}

// The strip that shows with the bars, full screen or not, held each way.
void reader_strip() {
  ReaderCard rc;
  rc.add("year.epub", epub_builder::makeEpub(yearBook()));
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown})
    for (const uint32_t full : {1u, 0u}) {
      BookRig r(rc, readersSettings(o));
      setReaderPref(r, 1, full);
      const std::vector<uint8_t> hidden = r.pixels();
      CHECK(r.app.readerStripAt(0).h == 0);
      if (full) renderBoth(r.app, r.t, o == Orientation::Upright ? "reader-start" : o == Orientation::RightEdgeUp ? "reader-start-turned" : "reader-start-left");
      showBars(r);
      renderBoth(r.app, r.t,
                 ((full ? std::string("reader-strip") : std::string("reader-strip-full-screen-off")) +
                  (o == Orientation::Upright ? "" : o == Orientation::RightEdgeUp ? "-turned" : "-left"))
                     .c_str());
      const Rect area = r.app.screenAreaRect();
      const Rect library = r.app.readerStripAt(0), contents = r.app.readerStripAt(1), line = r.app.readerStripAt(2);
      CHECK(library.x == 12 && contents.x == library.right() + 10 && line.x == contents.right() + 24);
      CHECK(line.right() == area.w - 18 && line.w >= 120 && library.h >= kTouchMin);
      CHECK(library.bottom() == area.h - 10 && contents.y == library.y && line.y > library.y && line.y < library.bottom());
      // Its own ground does nothing, and the page over it hides it, as does
      // a page turned.
      CHECK(r.tapAt({library.right() + 4, library.y, 1, 1}) == Refresh::None);
      CHECK(r.tapAt({area.w / 2, area.h / 2, 1, 1}) == Refresh::Fast && !barsShown(r) && r.pixels() == hidden);
      showBars(r);
      CHECK(r.key(o == Orientation::RightEdgeUp ? Key::LeftButton : Key::RightButton) == Refresh::Fast && !barsShown(r));
      // Its buttons.
      showBars(r);
      CHECK(r.tapAt(contents) == Refresh::Fast && r.at("screen=reader:contents") && logged("ui: reader view=contents why=strip"));
      tapLowerLeft(r, 0);
      CHECK(r.at("screen=reader:page") && !barsShown(r));
      showBars(r);
      CHECK(r.tapAt(library) == Refresh::Fast && r.at("screen=reader:library") && logged("ui: reader view=library why=strip"));
    }
  // Over the page in its menus and dialogs, and above the keyboard.
  BookRig m(rc, readersSettings());
  showBars(m);
  m.tapAt({4, 4, 1, 1});
  CHECK(over(m, "menu"));
  renderBoth(m.app, m.t, "reader-strip-menu");
  m.tapAt({300, 400, 1, 1});
  m.keyboardTap();
  CHECK(kbShown(m));
  if (!barsShown(m)) m.tapAt({240, 200, 1, 1});
  CHECK(m.app.readerStripAt(0).h > 0 && m.app.readerStripAt(0).bottom() < 536);
  renderBoth(m.app, m.t, "reader-strip-keyboard");
}

// Full screen, the keyboard opens over the page, with the title row over its
// top: the text neither moves nor lays out again (docs/reader.md).
void reader_keyboard_over_page() {
  ReaderCard rc;
  rc.add("year.epub", epub_builder::makeEpub(yearBook()));
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    // No black border, which a book's page has none of at its sides and the
    // library has, so the keyboard is at the same place over both.
    Settings st = readersSettings(o);
    st.border = Border::all(0);
    BookRig r(rc, st);
    setReaderPref(r, 1, 1);
    r.key(o == Orientation::RightEdgeUp ? Key::LeftButton : Key::RightButton);
    const std::vector<uint8_t> closed = r.pixels();
    const std::string place = r.where().substr(0, r.where().find(" overlay"));
    r.keyboardTap();
    CHECK(kbShown(r));
    CHECK(r.where().substr(0, r.where().find(" overlay")) == place);
    // Under the title row, above the keyboard and clear of its strip.
    const Rect a = r.app.screenAreaRect(), page = {a.x + 8, a.y + 90, 220, 350};
    const std::vector<uint8_t> open = readerPixels(r.app, r.t, page);
    // Nothing of the page shows through the keyboard: its strip is as it is
    // over the library, which draws nothing there.
    if (o != Orientation::Upright) {
      const Rect strip = {o == Orientation::RightEdgeDown ? 8 : 560, 8, 232, 464};
      BookRig l(rc, st);
      showBars(l);
      l.tapAt(l.app.readerStripAt(0));
      l.keyboardTap();
      CHECK(l.at("screen=reader:library") && readerPixels(l.app, l.t, strip) == readerPixels(r.app, r.t, strip));
    }
    CHECK(r.pixels() != closed);
    renderBoth(r.app, r.t,
               o == Orientation::Upright ? "reader-keyboard" : o == Orientation::RightEdgeUp ? "reader-keyboard-turned" : "reader-keyboard-left");
    r.keyboardTap();
    CHECK(!kbShown(r) && r.pixels() == closed);
    CHECK(readerPixels(r.app, r.t, page) == open);
  }
}

// The middle of the screen: some of the text shown.
std::vector<uint8_t> text(const BookRig& r) {
  const Rect a = r.app.screenAreaRect();
  return readerPixels(r.app, r.t, {a.x + a.w / 4, a.y + a.h / 4, a.w / 2, a.h / 2});
}

// The book's line: dragged, dropped, snapped to a chapter, and gone back
// from.
void reader_line() {
  ReaderCard rc;
  rc.add("year.epub", epub_builder::makeEpub(yearBook()));
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown})
    for (const uint32_t full : {1u, 0u}) {
      BookRig r(rc, readersSettings(o));
      setReaderPref(r, 1, full);
      const Key on = o == Orientation::RightEdgeUp ? Key::LeftButton : Key::RightButton;
      for (int i = 0; i < 3; ++i) r.key(on);
      showBars(r);
      LineFinger f(r);
      const std::vector<uint8_t> was = text(r);
      const std::vector<uint8_t> page = r.pixels();
      const int home = f.handle(), w = f.line.w;
      CHECK(home > 0 && home < w / 3 && !f.ring(home + 20));
      // Dragged to the middle: the handle is there, the ring is where
      // reading was, a chapter is named, and the page is as it was.
      const int middle = w / 2 + 3;
      f.drag(home, middle);
      CHECK(f.handle() >= middle - 5 && f.handle() <= middle + 5 && f.ring(home) && text(r) == was);
      if (full) renderBoth(r.app, r.t, o == Orientation::Upright ? "reader-line-drag" : o == Orientation::RightEdgeUp ? "reader-line-drag-turned" : "reader-line-drag-left");
      // A pixel's waver is no move; more is.
      f.move(middle + 1);
      f.move(middle);
      CHECK(f.step(200) == Refresh::None);
      f.move(middle + 12);
      CHECK(f.step(200) == Refresh::Fast);
      f.draw();
      // Up off the line, the handle goes back, and lifted there nothing
      // changes.
      f.move(middle + 12, 120);
      CHECK(f.step() == Refresh::Fast);
      f.draw();
      CHECK(f.handle() == home && f.lift(middle + 12, 120) == Refresh::Fast && text(r) == was && r.pixels() == page);
      f.draw();
      // Dropped: there in one refresh, with the bars still up, and the ring.
      logLines.clear();
      f.drag(home, middle);
      CHECK(f.lift(middle) == Refresh::Fast && logged("ui: reader goto spine=") && logged("why=line") && barsShown(r));
      f.draw();
      const std::vector<uint8_t> there = text(r);
      CHECK(there != was && f.ring(home) && f.handle() >= middle - 14 && f.handle() <= middle + 14);
      if (o == Orientation::Upright && full) renderBoth(r.app, r.t, "reader-line-dropped");
      // Again, from there: the ring stays where it was, and is the way back.
      f.drag(f.handle(), w - 3);
      CHECK(f.ring(home));
      CHECK(f.lift(home) == Refresh::Fast && text(r) == was);
      f.draw();
      // Its ends: the book's first page, and its last.
      f.drag(home, w + 60);
      CHECK(f.handle() == w - 1 && f.lift(w + 60) == Refresh::Fast && logged("ui: reader goto spine=14/14"));
      f.draw();
      const auto [page1, pages] = pageOf(r);
      CHECK(page1 == pages);
      f.drag(f.handle(), -60);
      CHECK(f.handle() == 0);
      f.lift(-60);
      f.draw();
      CHECK(logged("ui: reader goto spine=1/14 place=0 why=line"));
      // Quick, and no handle is drawn on the way.
      f.down(2);
      f.move(40);
      CHECK(f.step(0) == Refresh::None && f.lift(w / 3) == Refresh::Fast && text(r) != was);
      f.draw();
      // A tap goes there too, but on the handle it is nothing.
      const std::vector<uint8_t> third = text(r);
      f.down(f.handle() + 5);
      CHECK(f.lift(f.handle() + 5) == Refresh::None && text(r) == third);
      f.down(home);
      CHECK(f.lift(home) == Refresh::Fast && text(r) == was);
      f.draw();
      // Hidden and shown again, the bars have no ring.
      f.drag(f.handle(), middle);
      f.lift(middle);
      f.draw();
      CHECK(f.ring(home));
      r.tapAt({r.app.screenAreaRect().w / 2, r.app.screenAreaRect().h / 2, 1, 1});
      showBars(r);
      f.draw();
      CHECK(!f.ring(home));
      // A key in the middle of one ends it, and turns the page.
      f.drag(f.handle(), w - 20);
      logLines.clear();
      const std::vector<uint8_t> before = text(r);
      CHECK(r.key(on) == Refresh::Fast && logged("ui: scroll end why=key") && !barsShown(r));
      f.draw();
      CHECK(f.lift(w - 20) == Refresh::None && text(r) != before);
      // So does its lift not coming.
      showBars(r);
      f.draw();
      const std::vector<uint8_t> still = text(r);
      f.drag(f.handle(), 20);
      CHECK(r.app.dropTouch("no_lift") == Refresh::Fast && text(r) == still);
      f.draw();
      CHECK(f.lift(20) == Refresh::None && text(r) == still);
    }
  // Near a tick it goes to the chapter's start.
  BookRig r(rc, readersSettings());
  showBars(r);
  LineFinger f(r);
  int ticks = 0;
  const Point zero = r.app.screenPoint({f.line.x, f.line.y, 0, 0});
  for (int px = 30; px < f.line.w - 8; ++px) {
    if (toneAt(r.app, r.t, zero.x + px, zero.y - 4) != kBlack) continue;
    ++ticks;
    for (const int d : {-4, 4}) {
      logLines.clear();
      f.drag(f.handle(), px + d);
      f.lift(px + d);
      CHECK(logged(" place=0 why=line"));
      f.draw();
      r.tapAt({200, 300, 1, 1});
      showBars(r);
      f.draw();
      f.drag(f.handle(), 5);
      f.lift(5);
      r.tapAt({200, 300, 1, 1});
      showBars(r);
      f.draw();
    }
  }
  CHECK(ticks >= 8 && ticks <= 13);
  // A book with no contents has a tick a chapter; one chapter, none to
  // speak of; and neither trips.
  epub_builder::BookSpec bare = keeperBook();
  bare.nav = bare.ncx = false;
  bare.chapters.resize(1);
  ReaderCard one;
  one.add("bare.epub", epub_builder::makeEpub(bare));
  BookRig b(one, readersSettings());
  showBars(b);
  LineFinger g(b);
  g.drag(g.handle(), g.line.w / 2);
  CHECK(g.lift(g.line.w / 2) == Refresh::Fast && readerPageNo(b) > 1);
  g.draw();
}

// What the Reader keeps in flash: its files, whole and not.
void reader_files() {
  ReaderPlaces p;
  CHECK(p.count() == 0 && !p.put({0, 5, 5}) && p.since(7) == 0);
  for (uint32_t k = 1; k <= 520; ++k) CHECK(p.put({k, k * 3, static_cast<uint16_t>(k)}));
  CHECK(p.count() == 500 && p.at(0).key == 520 && !p.find(20) && p.find(21)->place == 63 && p.since(520) == 0 && p.since(1) == 500);
  CHECK(!p.put({520, 1560, 520}) && p.put({100, 9, kReaderWhole}) && p.at(0).key == 100 && p.count() == 500);
  std::vector<uint8_t> bytes = p.encode();
  ReaderPlaces q;
  CHECK(q.decode(bytes) && q.count() == 500 && q.at(499) == p.at(499) && q.find(100)->far == kReaderWhole);
  ReaderTitles t;
  t[7] = {"Salt and Lanterns", "Tomas Verrin", "salt.epub", true};
  t[8] = {"", "", std::string(251, 'x'), true};
  t[9] = {"Not read", "", "not.epub", false};
  std::string accents;
  for (int i = 0; i < 200; ++i) accents += "é";
  t[10] = {accents, accents + "x", "", true};
  std::vector<uint8_t> titles = encodeReaderTitles(t, {10, 9, 7, 7, 77});
  ReaderTitles u;
  CHECK(decodeReaderTitles(titles, u) && u.size() == 3 && u[7].title == "Salt and Lanterns" && u[7].author == "Tomas Verrin" && u[7].file == "salt.epub");
  CHECK(u[8].read && u[8].title.empty() && u[8].file.empty() && u[10].title.size() == 250 && u[10].author == u[10].title && !u.count(9));
  // Cut short, or a byte changed: none, and no trip.
  for (auto* whole : {&bytes, &titles})
    for (size_t i = 0; i < whole->size(); i += whole == &bytes ? 7 : 1) {
      std::vector<uint8_t> bad(whole->begin(), whole->begin() + static_cast<std::ptrdiff_t>(i));
      ReaderTitles none;
      CHECK(!q.decode(bad) && q.count() == 0 && !decodeReaderTitles(bad, none) && none.empty());
      bad = *whole;
      bad[i] ^= 0x40;
      CHECK(!q.decode(bad) && q.count() == 0 && !decodeReaderTitles(bad, none) && none.empty());
    }
  // One that says it holds more than it does, its CRC right.
  for (auto whole : {bytes, titles}) {
    whole.resize(whole.size() - 4);
    whole[5] = 0xFF, whole[6] = 0x01;
    putU32(whole, ui::crc32(whole.data(), whole.size()));
    ReaderTitles none;
    CHECK(!q.decode(whole) && !decodeReaderTitles(whole, none) && none.empty());
  }
}

// Opens the book `name` of the library from wherever `r` is, and goes
// `pages` on.
void readOn(BookRig& r, const ReaderCard& rc, const char* name, int pages) {
  if (!r.at("screen=reader:library")) {
    readerMenu(r);
    tapMenu(r, 0);
  }
  CHECK(r.at("screen=reader:library"));
  const uint32_t key = readerBookKey(name, rc.card.files.at(std::string("/pxos/books/") + name).size());
  CHECK(r.openBook(key));
  for (int i = 0; i < pages; ++i) r.key(Key::RightButton);
}

// Every book's place, past the seven of the state; and titles kept.
void reader_kept() {
  ReaderCard rc;
  std::vector<std::string> names;
  for (int i = 0; i < 12; ++i) {
    epub_builder::BookSpec b = yearBook();
    b.title = "Volume " + std::to_string(i + 1);
    names.push_back("volume" + std::to_string(i) + ".epub");
    rc.add(names.back(), epub_builder::makeEpub(b));
  }
  store::MemoryFiles flash;
  logLines.clear();
  Rig first;
  first.app.setBooks(&rc.books);
  first.app.setReaderFiles(&flash);
  bool found = false;
  first.app.devOpenApp("reader", first.t += 1000, found);
  CHECK(logged("ui: reader files places=0 result=none titles=0 result=none") && logged("ui: reader list books=12 read=12 ms="));
  CHECK(logged("ui: reader file=reader-titles.bin count=12 ") && flash.files.count(kReaderTitlesFile) == 1);
  // Each to a page of its own, the first of them longest ago.
  BookRig r(rc, testDefaults(), nullptr, &flash);
  std::vector<std::vector<uint8_t>> pages;
  for (int i = 0; i < 12; ++i) {
    readOn(r, rc, names[static_cast<size_t>(i)].c_str(), i + 1);
    pages.push_back(r.pixels());
  }
  r.key(Key::BottomButton);
  CHECK(logged("ui: reader file=reader-places.bin count=12 "));
  const AppPrefs state = r.app.appPrefs();
  const auto again = [&](store::Files* files, const AppPrefs* prefs, int kept) {
    logLines.clear();
    BookRig a(rc, testDefaults(), prefs, files);
    int there = 0;
    for (int i = 0; i < 12; ++i) {
      readOn(a, rc, names[static_cast<size_t>(i)].c_str(), 0);
      if (a.pixels() == pages[static_cast<size_t>(i)]) ++there;
    }
    CHECK(there == kept);
    if (there != kept) std::fprintf(stderr, "  %d places kept, not %d\n", there, kept);
  };
  // After a restart, all twelve, and no book opened for its title.
  store::MemoryFiles was = flash;
  again(&flash, &state, 12);
  CHECK(logged("titles=12 result=loaded") && logged("ui: reader list books=12 read=0 ms="));
  // With the state lost they are all there but that none reopens.
  flash = was;
  again(&flash, nullptr, 12);
  // The book it was left in comes back before anything is listed: by its
  // file's name, or with that not kept by the card's, and kept then.
  r.app.devOpenApp("reader", r.t += 1000, found);
  readOn(r, rc, names[4].c_str(), 2);
  r.key(Key::RightButton);
  r.key(Key::BottomButton);
  const AppPrefs inBook = r.app.appPrefs();
  store::MemoryFiles empty;
  store::MemoryFiles full = flash;
  for (store::MemoryFiles* files : {&full, &empty, &empty}) {
    const bool first = files == &empty && empty.files.empty();
    logLines.clear();
    rc.card.readAtCalls = 0;
    Rig a(testDefaults());
    a.app.setBooks(&rc.books);
    a.app.setAppPrefs(inBook);
    a.app.setReaderFiles(files);
    a.app.devOpenApp("reader", a.t += 1000, found);
    CHECK(a.at("screen=reader:page") && logged("why=reopen") && !logged("ui: reader list"));
    // The book's own reads, and fewer than the twelve books' would be.
    CHECK(rc.card.readAtCalls > 0 && rc.card.readAtCalls < 12);
    CHECK(logged(first ? "ui: reader file=reader-titles.bin count=1 " : "ui: reader reopen") == first);
    // The library lists them, when it is asked for.
    logLines.clear();
    readerMenu(a);
    tapMenu(a, 0);
    CHECK(a.at("screen=reader:library") && logged("ui: reader list books=12 ") && a.app.readerBookAt(0) == readerBookKey(names[4], rc.card.files.at("/pxos/books/" + names[4]).size()));
  }
  CHECK(empty.files.count(kReaderTitlesFile) == 1);
  // Gone, it is the library, listed.
  {
    ReaderCard other;
    other.shelve();
    logLines.clear();
    Rig a(testDefaults());
    a.app.setBooks(&other.books);
    a.app.setAppPrefs(inBook);
    a.app.devOpenApp("reader", a.t += 1000, found);
    CHECK(a.at("screen=reader:library") && logged(" missing") && logged("ui: reader list books=4 read=4"));
  }
  // With no file, or a damaged one, the state's seven, which are carried
  // over into a new one.
  store::MemoryFiles none;
  again(&none, &state, 7);
  CHECK(logged("ui: reader files places=7 result=none titles=0 result=none"));
  for (const char* name : {kReaderPlacesFile, kReaderTitlesFile}) {
    flash = was;
    flash.files[name][9] ^= 1;
    again(&flash, &state, name == std::string(kReaderPlacesFile) ? 7 : 12);
    CHECK(logged("result=damaged"));
  }
  // Flash that takes no more is a place lost, and no more than that.
  flash = was;
  flash.failAll = true;
  again(&flash, &state, 12);
  CHECK(logged("ui: reader file=reader-places.bin count=12 bytes=131 ok=0"));
  // A book that is new is read alone, and one that does not open again at
  // every start, with no title kept.
  flash = was;
  rc.add("new.epub", epub_builder::makeEpub(yearBook()));
  rc.add("bad.epub", std::vector<uint8_t>(300, 'x'));
  for (const int read : {2, 1}) {
    logLines.clear();
    Rig n;
    n.app.setBooks(&rc.books);
    n.app.setReaderFiles(&flash);
    n.app.devOpenApp("reader", n.t += 1000, found);
    CHECK(logged(("ui: reader list books=14 read=" + std::to_string(read) + " ms=").c_str()));
  }
}

// The library as designed, its books' progress from the file alone.
void reader_library_designed() {
  struct Book {
    const char *title, *author;
    int far;  // percent; -1 not begun, -2 begun, and not known how far
  };
  const Book books[] = {{"The Keeper's Year", "Ines Calder", 38}, {"Salt and Lanterns", "Tomas Verrin", 72},
                        {"A Field Guide to Small Machines", "Oda Pell", 11}, {"Night Ferry", "Jonas Ambry", 96},
                        {"The Sailor's Daughters", "Mirela Quist", -2}, {"How Bridges Stand", "R. T. Osgood", 1},
                        {"Eleven Winters", "Petra Halloway", -1}, {"Low Tide Stories", "Wen Tallis", -1},
                        {"The Orchard Ledger", "Wen Tallis", -1}, {"The Second Orchard Ledger", "Wen Tallis", -1},
                        {"Unbroken Weather", "Ines Calder", -1}};
  ReaderCard rc;
  ReaderPlaces places;
  for (int i = static_cast<int>(std::size(books)) - 1; i >= 0; --i) {
    const Book& b = books[i];
    epub_builder::BookSpec spec = yearBook();
    spec.title = b.title;
    spec.author = b.author;
    const std::vector<uint8_t> bytes = epub_builder::makeEpub(spec);
    const std::string name = "book" + std::to_string(i) + ".epub";
    rc.add(name, bytes);
    if (b.far != -1)
      places.put({readerBookKey(name, bytes.size()), 5, b.far < 0 ? kReaderUnknown : static_cast<uint16_t>(b.far * 100)});
  }
  store::MemoryFiles flash;
  flash.files[kReaderPlacesFile] = places.encode();
  const auto draw = [&](Settings s, const char* name) {
    s.border = Border{{8, 4, 4, 4}};
    Rig r(s);
    r.app.setBooks(&rc.books);
    r.app.setReaderFiles(&flash);
    bool found = false;
    r.app.devOpenApp("reader", r.t += 1000, found);
    CHECK(found && logged("ui: reader files places=6 result=loaded"));
    for (int i = 0; i < 3; ++i) {
      const std::string file = "book" + std::to_string(i) + ".epub";
      CHECK(r.app.readerBookAt(i) == readerBookKey(file, rc.card.files.at("/pxos/books/" + file).size()));
    }
    renderBoth(r.app, r.t, name);
    if (s.orientation != Orientation::Upright) return;
    // Each bar is as long as its book is far in.
    Screen sc;
    Surface px = sc.surface(RenderMode::Mono);
    r.app.draw(px, r.t);
    for (int i = 0; i < static_cast<int>(std::size(books)) && r.app.readerBookAt(i) != 0; ++i) {
      const Rect c = r.app.readerBookRect(i);
      const Point z = r.app.screenPoint({c.x, c.y, 0, 0});
      int thick = 0, line = 0;
      for (int x = 8; x < c.w - 8; ++x) {
        const int y = z.y + c.h - lay().px(27);
        thick += px.at(z.x + x, y) < 0x80;
        line += px.at(z.x + x, y + 2) < 0x80;
      }
      const int w = c.w - lay().px(39);
      CHECK(line == (books[i].far == -1 ? 0 : w));
      CHECK(thick == (books[i].far < 0 ? 0 : std::max(5, w * books[i].far / 100)));
    }
  };
  draw(readersDesign(), "reader-library");
  draw(heldAs(Orientation::RightEdgeUp), "reader-library-turned");
}

// The library's list, kept while the card is the same one, and made again
// when it may not be.
void reader_list_kept() {
  ReaderCard rc;
  rc.shelve();
  const auto keyOf = [&](const char* name) {
    return readerBookKey(name, rc.card.files.at(std::string("/pxos/books/") + name).size());
  };
  const uint32_t lamp = keyOf("lamp-keeper.epub"), tides = keyOf("tides.epub");
  Rig r;
  r.app.setBooks(&rc.books);
  bool found = false;
  // What opening the library logs of its list.
  const auto listed = [&](auto&& open, const char* line) {
    logLines.clear();
    open();
    CHECK(r.at("screen=reader:library") && logged(line));
  };
  const auto fromHome = [&] { r.app.devOpenApp("reader", r.t += 1000, found); };
  const auto library = [&] {
    readerMenu(r);
    tapMenu(r, 0);
  };
  const auto open = [&](uint32_t key) {
    for (int i = 0; r.app.readerBookAt(i) != 0; ++i)
      if (r.app.readerBookAt(i) == key) {
        tapBook(r, i);
        break;
      }
    CHECK(r.at("screen=reader:page"));
  };
  listed(fromHome, "ui: reader list books=4 read=4 ms=");
  const int reads = rc.card.folderReads;
  // From a book, it is first; and nothing is asked of the card.
  open(lamp);
  listed(library, "ui: reader list books=4 kept=1");
  CHECK(r.app.readerBookAt(0) == lamp);
  open(tides);
  listed(library, "ui: reader list books=4 kept=1");
  CHECK(r.app.readerBookAt(0) == tides && r.app.readerBookAt(1) == lamp);
  r.key(Key::BottomButton);
  listed(fromHome, "ui: reader list books=4 kept=1");
  CHECK(rc.card.folderReads == reads);
  // The card looked at again: a new book on it, and one gone.
  rc.add("year.epub", epub_builder::makeEpub(yearBook()));
  rc.card.files.erase("/pxos/books/garden.epub");
  open(lamp);
  listed(library, "ui: reader list books=4 read=1 ms=");
  CHECK(r.app.readerBookAt(0) == lamp && rc.card.folderReads == reads + 1);
  // Out, and in again.
  open(lamp);
  rc.ready = false;
  listed(library, "ui: reader list card=not_ready");
  CHECK(r.app.readerBookAt(0) == 0);
  r.key(Key::BottomButton);
  rc.ready = true;
  listed(fromHome, "ui: reader list books=4 read=0 ms=");
  // A book that is not there when it is opened: the card is not what it
  // was, though nothing has said so.
  rc.card.files.erase("/pxos/books/tides.epub");
  for (int i = 0; i < 4; ++i)
    if (r.app.readerBookAt(i) == tides) tapBook(r, i);
  CHECK(r.at("screen=reader:library page=1/1 overlay=alert"));
  tapButton(r, 0);
  r.key(Key::BottomButton);
  listed(fromHome, "ui: reader list books=3 read=0 ms=");
}

// The page dark: light on black, drawn by the Reader, and what is over it
// (the bars, the strip, a menu) as it is over a light page.
void reader_dark_page() {
  ReaderCard rc;
  rc.add("year.epub", epub_builder::makeEpub(yearBook()));
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp})
    for (const uint32_t full : {1u, 0u}) {
      BookRig r(rc, readersSettings(o));
      setReaderPref(r, 1, full);
      const std::vector<uint8_t> light = text(r);
      setReaderPref(r, 7, 1);
      const std::vector<uint8_t> dark = text(r);
      CHECK(dark != light && dark.size() == light.size());
      // Mostly black now, where it was mostly white, and still some ink.
      size_t black = 0, white = 0;
      for (uint8_t v : dark) (v < 0x80 ? black : white)++;
      CHECK(black > dark.size() * 3 / 4 && white > 0);
      const std::string turned = o == Orientation::Upright ? "" : "-turned";
      renderBoth(r.app, r.t, ((full ? std::string("reader-dark") : std::string("reader-dark-full-screen-off")) + turned).c_str());
      if (full) {
        showBars(r);
        renderBoth(r.app, r.t, ("reader-dark-strip" + turned).c_str());
        if (o == Orientation::Upright) {
          r.tapAt({4, 4, 1, 1});
          CHECK(over(r, "menu"));
          renderBoth(r.app, r.t, "reader-dark-menu");
          r.tapAt({300, 400, 1, 1});
        }
      }
      setReaderPref(r, 7, 0);
      CHECK(text(r) == light);
    }
}

// A chapter's title at twice its pixels: Titles Smoothed (EPX) changes
// only the title, and Doubled puts the blocks back.
void reader_smooth_titles() {
  epub_builder::BookSpec b;
  b.title = "Titles";
  b.author = "A. Placeholder";
  b.chapters = {{"Relentless", "<h1>35. Relentless</h1><p>" + keeperParagraph(0) + "</p>"},
                {"Wave", "<h1>W, K &amp; S: a Wave</h1><p>" + keeperParagraph(1) + "</p>"}};
  ReaderCard rc;
  rc.add("titles.epub", epub_builder::makeEpub(b));
  BookRig r(rc, readersSettings(Orientation::Upright));
  auto page = [&] { return readerPixels(r.app, r.t, r.app.screenAreaRect()); };
  for (const uint32_t font : {3u, 1u}) {  // Compact, Classic
    setReaderPref(r, 0, font);
    const std::vector<uint8_t> doubled = page();
    setReaderPref(r, 8, 1);
    const std::vector<uint8_t> smoothed = page();
    CHECK(smoothed != doubled && smoothed.size() == doubled.size());
    // Only a little changes: the title's corners.
    size_t changed = 0;
    for (size_t i = 0; i < doubled.size(); ++i) changed += doubled[i] != smoothed[i];
    CHECK(changed > 0 && changed < doubled.size() / 50);
    const std::string name = font == 3 ? "compact" : "classic";
    renderBoth(r.app, r.t, ("reader-titles-smoothed-" + name).c_str());
    setReaderPref(r, 8, 0);
    renderBoth(r.app, r.t, ("reader-titles-doubled-" + name).c_str());
    CHECK(page() == doubled);
  }
  CHECK(r.app.settingsFileText().find("\nreader-titles: Doubled\n") != std::string::npos);
}

// A book for the turned page: a chapter that opens with a title, and one
// with a block quote, each over a few pages.
epub_builder::BookSpec columnsBook() {
  epub_builder::BookSpec b;
  b.title = "Two Columns";
  b.author = "A. Placeholder";
  std::string first = "<h1>The Keeper's Night</h1>";
  for (int k = 0; k < 30; ++k) first += "<p>" + keeperParagraph(k) + "</p>";
  std::string second = "<p>" + keeperParagraph(8) + "</p>";
  second += "<blockquote><p>" + keeperParagraph(9) + "</p><p>" + keeperParagraph(10) + "</p></blockquote>";
  for (int k = 11; k < 16; ++k) second += "<p>" + keeperParagraph(k) + "</p>";
  b.chapters = {{"The Keeper's Night", first}, {"The Log", second}};
  return b;
}

// Turned, the page is the screen's whole width: in two columns by default
// (Preferences… > Turned), or one. Upright, Turned changes nothing. A turn
// of the screen keeps the place.
void reader_turned_columns() {
  ReaderCard rc;
  rc.add("columns.epub", epub_builder::makeEpub(columnsBook()));
  const Orientation turnedUp = Orientation::RightEdgeUp;
  // Onward, as held right edge up (reader_side_keys()).
  const Key onward = Key::LeftButton;
  // Upright: the same pixels with either choice.
  {
    BookRig u(rc, readersSettings());
    const std::vector<uint8_t> two = u.pixels();
    setReaderPref(u, 9, 0);
    CHECK(u.pixels() == two);
    CHECK(u.app.settingsFileText().find("\nreader-turned: 1 column\n") != std::string::npos);
  }
  for (const uint32_t font : {3u, 1u}) {  // Compact, Classic
    const std::string name = font == 3 ? "compact" : "classic";
    const int line = fonts::family(font == 3 ? FontFamily::Compact : FontFamily::Classic).layoutLine;
    logLines.clear();
    BookRig r(rc, testDefaults());
    setReaderPref(r, 0, font);
    r.key(Key::BottomButton);  // home
    {
      BookRig t(rc, heldAs(turnedUp), &r.app.appPrefs());
      CHECK(t.app.settingsFileText().find("\nreader-turned: 2 columns\n") != std::string::npos);
      // 800 less a 20 px margin at each side, a 40 px gutter: two of 360.
      CHECK(logged((" w=760 h=448 line=" + std::to_string(line) + " columns=2 column=360 gutter=40").c_str()));
      CHECK(t.at("screen=reader:page page=1/"));
      // Ink in both columns, and none in the gutter.
      const Rect left = {20, 16, 360, 448}, gutter = {380, 16, 40, 448}, right = {420, 16, 360, 448};
      const auto inked = [&](const Rect& box) {
        size_t n = 0;
        for (uint8_t v : readerPixels(t.app, t.t, box)) n += v < 0x80;
        return n;
      };
      CHECK(inked(left) > 0 && inked(right) > 0 && inked(gutter) == 0);
      renderBoth(t.app, t.t, ("reader-turned-columns-title-" + name).c_str());
      // The second chapter's first page: its block quote, set in within its
      // column.
      for (int k = 0; k < 20 && !logged("spine=2/2"); ++k) t.key(onward);
      CHECK(logged("ui: reader page to=1/") && logged("spine=2/2"));
      renderBoth(t.app, t.t, ("reader-turned-columns-quote-" + name).c_str());
      CHECK(inked(gutter) == 0);
      // One column: the whole 760 px.
      logLines.clear();
      setReaderPref(t, 9, 0);
      t.pixels();
      CHECK(logged((" w=760 h=448 line=" + std::to_string(line)).c_str()) && !logged(" columns="));
      CHECK(inked(gutter) > 0);
      renderBoth(t.app, t.t, ("reader-turned-one-column-quote-" + name).c_str());
    }
  }
  // The place across a turn of the screen, by the Rotation action: upright,
  // turned in two columns or one, upright again, the same page.
  // (test_reader_layout's test_columns() checks the turned page holds it.)
  Settings rotates = readersSettings();
  rotates.lastTurned = turnedUp;
  BookRig r(rc, rotates);
  const std::string start = r.where();
  for (int k = 0; k < 3; ++k) r.key(Key::RightButton);
  const std::string before = r.where();
  CHECK(before != start && readerPageNo(r) == 4);
  for (const uint32_t columns : {1u, 0u}) {
    setReaderPref(r, 9, columns);
    logLines.clear();
    CHECK(r.bar(ButtonAction::Rotation) == Refresh::Full && turned(r.app.orientation()));
    CHECK(r.at("screen=reader:page page="));
    CHECK(logged(columns ? " columns=2 " : " w=") && (columns || !logged(" columns=")));
    CHECK(readerPageNo(r) >= 1);
    CHECK(r.bar(ButtonAction::Rotation) == Refresh::Full && !turned(r.app.orientation()));
    CHECK(r.where() == before);
  }
}

void test_reader_book() {
  reader_old_preferences();
  reader_dialogs();
  reader_page_preferences();
  reader_contents();
  reader_side_keys();
  reader_strip();
  reader_keyboard_over_page();
  reader_dark_page();
  reader_smooth_titles();
  reader_turned_columns();
  reader_line();
  reader_files();
  reader_kept();
  reader_list_kept();
  reader_library_designed();
}

}  // namespace
