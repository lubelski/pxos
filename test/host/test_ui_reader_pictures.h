// The library's covers from the books' own pictures (reader_covers.h,
// docs/reader.md#covers): made on the App's tick from a JPEG (baseline and
// progressive) or a PNG found each of the three ways a book names one, kept
// in the card's cache and read from it after a restart, drawn in the same
// frame as a drawn cover, right in dark mode; the drawn cover for a book
// with none or one that cannot be read; the cache's files of a book gone
// removed. Every picture is made by picture_builder.h. Included by
// test_ui.cpp, after test_ui_reader.h.
#pragma once

#include <algorithm>
#include <cmath>
#include <set>

#include "../../src/ui/reader_covers.h"
#include "picture_builder.h"

namespace {

using picture_builder::Rgb;

// A lighthouse at dusk: a sky dark at the top and light at the horizon, a
// striped tower with its lamp lit, and a dark sea.
Rgb lighthouse(int w, int h, int x, int y) {
  const int horizon = h * 7 / 10;
  if (y >= horizon) return ((y - horizon) / 9 + x / 40) % 4 == 0 ? Rgb{90, 100, 120} : Rgb{20, 30, 50};
  const int tx = w * 44 / 100, tw = w * 12 / 100, top = h * 3 / 10;
  const int lampY = top - h / 20;
  const double dx = x - (tx + tw / 2.0), dy = y - lampY;
  if (dx * dx + dy * dy < (tw * 0.6) * (tw * 0.6)) return {255, 240, 200};
  if (x >= tx && x < tx + tw && y >= top) return ((y - top) / (h / 12)) % 2 == 0 ? Rgb{245, 245, 240} : Rgb{150, 20, 20};
  const uint8_t v = static_cast<uint8_t>(30 + 190 * y / horizon);
  return {v, static_cast<uint8_t>(v * 9 / 10), static_cast<uint8_t>(std::min(255, v + 30))};
}

// A full moon over water: rings round a light disc on black.
Rgb moon(int w, int h, int x, int y) {
  const double dx = x - w / 2.0, dy = y - h / 3.0, d = std::sqrt(dx * dx + dy * dy);
  if (d < w / 5.0) return picture_builder::gray(235);
  if (y > h * 2 / 3) return picture_builder::gray(((y / 6) % 3 == 0 && std::fabs(dx) < w / 4.0) ? 200 : 15);
  return picture_builder::gray(static_cast<uint8_t>(d < w / 2.5 ? 60 : 15));
}

// A harbour's lights: a black left half and a white right half, so a test
// can tell the picture from its negative.
Rgb halvesCover(int w, int, int x, int) { return picture_builder::gray(x < w / 2 ? 0 : 255); }

std::string jpegCover(int w, int h, bool progressive, Rgb (*f)(int, int, int, int)) {
  picture_builder::JpegSpec spec;
  spec.w = w;
  spec.h = h;
  spec.colour = true;
  spec.subsample = true;
  spec.progressive = progressive;
  return picture_builder::makeJpeg(spec, [=](int x, int y) { return f(w, h, x, y); });
}

std::string pngCover(int w, int h, Rgb (*f)(int, int, int, int)) {
  picture_builder::PngSpec spec;
  spec.w = w;
  spec.h = h;
  spec.type = 2;
  return picture_builder::makePng(spec, [=](int x, int y) { return f(w, h, x, y); });
}

// The books of these tests, with their covers: A Garden Year (none),
// Harbour Lights (a progressive JPEG, by the guide), Notes on Tides (a PNG,
// cover-image), The Lamp Keeper's Log (a JPEG, <meta name="cover">).
void shelveWithCovers(ReaderCard& rc) {
  using Cover = epub_builder::BookSpec::Cover;
  epub_builder::BookSpec keeper = keeperBook();
  keeper.coverWay = Cover::Meta;
  keeper.cover = jpegCover(600, 900, false, lighthouse);
  rc.add("lamp-keeper.epub", epub_builder::makeEpub(keeper));
  epub_builder::BookSpec tides = tidesBook();
  tides.coverWay = Cover::CoverImage;
  tides.cover = pngCover(400, 600, moon);
  tides.coverFile = "images/moon.png";
  tides.coverType = "image/png";
  rc.add("tides.epub", epub_builder::makeEpub(tides));
  rc.add("garden.epub", epub_builder::makeEpub(gardenBook()));
  epub_builder::BookSpec harbour = tidesBook();
  harbour.title = "Harbour Lights";
  harbour.author = "C. Sample";
  harbour.coverWay = Cover::Guide;
  harbour.cover = jpegCover(800, 1200, true, halvesCover);
  rc.add("harbour.epub", epub_builder::makeEpub(harbour));
}

uint32_t keyOfFile(const ReaderCard& rc, const char* name) {
  return readerBookKey(name, rc.card.files.at(std::string("/pxos/books/") + name).size());
}

// The cache's file names.
std::set<std::string> coverFiles(const ReaderCard& rc) {
  std::set<std::string> names;
  const std::string prefix = "/pxos/cache/covers/";
  for (const auto& f : rc.card.files)
    if (f.first.compare(0, prefix.size(), prefix) == 0) names.insert(f.first.substr(prefix.size()));
  return names;
}

// The screen as `app` draws it, in Mono.
std::vector<uint8_t> libraryPixels(const App& app, uint32_t t) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  app.draw(s, t);
  return sc.px;
}

