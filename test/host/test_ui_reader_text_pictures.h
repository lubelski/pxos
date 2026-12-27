// Pictures in a book's text (app_reader_pictures.cpp, reader_pictures.h,
// docs/reader.md#pictures-in-the-text): laid out at their files' sizes
// before they are made, so nothing moves when they come; drawn as a frame
// first, then made off the UI's loop by the cover's worker, handed out on
// the App's tick (JPEG, PNG, GIF), kept in the card's
// cache and read from it after a restart, the next page's made ahead; as
// themselves in the dark; a chapter of one picture filling its page; one
// that cannot be made keeping its frame and its alt text; a tap showing
// one on the whole screen, with its 2-bit picture for the glue's gray
// pass, and any tap or key going back; turned in two columns, each picture
// fitting its column; the cache's files of a book gone removed. Every
// picture is made by picture_builder.h. Included by test_ui.cpp, after
// test_ui_reader_book.h and test_ui_reader_pictures.h.
#pragma once

#include <set>

#include "../../src/ui/reader_pictures.h"
#include "picture_builder.h"

namespace {

// A book with pictures in its text: a wide JPEG of a harbour (black on its
// left half, white on its right), a small GIF and a PNG between the
// paragraphs of its first chapter; a plate (a tall PNG in an SVG, as a
// cover page wraps one) as its second; and in its third, an SVG file and
// a JPEG cut short, which cannot be made, each with alt text.
// The harbour from the shore at the turn of the light: night over its left
// half, with the town's windows lit, and day over its right, a dark hill
// along the bottom of both; so the left half is mostly dark and the right
// mostly light, in the dark too, not its negative.
Rgb harbourScene(int w, int h, int x, int y) {
  if (y > h * 85 / 100) return picture_builder::gray(30);  // the hill
  if (x < w / 2) {
    const bool window = (x / 12) % 5 == 1 && (y / 10) % 6 == 4 && y > h / 2;
    return picture_builder::gray(window ? 230 : static_cast<uint8_t>(15 + 30 * y / h));
  }
  const bool cloud = ((x - w / 2) / 50 + y / 30) % 7 == 0 && y < h / 3;
  return picture_builder::gray(cloud ? 170 : static_cast<uint8_t>(245 - 20 * y / h));
}

epub_builder::BookSpec picturesBook() {
  epub_builder::BookSpec b;
  b.title = "Pictures of the Bay";
  b.author = "A. Placeholder";
  const std::string jpeg =
      picture_builder::makeJpeg({.w = 1200, .h = 600}, [](int x, int y) { return harbourScene(1200, 600, x, y); });
  b.files = {{"images/harbour.jpg", jpeg, 0},
             {"images/gull.gif", picture_builder::makeGif({.w = 160, .h = 120}, [](int x, int y) { return moon(160, 120, x, y); }), 8},
             {"images/buoy.png", picture_builder::makePng({.w = 160, .h = 240}, picture_builder::halves(160)), 0},
             {"images/plate.png",
              picture_builder::makePng({.w = 300, .h = 600, .type = 2}, [](int x, int y) { return lighthouse(300, 600, x, y); }),
              0},
             {"images/bay.svg", "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"40\" height=\"40\"/>", 8},
             {"images/lamp.jpg",
              picture_builder::makeJpeg({.w = 400, .h = 300}, picture_builder::halves(400)).substr(0, 700), 0}};
  std::string one = "<h1>The Harbour</h1><p>" + keeperParagraph(0) +
                    "</p><p><img src=\"../images/harbour.jpg\" alt=\"The harbour at dusk\"/></p><p>" + keeperParagraph(1) +
                    "</p><p><img src=\"../images/gull.gif\" alt=\"\"/></p>";
  for (int i = 2; i < 8; ++i) one += "<p>" + keeperParagraph(i) + "</p>";
  one += "<p><img src=\"../images/buoy.png\"/></p>";
  for (int i = 8; i < 12; ++i) one += "<p>" + keeperParagraph(i) + "</p>";
  const std::string plate =
      "<div><svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" viewBox=\"0 0 300 600\">"
      "<image width=\"300\" height=\"600\" xlink:href=\"../images/plate.png\"/></svg></div>";
  const std::string three = "<h1>Lost</h1><p>" + keeperParagraph(3) +
                            "</p><p><img src=\"../images/bay.svg\" alt=\"A drawing of the bay\"/></p><p>" +
                            keeperParagraph(4) + "</p><p><img src=\"../images/lamp.jpg\" alt=\"The old lamp\"/></p>";
  b.chapters = {{"The Harbour", one}, {"Plate", plate}, {"Lost", three}};
  return b;
}

std::set<std::string> pictureFiles(const ReaderCard& rc) {
  std::set<std::string> names;
  const std::string prefix = "/pxos/cache/pictures/";
  for (const auto& f : rc.card.files)
    if (f.first.compare(0, prefix.size(), prefix) == 0) names.insert(f.first.substr(prefix.size()));
  return names;
}

// Percent of black in `r` (in the app area) of `px`, the screen drawn
// upright, a few pixels in from its edges.
int blackIn(const App& app, const std::vector<uint8_t>& px, const Rect& r) {
  const Point z = app.screenPoint({r.x, r.y, 0, 0});
  long sum = 0, n = 0;
  for (int y = 3; y < r.h - 3; ++y)
    for (int x = 3; x < r.w - 3; ++x, ++n) sum += px[static_cast<size_t>((z.y + y) * kScreenW + z.x + x)] < 0x80;
  return n ? static_cast<int>(sum * 100 / n) : -1;
}
Rect leftHalf(const Rect& r) { return {r.x, r.y, r.w / 2, r.h}; }
Rect rightHalf(const Rect& r) { return {r.x + r.w / 2, r.y, r.w - r.w / 2, r.h}; }

// The pixels outside every picture box of the page.
std::vector<uint8_t> aroundPictures(const App& app, std::vector<uint8_t> px) {
  for (int n = 0;; ++n) {
    const Rect b = app.readerPictureRect(n);
    if (b.w <= 0) break;
    const Point z = app.screenPoint({b.x, b.y, 0, 0});
    for (int y = 0; y < b.h; ++y)
      for (int x = 0; x < b.w; ++x) px[static_cast<size_t>((z.y + y) * kScreenW + z.x + x)] = 0x42;
  }
  return px;
}

// Ticks, the cover's worker (CoverWork) running the job handed out after
// each, as main.cpp's does on the device; how many of the ticks drew (the
// page is drawn once, when none of its pictures is left to make).
template <class R>
int tickPictures(R& r, int ticks = 12) {
  int drew = 0;
  for (int i = 0; i < ticks; ++i) {
    drew += r.app.tick(r.t += 100) != Refresh::None;
    r.app.coverWork().work();
  }
  return drew;
}

// On to the first page with a picture.
template <class R>
void toPicture(R& r, Key onward = Key::RightButton) {
  for (int k = 0; k < 10 && r.app.readerPictureRect(0).w <= 0; ++k) r.key(onward);
}

void test_reader_text_pictures() {
  ReaderCard rc;
  rc.add("pictures.epub", epub_builder::makeEpub(picturesBook()));
  const uint32_t key = keyOfFile(rc, "pictures.epub");
  logLines.clear();
  BookRig r(rc, readersSettings());
  // Its sizes read as the chapter opened, and its pages laid out with them.
  CHECK(logged("ui: reader chapter spine=1/3 "));
  toPicture(r);
  const std::pair<int, int> pages = pageOf(r);
  const Rect wide = r.app.readerPictureRect(0);
  CHECK(wide.w > 300 && wide.h == wide.w / 2);  // to the text's width, its own shape
  // Before the tick: its frame, a pixel of ink round white, and nothing
  // written.
  std::vector<uint8_t> px = r.pixels();
  CHECK(blackIn(r.app, px, wide) == 0);
  const Point corner = r.app.screenPoint({wide.x, wide.y, 0, 0});
  CHECK(px[static_cast<size_t>(corner.y * kScreenW + corner.x + 10)] < 0x80);
  CHECK(pictureFiles(rc).empty());
  const std::vector<uint8_t> around = aroundPictures(r.app, px);
  // The worker makes the page's pictures, and the page is drawn once with
  // them: the harbour's black half and white half, in its box; nothing else
  // on the page moved.
  CHECK(tickPictures(r) == 1);
  char line[200];
  std::snprintf(line, sizeof(line),
                "ui: reader picture spine=1 n=0 page=shown is=made format=jpeg result=ok size=1200x600 shrink=2 ");
  CHECK(logged(line));
  px = r.pixels();
  CHECK(blackIn(r.app, px, leftHalf(wide)) > 75 && blackIn(r.app, px, rightHalf(wide)) < 25);
  CHECK(aroundPictures(r.app, px) == around);
  CHECK(pageOf(r) == pages);
  const std::string harbour = pictureFileName(key, picturePathKey("OEBPS/images/harbour.jpg"), wide.w, wide.h);
  CHECK(pictureFiles(rc).count(harbour));
  renderBoth(r.app, r.t, "reader-text-pictures");
  // Then the next page's, ahead, one a tick, to the card only: turned
  // to, a page whose pictures were made ahead is drawn whole at once.
  {
    BookRig ahead(rc, readersSettings());
    toPicture(ahead);
    tickPictures(ahead);
    bool buoy = false;
    for (int k = 0; k < 8 && !buoy; ++k) {
      for (int i = 0; i < 3; ++i) {
        CHECK(ahead.app.tick(ahead.t += 100) == Refresh::None);
        ahead.app.coverWork().work();
      }
      CHECK(ahead.app.tick(ahead.t += 100) == Refresh::None);
      ahead.key(Key::RightButton);
      const Rect b = ahead.app.readerPictureRect(0);
      if (b.w != 160 || b.h != 240) continue;
      buoy = true;
      CHECK(logged("page=next is=made format=png result=ok size=160x240"));
      const std::vector<uint8_t> bp = ahead.pixels();
      CHECK(blackIn(ahead.app, bp, leftHalf(b)) > 90 && blackIn(ahead.app, bp, rightHalf(b)) < 10);
    }
    CHECK(buoy);
  }

  // Pictures as themselves in the dark: the system's Dark, and a dark page.
  for (const bool system : {true, false}) {
    Settings s = readersSettings();
    if (system) s.appearance = Appearance::Dark;
    BookRig d(rc, s);
    if (!system) setReaderPref(d, 7, 1);
    toPicture(d);
    logLines.clear();
    CHECK(tickPictures(d) == 0 && !logged("page=shown is=made"));  // read from the cache
    const std::vector<uint8_t> dp = d.pixels();
    const Rect b = d.app.readerPictureRect(0);
    CHECK(blackIn(d.app, dp, leftHalf(b)) > 75 && blackIn(d.app, dp, rightHalf(b)) < 25);
    if (system) renderBoth(d.app, d.t, "reader-text-pictures-dark");
  }

  // A tap on it: the whole screen, as large as it holds, with a 2-bit
  // picture for the gray pass; the tick draws nothing over it.
  logLines.clear();
  CHECK(r.tapAt(wide) == Refresh::Full);
  CHECK(r.at("screen=reader:picture"));
  CHECK(logged("ui: reader picture_view n=0 open format=jpeg size=1200x600 box=480x240 gray=made"));
  CHECK(r.app.readerGrayPicture() != nullptr && r.app.readerGrayPicture()->bits == 2);
  CHECK(r.app.tick(r.t += 100) == Refresh::None);
  px = r.pixels();
  const int top = (kScreenH - 240) / 2;
  long dark = 0, light = 0;
  for (int y = top + 10; y < top + 190; ++y)
    for (int x = 10; x < 230; ++x) dark += px[static_cast<size_t>(y * kScreenW + x)] < 0x80;
  for (int y = top + 10; y < top + 190; ++y)
    for (int x = 250; x < 470; ++x) light += px[static_cast<size_t>(y * kScreenW + x)] >= 0x80;
  CHECK(dark > 180 * 220 * 3 / 4 && light > 180 * 220 * 3 / 4);
  renderBoth(r.app, r.t, "reader-picture-view");
  // The glue's pass, once.
  r.app.readerGrayPictureShown("shown");
  CHECK(r.app.readerGrayPicture() == nullptr);
  CHECK(logged("ui: reader picture_view n=0 gray=shown"));
  // A tap anywhere goes back, to the same page, full.
  CHECK(r.tap(240, 100) == Refresh::Full);
  CHECK(r.at("screen=reader:page") && pageOf(r) == pages);
  CHECK(logged("ui: reader picture_view n=0 close why=tap"));
  // A key too, and turns nothing.
  r.tapAt(wide);
  CHECK(r.at("screen=reader:picture"));
  CHECK(r.key(Key::RightButton) == Refresh::Full);
  CHECK(r.at("screen=reader:page") && pageOf(r) == pages);
  // Asleep, it closes: the wake is on the page.
  r.tapAt(wide);
  r.app.sleep(r.t += 1000, 80);
  CHECK(!r.app.readerPictureOpen());
  r.app.wake(r.t += 1000, r.app.clockMs(r.t));
  CHECK(r.at("screen=reader:page") && pageOf(r) == pages);

  // After a restart: read from the card as the page is drawn, not made.
  {
    logLines.clear();
    BookRig again(rc, readersSettings());
    toPicture(again);
    const std::vector<uint8_t> ap = again.pixels();
    const Rect b = again.app.readerPictureRect(0);
    CHECK(blackIn(again.app, ap, leftHalf(b)) > 75);
    for (int i = 0; i < 4; ++i) again.app.tick(again.t += 100);
    CHECK(!logged("page=shown is=made"));
  }

  // The plate: alone in its chapter, as large as the page holds.
  logLines.clear();
  for (int k = 0; k < 12 && !r.at("screen=reader:page page=1/1"); ++k) r.key(Key::RightButton);
  CHECK(logged("spine=2/3"));
  const Rect plate = r.app.readerPictureRect(0);
  CHECK(plate.h > 500 && plate.w == plate.h / 2);
  CHECK(tickPictures(r) == 1);
  CHECK(logged("is=made format=png result=ok size=300x600"));
  px = r.pixels();
  const int lit = blackIn(r.app, px, plate);
  CHECK(lit > 20 && lit < 90);  // a picture, dithered: neither blank nor solid
  renderBoth(r.app, r.t, "reader-text-picture-plate");

  // What cannot be made: the SVG is its alt text, laid out as text; the JPEG
  // cut short is marked bad and keeps its frame, with its alt text in it.
  logLines.clear();
  r.key(Key::RightButton);
  CHECK(logged("spine=3/3"));
  tickPictures(r);
  CHECK(logged("is=bad format=jpeg result=damaged size=400x300"));
  CHECK(pictureFiles(rc).count(badPictureFileName(key, picturePathKey("OEBPS/images/lamp.jpg"))));
  for (int k = 0; k < 4 && r.app.readerPictureRect(0).w <= 0; ++k) r.key(Key::RightButton);
  const Rect lamp = r.app.readerPictureRect(0);
  CHECK(lamp.w > 0);
  px = r.pixels();
  // Its frame and its alt text, no picture.
  CHECK(blackIn(r.app, px, lamp) < 5);
  const Point lz = r.app.screenPoint({lamp.x, lamp.y, 0, 0});
  int letters = 0;
  for (int y = lamp.h / 3; y < lamp.h * 2 / 3; ++y)
    for (int x = 4; x < lamp.w - 4; ++x) letters += px[static_cast<size_t>((lz.y + y) * kScreenW + lz.x + x)] < 0x80;
  CHECK(letters > 100);
  CHECK(px[static_cast<size_t>(lz.y * kScreenW + lz.x + lamp.w / 2)] < 0x80);
  renderBoth(r.app, r.t, "reader-text-picture-bad");
  // Not tried again.
  logLines.clear();
  r.app.tick(r.t += 100);
  CHECK(!logged("ui: reader picture "));

  // The book gone from the card: its pictures' files go when the library
  // lists it.
  rc.card.files.erase("/pxos/books/pictures.epub");
  ++rc.looks;
  rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeperBook()));
  logLines.clear();
  BookRig after(rc, readersSettings());
  CHECK(logged("ui: reader pictures removed="));
  CHECK(pictureFiles(rc).empty());
}

