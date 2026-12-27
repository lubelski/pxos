// Host tests for src/picture/: pictures made here (picture_builder.h) as
// JPEG (baseline and progressive, gray and colour), PNG (each kind of
// pixel) and GIF (its first frame), made into small pictures of 1 and 2 bits, cut and fitted to a
// box; a picture's size read from its first bytes; the BMP form they are
// kept in on the card; drawing one, turned for dark mode; and the sleep
// pictures stored deflated, inflated as they are drawn.
//
// Build and run: scripts/host_test.sh

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/picture/draw.h"
#include "../../src/picture/picture.h"
#include "../../src/picture/sleep_pictures.h"
#include "../../src/store/memory.h"
#include "picture_builder.h"

using namespace picture;
using namespace picture_builder;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

const uint8_t* bytes(const std::string& s) { return reinterpret_cast<const uint8_t*>(s.data()); }

Result make(const std::string& file, int w, int h, Fit fit, int bits, Bitmap& out, Info* info = nullptr) {
  return render(bytes(file), file.size(), w, h, fit, bits, out, info);
}

// The mean tone (0..255) of a rectangle of the picture.
int mean(const Bitmap& b, int x0, int y0, int x1, int y1) {
  if (b.empty()) return -1;
  long sum = 0, n = 0;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x, ++n) sum += b.tone(x, y);
  return n ? static_cast<int>(sum / n) : -1;
}

// Black left half, white right half, as `halves` draws it: the left
// quarter and the right quarter of the result, away from the middle.
bool showsHalves(const Bitmap& b) {
  return mean(b, 0, 0, b.w / 4, b.h) < 40 && mean(b, b.w * 3 / 4, 0, b.w, b.h) > 215;
}

void test_format() {
  const std::string jpeg = makeJpeg({}, halves(64));
  const std::string png = makePng({}, halves(64));
  CHECK(formatOf(bytes(jpeg), jpeg.size()) == Format::Jpeg);
  CHECK(formatOf(bytes(png), png.size()) == Format::Png);
  const std::string gif = "GIF89a\x10\x00\x10\x00";
  CHECK(formatOf(bytes(gif), gif.size()) == Format::Gif);
  CHECK(formatOf(bytes(gif), 3) == Format::Unknown);
  CHECK(formatOf(nullptr, 0) == Format::Unknown);
  CHECK(std::strcmp(formatName(Format::Png), "png") == 0);
  // GIF's first bytes alone: known, and no frame to read.
  Bitmap b;
  CHECK(make(gif, 10, 10, Fit::Fill, 1, b) == Result::Damaged);
  CHECK(b.empty());
  const std::string text = "<html>not a picture</html>";
  CHECK(make(text, 10, 10, Fit::Fill, 1, b) == Result::Unsupported);
}

void test_jpeg_baseline() {
  Bitmap b;
  Info info;
  // Gray, 4:4:4.
  CHECK(make(makeJpeg({.w = 64, .h = 64}, halves(64)), 32, 32, Fit::Fill, 1, b, &info) == Result::Ok);
  CHECK(b.w == 32 && b.h == 32 && b.bits == 1);
  CHECK(info.format == Format::Jpeg && info.width == 64 && info.height == 64 && !info.progressive);
  CHECK(info.shrink == 2);  // 64 / 2 is still no smaller than 32
  CHECK(showsHalves(b));
  // Colour, 4:2:0, a size that is no multiple of the MCU, made smaller by 4.
  const std::string colour =
      makeJpeg({.w = 203, .h = 301, .colour = true, .subsample = true}, [](int x, int) {
        return x < 101 ? Rgb{10, 20, 30} : Rgb{250, 240, 230};
      });
  CHECK(make(colour, 48, 72, Fit::Fill, 1, b, &info) == Result::Ok);
  CHECK(info.shrink == 4);
  CHECK(showsHalves(b));
  // A ramp in four levels: darker at the top than at the bottom, and every
  // band in between.
  CHECK(make(makeJpeg({.w = 96, .h = 160, .colour = true}, rampDown(160)), 48, 80, Fit::Fill, 2, b) == Result::Ok);
  CHECK(b.bits == 2);
  const int top = mean(b, 0, 0, 48, 10), mid = mean(b, 0, 35, 48, 45), bottom = mean(b, 0, 70, 48, 80);
  CHECK(top < 50);
  CHECK(mid > 90 && mid < 165);
  CHECK(bottom > 205);
  // At full size (shrink 1) when the box is as large as the picture.
  CHECK(make(makeJpeg({.w = 40, .h = 40}, halves(40)), 40, 40, Fit::Fill, 1, b, &info) == Result::Ok);
  CHECK(info.shrink == 1);
  CHECK(showsHalves(b));
}

