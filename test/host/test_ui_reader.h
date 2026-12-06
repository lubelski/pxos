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
  book::CardBooks books{card, lock, [this] { return ready; }};
  ReaderCard() {
    c.check();
    card.folders.insert("/pxos");
  }
  void add(const std::string& name, const std::vector<uint8_t>& bytes) {
    card.folders.insert("/pxos/books");
    card.files["/pxos/books/" + name] = bytes;
  }
  void shelve() {
    add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
    add("tides.epub", epub_builder::makeEpub(tidesBook()));
    add("garden.epub", epub_builder::makeEpub(gardenBook()));
    const std::string text = "Not a book: a letter saved with the wrong name, long enough to look in.";
    add("broken.epub", std::vector<uint8_t>(text.begin(), text.end()));
  }
};

constexpr Point kReaderIcon = {285, 247};  // the launcher's seventh cell

void openReaderApp(Rig& r) {
  r.tap(kReaderIcon.x, kReaderIcon.y);
  r.after();
}

// The middle of Contents' row `k`, upright.
int readerRowY(int k, FontFamily f = testFamily) { return lay(f).listTop() + k * lay(f).rowH() + lay(f).rowH() / 2; }
// The middle of the library's row `k` (a title and its author), upright.
int readerBookY(int k, FontFamily f = testFamily) {
  return lay(f).listTop() + k * lay(f).rowTwoLinesH() + lay(f).rowTwoLinesH() / 2;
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
  openReaderApp(r);
  CHECK(logged("ui: app state load app=reader view=library book=00000000 place=0:0 why=launcher"));
  CHECK(logged("ui: reader list books=4 read=4"));
  CHECK(r.at("screen=reader:library page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "reader-library");
  // A to Z by title, the file's name for one with none: A Garden Year,
  // broken, Notes on Tides, The Lamp Keeper's Log.
  CHECK(r.tap(200, readerBookY(1)) == Refresh::Fast);
  CHECK(logged("ui: reader open book=") && logged("result=not_zip why=library"));
  CHECK(r.at("screen=reader:library page=1/1 overlay=alert"));
  renderBoth(r.app, r.t, "reader-cant-open");
  tapButton(r, 0);
  CHECK(r.at("screen=reader:library page=1/1 overlay=none"));
  // The Lamp Keeper's Log, from its start: the chapter's heading.
  logLines.clear();
  CHECK(r.tap(200, readerBookY(3)) == Refresh::Fast);
  CHECK(logged("ui: reader open book="));
  CHECK(logged("title=\"The Lamp Keeper's Log\" spine=1/3 place=0 why=library"));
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
  CHECK(logged("ui: reader list books=4 read=0"));
  renderBoth(r.app, r.t, "reader-library-recent");
  logLines.clear();
  r.tap(200, readerBookY(0));
  CHECK(logged("title=\"The Lamp Keeper's Log\" spine=3/3"));
  // A second book has its own place; the first keeps its.
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  r.tap(200, readerBookY(3));  // Notes on Tides (A Garden Year, broken before it)
  CHECK(logged("title=\"Notes on Tides\" spine=1/2 place=0"));
  r.tap(kBarDown, kBarY);
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  r.tap(200, readerBookY(1));  // The Lamp Keeper's Log, second now
  CHECK(logged("title=\"The Lamp Keeper's Log\" spine=3/3"));
}

void test_reader_font_turned_and_sleep() {
  ReaderCard rc;
  rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
  Rig r;
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  r.tap(200, readerBookY(0));
  for (int i = 0; i < 2; ++i) r.tap(kBarDown, kBarY);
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
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 0 * 115 + 57, 56 + 131 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=reader:page page="));
    const int turnedPage = readerPageNo(t);
    CHECK(turnedPage >= 1 && turnedPage <= 3);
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

// The library's rows: a title with its author under it, a gray divider
// between rows, each row the same height whether the book has an author
// or not, and long names cut to a line each. In the Reader's Font,
// Classic and Compact, upright and turned.
void test_reader_library_rows() {
  ReaderCard rc;
  rc.shelve();
  rc.add("long-names.epub", epub_builder::makeEpub(longNamesBook()));
  Rig r;
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  CHECK(logged("ui: reader list books=5 read=5"));
  // A to Z: A Garden Year (no author), broken, Notes on Tides, The
  // Complete…, The Lamp Keeper's Log.
  CHECK(r.at("screen=reader:library page=1/1 overlay=none"));
  // The divider between the first two rows, gray in Gray4; nothing at the
  // first row's top.
  const LineLayout l = lay();
  const int rowH = l.rowTwoLinesH();
  CHECK(rowH >= kTouchMin);
  CHECK(toneAt(r.app, r.t, 100, l.listTop() + rowH) == kLight);
  CHECK(toneAt(r.app, r.t, 100, l.listTop()) == kWhite);
  // Past the divider's end, clear of the scroll bar: white.
  CHECK(toneAt(r.app, r.t, kScreenW - 30, l.listTop() + rowH) == kWhite);
  // Every row the same height, the authorless first too: the fourth row
  // opens the fourth book.
  logLines.clear();
  CHECK(r.tap(200, readerBookY(3)) == Refresh::Fast);
  CHECK(logged("title=\"The Complete and Unabridged Account"));
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  CHECK(r.at("screen=reader:library"));
  // The book just opened is first now.
  AppPrefs p = r.app.appPrefs();
  const int reader = p.find("reader");
  CHECK(reader >= 0);
  p.set(reader, 0, 1);  // Classic
  r.app.setAppPrefs(p);
  renderBoth(r.app, r.t, "reader-library-rows-classic");
  p.set(reader, 0, 3);  // Compact
  r.app.setAppPrefs(p);
  renderBoth(r.app, r.t, "reader-library-rows-compact");
  CHECK(toneAt(r.app, r.t, 100, lay(FontFamily::Compact).listTop() + lay(FontFamily::Compact).rowTwoLinesH()) == kLight);
  logLines.clear();
  // The Complete… first, then A Garden Year, broken, Notes on Tides.
  CHECK(r.tap(200, readerBookY(3, FontFamily::Compact)) == Refresh::Fast);
  CHECK(logged("title=\"Notes on Tides\""));
  // Left in the library, so the turned Reader opens there.
  r.tap(kBarMenu, kBarY);
  tapMenu(r, 0);
  CHECK(r.at("screen=reader:library"));
  r.key(Key::BottomButton);
  // Turned, in each font.
  for (const auto& [choice, name] : {std::pair<int, const char*>{1, "reader-library-rows-turned-classic"},
                                     std::pair<int, const char*>{3, "reader-library-rows-turned-compact"}}) {
    Rig t(heldAs(Orientation::RightEdgeUp));
    t.app.setBooks(&rc.books);
    AppPrefs tp = r.app.appPrefs();
    tp.set(tp.find("reader"), 0, static_cast<uint32_t>(choice));
    t.app.setAppPrefs(tp);
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 0 * 115 + 57, 56 + 131 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    // Four rows a page turned at Classic's line, so five books are two
    // pages there and one at Compact's.
    CHECK(t.at(choice == 1 ? "screen=reader:library page=1/2" : "screen=reader:library page=1/1"));
    renderBoth(t.app, t.t, name);
  }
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
  CHECK(tapMenu(r, 0) == Refresh::Fast);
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
    l.tap(200, readerBookY(0));
    CHECK(l.at("screen=reader:page page=1/1"));
    CHECK(l.tap(kBarDown, kBarY) == Refresh::Fast);
    CHECK(logged("ui: reader chapter spine=2/3 bytes=0 blocks=0 result=chapter_too_large"));
    renderBoth(l.app, l.t, "reader-chapter-too-large");
    CHECK(l.tap(kBarDown, kBarY) == Refresh::Fast);
    CHECK(logged("ui: reader chapter spine=3/3"));
    CHECK(l.at("screen=reader:page page=1/1"));
  }
}

void test_reader_black_border() {
  // Preferences > Display, an 8 px black border: the page is laid out inside the
  // frame, which stays black, and taps go where the page is drawn.
  ReaderCard rc;
  rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
  Rig r(withBorder());
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  CHECK(r.at("screen=reader:library"));
  r.tap(200, readerBookY(0) + 8);
  CHECK(r.at("screen=reader:page page=1/"));
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=2/"));
  renderBoth(r.app, r.t, "reader-page-border");
  CHECK(borderBlack(r.app, r.t));
  CHECK(logged("w=432"));  // 16 px margins inside an area 8 px in each side
  CHECK(r.tap(400, 400) == Refresh::Fast);
  CHECK(r.at("screen=reader:page page=3/"));
  r.key(Key::BottomButton);  // the place kept
  {
    Rig t(withBorder(heldAs(Orientation::RightEdgeUp)));
    t.app.setBooks(&rc.books);
    t.app.setAppPrefs(r.app.appPrefs());
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 0 * 115 + 57 + 8, 56 + 131 + 60 + 8);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=reader:page"));
    renderBoth(t.app, t.t, "reader-turned-border");
    CHECK(borderBlack(t.app, t.t));
  }
}

}  // namespace
