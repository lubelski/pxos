// JPEG through the vendored JPEGDEC (codecs.h). This file is the one place
// JPEGDEC is compiled: its source is included whole, after the settings.
#include <new>

#include "../store/memory.h"
#include "codecs.h"

// The Reader asks for 8-bit gray, which JPEGDEC's SIMD code does not speed
// up; without it every build runs the same C.
// (JPEGDEC.h turns NEON on for any 64-bit ARM whatever NO_SIMD says, so it
// is turned off again between the header and the code.)
#define NO_SIMD 1
#include "../../third_party/jpegdec/src/JPEGDEC.h"
#undef HAS_NEON
#include "../../third_party/jpegdec/src/JPEGDEC.cpp"

namespace picture::codec {

namespace {

// JPEGDEC's state, about 20 KB, in bulk memory and given back on leaving.
class Decoder {
 public:
  Decoder() : mem_(store::bulkAlloc(sizeof(JPEGDEC))) {
    if (mem_) jpeg_ = new (mem_) JPEGDEC();
  }
  ~Decoder() {
    if (!jpeg_) return;
    jpeg_->close();
    jpeg_->~JPEGDEC();
    store::bulkFree(mem_);
  }
  Decoder(const Decoder&) = delete;
  Decoder& operator=(const Decoder&) = delete;
  JPEGDEC* operator->() const { return jpeg_; }
  explicit operator bool() const { return jpeg_ != nullptr; }

 private:
  void* mem_;
  JPEGDEC* jpeg_ = nullptr;
};

struct Call {
  GrayBlock block;
  void* user;
  bool stopped = false;
};

int drawGray(JPEGDRAW* d) {
  Call* c = static_cast<Call*>(d->pUser);
  if (!c->block(c->user, d->x, d->y, d->iWidthUsed, d->iHeight, reinterpret_cast<const uint8_t*>(d->pPixels),
                d->iWidth)) {
    c->stopped = true;
    return 0;
  }
  return 1;
}

int noDraw(JPEGDRAW*) { return 0; }

}  // namespace

Result jpegHeader(const uint8_t* data, size_t len, Header& out) {
  if (len > 0x7fffffff) return Result::TooLarge;
  Decoder j;
  if (!j) return Result::NoMemory;
  if (!j->openRAM(const_cast<uint8_t*>(data), static_cast<int>(len), noDraw))
    return j->getLastError() == JPEG_UNSUPPORTED_FEATURE ? Result::Unsupported : Result::Damaged;
  out.width = j->getWidth();
  out.height = j->getHeight();
  out.progressive = j->getJPEGType() == JPEG_MODE_PROGRESSIVE;
  if (out.width <= 0 || out.height <= 0) return Result::Damaged;
  return out.width > kMaxSide || out.height > kMaxSide ? Result::TooLarge : Result::Ok;
}

Result jpegGray(const uint8_t* data, size_t len, int shrink, GrayBlock block, void* user) {
  if (len > 0x7fffffff) return Result::TooLarge;
  Decoder j;
  if (!j) return Result::NoMemory;
  if (!j->openRAM(const_cast<uint8_t*>(data), static_cast<int>(len), drawGray)) return Result::Damaged;
  if (j->getWidth() > kMaxSide || j->getHeight() > kMaxSide) return Result::TooLarge;
  Call call{block, user};
  j->setUserPointer(&call);
  j->setPixelType(EIGHT_BIT_GRAYSCALE);
  const int options = shrink >= 8 ? JPEG_SCALE_EIGHTH : shrink >= 4 ? JPEG_SCALE_QUARTER : shrink >= 2 ? JPEG_SCALE_HALF : 0;
  if (j->decode(0, 0, options) == 1) return Result::Ok;
  if (call.stopped) return Result::Stopped;
  return j->getLastError() == JPEG_UNSUPPORTED_FEATURE ? Result::Unsupported : Result::Damaged;
}

}  // namespace picture::codec