// Turned, in two columns: each picture fits its column; and the view of
// one is the turned screen's, as large as it holds.
void test_reader_text_pictures_turned() {
  ReaderCard rc;
  rc.add("pictures.epub", epub_builder::makeEpub(picturesBook()));
  BookRig t(rc, readersSettings(Orientation::RightEdgeUp));
  CHECK(logged(" columns=2 column="));
  toPicture(t, Key::LeftButton);  // onward, held right edge up
  CHECK(tickPictures(t) == 1);
  for (int n = 0;; ++n) {
    const Rect b = t.app.readerPictureRect(n);
    if (b.w <= 0) break;
    CHECK(b.w <= 360);
  }
  const Rect wide = t.app.readerPictureRect(0);
  CHECK(wide.w > 0);
  renderBoth(t.app, t.t, "reader-text-pictures-turned");
  logLines.clear();
  CHECK(t.tapAt(wide) == Refresh::Full);
  CHECK(logged("ui: reader picture_view n=0 open format=jpeg size=1200x600 box=800x400 gray=made"));
  renderBoth(t.app, t.t, "reader-picture-view-turned");
  CHECK(t.tap(240, 400) == Refresh::Full);
  CHECK(t.at("screen=reader:page"));
}

// A GIF cover, read now; and one marked bad before GIF was read is tried
// again.
void test_reader_gif_cover() {
  ReaderCard rc;
  using Cover = epub_builder::BookSpec::Cover;
  epub_builder::BookSpec gif = tidesBook();
  gif.title = "Moving Pictures";
  gif.coverWay = Cover::Guide;
  gif.cover = picture_builder::makeGif({.w = 200, .h = 300}, picture_builder::halves(200));
  gif.coverFile = "images/cover.gif";
  gif.coverType = "image/gif";
  rc.add("gif.epub", epub_builder::makeEpub(gif));
  const uint32_t key = keyOfFile(rc, "gif.epub");
  const std::string old = "unsupported";
  rc.card.folders.insert("/pxos/cache");
  rc.card.folders.insert("/pxos/cache/covers");
  rc.card.files["/pxos/cache/covers/" + badCoverFileName(key, "gif")] = std::vector<uint8_t>(old.begin(), old.end());
  Rig r(readersDesign());
  r.app.setBooks(&rc.books);
  bool found = false;
  r.app.devOpenApp("reader", r.t += 1000, found);
  logLines.clear();
  CHECK(tickCovers(r) >= 1);
  char line[160];
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=made source=guide format=gif result=ok size=200x300",
                static_cast<unsigned long>(key));
  CHECK(logged(line));
  CHECK(!coverFiles(rc).count(badCoverFileName(key, "gif")));
}