void test_jpeg_progressive() {
  Bitmap b;
  Info info;
  // Read at 1/8 (its first scan alone), then brought up to the box.
  CHECK(make(makeJpeg({.w = 256, .h = 256, .progressive = true}, halves(256)), 48, 48, Fit::Fill, 1, b, &info) ==
        Result::Ok);
  CHECK(info.progressive && info.shrink == 8);
  CHECK(showsHalves(b));
  // Colour with every component's DC in one scan.
  CHECK(make(makeJpeg({.w = 256, .h = 256, .colour = true, .subsample = true, .progressive = true}, halves(256)), 48, 48,
             Fit::Fill, 1, b) == Result::Ok);
  CHECK(showsHalves(b));
  // Colour with luma's DC in a scan of its own: the scan holds no chroma,
  // which the decoder must not look for (third_party/jpegdec/VENDORED.md).
  CHECK(make(makeJpeg({.w = 256, .h = 256, .colour = true, .progressive = true, .splitDc = true}, halves(256)), 48, 48,
             Fit::Fill, 1, b) == Result::Ok);
  CHECK(showsHalves(b));
  // A box larger than an eighth of the picture: brought up, not refused.
  CHECK(make(makeJpeg({.w = 128, .h = 128, .progressive = true}, halves(128)), 64, 64, Fit::Fill, 1, b) == Result::Ok);
  CHECK(showsHalves(b));
}

void test_png() {
  Bitmap b;
  Info info;
  for (int type : {0, 2, 3, 4, 6}) {
    CHECK(make(makePng({.w = 60, .h = 90, .type = type}, halves(60)), 30, 45, Fit::Fill, 1, b, &info) == Result::Ok);
    CHECK(info.format == Format::Png && info.width == 60 && info.height == 90);
    CHECK(showsHalves(b));
  }
  // Transparent pixels lie on white.
  for (int type : {4, 6}) {
    CHECK(make(makePng({.w = 40, .h = 40, .type = type, .alpha = [](int, int) { return uint8_t{0}; }},
                       [](int, int) { return gray(0); }),
               20, 20, Fit::Fill, 1, b) == Result::Ok);
    CHECK(mean(b, 0, 0, 20, 20) == 255);
  }
  // A tall picture made a row at a time: nothing its size is held.
  CHECK(make(makePng({.w = 600, .h = 2400}, rampDown(2400)), 60, 240, Fit::Fill, 1, b) == Result::Ok);
  CHECK(mean(b, 0, 0, 60, 20) < 40 && mean(b, 0, 220, 60, 240) > 215);
}

// GIF's first frame (codec_gif.cpp): as a PNG of the same pattern is,
// interlaced or not, with its frame placed on its screen, its palette the
// screen's or its own, a transparent colour on white, and a broken one
// failing with a reason.
void test_gif() {
  Bitmap b;
  Info info;
  for (const bool interlaced : {false, true})
    for (const bool local : {false, true}) {
      const std::string gif = makeGif({.w = 60, .h = 90, .interlaced = interlaced, .localPalette = local}, halves(60));
      CHECK(make(gif, 30, 45, Fit::Fill, 1, b, &info) == Result::Ok);
      CHECK(info.format == Format::Gif && info.width == 60 && info.height == 90);
      CHECK(showsHalves(b));
    }
  // Interlaced, row by row: a ramp down comes out a ramp down, every row
  // where it belongs (2 bits, a box the picture's own size).
  CHECK(make(makeGif({.w = 16, .h = 64, .interlaced = true}, rampDown(64)), 16, 64, Fit::Fill, 2, b) == Result::Ok);
  CHECK(mean(b, 0, 0, 16, 8) < 60 && mean(b, 0, 56, 16, 64) > 195);
  for (int y = 8; y < 64; y += 8) CHECK(mean(b, 0, y - 8, 16, y) <= mean(b, 0, y, 16, y + 8) + 10);
  // Its frame in the middle of a white screen twice its size.
  const std::string placed =
      makeGif({.w = 20, .h = 20, .left = 10, .top = 10, .screenW = 40, .screenH = 40}, [](int, int) { return gray(0); });
  CHECK(make(placed, 40, 40, Fit::Fill, 1, b, &info) == Result::Ok);
  CHECK(info.width == 40 && info.height == 40);
  CHECK(mean(b, 0, 0, 40, 8) == 255 && mean(b, 12, 12, 28, 28) == 0);
  // Its transparent gray (black here) on white.
  CHECK(make(makeGif({.w = 20, .h = 20, .transparent = 0}, [](int, int) { return gray(0); }), 20, 20, Fit::Fill, 1, b) ==
        Result::Ok);
  CHECK(mean(b, 0, 0, 20, 20) == 255);
  // Cut short in its codes: what came is a picture; cut before them, damaged.
  const std::string gif = makeGif({.w = 40, .h = 40}, halves(40));
  CHECK(make(gif.substr(0, gif.size() - 400), 20, 20, Fit::Fill, 1, b) == Result::Ok);
  CHECK(make(gif.substr(0, 791), 20, 20, Fit::Fill, 1, b) == Result::Damaged);
  // Codes that do not hold together.
  std::string bad = gif;
  for (size_t i = 13 + 768 + 11; i < bad.size() - 2; i += 7) bad[i] = static_cast<char>(0xFF);
  const Result r = make(bad, 20, 20, Fit::Fill, 1, b);
  CHECK(r == Result::Ok || r == Result::Damaged);
}