// Ticks enough for every cover of the page to be made; how many of the
// ticks drew (a tick that made only covers with no picture draws nothing).
template <class R>
int tickCovers(R& r) {
  int drew = 0;
  for (int i = 0; i < 12; ++i) drew += r.app.tick(r.t += 100) != Refresh::None;
  return drew;
}

void test_reader_cover_pictures() {
  ReaderCard rc;
  shelveWithCovers(rc);
  Rig r(readersDesign());
  r.app.setBooks(&rc.books);
  bool found = false;
  r.app.devOpenApp("reader", r.t += 1000, found);
  CHECK(found && r.at("screen=reader:library page=1/1"));
  CHECK(r.app.readerBookAt(3) != 0 && r.app.readerBookAt(4) == 0);
  // Drawn at first: nothing is made until the App ticks, and nothing written.
  CHECK(coverFiles(rc).empty());
  const Rect c = r.app.readerBookRect(0);
  const int pw = c.w - 4;  // the frame: 3 px of spine at the left, 1 px at the right
  const int ph = c.h - 2;
  logLines.clear();
  CHECK(tickCovers(r) >= 1);
  const uint32_t keeper = keyOfFile(rc, "lamp-keeper.epub"), tides = keyOfFile(rc, "tides.epub");
  const uint32_t garden = keyOfFile(rc, "garden.epub"), harbour = keyOfFile(rc, "harbour.epub");
  char line[160];
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=made source=meta format=jpeg result=ok size=600x900",
                static_cast<unsigned long>(keeper));
  CHECK(logged(line));
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=made source=cover-image format=png",
                static_cast<unsigned long>(tides));
  CHECK(logged(line));
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=made source=guide format=jpeg result=ok size=800x1200 shrink=8",
                static_cast<unsigned long>(harbour));
  CHECK(logged(line));
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=none source=none", static_cast<unsigned long>(garden));
  CHECK(logged(line));
  const std::set<std::string> files = coverFiles(rc);
  CHECK(files.size() == 4);
  CHECK(files.count(coverFileName(keeper, pw, ph)) && files.count(coverFileName(tides, pw, ph)) &&
        files.count(coverFileName(harbour, pw, ph)) && files.count(noCoverFileName(garden)));
  // Nothing more to make.
  CHECK(r.app.tick(r.t += 100) == Refresh::None);
  renderBoth(r.app, r.t, "reader-covers-pictures");

  // In the frame a drawn cover has: 1 px round it and 3 at its left, and
  // the picture inside. Harbour Lights is black on its left half, white on
  // its right: in the light and, not as its negative, in the dark.
  const auto inside = [&](App& app, std::vector<uint8_t>& px, int k, RenderMode mode) {
    Screen sc;
    Surface s = sc.surface(mode);
    app.draw(s, r.t);
    px = sc.px;
    return app.screenPoint({app.readerBookRect(k).x, app.readerBookRect(k).y, 0, 0});
  };
  int hk = -1;
  for (int k = 0; k < 4; ++k)
    if (r.app.readerBookAt(k) == harbour) hk = k;
  CHECK(hk >= 0);
  const auto darkness = [&](const std::vector<uint8_t>& px, Point z, int x0, int x1) {
    long sum = 0, n = 0;
    for (int y = 20; y < ph - 20; ++y)
      for (int x = x0; x < x1; ++x, ++n) sum += px[static_cast<size_t>((z.y + y) * kScreenW + z.x + x)] < 0x80;
    return n ? static_cast<int>(sum * 100 / n) : -1;  // percent black
  };
  for (const bool dark : {false, true}) {
    Settings s = readersDesign();
    if (dark) s.appearance = Appearance::Dark;
    Rig d(s);
    d.app.setBooks(&rc.books);
    d.app.devOpenApp("reader", d.t += 1000, found);
    CHECK(d.app.tick(d.t += 100) == Refresh::None);  // read from the cache, not made again
    std::vector<uint8_t> px;
    const Point z = inside(d.app, px, hk, RenderMode::Mono);
    CHECK(darkness(px, z, 3 + 10, 3 + pw / 2 - 10) > 95);
    CHECK(darkness(px, z, 3 + pw / 2 + 10, 3 + pw - 10) < 5);
    // The frame's left, a cover's spine, is the frame's colour either way.
    const uint8_t spine = px[static_cast<size_t>((z.y + 50) * kScreenW + z.x + 1)];
    CHECK(dark ? spine >= 0x80 : spine < 0x80);
    if (dark) renderBoth(d.app, d.t, "reader-covers-pictures-dark");
  }

  // A book begun: its bar on a white plate over its picture.
  logLines.clear();
  tapBook(r, hk);
  for (int i = 0; i < 2; ++i) r.key(Key::RightButton);
  readerMenu(r);
  tapMenu(r, 0);
  CHECK(r.app.readerBookAt(0) == harbour);
  std::vector<uint8_t> px;
  const Point z = inside(r.app, px, 0, RenderMode::Mono);
  const int barY = c.h - lay().px(27);
  int white = 0;
  for (int x = lay().px(21); x < c.w - lay().px(18); ++x) white += px[static_cast<size_t>((z.y + barY - 2) * kScreenW + z.x + x)] >= 0x80;
  CHECK(white > (c.w - lay().px(39)) * 9 / 10);
  renderBoth(r.app, r.t, "reader-covers-pictures-begun");

  // A cache file cut short (the power gone as it was written) is made again.
  const std::string tidesFile = "/pxos/cache/covers/" + coverFileName(tides, pw, ph);
  rc.card.files[tidesFile].resize(100);
  {
    Rig again(readersDesign());
    again.app.setBooks(&rc.books);
    again.app.devOpenApp("reader", again.t += 1000, found);
    logLines.clear();
    CHECK(tickCovers(again) == 1);
    std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=made", static_cast<unsigned long>(tides));
    CHECK(logged(line));
    CHECK(rc.card.files[tidesFile].size() > 1000);
  }

  // A book gone from the card: its files go when the library lists the card.
  rc.card.files.erase("/pxos/books/lamp-keeper.epub");
  ++rc.looks;
  {
    logLines.clear();
    Rig gone(readersDesign());
    gone.app.setBooks(&rc.books);
    gone.app.devOpenApp("reader", gone.t += 1000, found);
    CHECK(logged("ui: reader covers removed=1"));
    const std::set<std::string> left = coverFiles(rc);
    CHECK(left.size() == 3 && !left.count(coverFileName(keeper, pw, ph)));
  }
  // Only the cache is written: the books are as they were.
  CHECK(rc.card.outsideCalls == 0);
}