// The pictures in the text are made off the UI's loop, by the covers'
// worker (reader_covers.h, CoverWork): a tick hands out one job and returns
// at once, the page is served while it waits, the page is drawn once when
// it has all of its own, and a job the page no longer wants (the page
// turned, the library shown, the Reader left, the card gone, a sleep,
// Drive) stops and writes nothing.
void test_reader_text_pictures_off_the_loop() {
  ReaderCard rc;
  rc.add("pictures.epub", epub_builder::makeEpub(picturesBook()));
  const uint32_t key = keyOfFile(rc, "pictures.epub");
  BookRig r(rc, readersSettings());
  toPicture(r);
  const std::pair<int, int> pages = pageOf(r);
  const Rect wide = r.app.readerPictureRect(0);
  const std::vector<uint8_t> framed = r.pixels();
  char line[200];

  // One job handed out, nothing made on the tick itself: the frame stays.
  logLines.clear();
  CHECK(r.app.tick(r.t += 100) == Refresh::None);
  CHECK(r.app.coverWork().waiting());
  const CoverJob* j = r.app.coverWork().job();
  CHECK(j && j->kind == CoverJob::Kind::Text && j->key == key && j->w == wide.w && j->h == wide.h && j->shown);
  CHECK(j && j->path == picturePathKey("OEBPS/images/harbour.jpg") && j->room && j->file == "pictures.epub");
  std::snprintf(line, sizeof(line), "ui: reader picture_job queued book=%08lx spine=1 n=0 page=shown box=%dx%d",
                static_cast<unsigned long>(key), wide.w, wide.h);
  CHECK(logged(line));
  CHECK(pictureFiles(rc).empty() && r.pixels() == framed);
  // Ticks while it waits hand out nothing more and draw nothing.
  CHECK(r.app.tick(r.t += 100) == Refresh::None && r.app.coverWork().waiting());
  CHECK(r.app.coverWork().job()->path == picturePathKey("OEBPS/images/harbour.jpg"));

  // The page turned while it waits: served at once, and the job, of the
  // page left, stops when the worker comes to it, writing nothing.
  logLines.clear();
  CHECK(r.key(Key::RightButton) == Refresh::Fast);
  r.app.tick(r.t += 100);
  std::snprintf(line, sizeof(line), "ui: reader picture_job cancelled book=%08lx spine=1 n=0 why=page",
                static_cast<unsigned long>(key));
  CHECK(logged(line));
  r.app.coverWork().work();
  logLines.clear();
  r.app.tick(r.t += 100);
  std::snprintf(line, sizeof(line), "ui: reader picture_job stopped book=%08lx spine=1 n=0 ms=",
                static_cast<unsigned long>(key));
  CHECK(logged(line));
  CHECK(!pictureFiles(rc).count(pictureFileName(key, picturePathKey("OEBPS/images/harbour.jpg"), wide.w, wide.h)));

  // Back to it: made, and the page drawn once with all of its own, nothing
  // else on it moved. The log says how long it took, step by step.
  CHECK(r.key(Key::LeftButton) == Refresh::Fast);
  CHECK(pageOf(r) == pages);
  logLines.clear();
  CHECK(tickPictures(r) == 1);
  CHECK(logged("ui: reader pictures drawn page="));
  CHECK(logged("ui: reader picture spine=1 n=0 page=shown is=made format=jpeg result=ok size=1200x600 shrink=2 "));
  CHECK(logged(" read_ms=") && logged(" decode_ms=") && logged(" queued_ms=") && logged(" stack_min_free=0"));
  const std::vector<uint8_t> made = r.pixels();
  CHECK(made != framed && aroundPictures(r.app, made) == aroundPictures(r.app, framed));
  CHECK(blackIn(r.app, made, leftHalf(wide)) > 75 && blackIn(r.app, made, rightHalf(wide)) < 25);
  // Nothing more for the page: nothing drawn again.
  CHECK(tickPictures(r) == 0);

  // With the cache gone, on an App of its own each: the harbour handed out
  // again, and then not wanted.
  auto fresh = [&](const char* why, auto&& then) {
    for (auto it = rc.card.files.begin(); it != rc.card.files.end();)
      it = it->first.rfind("/pxos/cache/", 0) == 0 ? rc.card.files.erase(it) : std::next(it);
    BookRig f(rc, readersSettings());
    toPicture(f);
    f.app.tick(f.t += 100);
    CHECK(f.app.coverWork().waiting() && f.app.coverWork().job()->kind == CoverJob::Kind::Text);
    logLines.clear();
    then(f);
    std::snprintf(line, sizeof(line), "ui: reader picture_job cancelled book=%08lx spine=1 n=0 why=%s",
                  static_cast<unsigned long>(key), why);
    CHECK(logged(line));
    // The worker comes to it: it stops before it opens the book.
    f.app.coverWork().work();
    f.app.tick(f.t += 100);
    std::snprintf(line, sizeof(line), "ui: reader picture_job stopped book=%08lx spine=1 n=0 ",
                  static_cast<unsigned long>(key));
    CHECK(logged(line));
    CHECK(pictureFiles(rc).empty());
  };
  // The library shown.
  fresh("view", [&](BookRig& f) {
    readerMenu(f);
    tapMenu(f, 0);
    CHECK(f.at("screen=reader:library"));
    f.app.tick(f.t += 100);
  });
  // Home: the Reader left.
  fresh("left", [&](BookRig& f) {
    f.key(Key::BottomButton);
    CHECK(f.at("screen=launcher"));
    f.app.tick(f.t += 100);
  });
  // The card gone.
  fresh("card", [&](BookRig& f) {
    rc.ready = false;
    f.app.tick(f.t += 100);
    rc.ready = true;
  });
  // A sleep: the card powers down. After the wake it is handed out again.
  fresh("sleep", [&](BookRig& f) {
    f.app.sleep(f.t += 1000, 80);
    f.app.wake(f.t += 1000, f.app.clockMs(f.t));
  });
  // Drive starting: the card goes to the computer.
  fresh("drive", [&](BookRig& f) { f.app.driveStarting(); });

  // Pictures that take long: the page is drawn with those in once 1.5 s
  // have passed since its first was handed out, and again with the rest.
  // A book of one page with two small pictures.
  {
    ReaderCard two;
    epub_builder::BookSpec b = picturesBook();
    b.chapters = {{"Two", "<h1>Two</h1><p><img src=\"../images/gull.gif\"/></p><p><img src=\"../images/buoy.png\"/></p>"}};
    two.add("two.epub", epub_builder::makeEpub(b));
    BookRig s(two, readersSettings());
    toPicture(s);
    CHECK(s.app.readerPictureRect(1).w > 0);
    logLines.clear();
    CHECK(s.app.tick(s.t += 100) == Refresh::None);
    s.app.coverWork().work();
    s.t += 2000;
    CHECK(s.app.tick(s.t += 100) == Refresh::Fast);  // the gull in, the buoy handed out
    CHECK(logged("ui: reader pictures drawn page=1 pictures=1 left=1 waited_ms=2"));
    CHECK(s.app.coverWork().waiting() && s.app.coverWork().job()->path == picturePathKey("OEBPS/images/buoy.png"));
    s.app.coverWork().work();
    CHECK(s.app.tick(s.t += 100) == Refresh::Fast);
    CHECK(logged("ui: reader pictures drawn page=1 pictures=1 left=0 waited_ms="));
    CHECK(tickPictures(s) == 0);
  }
  // Only the cache is written: the books are as they were.
  CHECK(rc.card.outsideCalls == 0);
}

