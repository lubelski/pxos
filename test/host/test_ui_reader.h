// The Reader (app_reader.cpp, docs/reader.md): the library of books on a
// model card, a book opened at its place, pages turned by the bar, the
// side buttons and taps, across chapters both ways, Contents, the place
// kept per book across leaving, a restart and a deep sleep, the Font
// preference, turning, the black border, and the books and cards that cannot be read. Every
// book here is built from text written for these tests (epub_builder.h).
// Included by test_ui.cpp.
#pragma once

#include <mutex>

#include "../../src/book/card_books.h"
#include "epub_builder.h"

namespace {

// Prose for the test books, written for them: a lighthouse keeper's year.
std::string keeperParagraph(int i) {
  static const char* const kSentences[] = {
      "The keeper climbed the stairs at dusk, one hundred and twelve of them, and lit the lamp.",
      "Below him the water turned from grey to black, and the first ship's lights came up out of the south.",
      "He wrote the weather in the log: wind from the west, a little rain, the glass falling.",
      "On clear nights he could see the town across the bay, its windows going out one by one.",
      "There was bread to bake on Tuesdays, and the brass to polish every morning without fail.",
      "Once a month the supply boat came, if the sea allowed it, with letters and tea and oil.",
      "He kept a small garden in the lee of the wall, where the salt wind could not reach the beans.",
      "The gulls knew him, and waited on the rail for the crusts he saved from his breakfast.",
      "In winter the storms came one after another, and the whole tower hummed like a struck bell.",
      "He did not mind the quiet; it was the noise of the town that he had never learned to like.",
  };
  std::string p;
  for (int k = 0; k < 4; ++k) {
    if (k) p += ' ';
    p += kSentences[(i * 3 + k) % 10];
  }
  return p;
}

epub_builder::BookSpec keeperBook() {
  epub_builder::BookSpec b;
  b.title = "The Lamp Keeper's Log";
  b.author = "A. Placeholder";
  std::string one = "<h1>Chapter One</h1><h2>Wind</h2>";
  for (int i = 0; i < 14; ++i) one += "<p>" + keeperParagraph(i) + "</p>\n";
  std::string two = "<h1>Chapter Two</h1><h2>Rain</h2><p>" + keeperParagraph(3) +
                    "</p><p>What he kept in the store room:</p><ul><li>Oil for the lamp, forty gallons</li>"
                    "<li>Wicks, trimmed and boxed</li><li>Flour, tea and salt</li></ul>";
  for (int i = 4; i < 9; ++i) two += "<p>" + keeperParagraph(i) + "</p>\n";
  std::string three = "<h1>Chapter Three</h1><h2>Ships</h2>";
  for (int i = 6; i < 9; ++i) three += "<p>" + keeperParagraph(i) + "</p>\n";
  b.chapters = {{"Chapter One: Wind", one}, {"Chapter Two: Rain", two}, {"Chapter Three: Ships", three}};
  return b;
}

epub_builder::BookSpec tidesBook() {
  epub_builder::BookSpec b;
  b.title = "Notes on Tides";
  b.author = "B. Example";
  b.chapters = {{"High Water", "<h1>High Water</h1><p>" + keeperParagraph(1) + "</p>"},
                {"Low Water", "<h1>Low Water</h1><p>" + keeperParagraph(2) + "</p>"}};
  return b;
}

epub_builder::BookSpec gardenBook() {
  epub_builder::BookSpec b;
  b.title = "A Garden Year";
  b.author = "";
  b.nav = false;  // its contents from the NCX
  b.chapters = {{"Spring", "<h1>Spring</h1><p>" + keeperParagraph(6) + "</p>"}};
  return b;
}

epub_builder::BookSpec longNamesBook() {
  epub_builder::BookSpec b;
  b.title = "The Complete and Unabridged Account of a Lighthouse Keeper's Many Winters on the Rock";
  b.author = "Abigail Placeholder-Examplesworth, with Notes by Her Assistant Keeper";
  b.chapters = {{"Winter", "<h1>Winter</h1><p>" + keeperParagraph(8) + "</p>"}};
  return b;
}

// A model card with a books folder, and the Reader's view of it.
struct ReaderCard {
  fake_card::FakeCard card;
  storage::Card c{card, nullptr};
  std::mutex lock;
  bool ready = true;
  uint32_t looks = 1;  // another: the card may hold other books
  book::CardBooks books{card, card, lock, [this] { return ready; }, [this] { return looks; }};
  ReaderCard() {
    c.check();
    card.folders.insert("/pxos");
  }
  void add(const std::string& name, const std::vector<uint8_t>& bytes) {
    card.folders.insert("/pxos/books");
    card.files["/pxos/books/" + name] = bytes;
    ++looks;
  }
  void shelve() {
    add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
    add("tides.epub", epub_builder::makeEpub(tidesBook()));
    add("garden.epub", epub_builder::makeEpub(gardenBook()));
    const std::string text = "Not a book: a letter saved with the wrong name, long enough to look in.";
    add("broken.epub", std::vector<uint8_t>(text.begin(), text.end()));
  }
};

// The log's line for a book opened, up to its place: which book, by its key.
std::string openedLine(const ReaderCard& rc, const char* file) {
  char line[64];
  std::snprintf(line, sizeof(line), "ui: reader open book=%08lx spine=",
                static_cast<unsigned long>(readerBookKey(file, rc.card.files.at(std::string("/pxos/books/") + file).size())));
  return line;
}

constexpr Point kReaderIcon = {kAppX(AppId::Reader), kAppY(AppId::Reader)};

// The Reader's preferences: Font (0), Full screen (1, Off 0, On 1), Line
// spacing (2), Margins (3), Paragraphs (4), and Side keys (5, On 0, Off 1).
void setReaderPref(Rig& r, int pref, uint32_t value) {
  AppPrefs p = r.app.appPrefs();
  p.set(p.find("reader"), pref, value);
  r.app.setAppPrefs(p);
}

// The design's screen: the 5-way Nav, and a black border.
Settings readersDesign() {
  Settings s = withBorder(Border{{8, 4, 4, 4}});
  s.barLayout = BarLayout::Navigator;
  return s;
}

// Without its side keys, whose tests are test_ui_reader_book.h's: a page
// has the tap areas it had before them.
void openReaderApp(Rig& r) {
  setReaderPref(r, 5, 1);
  r.tap(kReaderIcon.x, kReaderIcon.y);
  r.after();
}

// The middle of Contents' row `k`, upright.
int readerRowY(int k, FontFamily f = testFamily) { return lay(f).listTop() + k * lay(f).rowH() + lay(f).rowH() / 2; }
// Taps the library's book `k`, of the page it shows.
template <class R>
Refresh tapBook(R& r, int k) {
  const Point p = r.app.tapPoint(r.app.readerBookRect(k));
  return r.tap(p.x, p.y);
}

// The bar's Menu from a book's page: full screen, a tap near the top
// shows the bars first.
void readerMenu(Rig& r) {
  if (r.where().find(" bars=hidden") != std::string::npos) {
    const Point top = r.app.tapPoint({r.app.screenAreaRect().w / 2, 8, 1, 1});
    r.tap(top.x, top.y);
  }
  r.tap(kBarMenu, kBarY);
}

// The page shown, from the App's description ("page=3/12"): 3.
int readerPageNo(const Rig& r) {
  const std::string w = r.where();
  const size_t at = w.find(" page=");
  return at == std::string::npos ? -1 : std::atoi(w.c_str() + at + 6);
}

void test_reader_library_and_pages() {
  ReaderCard rc;
  rc.shelve();
  Rig r;
  r.app.setBooks(&rc.books);
  // The page with its title row and device bar, Full screen Off; full
  // screen is test_reader_full_screen's.
  setReaderPref(r, 1, 0);
  openReaderApp(r);
  CHECK(logged("ui: app state load app=reader view=library book=00000000 place=0:0 why=launcher"));
  CHECK(logged("ui: reader list books=4 read=4"));
  CHECK(r.at("screen=reader:library page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "reader-library");
  // A to Z by title, the file's name for one with none: A Garden Year,
  // broken, Notes on Tides, The Lamp Keeper's Log.
  CHECK(tapBook(r, 1) == Refresh::Fast);
  CHECK(logged("ui: reader open book=") && logged("result=not_zip why=library"));
  CHECK(r.at("screen=reader:library page=1/1 overlay=alert"));
  renderBoth(r.app, r.t, "reader-cant-open");
  tapButton(r, 0);
  CHECK(r.at("screen=reader:library page=1/1 overlay=none"));
  // The Lamp Keeper's Log, from its start: the chapter's heading.
  logLines.clear();
  CHECK(tapBook(r, 3) == Refresh::Fast);
  CHECK(logged((openedLine(rc, "lamp-keeper.epub") + "1/3 place=0 why=library").c_str()));
  CHECK(r.at("screen=reader:page page=1/"));
  CHECK(logged("ui: reader chapter spine=1/3 bytes="));
  CHECK(logged(" result=ok"));
  renderBoth(r.app, r.t, "reader-chapter-opening");
  const std::string first = r.where();
  // The bar's Down, the right side button (Page down), and a tap on the
  // page's right part each turn a page on; Up, the left button and the
  // left third back.
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(logged("ui: reader page to=2/") && logged("spine=1/3 from=key"));
  CHECK(r.at("screen=reader:page page=2/"));
  renderBoth(r.app, r.t, "reader-mid-chapter");
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=3/"));
  CHECK(r.tap(400, 400) == Refresh::Fast);
  CHECK(logged("from=tap"));
  CHECK(r.at("screen=reader:page page=4/"));
  CHECK(r.tap(40, 400) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=3/"));
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast);
  CHECK(r.where() == first);
  // At the book's first page, back does nothing.
  CHECK(r.tap(kBarUp, kBarY) == Refresh::None);
  CHECK(logged("ui: reader page unchanged at=1/"));
  // On past the chapter's end into the next, and back to its last page.
  int turns = 0;
  logLines.clear();
  while (!logged("spine=2/3") && turns < 40) {
    r.tap(kBarDown, kBarY);
    ++turns;
  }
  CHECK(logged("ui: reader chapter spine=2/3"));
  CHECK(logged("ui: reader page to=1/") && logged("spine=2/3 from=key"));
  renderBoth(r.app, r.t, "reader-chapter-two");
  logLines.clear();
  r.tap(kBarUp, kBarY);
  CHECK(logged("spine=1/3 from=key"));
  CHECK(r.at((std::string("screen=reader:page page=") + std::to_string(turns) + "/" + std::to_string(turns)).c_str()));
  r.tap(kBarDown, kBarY);

  // Book > Contents: the chapters, where the reader is in Bold; a row
  // jumps there.
  r.tap(kBarMenu, kBarY);
  CHECK(logged("ui: menu open title=Book"));
  renderBoth(r.app, r.t, "reader-menu");
  CHECK(tapMenu(r, 1) == Refresh::Fast);
  CHECK(logged("ui: reader view=contents why=menu"));
  CHECK(r.at("screen=reader:contents page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "reader-contents");
  CHECK(r.tap(200, readerRowY(2)) == Refresh::Fast);
  CHECK(logged("ui: reader goto spine=3/3 why=contents"));
  CHECK(r.at("screen=reader:page page=1/"));
  // Done goes back without moving.
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 1);
  CHECK(r.at("screen=reader:contents"));
  const Point done = r.app.tapPoint(r.app.lowerLeftButtonAt(0));
  CHECK(r.tap(done.x, done.y) == Refresh::Fast);
  CHECK(logged("ui: reader view=page why=done"));

  // Home keeps the place; the Reader opens there again.
  CHECK(r.key(Key::BottomButton) == Refresh::Full);
  CHECK(logged("ui: app state save app=reader view=page book="));
  CHECK(logged("place=2:0 changed=1 why=home"));
  logLines.clear();
  openReaderApp(r);
  CHECK(logged("view=page") && logged("place=2:0 why=launcher"));
  // The book is still open; its chapter, let go on leaving, is read again.
  CHECK(r.at("screen=reader:page page=1/"));
  CHECK(logged("ui: reader chapter spine=3/3"));
  // A restart: the state, as NVS would hold it, on a new App.
  {
    Rig b;
    b.app.setBooks(&rc.books);
    b.app.setAppPrefs(r.app.appPrefs());
    openReaderApp(b);
    CHECK(b.at("screen=reader:page page=1/"));
    CHECK(logged("ui: reader chapter spine=3/3"));
  }
  // Library first in the list now: the book just read.
  r.tap(kBarMenu, kBarY);
  CHECK(tapMenu(r, 0) == Refresh::Fast);
  CHECK(logged("ui: reader view=library why=menu"));
  CHECK(logged("ui: reader list books=4 kept=1"));
  renderBoth(r.app, r.t, "reader-library-recent");
  logLines.clear();
  tapBook(r, 0);
  CHECK(logged((openedLine(rc, "lamp-keeper.epub") + "3/3").c_str()));
  // A second book has its own place; the first keeps its.
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  tapBook(r, 3);  // Notes on Tides (A Garden Year, broken before it)
  CHECK(logged((openedLine(rc, "tides.epub") + "1/2 place=0").c_str()));
  r.tap(kBarDown, kBarY);
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  tapBook(r, 1);  // The Lamp Keeper's Log, second now
  CHECK(logged((openedLine(rc, "lamp-keeper.epub") + "3/3").c_str()));
}

// A book's title, its author, its file's name and what is in it are the
// owner's: all through it, on the card and off it, no log line has any.
void test_reader_names_stay() {
  ReaderCard rc;
  epub_builder::BookSpec quokkas;
  quokkas.title = "Quokkas of Zanzibar";
  quokkas.author = "Wilhelmina Xylander";
  quokkas.chapters = {{"Wombats", "<h1>Wombats</h1><p>Numbats and bilbies.</p>"},
                      {"Bandicoots", "<h1>Bandicoots</h1><p>Potoroos.</p>"}};
  rc.add("numbat-book.epub", epub_builder::makeEpub(quokkas));
  const std::string text = "not a book";
  rc.add("bilby-notes.epub", std::vector<uint8_t>(text.begin(), text.end()));
  std::vector<std::string> all;
  const auto keep = [&](const Rig& r) {
    all.insert(all.end(), logLines.begin(), logLines.end());
    logLines.clear();
    all.push_back(r.where());
  };
  Rig r;
  r.app.setBooks(&rc.books);
  setReaderPref(r, 1, 0);
  openReaderApp(r);
  keep(r);
  tapBook(r, 0);  // the broken one: an alert
  CHECK(r.at("screen=reader:library page=1/1 overlay=alert"));
  keep(r);
  tapButton(r, 0);
  tapBook(r, 1);
  CHECK(r.at("screen=reader:page"));
  for (int i = 0; i < 4; ++i) r.tap(kBarDown, kBarY);
  keep(r);
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 1);
  CHECK(r.at("screen=reader:contents"));
  r.tap(200, readerRowY(1));
  keep(r);
  r.key(Key::BottomButton);
  openReaderApp(r);
  r.app.sleep(r.t, 80);
  r.app.wake(r.t, r.app.clockMs(r.t));
  keep(r);
  r.key(Key::BottomButton);
  rc.card.files.clear();
  rc.ready = false;
  Rig gone;
  gone.app.setBooks(&rc.books);
  gone.app.setAppPrefs(r.app.appPrefs());
  openReaderApp(gone);
  rc.ready = true;
  gone.app.tick(gone.t += 100);
  keep(gone);
  CHECK(all.size() > 30);
  for (const std::string& line : all)
    for (const char* words : {"uokka", "anzibar", "ilhelmina", "ylander", "ombat", "umbat", "ilb", "andicoot", "otoroo"}) {
      CHECK(line.find(words) == std::string::npos);
      if (line.find(words) != std::string::npos) std::fprintf(stderr, "  logged: %s\n", line.c_str());
    }
}

void test_reader_font_turned_and_sleep() {
  ReaderCard rc;
  rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
  Rig r;
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  tapBook(r, 0);
  for (int i = 0; i < 2; ++i) r.key(Key::RightButton);
  CHECK(r.at("screen=reader:page page=3/"));
  // Its own Font, as Memos' (Options > Preferences…): Compact, then
  // Classic, then System again: the same page as before.
  const std::string before = r.where();
  AppPrefs p = r.app.appPrefs();
  const int reader = p.find("reader");
  CHECK(reader >= 0);
  p.set(reader, 0, 3);  // Compact
  r.app.setAppPrefs(p);
  CHECK(logged("ui: app prefs app=reader font=Compact"));
  CHECK(r.at("screen=reader:page page="));
  CHECK(readerPageNo(r) >= 1 && readerPageNo(r) <= 3);
  renderBoth(r.app, r.t, "reader-page-compact");
  p.set(reader, 0, 1);  // Classic
  r.app.setAppPrefs(p);
  renderBoth(r.app, r.t, "reader-page-classic");
  CHECK(r.app.settingsFileText().find("\nreader-font: Classic\n") != std::string::npos);
  p.set(reader, 0, 0);  // System
  r.app.setAppPrefs(p);
  CHECK(r.where() == before);
  // Turned: the same place, on the turned page that holds it, and a tap
  // on the right turns on.
  r.key(Key::BottomButton);
  {
    Rig t(heldAs(Orientation::RightEdgeUp));
    t.app.setBooks(&rc.books);
    t.app.setAppPrefs(r.app.appPrefs());
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, kTurnedAppX(AppId::Reader), kTurnedAppY(AppId::Reader));
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=reader:page page="));
    const int turnedPage = readerPageNo(t);
    // Turned full screen a page is two columns of 360 x 448 against
    // upright's 440 x 768, with less room above the chapter's title, so
    // upright's third page is about the third turned.
    CHECK(turnedPage >= 2 && turnedPage <= 4);
    renderBoth(t.app, t.t, "reader-turned");
    CHECK(tapSeen(t, 700, 300) == Refresh::Fast);
    CHECK(readerPageNo(t) == turnedPage + 1);
  }
  // Deep sleep and back: the sleep record says the Reader, the state its
  // place.
  openReaderApp(r);
  CHECK(r.where() == before);
  r.app.sleep(r.t, 80);
  CHECK(logged("ui: app state save app=reader view=page"));
  const ResumeState rs = r.app.resumeState(r.t);
  CHECK(rs.screen == 13);
  Rig b;
  b.app.setBooks(&rc.books);
  b.app.setAppPrefs(r.app.appPrefs());
  logLines.clear();
  b.app.restore(rs, b.t, 0);
  CHECK(logged("why=restore"));
  CHECK(logged("why=reopen"));
  CHECK(b.where() == before);
  // The card not ready yet (just after a wake): the library says so, and
  // the book opens once it is.
  rc.ready = false;
  Rig w;
  w.app.setBooks(&rc.books);
  w.app.setAppPrefs(r.app.appPrefs());
  logLines.clear();
  w.app.restore(rs, w.t, 0);
  CHECK(w.at("screen=reader:library"));
  CHECK(w.app.tick(w.t += 100) == Refresh::None);
  renderBoth(w.app, w.t, "reader-no-card");
  rc.ready = true;
  CHECK(w.app.tick(w.t += 100) == Refresh::Fast);
  CHECK(logged("why=reopen"));
  CHECK(w.where() == before);
}

// The library, a grid of covers: each on the area and clear of the next and
// of the scroll bar, its parts in their places, long names and all, held
// each way and in each font; and its three orders.
void test_reader_library_covers() {
  ReaderCard rc;
  rc.shelve();
  rc.add("long-names.epub", epub_builder::makeEpub(longNamesBook()));
  for (int i = 0; i < 9; ++i) {
    epub_builder::BookSpec b = tidesBook();
    b.title = "Volume " + std::to_string(i + 1);
    b.author = i % 3 == 0 ? "" : i % 3 == 1 ? "Wen Tallis" : "Edda Vane";
    rc.add("volume" + std::to_string(i) + ".epub", epub_builder::makeEpub(b));
  }
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    Settings s = heldAs(o);
    s.border = Border{{8, 4, 4, 4}};
    Rig r(s);
    r.app.setBooks(&rc.books);
    bool found = false;
    r.app.devOpenApp("reader", r.t += 1000, found);
    CHECK(found && r.at("screen=reader:library page=1/"));
    const Rect area = r.app.screenAreaRect();
    int n = 0;
    for (; r.app.readerBookAt(n) != 0; ++n) {
      const Rect c = r.app.readerBookRect(n);
      CHECK(c.x >= 8 && c.y >= lay().titleH() && c.right() + 4 <= area.w - 28 && c.bottom() + 4 <= area.h);
      for (int k = 0; k < n; ++k) {
        const Rect d = r.app.readerBookRect(k);
        CHECK(c.x >= d.right() + 8 || c.y >= d.bottom() + 8);
      }
    }
    // More of them across turned, and fewer in a larger font.
    const bool small = lay().line < kClassicLine;
    if (o == Orientation::Upright) CHECK(n == (small ? 9 : 4) && r.app.readerBookRect(n - 1).x > 100);
    if (o != Orientation::Upright) CHECK(n == (small ? 8 : 3));
    renderBoth(r.app, r.t, o == Orientation::Upright ? "reader-covers-new" : o == Orientation::RightEdgeUp ? "reader-covers-turned" : "reader-covers-turned-left");
    // Between two covers, nothing.
    const Rect c0 = r.app.readerBookRect(0), c1 = r.app.readerBookRect(1);
    const Point gap = r.app.tapPoint({(c0.right() + c1.x) / 2 + 2, c0.y + 20, 1, 1});
    CHECK(r.tap(gap.x, gap.y) == Refresh::None && r.at("screen=reader:library"));
    // And on one, its book.
    const uint32_t second = r.app.readerBookAt(1);
    logLines.clear();
    tapBook(r, 1);
    char key[24];
    std::snprintf(key, sizeof(key), "book=%08lx", static_cast<unsigned long>(second));
    CHECK(logged(key));
  }
  // A cover, as drawn: 1 px round it and 3 at its left, the shadow's half of
  // the pixels past its foot and its right, and white between.
  Rig r(readersDesign());
  r.app.setBooks(&rc.books);
  bool found = false;
  r.app.devOpenApp("reader", r.t += 1000, found);
  Screen sc;
  Surface px = sc.surface(RenderMode::Mono);
  r.app.draw(px, r.t);
  const Rect c = r.app.readerBookRect(0);
  const Point z = r.app.screenPoint({c.x, c.y, 0, 0});
  const auto black = [&](int x, int y) { return px.at(z.x + x, z.y + y) < 0x80; };
  for (int y = 0; y < c.h; ++y) {
    for (int x = 0; x < 5; ++x) CHECK(black(x, y) == (x < 3 || y == 0 || y == c.h - 1));
    CHECK(black(c.w - 1, y));
    for (int x = c.w; x < c.w + 4; ++x) CHECK(black(x, y) == (y >= 4 && (z.x + x + z.y + y) % 2 == 0));
  }
  for (int x = 4; x < c.w; ++x)
    for (int y = c.h; y < c.h + 4; ++y) CHECK(black(x, y) == ((z.x + x + z.y + y) % 2 == 0));
  // A book begun has a bar near the foot, and all else on it is where it
  // was: begun or not, its title and its author are in their places.
  const std::vector<uint8_t> was = sc.px;
  const uint32_t book = r.app.readerBookAt(0);
  tapBook(r, 0);
  for (int i = 0; i < 4; ++i) r.key(Key::RightButton);
  readerMenu(r);
  tapMenu(r, 0);
  CHECK(r.app.readerBookAt(0) == book);  // the one opened last leads, and it led
  r.app.draw(px, r.t);
  int bar = 0, rest = 0;
  for (int y = 0; y < c.h; ++y)
    for (int x = 0; x < c.w; ++x) {
      const size_t i = static_cast<size_t>((z.y + y) * kScreenW + z.x + x);
      if (sc.px[i] != was[i]) ++(y >= c.h - lay().px(27) && y < c.h - lay().px(27) + 5 ? bar : rest);
    }
  CHECK(bar > 60 && rest == 0);
  renderBoth(r.app, r.t, "reader-covers-begun");

  // The orders.
  const auto shown = [&] {
    std::vector<uint32_t> keys;
    for (int k = 0; k < 20 && pageOf(r).first > 1; ++k) r.key(Key::LeftButton);
    for (;;) {
      for (int i = 0; r.app.readerBookAt(i) != 0; ++i) keys.push_back(r.app.readerBookAt(i));
      if (r.key(Key::RightButton) == Refresh::None) break;
    }
    for (int k = 0; k < 20 && pageOf(r).first > 1; ++k) r.key(Key::LeftButton);
    return keys;
  };
  const auto keyOf = [&](const char* name) {
    return readerBookKey(name, rc.card.files.at(std::string("/pxos/books/") + name).size());
  };
  const auto choose = [&](int order) {
    const Point p = r.app.tapPoint({r.app.screenAreaRect().w - 40, 20, 1, 1});
    CHECK(r.tap(p.x, p.y) == Refresh::Fast && over(r, "popup"));
    if (order == 0) renderBoth(r.app, r.t, "reader-order");
    const Point q = r.app.tapPoint(r.app.popupItemRect(order));
    r.tap(q.x, q.y);
    CHECK(over(r, "none") && r.at("screen=reader:library page=1/"));
  };
  // One opened that is not first by its title leads the Recent ones.
  const uint32_t third = r.app.readerBookAt(2);
  tapBook(r, 2);
  readerMenu(r);
  tapMenu(r, 0);
  const std::vector<uint32_t> recent = shown();
  CHECK(recent.size() == 14 && recent[0] == third && recent[1] == book);
  logLines.clear();
  choose(1);
  CHECK(logged("ui: reader order=title"));
  const std::vector<uint32_t> byTitle = shown();
  CHECK(byTitle.size() == 14 && byTitle != recent && byTitle[0] == keyOf("garden.epub") && byTitle[1] == keyOf("broken.epub"));
  CHECK(byTitle[13] == keyOf("volume8.epub"));
  choose(2);
  CHECK(logged("ui: reader order=author"));
  const std::vector<uint32_t> byAuthor = shown();
  CHECK(byAuthor[0] == keyOf("lamp-keeper.epub"));  // A. Placeholder
  CHECK(byAuthor[13] == keyOf("volume6.epub"));      // none, and the last of those by title
  // Kept, over a restart; and opening a book moves nothing in this order.
  {
    r.key(Key::BottomButton);
    Rig b(readersDesign());
    b.app.setBooks(&rc.books);
    b.app.setAppPrefs(r.app.appPrefs());
    b.app.devOpenApp("reader", b.t += 1000, found);
    CHECK(b.app.readerBookAt(0) == byAuthor[0]);
    r.app.devOpenApp("reader", r.t += 1000, found);
    CHECK(shown() == byAuthor);
  }
  choose(0);
  CHECK(shown() == recent);
  // With one book there is no order to choose.
  ReaderCard one;
  one.add("tides.epub", epub_builder::makeEpub(tidesBook()));
  Rig single(readersDesign());
  single.app.setBooks(&one.books);
  single.app.devOpenApp("reader", single.t += 1000, found);
  const Point p = single.app.tapPoint({single.app.screenAreaRect().w - 40, 20, 1, 1});
  CHECK(single.tap(p.x, p.y) == Refresh::None && over(single, "none"));
}

void test_reader_empty_and_broken() {
  // No books folder: the library says where books go, and makes nothing.
  ReaderCard rc;
  Rig r;
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  CHECK(logged("ui: reader list books=0 read=0"));
  CHECK(r.at("screen=reader:library page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "reader-empty");
  CHECK(rc.card.folders.count("/pxos/books") == 0 && rc.card.fileWrites == 0);
  // Its only menu, Options: Preferences… opens the Reader's own.
  r.tap(kBarMenu, kBarY);
  CHECK(logged("ui: menu open title=Options"));
  CHECK(tapMenu(r, 1) == Refresh::Fast);
  CHECK(logged("ui: dialog open name=app_prefs app=reader"));
  renderBoth(r.app, r.t, "reader-prefs");
  tapButton(r, 1);
  // No card at all (no Books given): the library says so.
  Rig none;
  openReaderApp(none);
  CHECK(none.at("screen=reader:library page=1/1"));
  // Up and Down on a page with no book do nothing.
  CHECK(none.tap(kBarDown, kBarY) == Refresh::None);
  // A chapter too large to open says so on its page; the next turns past it.
  {
    epub_builder::BookSpec big;
    big.title = "A Long Chapter";
    big.method = 0;
    std::string body;
    while (body.size() <= book::kMaxChapterBytes) body += "<p>" + keeperParagraph(static_cast<int>(body.size() % 7)) + "</p>";
    big.chapters = {{"Short", "<h1>Short</h1><p>A short first chapter.</p>"}, {"Long", body},
                    {"After", "<h1>After</h1><p>The chapter after the long one.</p>"}};
    rc.add("long.epub", epub_builder::makeEpub(big));
    Rig l;
    l.app.setBooks(&rc.books);
    openReaderApp(l);
    tapBook(l, 0);
    CHECK(l.at("screen=reader:page page=1/1"));
    CHECK(l.key(Key::RightButton) == Refresh::Fast);
    CHECK(logged("ui: reader chapter spine=2/3 bytes=0 blocks=0 result=chapter_too_large"));
    renderBoth(l.app, l.t, "reader-chapter-too-large");
    CHECK(l.key(Key::RightButton) == Refresh::Fast);
    CHECK(logged("ui: reader chapter spine=3/3"));
    CHECK(l.at("screen=reader:page page=1/1"));
  }
}

void test_reader_black_border() {
  // Preferences > Display, an 8 px black border: the page is laid out inside
  // it at the top and the foot, where it stays black, and has none at its
  // sides; the library keeps it all. Taps go where the page is drawn.
  ReaderCard rc;
  rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
  Rig r(withBorder());
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  CHECK(r.at("screen=reader:library"));
  CHECK(borderBlack(r.app, r.t) && r.app.screenAreaRect().w == kScreenW - 16);
  tapBook(r, 0);
  CHECK(r.at("screen=reader:page page=1/"));
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=2/"));
  renderBoth(r.app, r.t, "reader-page-border");
  CHECK(borderBlack(r.app, r.t, false) && r.app.screenAreaRect().w == kScreenW);
  CHECK(toneAt(r.app, r.t, 0, 400) == kWhite && toneAt(r.app, r.t, kScreenW - 1, 400) == kWhite);
  CHECK(logged("w=440"));  // 20 px margins from the screen's edges
  CHECK(r.tap(400, 400) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=3/"));
  r.key(Key::BottomButton);  // the place kept
  {
    Rig t(withBorder(heldAs(Orientation::RightEdgeUp)));
    t.app.setBooks(&rc.books);
    t.app.setAppPrefs(r.app.appPrefs());
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, kTurnedAppX(AppId::Reader) + 8, kTurnedAppY(AppId::Reader) + 8);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=reader:page"));
    renderBoth(t.app, t.t, "reader-turned-border");
    CHECK(borderBlack(t.app, t.t, false));
    CHECK(toneAt(t.app, t.t, 0, 240) == kWhite && toneAt(t.app, t.t, kScreenH - 1, 240) == kWhite);
    // Contents has it all.
    readerMenu(t);
    tapMenu(t, 1);
    CHECK(t.at("screen=reader:contents") && borderBlack(t.app, t.t));
  }
}


// The pixels of `box` on the screen, in Gray4.
std::vector<uint8_t> readerPixels(const App& app, uint32_t t, const Rect& box) {
  Screen sc;
  Surface f = sc.surface(RenderMode::Gray4);
  app.draw(f, t);
  std::vector<uint8_t> px;
  for (int y = box.y; y < box.bottom(); ++y)
    for (int x = box.x; x < box.right(); ++x) px.push_back(f.at(x, y));
  return px;
}

// Full screen (docs/reader.md#full-screen), on by default: a book's page
// with no title row and no device bar. A tap near the top or bottom shows
// both over the text, which does not move; a tap on the text hides them,
// as a page turned does. The menus and the bar's slots work as always
// while they show. Upright and turned, Classic and Compact, the black
// border, and the preference Off.
// A memo quoted in a chapter: a block quote, set in from both sides, in
// Compact and Classic. Indented paragraphs are test_reader_layout.cpp's.
void test_reader_block_quote() {
  epub_builder::BookSpec b;
  b.title = "The Keeper's Letters";
  b.author = "A. Placeholder";
  b.chapters = {{"Orders", "<h1>Orders</h1><p>" + keeperParagraph(0) +
                               " Late one evening a note came from the board:</p><blockquote><p>" +
                               keeperParagraph(1) + "</p></blockquote><p>" + keeperParagraph(2) + "</p><p>" +
                               keeperParagraph(3) + "</p>"}};
  ReaderCard rc;
  rc.add("letters.epub", epub_builder::makeEpub(b));
  Rig r;
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  tapBook(r, 0);
  CHECK(r.at("screen=reader:page page=1/"));
  setReaderPref(r, 0, 3);  // Compact
  renderBoth(r.app, r.t, "reader-quote-compact");
  setReaderPref(r, 0, 1);  // Classic
  renderBoth(r.app, r.t, "reader-quote-classic");
}

void test_reader_full_screen() {
  ReaderCard rc;
  rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
  Rig r;
  r.app.setBooks(&rc.books);
  setReaderPref(r, 0, 1);  // Classic, whatever the default font
  openReaderApp(r);
  CHECK(r.at("screen=reader:library page=1/1 overlay=none"));
  CHECK(r.where().find("bars=") == std::string::npos);  // the library keeps its chrome
  tapBook(r, 0);
  CHECK(r.at("screen=reader:page page=1/") && r.where().find(" bars=hidden") != std::string::npos);
  // A page on: the right of the page. Laid out on the whole screen, 20 px
  // in from its sides and 16 from its top and foot.
  CHECK(r.tap(400, 400) == Refresh::Fast);
  CHECK(logged("ui: reader layout spine=1 pages=") && logged(" w=440 h=768 line=33"));
  CHECK(logged("ui: reader page to=2/") && logged("from=tap"));
  CHECK(r.at("screen=reader:page page=2/"));
  renderBoth(r.app, r.t, "reader-full-screen");
  // No title tab, no device bar: white in their corners.
  {
    int rule = 0;  // no title row's rule
    for (int y = 0; y < 80; ++y) rule += toneAt(r.app, r.t, 4, y) == kBlack;
    CHECK(rule == 0);
  }
  CHECK(toneAt(r.app, r.t, 4, kScreenH - 4) == kWhite);
  CHECK(toneAt(r.app, r.t, kScreenW / 2, kScreenH - 4) == kWhite);
  // The text where the bars go, before they show: down to the strip above
  // the device bar, whose buttons are 56 px tall.
  const Rect between = {0, lay(FontFamily::Classic).titleH(), kScreenW,
                        kBarY - 40 - (56 + 22) - lay(FontFamily::Classic).titleH()};
  const std::vector<uint8_t> text = readerPixels(r.app, r.t, between);

  // A tap near the top shows both bars over the text; the page stays.
  logLines.clear();
  CHECK(r.tap(240, 20) == Refresh::Fast);
  CHECK(logged("ui: reader bars=shown why=tap"));
  CHECK(r.at("screen=reader:page page=2/") && r.where().find(" bars=shown") != std::string::npos);
  CHECK(!logged("ui: reader page"));
  CHECK(!logged("ui: reader layout"));  // nothing laid out again
  renderBoth(r.app, r.t, "reader-full-screen-bars");
  {
    int rule = 0;  // the title row's rule, down its left edge
    for (int y = 0; y < 80; ++y) rule += toneAt(r.app, r.t, 4, y) == kBlack;
    CHECK(rule >= 3);
  }
  CHECK(toneAt(r.app, r.t, kScreenW / 2, kScreenH - 4) == kBlack);  // the device bar
  // Between the bars, every pixel as it was: the text did not move.
  CHECK(readerPixels(r.app, r.t, between) == text);
  // A tap on the text hides them, and turns nothing.
  logLines.clear();
  CHECK(r.tap(400, 400) == Refresh::Fast);
  CHECK(logged("ui: reader bars=hidden why=tap") && !logged("ui: reader page"));
  CHECK(r.at("screen=reader:page page=2/") && r.where().find(" bars=hidden") != std::string::npos);
  CHECK(readerPixels(r.app, r.t, between) == text);
  // Near the bottom too, on the bar's place; then the bar's Down turns a
  // page and hides them.
  CHECK(r.tap(kBarTime, kBarY) == Refresh::Fast);
  CHECK(r.where().find(" bars=shown") != std::string::npos);
  logLines.clear();
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(logged("ui: bar slot=5 action=\"Down\""));
  CHECK(logged("ui: reader bars=hidden why=key") && logged("ui: reader page to=3/") && logged("from=key"));
  CHECK(r.at("screen=reader:page page=3/") && r.where().find(" bars=hidden") != std::string::npos);
  // With them hidden the bar's place is the page's: its middle turns on.
  CHECK(r.tap(kBarUp, kBarY - 120) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=4/"));
  // The left third back, a side button back and on, bars hidden or shown.
  CHECK(r.tap(40, 400) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=3/"));
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=2/"));
  r.tap(240, 20);
  logLines.clear();
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  CHECK(logged("ui: reader bars=hidden why=key"));
  CHECK(r.at("screen=reader:page page=3/") && r.where().find(" bars=hidden") != std::string::npos);
  // At the book's first page back changes only the bars.
  while (r.key(Key::LeftButton) != Refresh::None) {
  }
  r.tap(240, 20);
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(logged("ui: reader page unchanged at=1/"));
  CHECK(r.where().find(" bars=hidden") != std::string::npos);
  CHECK(r.key(Key::LeftButton) == Refresh::None);
  r.key(Key::RightButton);

  // The menus from the title row's tab, with the bars shown.
  r.tap(240, 20);
  CHECK(r.tap(20, 20) == Refresh::Fast);
  CHECK(logged("ui: menu open title=Book"));
  renderBoth(r.app, r.t, "reader-full-screen-menu");
  CHECK(tapMenu(r, 1) == Refresh::Fast);  // Contents, with its title row
  CHECK(r.at("screen=reader:contents") && r.where().find("bars=") == std::string::npos);
  const Point done = r.app.tapPoint(r.app.lowerLeftButtonAt(0));
  CHECK(r.tap(done.x, done.y) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=2/") && r.where().find(" bars=hidden") != std::string::npos);
  // A Menu control with the bars hidden shows them with its menu.
  {
    Settings st = testDefaults();
    st.buttons[static_cast<int>(Control::LeftButton)] = ButtonAction::Menu;
    Rig m(st);
    m.app.setBooks(&rc.books);
    m.app.setAppPrefs(r.app.appPrefs());
    openReaderApp(m);
    tapBook(m, 0);
    CHECK(m.at("screen=reader:page") && m.where().find(" bars=hidden") != std::string::npos);
    CHECK(m.key(Key::LeftButton) == Refresh::Fast);
    CHECK(logged("ui: reader bars=shown why=menu") && logged("ui: menu open title=Book"));
    CHECK(m.where().find("overlay=menu bars=shown") != std::string::npos);
  }
  r.tap(240, 20);
  // Options > Preferences…, over the page with its bars; Cancel leaves them
  // shown.
  r.tap(20, 20);   // the tab: Book
  r.tap(170, 20);  // the Options menu's title
  CHECK(tapMenu(r, 1) == Refresh::Fast);
  CHECK(logged("ui: dialog open name=app_prefs app=reader"));
  renderBoth(r.app, r.t, "reader-full-screen-prefs");
  tapButton(r, 1);
  CHECK(r.at("screen=reader:page page=2/") && r.where().find("overlay=none bars=shown") != std::string::npos);
  r.key(Key::BottomButton);

  // Compact: the same, a 22 px line.
  openReaderApp(r);
  setReaderPref(r, 0, 3);
  CHECK(r.at("screen=reader:page") && r.where().find(" bars=hidden") != std::string::npos);
  renderBoth(r.app, r.t, "reader-full-screen-compact");
  CHECK(r.tap(240, 20) == Refresh::Fast);
  renderBoth(r.app, r.t, "reader-full-screen-compact-bars");
  setReaderPref(r, 0, 1);

  // Off: the title row and the device bar stay, the page's place in the
  // title row's right, and the page laid out between them.
  logLines.clear();
  setReaderPref(r, 1, 0);
  CHECK(logged("ui: app prefs app=reader font=Classic full-screen=Off"));
  CHECK(r.where().find(" bars=shown") != std::string::npos);  // the strip, still
  r.key(Key::RightButton);
  r.key(Key::LeftButton);
  CHECK(r.where().find("bars=") == std::string::npos);
  CHECK(r.app.settingsFileText().find("\nreader-full-screen: Off\n") != std::string::npos);
  r.key(Key::RightButton);
  CHECK(logged(" w=440 h="));
  renderBoth(r.app, r.t, "reader-page-off");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);  // the bar's Down, as before
  setReaderPref(r, 1, 1);
  CHECK(r.where().find(" bars=hidden") != std::string::npos);
  r.key(Key::BottomButton);

  // Turned, right edge up: the whole 800 x 480; the top band and the
  // bottom band as held show the bars, the bar at the right.
  {
    Rig t(heldAs(Orientation::RightEdgeUp));
    t.app.setBooks(&rc.books);
    t.app.setAppPrefs(r.app.appPrefs());
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, kTurnedAppX(AppId::Reader), kTurnedAppY(AppId::Reader));
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=reader:page") && t.where().find(" bars=hidden") != std::string::npos);
    CHECK(logged(" w=760 h=448 line=33 columns=2 column=360 gutter=40"));  // the whole width, in two columns
    const int page = readerPageNo(t);
    renderBoth(t.app, t.t, "reader-full-screen-turned");
    // The bar's place, in the middle: the page's right, on.
    CHECK(tapSeen(t, 760, 240) == Refresh::Fast);
    CHECK(readerPageNo(t) == page + 1);
    CHECK(tapSeen(t, 400, 470) == Refresh::Fast);  // near the bottom
    CHECK(t.where().find(" bars=shown") != std::string::npos);
    CHECK(readerPageNo(t) == page + 1);
    renderBoth(t.app, t.t, "reader-full-screen-turned-bars");
    CHECK(tapSeen(t, 400, 240) == Refresh::Fast);
    CHECK(t.where().find(" bars=hidden") != std::string::npos);
    CHECK(tapSeen(t, 400, 10) == Refresh::Fast);  // near the top
    CHECK(t.where().find(" bars=shown") != std::string::npos);
    CHECK(tapSeen(t, 760, 48) == Refresh::Fast);  // slot 5, at the top: Down
    CHECK(readerPageNo(t) == page + 2 && t.where().find(" bars=hidden") != std::string::npos);
  }
  // Right edge down, the bar at the left: its place is the page's too.
  {
    Rig t(heldAs(Orientation::RightEdgeDown));
    t.app.setBooks(&rc.books);
    t.app.setAppPrefs(r.app.appPrefs());
    const Point icon = screenToPortrait(Orientation::RightEdgeDown, 80 + kTurnedAppX(AppId::Reader), kTurnedAppY(AppId::Reader));
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=reader:page") && t.where().find(" bars=hidden") != std::string::npos);
    const int page = readerPageNo(t);
    CHECK(tapSeen(t, 40, 240) == Refresh::Fast);  // the left third: back
    CHECK(readerPageNo(t) == page - 1 || page == 1);
    renderBoth(t.app, t.t, "reader-full-screen-turned-left");
  }
  // The black border: the page inside it, the bars over the page where
  // they are with the border.
  {
    Rig b(withBorder());
    b.app.setBooks(&rc.books);
    b.app.setAppPrefs(r.app.appPrefs());
    openReaderApp(b);
    CHECK(b.at("screen=reader:page") && b.where().find(" bars=hidden") != std::string::npos);
    CHECK(logged(" w=440 h=752 line=33"));
    CHECK(borderBlack(b.app, b.t, false));
    renderBoth(b.app, b.t, "reader-full-screen-border");
    CHECK(b.tap(240, 4) == Refresh::Fast);  // on the border, near the top
    CHECK(b.where().find(" bars=shown") != std::string::npos);
    CHECK(borderBlack(b.app, b.t, false));
    renderBoth(b.app, b.t, "reader-full-screen-border-bars");
    // Sleep and wake: the page full screen again, its bars hidden.
    b.app.sleep(b.t, 80);
    const ResumeState rs = b.app.resumeState(b.t);
    Rig w(withBorder());
    w.app.setBooks(&rc.books);
    w.app.setAppPrefs(b.app.appPrefs());
    w.app.restore(rs, w.t, 0);
    CHECK(w.where() == b.where().substr(0, b.where().find(" bars=")) + " bars=hidden" ||
          w.where().find(" bars=hidden") != std::string::npos);
  }
}

}  // namespace
