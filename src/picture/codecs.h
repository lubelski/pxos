// The picture decoders behind one small interface (docs/reader.md,
// "Covers"): JPEG by JPEGDEC and PNG by PNGdec, both vendored
// (third_party/jpegdec/, third_party/pngdec/, Apache-2.0), and GIF's first
// frame by this project's own codec_gif.cpp. Each gives 8-bit
// gray, top to bottom, to a callback; everything after that (the crop, the
// scale, the dither) is src/picture/picture.h's, in this project's own code.
//
// Each decoder is one translation unit that includes the vendored source
// whole (codec_jpeg.cpp, codec_png.cpp), so its settings are in one place
// and every build compiles the same thing. The host tests and the simulator
// build those two without the sanitizers, as the other vendored code
// (scripts/build_picture_codecs_host.sh).
//
// Memory: the decoder's state is taken from bulk memory (store/memory.h),
// PSRAM on the device, and given back before the call returns: JPEGDEC
// about 20 KB, PNGdec about 70 KB (its 32 KB inflate window and a line
// buffer for 4,096 pixels of RGB). Neither keeps anything large on the
// stack. The file itself is in memory, whole.
#pragma once

#include <cstddef>
#include <cstdint>

namespace picture {

// What became of a picture.
enum class Result : uint8_t {
  Ok,
  Unsupported,  // not a format read here, or a part of one that is not (16-bit or interlaced PNG)
  Damaged,      // the decoder found the file broken
  TooLarge,     // larger than kMaxSide, or a PNG wider than its line buffer
  NoMemory,     // the decoder's state could not be had
  Stopped,      // the callback said to stop
  Short,        // measure(): the bytes given end before the size; give it more of the file
};
const char* resultName(Result r);  // "ok", "unsupported", "damaged", "too_large", "no_memory", "stopped"

// The longest side a picture may have, either way.
constexpr int kMaxSide = 8192;

namespace codec {

struct Header {
  int width = 0, height = 0;
  bool progressive = false;  // JPEG: only its first scan is read, at 1/8
};

// JPEG. jpegHeader() reads the size, or says why it cannot.
Result jpegHeader(const uint8_t* data, size_t len, Header& out);
// A block of gray pixels at (x, y) of the picture at its decoded size, `w`
// x `h` of them, `stride` bytes from one row to the next. False stops the
// decode.
using GrayBlock = bool (*)(void* user, int x, int y, int w, int h, const uint8_t* px, int stride);
// Decodes at 1/`shrink` of its size (1, 2, 4 or 8; a progressive file at 1/8
// whatever is asked): ceil(width / shrink) x ceil(height / shrink) pixels,
// in blocks a row of MCUs at a time, left to right, top to bottom.
Result jpegGray(const uint8_t* data, size_t len, int shrink, GrayBlock block, void* user);

// PNG. pngHeader() reads the size, or says why it cannot.
Result pngHeader(const uint8_t* data, size_t len, Header& out);
// Row `y` of gray pixels, `w` of them, top to bottom. Transparent pixels
// are laid on white. False stops the decode.
using GrayRow = bool (*)(void* user, int y, const uint8_t* px, int w);
Result pngGray(const uint8_t* data, size_t len, GrayRow row, void* user);

// GIF, its first frame (codec_gif.cpp, this project's own): gifHeader()
// reads the size of its screen (the frame's own when the screen says 0 x
// 0); gifGray() gives its rows as pngGray() does, white outside the frame
// and where it is transparent. Its palette indices are held whole while it
// works, so a frame of more than 4,194,304 pixels is TooLarge.
Result gifHeader(const uint8_t* data, size_t len, Header& out);
Result gifGray(const uint8_t* data, size_t len, GrayRow row, void* user);

}  // namespace codec
}  // namespace picture