// The worker's side of a picture in the text, without the App: a job of
// its own kind, read through a Source of the book's own; stopped before it
// runs or between the decoding's rows, it writes nothing; and what it made
// taken in by ReaderPictures only for what it still knows.
void test_reader_picture_work() {
  ReaderCard rc;
  rc.add("pictures.epub", epub_builder::makeEpub(picturesBook()));
  const uint32_t key = keyOfFile(rc, "pictures.epub");
  std::unique_ptr<book::Source> src = rc.books.open("pictures.epub");
  book::Book bk;
  CHECK(src && bk.open(*src));
  book::ZipEntry harbour, gull, lamp;
  CHECK(bk.fileEntry("OEBPS/images/harbour.jpg", harbour) && bk.fileEntry("OEBPS/images/gull.gif", gull) &&
        bk.fileEntry("OEBPS/images/lamp.jpg", lamp));
  const uint32_t path = picturePathKey("OEBPS/images/harbour.jpg");
  const std::string folder = "/pxos/cache/pictures/";
  CoverWork w;
  CoverJob j;
  j.kind = CoverJob::Kind::Text;
  j.file = "pictures.epub";
  j.key = key;
  j.w = 300;
  j.h = 150;
  j.entry = harbour;
  j.path = path;
  j.room = true;
  CoverResult done;
  // Stopped before it runs: nothing read, nothing written.
  CHECK(w.start(rc.books, j) && w.waiting());
  w.cancel();
  CHECK(w.work() && w.take(done) && !w.busy());
  CHECK(done.text.is == PictureMade::Is::Stopped && done.kept.empty() && done.pic.empty() && done.text.bytes == 0);
  CHECK(!rc.card.files.count(folder + pictureFileName(key, path, 300, 150)));
  // Run whole: made at its box's size and kept.
  CHECK(w.start(rc.books, j) && !w.cancelled() && w.work() && w.take(done));
  CHECK(done.text.is == PictureMade::Is::Made && done.pic.w == 300 && done.pic.h == 150 && done.pic.bits == 1);
  CHECK(done.kept == pictureFileName(key, path, 300, 150) && rc.card.files.count(folder + done.kept));
  CHECK(done.text.info.format == picture::Format::Jpeg && done.text.bytes > 0 && done.stackFree == 0);
  CHECK(done.job.kind == CoverJob::Kind::Text && done.job.path == path);
  // A deflated one (the GIF), and one with no room left: shown, not kept.
  j.entry = gull;
  j.path = picturePathKey("OEBPS/images/gull.gif");
  j.w = 160;
  j.h = 120;
  j.room = false;
  CHECK(w.start(rc.books, j) && w.work() && w.take(done));
  CHECK(done.text.is == PictureMade::Is::NotSaved && done.kept.empty() && done.pic.w == 160 &&
        done.text.info.format == picture::Format::Gif);
  // One that cannot be made: marked bad, never tried again.
  j.entry = lamp;
  j.path = picturePathKey("OEBPS/images/lamp.jpg");
  j.room = true;
  CHECK(w.start(rc.books, j) && w.work() && w.take(done));
  CHECK(done.text.is == PictureMade::Is::Bad && done.kept == badPictureFileName(key, j.path) && done.pic.empty());

  // Stopped between two rows of the decoding: Stopped, nothing written.
  struct Asked {
    int n = 0;
  } asked;
  const picture::KeepGoing tenth{[](void* a) { return ++static_cast<Asked*>(a)->n < 10; }, &asked};
  picture::Bitmap pic;
  std::string kept;
  PictureMade m = makeBookPicture(rc.books, "pictures.epub", harbour, key, path, 240, 120, true, pic, kept, &tenth);
  CHECK(m.is == PictureMade::Is::Stopped && m.result == picture::Result::Stopped && asked.n == 10);
  CHECK(pic.empty() && kept.empty() && !rc.card.files.count(folder + pictureFileName(key, path, 240, 120)));
  // The card gone: failed, and tried again when the book is opened again.
  rc.ready = false;
  m = makeBookPicture(rc.books, "pictures.epub", harbour, key, path, 240, 120, true, pic, kept);
  CHECK(m.is == PictureMade::Is::Failed && kept.empty());
  rc.ready = true;

  // Taken in: only for what ReaderPictures still knows.
  ReaderPictures rp;
  rp.setBook(rc.books, key);
  const uint32_t was = rp.generation();
  m = makeBookPicture(rc.books, "pictures.epub", harbour, key, path, 240, 120, true, pic, kept);
  CHECK(m.is == PictureMade::Is::Made);
  rp.forget();
  rp.setBook(rc.books, key);
  CHECK(rp.generation() != was);
  CHECK(!rp.took(was, {path, 240, 120}, m, std::move(pic), kept) && rp.held() == 0);
  // Its file is in the cache all the same, and the listing found it.
  const picture::Bitmap* out = nullptr;
  CHECK(rp.look(rc.books, "OEBPS/images/harbour.jpg", 240, 120, out) == ReaderPictures::Look::Picture && out);
  // Stopped: still wanted. Failed: its frame, until the book is opened again.
  PictureMade stopped;
  stopped.is = PictureMade::Is::Stopped;
  CHECK(!rp.took(rp.generation(), {path, 200, 100}, stopped, {}, std::string()));
  CHECK(rp.look(rc.books, "OEBPS/images/harbour.jpg", 200, 100, out) == ReaderPictures::Look::Wanted);
  CHECK(!rp.took(rp.generation(), {path, 200, 100}, PictureMade{}, {}, std::string()));
  CHECK(rp.look(rc.books, "OEBPS/images/harbour.jpg", 200, 100, out) == ReaderPictures::Look::Bad);
  // Made and taken: held to draw, and counted as fresh until drawn.
  m = makeBookPicture(rc.books, "pictures.epub", harbour, key, path, 180, 90, true, pic, kept);
  CHECK(rp.took(rp.generation(), {path, 180, 90}, m, std::move(pic), kept) && rp.held() == 2);
  CHECK(rp.cached("OEBPS/images/harbour.jpg", 180, 90));
  rp.noteFresh();
  CHECK(rp.fresh() == 1);
  rp.keepOnly({{path, 180, 90}});
  CHECK(rp.fresh() == 0 && rp.held() == 1);
}

// The cache's names, without the App.
void test_reader_pictures_model() {
  CHECK(pictureFileName(0x0a1b2c3d, 0x4e5f6a7b, 432, 216) == "0a1b2c3d-4e5f6a7b-432x216.bmp");
  CHECK(badPictureFileName(0x0a1b2c3d, 0x4e5f6a7b) == "0a1b2c3d-4e5f6a7b-bad");
  uint32_t key = 0;
  CHECK(pictureFileBook("0a1b2c3d-4e5f6a7b-432x216.bmp", key) && key == 0x0a1b2c3d);
  CHECK(pictureFileBook("0a1b2c3d-4e5f6a7b-bad", key));
  CHECK(!pictureFileBook("0a1b2c3d-432x216.bmp", key) && !pictureFileBook("notes.txt", key) &&
        !pictureFileBook("0a1b2c3d-4e5f6a7b-other", key));
  CHECK(picturePathKey("OEBPS/a.png") != picturePathKey("OEBPS/b.png"));
}

}  // namespace