// A cover that cannot be made: a GIF cut off before its frame, a picture
// that is not one, and a book that does not open. Each is drawn as before;
// the first two are marked so they are not tried again.
void test_reader_cover_failures() {
  ReaderCard rc;
  using Cover = epub_builder::BookSpec::Cover;
  epub_builder::BookSpec gif = tidesBook();
  gif.title = "Moving Pictures";
  gif.coverWay = Cover::Guide;
  gif.cover = std::string("GIF89a\x10\x00\x10\x00\x80\x00\x00", 13);
  gif.coverFile = "images/cover.gif";
  gif.coverType = "image/gif";
  rc.add("gif.epub", epub_builder::makeEpub(gif));
  epub_builder::BookSpec junk = tidesBook();
  junk.title = "Odd Bytes";
  junk.coverWay = Cover::Meta;
  junk.cover = picture_builder::makeJpeg({.w = 64, .h = 64}, picture_builder::halves(64)).substr(0, 30);
  rc.add("junk.epub", epub_builder::makeEpub(junk));
  const std::string text = "Not a book at all, though it is named as one.";
  rc.add("broken.epub", std::vector<uint8_t>(text.begin(), text.end()));
  Rig r(readersDesign());
  r.app.setBooks(&rc.books);
  bool found = false;
  r.app.devOpenApp("reader", r.t += 1000, found);
  const std::vector<uint8_t> before = libraryPixels(r.app, r.t);
  logLines.clear();
  CHECK(tickCovers(r) == 0);  // nothing to draw again for: no picture
  char line[160];
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=bad source=guide format=gif result=damaged",
                static_cast<unsigned long>(keyOfFile(rc, "gif.epub")));
  CHECK(logged(line));
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=bad source=meta format=jpeg",
                static_cast<unsigned long>(keyOfFile(rc, "junk.epub")));
  CHECK(logged(line));
  std::snprintf(line, sizeof(line), "ui: reader cover book=%08lx is=failed", static_cast<unsigned long>(keyOfFile(rc, "broken.epub")));
  CHECK(logged(line));
  const std::set<std::string> files = coverFiles(rc);
  CHECK(files.size() == 2 && files.count(badCoverFileName(keyOfFile(rc, "gif.epub"), "gif")) &&
        files.count(badCoverFileName(keyOfFile(rc, "junk.epub"), "jpeg")));
  // Drawn as they were, to the pixel.
  CHECK(libraryPixels(r.app, r.t) == before);
  // Not tried again, here or after a restart (the one that did not open
  // is, after a restart).
  CHECK(r.app.tick(r.t += 100) == Refresh::None);
  logLines.clear();
  Rig again(readersDesign());
  again.app.setBooks(&rc.books);
  again.app.devOpenApp("reader", again.t += 1000, found);
  tickCovers(again);
  CHECK(!logged("is=bad"));
  CHECK(logged("is=failed"));
}

