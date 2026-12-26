// Pictures in a book's text (app_reader_pictures.cpp, reader_pictures.h,
// docs/reader.md#pictures-in-the-text): laid out at their files' sizes
// before they are made, so nothing moves when they come; drawn as a frame
// first, then made on the App's tick (JPEG, PNG, GIF), kept in the card's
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
  // The tick makes the page's pictures and draws them: the harbour's black
  // half and white half, in its box; nothing else on the page moved.
  CHECK(r.app.tick(r.t += 100) == Refresh::Fast);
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
    ahead.app.tick(ahead.t += 100);
    bool buoy = false;
    for (int k = 0; k < 8 && !buoy; ++k) {
      for (int i = 0; i < 3; ++i) CHECK(ahead.app.tick(ahead.t += 100) == Refresh::None);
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
    CHECK(d.app.tick(d.t += 100) == Refresh::None || !logged("page=shown is=made"));  // read from the cache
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
  r.app.tick(r.t += 100);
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
  for (int k = 0; k < 4; ++k) r.app.tick(r.t += 100);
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
  t.app.tick(t.t += 100);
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
