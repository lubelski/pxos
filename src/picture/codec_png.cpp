// PNG through the vendored PNGdec (codecs.h). This file is the one place
// PNGdec's own code is compiled: its source is included whole, after the
// settings. Its copy of zlib's inflate compiles on its own.
#include <new>

#include "../store/memory.h"
#include "codecs.h"

// Room for two lines of the widest picture read: 4,096 pixels of RGB, or
// 3,072 of RGBA ((pitch + 1) * 2 + 32 bytes, PNGdec's own check).
#define PNG_MAX_BUFFERED_PIXELS 24640
// The board profile names an ESP32-S3 dev board, which turns on an S3
// assembly path for RGB565 output that is not vendored and not used.
#undef ARDUINO_ESP32S3_DEV
#include "../../third_party/pngdec/src/PNGdec.cpp"

namespace picture::codec {

namespace {

// PNGdec's state, about 70 KB, in bulk memory and given back on leaving.
class Decoder {
 public:
  Decoder() : mem_(store::bulkAlloc(sizeof(PNG))) {
    if (mem_) png_ = new (mem_) PNG();
  }
  ~Decoder() {
    if (!png_) return;
    png_->close();
    png_->~PNG();
    store::bulkFree(mem_);
  }
  Decoder(const Decoder&) = delete;
  Decoder& operator=(const Decoder&) = delete;
  PNG* operator->() const { return png_; }
  explicit operator bool() const { return png_ != nullptr; }

 private:
  void* mem_;
  PNG* png_ = nullptr;
};

struct Call {
  GrayRow row;
  void* user;
  uint8_t* gray;  // a row's gray pixels
  bool stopped = false;
};

inline uint8_t luma(int r, int g, int b) { return static_cast<uint8_t>((r * 77 + g * 150 + b * 29 + 128) >> 8); }
// `v` with alpha `a` over white.
inline uint8_t overWhite(int v, int a) { return static_cast<uint8_t>((v * a + 255 * (255 - a) + 127) / 255); }

// Sample `x` of a row of 1, 2, 4 or 8 bits a sample, scaled to 0..255 for
// gray, or as it is for a palette index.
inline int sample(const uint8_t* s, int x, int bits) {
  switch (bits) {
    case 1:
      return (s[x >> 3] >> (7 - (x & 7))) & 1;
    case 2:
      return (s[x >> 2] >> (6 - 2 * (x & 3))) & 3;
    case 4:
      return (s[x >> 1] >> (4 - 4 * (x & 1))) & 15;
    default:
      return s[x];
  }
}

void toGray(const PNGDRAW* d, uint8_t* out) {
  const uint8_t* s = d->pPixels;
  const int w = d->iWidth;
  switch (d->iPixelType) {
    case PNG_PIXEL_GRAYSCALE: {
      const int most = (1 << d->iBpp) - 1;
      for (int x = 0; x < w; ++x) out[x] = static_cast<uint8_t>(sample(s, x, d->iBpp) * 255 / most);
      break;
    }
    case PNG_PIXEL_TRUECOLOR:
      for (int x = 0; x < w; ++x, s += 3) out[x] = luma(s[0], s[1], s[2]);
      break;
    case PNG_PIXEL_INDEXED: {
      const uint8_t* pal = d->pPalette;
      for (int x = 0; x < w; ++x) {
        const int i = sample(s, x, d->iBpp);
        const uint8_t v = luma(pal[i * 3], pal[i * 3 + 1], pal[i * 3 + 2]);
        out[x] = d->iHasAlpha ? overWhite(v, pal[768 + i]) : v;
      }
      break;
    }
    case PNG_PIXEL_GRAY_ALPHA:
      for (int x = 0; x < w; ++x, s += 2) out[x] = overWhite(s[0], s[1]);
      break;
    case PNG_PIXEL_TRUECOLOR_ALPHA:
      for (int x = 0; x < w; ++x, s += 4) out[x] = overWhite(luma(s[0], s[1], s[2]), s[3]);
      break;
    default:
      for (int x = 0; x < w; ++x) out[x] = 255;
      break;
  }
}

int drawGray(PNGDRAW* d) {
  Call* c = static_cast<Call*>(d->pUser);
  toGray(d, c->gray);
  if (!c->row(c->user, d->y, c->gray, d->iWidth)) {
    c->stopped = true;
    return 0;
  }
  return 1;
}

int noDraw(PNGDRAW*) { return 0; }

Result openError(int error) {
  switch (error) {
    case PNG_TOO_BIG:
      return Result::TooLarge;
    case PNG_UNSUPPORTED_FEATURE:
      return Result::Unsupported;
    case PNG_MEM_ERROR:
      return Result::NoMemory;
    default:
      return Result::Damaged;
  }
}

}  // namespace

Result pngHeader(const uint8_t* data, size_t len, Header& out) {
  if (len > 0x7fffffff) return Result::TooLarge;
  Decoder p;
  if (!p) return Result::NoMemory;
  if (const int e = p->openRAM(const_cast<uint8_t*>(data), static_cast<int>(len), noDraw); e != PNG_SUCCESS)
    return openError(e);
  out.width = p->getWidth();
  out.height = p->getHeight();
  out.progressive = false;
  if (out.width <= 0 || out.height <= 0) return Result::Damaged;
  return out.width > kMaxSide || out.height > kMaxSide ? Result::TooLarge : Result::Ok;
}

Result pngGray(const uint8_t* data, size_t len, GrayRow row, void* user) {
  if (len > 0x7fffffff) return Result::TooLarge;
  Decoder p;
  if (!p) return Result::NoMemory;
  if (const int e = p->openRAM(const_cast<uint8_t*>(data), static_cast<int>(len), drawGray); e != PNG_SUCCESS)
    return openError(e);
  const int w = p->getWidth(), h = p->getHeight();
  if (w > kMaxSide || h > kMaxSide) return Result::TooLarge;
  uint8_t* gray = static_cast<uint8_t*>(store::bulkAlloc(static_cast<size_t>(w)));
  if (!gray) return Result::NoMemory;
  Call call{row, user, gray};
  const int e = p->decode(&call, 0);
  store::bulkFree(gray);
  if (e == PNG_SUCCESS) return Result::Ok;
  if (call.stopped) return Result::Stopped;
  return openError(e);
}

}  // namespace picture::codec