// The covers held in memory and the names in the cache, without the App.
void test_reader_covers_model() {
  CHECK(coverFileName(0x0a1b2c3d, 190, 287) == "0a1b2c3d-190x287.bmp");
  CHECK(noCoverFileName(0x0a1b2c3d) == "0a1b2c3d-none");
  CHECK(badCoverFileName(0x0a1b2c3d, "gif") == "0a1b2c3d-bad-gif");
  uint32_t key = 0;
  CHECK(coverFileKey("0a1b2c3d-190x287.bmp", key) && key == 0x0a1b2c3d);
  CHECK(coverFileKey("0a1b2c3d-none", key) && coverFileKey("0a1b2c3d-bad-gif", key));
  CHECK(!coverFileKey("0A1B2C3D-none", key) && !coverFileKey("notes.txt", key) && !coverFileKey("0a1b2c3d-other", key));
  // Another size: what was held is let go, and the book is wanted again.
  ReaderCard rc;
  shelveWithCovers(rc);
  std::vector<book::BookFile> list;
  rc.books.list(list);
  ReaderCovers covers;
  covers.setSize(100, 150);
  const picture::Bitmap* pic = nullptr;
  CHECK(covers.look(rc.books, 1, pic) == ReaderCovers::Look::Drawn);  // the folder not listed yet
  covers.list(rc.books);
  ReaderShelfBook b;
  b.file = "lamp-keeper.epub";
  b.size = rc.card.files.at("/pxos/books/lamp-keeper.epub").size();
  b.key = readerBookKey(b.file, b.size);
  CHECK(covers.look(rc.books, b.key, pic) == ReaderCovers::Look::Wanted);
  CHECK(covers.make(rc.books, b).is == CoverMade::Is::Made);
  CHECK(covers.look(rc.books, b.key, pic) == ReaderCovers::Look::Picture && pic && pic->w == 100 && pic->h == 150);
  CHECK(covers.held() == 1);
  covers.keepOnly({});
  CHECK(covers.held() == 0);
  CHECK(covers.look(rc.books, b.key, pic) == ReaderCovers::Look::Picture);  // read from the card
  covers.setSize(120, 180);
  CHECK(covers.held() == 0);
  CHECK(covers.look(rc.books, b.key, pic) == ReaderCovers::Look::Wanted);
  covers.setSize(100, 150);
  CHECK(covers.look(rc.books, b.key, pic) == ReaderCovers::Look::Picture);
  // The card not ready: drawn for now, and nothing made or forgotten.
  covers.keepOnly({});
  rc.ready = false;
  CHECK(covers.look(rc.books, b.key, pic) == ReaderCovers::Look::Drawn);
  CHECK(covers.make(rc.books, b).is == CoverMade::Is::Failed);
  rc.ready = true;
  CHECK(covers.look(rc.books, b.key, pic) == ReaderCovers::Look::Picture);
}

}  // namespace
