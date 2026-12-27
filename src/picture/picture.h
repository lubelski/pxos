// Pictures from books (docs/reader.md, "Covers"): a JPEG or PNG file in
// memory made into a small picture of 2 or 4 levels, cut to a box, ready to
// draw. Shared by the PxOS and WxOS builds, the host tests and the
// simulator. Pure C++; the decoding itself is the vendored decoders'
// (codecs.h), and the drawing is draw.h's.
//
// The way through: the file is decoded to gray a row at a time, at the
// smallest size that is still no smaller than the box (a JPEG at 1/2, 1/4
// or 1/8 straight from the decoder); each row goes into a running average
// that makes the box's rows, after a cut to the box's shape; each of those
// is dithered (Atkinson's error diffusion, as the first Macintosh's
// pictures were) as it comes. Nothing the size of the whole picture at its
// own size is ever held, only one row of the box's sums and a few rows of
// dither error, so a 4,000-pixel-tall PNG costs what a small one does.
//
// The result is made at the size it is drawn at, never scaled again: a
// dithered picture scaled aliases.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

#include "codecs.h"

namespace picture {

enum class Format : uint8_t { Unknown, Jpeg, Png, Gif };
// By the file's first bytes, not its name.
Format formatOf(const uint8_t* data, size_t len);
const char* formatName(Format f);  // "unknown", "jpeg", "png", "gif"

// A block of bulk memory (PSRAM on the device), given back when dropped.
struct BulkFree {
  void operator()(uint8_t* p) const;
};
using Bytes = std::unique_ptr<uint8_t[], BulkFree>;
// `n` bytes of bulk memory, or null when there are none to be had.
Bytes bulkBytes(size_t n);

// A picture of 1 or 2 bits a pixel, rows top to bottom, the leftmost pixel
// in the high bits of a row's first byte, each row starting on a byte.
// Level 0 is black and the top level (1, or 3) white.
struct Bitmap {
  int w = 0, h = 0;
  uint8_t bits = 1;
  Bytes data;

  int stride() const { return (w * bits + 7) / 8; }
  size_t bytes() const { return static_cast<size_t>(stride()) * static_cast<size_t>(h); }
  bool empty() const { return !data || w <= 0 || h <= 0; }
  uint8_t level(int x, int y) const;
  void setLevel(int x, int y, uint8_t level);
  // The tone a level stands for: 0 or 255, or 0, 85, 170 or 255.
  uint8_t tone(int x, int y) const;
  // A blank (all white) picture; false when there is no memory for it.
  bool make(int width, int height, int depth);
};

// How a picture meets a box of another shape.
enum class Fit : uint8_t {
  Fill,     // fills the box, the overflow cut off evenly at both ends (a cover on the shelf)
  Contain,  // all of it, centered, the rest of the box white
};

// What render() found, for the log.
struct Info {
  Format format = Format::Unknown;
  int width = 0, height = 0;  // the file's own size
  int shrink = 1;             // what the decoder made it smaller by (JPEG)
  bool progressive = false;
};

// Makes `data` into a `w` x `h` picture of `bits` (1 or 2) bits a pixel.
// Its decoder's state, a row of sums and the dither's rows are bulk memory,
// given back before it returns. On anything but Ok, `out` is left empty.
// `keepGoing`, when given, is asked before each row (a JPEG's row of
// blocks) is used: once it says no, the decoding ends with Stopped. A
// cover's worker (ui/reader_covers.h, CoverWork) says no once it is told
// to stop, and between rows lets other tasks run.
struct KeepGoing {
  bool (*ask)(void* user) = nullptr;
  void* user = nullptr;
  bool operator()() const { return !ask || ask(user); }
};
Result render(const uint8_t* data, size_t len, int w, int h, Fit fit, int bits, Bitmap& out, Info* info = nullptr,
              const KeepGoing* keepGoing = nullptr);

// A picture's own size from the first bytes of its file, without decoding
// it, as a book's pages are laid out before its pictures are made
// (docs/reader.md#pictures-in-the-text): JPEG's frame header, after any
// segments before it (a camera's EXIF, a thumbnail); PNG's header; GIF's
// screen. Ok with the size and `format`; Short when the bytes end before
// the size is found (give it more of the file); Unsupported for any other
// format (SVG, WebP, BMP); Damaged when what is there does not hold
// together; TooLarge past kMaxSide either way. Its frame is a few dozen
// bytes and it takes no other memory.
Result measure(const uint8_t* data, size_t len, int& w, int& h, Format& format);

// The picture as a BMP file (1 bit with a black and white palette, or a
// 2-bit picture as 4 bits with a four-gray palette, which is what a
// computer opens), and back. readBmp() takes only what writeBmp() makes,
// and only at the size expected (0 for any): anything else, a file cut
// short among them, is false.
Bytes writeBmp(const Bitmap& b, size_t& len);
bool readBmp(const uint8_t* data, size_t len, int wantW, int wantH, Bitmap& out);

}  // namespace picture