// A picture's size from its first bytes (measure()): as a chapter's
// pages are laid out, before it is made.
void test_measure() {
  int w = 0, h = 0;
  Format f = Format::Unknown;
  const std::string jpeg = makeJpeg({.w = 120, .h = 80}, halves(120));
  CHECK(measure(bytes(jpeg), jpeg.size(), w, h, f) == Result::Ok && f == Format::Jpeg && w == 120 && h == 80);
  CHECK(measure(bytes(jpeg), 10, w, h, f) == Result::Short);
  // A JPEG with a large segment first (a camera's thumbnail): short of its
  // frame until enough of it is given.
  std::string exif = jpeg.substr(0, 2) + std::string("\xFF\xE1\x40\x00", 4) + std::string(0x4000 - 2, 'x') + jpeg.substr(2);
  CHECK(measure(bytes(exif), 8192, w, h, f) == Result::Short);
  CHECK(measure(bytes(exif), exif.size(), w, h, f) == Result::Ok && w == 120 && h == 80);
  const std::string png = makePng({.w = 33, .h = 77}, halves(33));
  CHECK(measure(bytes(png), 24, w, h, f) == Result::Ok && f == Format::Png && w == 33 && h == 77);
  CHECK(measure(bytes(png), 20, w, h, f) == Result::Short);
  const std::string gif = makeGif({.w = 45, .h = 12}, halves(45));
  CHECK(measure(bytes(gif), 20, w, h, f) == Result::Ok && f == Format::Gif && w == 45 && h == 12);
  // A GIF whose screen says 0 x 0: its frame's size, further in.
  std::string zero = gif;
  zero[6] = zero[7] = zero[8] = zero[9] = 0;
  CHECK(measure(bytes(zero), 20, w, h, f) == Result::Short);
  CHECK(measure(bytes(zero), zero.size(), w, h, f) == Result::Ok && w == 45 && h == 12);
  // Not read: SVG, and anything else.
  const std::string svg = "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"10\" height=\"10\"/>";
  CHECK(measure(bytes(svg), svg.size(), w, h, f) == Result::Unsupported && f == Format::Unknown);
  CHECK(measure(bytes(svg), 4, w, h, f) == Result::Short);
  // Too large either way.
  const std::string huge = makePng({.w = 9000, .h = 1}, halves(9000)).substr(0, 24);
  CHECK(measure(bytes(huge), huge.size(), w, h, f) == Result::TooLarge);
}

void test_fit() {
  Bitmap b;
  // A wide picture, black at both ends and white between: Fill cuts the
  // ends off, so the square is white; Contain keeps them, with white bands
  // above and below.
  const auto ends = [](int x, int) { return gray(x < 50 || x >= 150 ? 0 : 255); };
  const std::string wide = makePng({.w = 200, .h = 100}, ends);
  CHECK(make(wide, 40, 40, Fit::Fill, 1, b) == Result::Ok);
  CHECK(mean(b, 0, 0, 40, 40) > 245);
  CHECK(make(wide, 40, 40, Fit::Contain, 1, b) == Result::Ok);
  CHECK(mean(b, 0, 0, 40, 9) == 255);    // the band above
  CHECK(mean(b, 0, 31, 40, 40) == 255);  // and below
  CHECK(mean(b, 0, 12, 8, 28) < 20);     // the black left end
  // A tall picture, Fill: its middle; a frame `t` thick shows at the sides
  // only.
  const std::string tall = makeJpeg({.w = 64, .h = 256}, framed(64, 256, 8));
  CHECK(make(tall, 32, 32, Fit::Fill, 1, b) == Result::Ok);
  CHECK(mean(b, 0, 0, 3, 32) < 40);
  CHECK(mean(b, 8, 0, 24, 32) > 215);
}

