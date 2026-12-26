// Host tests for src/picture/: pictures made here (picture_builder.h) as
// JPEG (baseline and progressive, gray and colour) and PNG (each kind of
// pixel), made into small pictures of 1 and 2 bits, cut and fitted to a
// box; the BMP form they are kept in on the card; and drawing one, turned
// for dark mode.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/picture/draw.h"
#include "../../src/picture/picture.h"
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
  // GIF is known but not read yet.
  Bitmap b;
  CHECK(make(gif, 10, 10, Fit::Fill, 1, b) == Result::Unsupported);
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

}  // namespace

int main() {
  test_format();
  test_jpeg_baseline();
  test_jpeg_progressive();
  test_png();
  test_fit();
  test_failures();
  test_bmp();
  test_draw();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