void test_failures() {
  Bitmap b;
  const std::string png = makePng({.w = 40, .h = 40}, halves(40));
  // Cut short.
  CHECK(make(png.substr(0, 60), 20, 20, Fit::Fill, 1, b) == Result::Damaged);
  CHECK(b.empty());
  // A broken header CRC.
  std::string bad = png;
  bad[29] = static_cast<char>(bad[29] ^ 0xFF);
  CHECK(make(bad, 20, 20, Fit::Fill, 1, b) == Result::Damaged);
  // Wider than the line buffer.
  CHECK(make(makePng({.w = 8000, .h = 2}, halves(8000)), 20, 20, Fit::Fill, 1, b) == Result::TooLarge);
  // A JPEG with nothing after its first bytes.
  const std::string jpeg = makeJpeg({.w = 64, .h = 64}, halves(64));
  CHECK(make(jpeg.substr(0, 20), 20, 20, Fit::Fill, 1, b) != Result::Ok);
  // A JPEG cut in its data still comes to a picture or a reason, never a crash.
  const Result cut = make(jpeg.substr(0, jpeg.size() / 2), 20, 20, Fit::Fill, 1, b);
  CHECK(cut == Result::Ok || cut == Result::Damaged);
  // Bad boxes.
  CHECK(make(png, 0, 20, Fit::Fill, 1, b) == Result::Unsupported);
  CHECK(make(png, 20, 20, Fit::Fill, 3, b) == Result::Unsupported);
}

// Told to stop (a cover's worker cancelled): the decoding ends at its next
// row, with Stopped and nothing made; not told, the same file is made.
void test_stop() {
  const std::string jpeg = makeJpeg({.w = 256, .h = 256}, halves(256));
  const std::string png = makePng({.w = 256, .h = 256}, halves(256));
  const std::string gif = makeGif({.w = 256, .h = 256}, halves(256));
  for (const std::string* f : {&jpeg, &png, &gif}) {
    // Asked once a row; no after `rows` of them.
    struct Rows {
      int asked = 0, rows = 0;
      static bool ask(void* self) {
        Rows& r = *static_cast<Rows*>(self);
        return ++r.asked <= r.rows;
      }
    };
    for (const int rows : {0, 3}) {
      Rows r{0, rows};
      const KeepGoing going{Rows::ask, &r};
      Bitmap b;
      CHECK(render(bytes(*f), f->size(), 64, 64, Fit::Fill, 1, b, nullptr, &going) == Result::Stopped);
      CHECK(b.empty() && r.asked >= rows + 1);
    }
    Rows all{0, 1 << 30};
    const KeepGoing going{Rows::ask, &all};
    Bitmap b;
    CHECK(render(bytes(*f), f->size(), 64, 64, Fit::Fill, 1, b, nullptr, &going) == Result::Ok);
    CHECK(showsHalves(b) && all.asked > 0);
  }
}

void test_bmp() {
  for (int bits : {1, 2}) {
    Bitmap b;
    CHECK(make(makeJpeg({.w = 80, .h = 120}, rampDown(120)), 37, 55, Fit::Fill, bits, b) == Result::Ok);
    size_t len = 0;
    Bytes f = writeBmp(b, len);
    CHECK(f && len > 54);
    CHECK(f[0] == 'B' && f[1] == 'M');
    Bitmap back;
    CHECK(readBmp(f.get(), len, 37, 55, back));
    CHECK(back.w == 37 && back.h == 55 && back.bits == bits);
    bool same = true;
    for (int y = 0; y < b.h; ++y)
      for (int x = 0; x < b.w; ++x) same = same && back.level(x, y) == b.level(x, y);
    CHECK(same);
    CHECK(readBmp(f.get(), len, 0, 0, back));
    // Another size than the one asked for, or cut short: refused.
    CHECK(!readBmp(f.get(), len, 38, 55, back));
    CHECK(back.empty());
    CHECK(!readBmp(f.get(), len - 1, 37, 55, back));
    CHECK(!readBmp(f.get(), 20, 0, 0, back));
  }
}

void test_draw() {
  std::vector<uint8_t> px(static_cast<size_t>(ui::kScreenW) * ui::kScreenH, 200);
  ui::Surface s(px.data(), ui::RenderMode::Mono);
  Bitmap b;
  CHECK(make(makePng({.w = 40, .h = 40}, halves(40)), 20, 20, Fit::Fill, 1, b) == Result::Ok);
  picture::draw(s, b, 10, 30);
  CHECK(s.at(10, 30) == 0 && s.at(29, 49) == 255);
  CHECK(s.at(9, 30) == 200 && s.at(30, 30) == 200 && s.at(10, 50) == 200);
  // Turned: each tone its opposite, so a screen turned over afterwards
  // shows the picture as it is.
  picture::draw(s, b, 10, 30, true);
  CHECK(s.at(10, 30) == 255 && s.at(29, 49) == 0);
  // Inside the clip only.
  s.setClip({0, 0, 15, 800});
  picture::draw(s, b, 10, 100);
  CHECK(s.at(14, 100) == 0 && s.at(15, 100) == 200);
  s.clearClip();
  // Partly off the screen.
  picture::draw(s, b, 470, 790);
  CHECK(s.at(479, 799) == 0);
}

// How many pixels of `s`'s whole screen are not white.
int notWhite(const ui::Surface& s) {
  int n = 0;
  for (int y = 0; y < ui::kScreenH; ++y)
    for (int x = 0; x < ui::kScreenW; ++x) n += s.at(x, y) != 255;
  return n;
}

// The bulk memory the stored pictures inflate into: refused for the
// picture's block alone, so nothing else in the test is starved.
void* noPictureBlock(size_t n) { return n == static_cast<size_t>(kPictureBytes) ? nullptr : std::malloc(n); }

// Each stored picture inflates whole and draws black and white; one whose
// data is damaged, or whose 48,000 bytes cannot be had, draws nothing,
// leaves the screen white and says why, so a sleep can show something
// else (App::drawSleepPicture(), WxOS's shell).
void test_sleep_pictures_stored() {
  std::vector<uint8_t> px(static_cast<size_t>(ui::kScreenW) * ui::kScreenH, 200);
  ui::Surface s(px.data(), ui::RenderMode::Mono);
  int stored = 0;
  for (const SleepPicture* p : builtInSleepPictures()) {
    std::fill(px.begin(), px.end(), 200);
    const char* why = "unset";
    CHECK(p->draw(s, &why));
    CHECK(std::string(why) == "unset");
    int black = 0, other = 0;
    for (uint8_t v : px) {
      black += v == 0;
      other += v != 0 && v != 255;
    }
    CHECK(other == 0 && black > 0 && black < static_cast<int>(px.size()));
    const std::string key = p->key();
    if (key == "great-wave" || key == "sudden-shower" || key == "peacock-skirt") ++stored;
  }
  CHECK(stored == 3);

  // Damaged: a block type deflate does not have (BTYPE 3).
  const uint8_t damaged[] = {0x07, 0x00, 0x00, 0x00};
  std::fill(px.begin(), px.end(), 200);
  const char* why = nullptr;
  CHECK(!drawPackedPicture(s, damaged, sizeof(damaged), &why));
  CHECK(why && std::string(why) == "damaged" && notWhite(s) == 0);
  // Short: one stored block of 10 bytes, the last, where 48,000 were due.
  const uint8_t shortStream[] = {0x01, 0x0a, 0x00, 0xf5, 0xff, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  std::fill(px.begin(), px.end(), 200);
  CHECK(!drawPackedPicture(s, shortStream, sizeof(shortStream), &why));
  CHECK(std::string(why) == "short" && notWhite(s) == 0);
  // No memory for the picture's 48,000 bytes.
  store::setBulkMemory(noPictureBlock, nullptr);
  const SleepPicture* wave = findSleepPicture("great-wave");
  std::fill(px.begin(), px.end(), 200);
  CHECK(wave && !wave->draw(s, &why));
  CHECK(std::string(why) == "no_memory" && notWhite(s) == 0);
  // A pattern needs no memory and never fails.
  CHECK(findSleepPicture("arcs")->draw(s) && notWhite(s) > 0);
  store::setBulkMemory(nullptr, nullptr);
  CHECK(wave->draw(s));
}

}  // namespace

int main() {
  test_format();
  test_jpeg_baseline();
  test_jpeg_progressive();
  test_png();
  test_gif();
  test_measure();
  test_fit();
  test_failures();
  test_stop();
  test_bmp();
  test_draw();
  test_sleep_pictures_stored();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
