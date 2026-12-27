#include "picture.h"

#include <algorithm>
#include <cstring>

#include "../store/memory.h"

namespace picture {

const char* resultName(Result r) {
  switch (r) {
    case Result::Ok:
      return "ok";
    case Result::Unsupported:
      return "unsupported";
    case Result::Damaged:
      return "damaged";
    case Result::TooLarge:
      return "too_large";
    case Result::NoMemory:
      return "no_memory";
    case Result::Stopped:
      return "stopped";
    case Result::Short:
      return "short";
  }
  return "?";
}

Format formatOf(const uint8_t* d, size_t n) {
  if (n >= 3 && d[0] == 0xFF && d[1] == 0xD8 && d[2] == 0xFF) return Format::Jpeg;
  static const uint8_t kPng[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  if (n >= 8 && std::memcmp(d, kPng, 8) == 0) return Format::Png;
  if (n >= 6 && std::memcmp(d, "GIF8", 4) == 0 && (d[4] == '7' || d[4] == '9') && d[5] == 'a') return Format::Gif;
  return Format::Unknown;
}

const char* formatName(Format f) {
  switch (f) {
    case Format::Jpeg:
      return "jpeg";
    case Format::Png:
      return "png";
    case Format::Gif:
      return "gif";
    case Format::Unknown:
      break;
  }
  return "unknown";
}

void BulkFree::operator()(uint8_t* p) const {
  if (p) store::bulkFree(p);
}

Bytes bulkBytes(size_t n) { return Bytes(static_cast<uint8_t*>(store::bulkAlloc(n))); }

// --- Bitmap ---

uint8_t Bitmap::level(int x, int y) const {
  const uint8_t* row = data.get() + static_cast<size_t>(y) * stride();
  if (bits == 1) return (row[x >> 3] >> (7 - (x & 7))) & 1;
  return (row[x >> 2] >> (6 - 2 * (x & 3))) & 3;
}

void Bitmap::setLevel(int x, int y, uint8_t v) {
  uint8_t* row = data.get() + static_cast<size_t>(y) * stride();
  if (bits == 1) {
    const uint8_t m = static_cast<uint8_t>(0x80 >> (x & 7));
    row[x >> 3] = static_cast<uint8_t>(v ? row[x >> 3] | m : row[x >> 3] & ~m);
  } else {
    const int sh = 6 - 2 * (x & 3);
    row[x >> 2] = static_cast<uint8_t>((row[x >> 2] & ~(3 << sh)) | ((v & 3) << sh));
  }
}

uint8_t Bitmap::tone(int x, int y) const {
  const uint8_t v = level(x, y);
  return bits == 1 ? (v ? 255 : 0) : static_cast<uint8_t>(v * 85);
}

bool Bitmap::make(int width, int height, int depth) {
  data.reset();
  w = h = 0;
  if (width <= 0 || height <= 0 || width > kMaxSide || height > kMaxSide || (depth != 1 && depth != 2)) return false;
  w = width;
  h = height;
  bits = static_cast<uint8_t>(depth);
  data = bulkBytes(bytes());
  if (!data) {
    w = h = 0;
    return false;
  }
  std::memset(data.get(), 0xFF, bytes());
  return true;
}

namespace {

// --- The running average: rows of the picture in, rows of the box out ---
//
// The picture's crop (cx, cy, cw, ch) goes to tw x th. A box pixel is the
// mean of the source pixels whose top-left corners fall in its share of the
// crop, at least one: an area average going down in size, the nearest pixel
// going up.
class Scaler {
 public:
  using Out = void (*)(void* user, int y, const uint8_t* px);

  bool begin(int cx, int cy, int cw, int ch, int tw, int th, Out out, void* user) {
    cx_ = cx, cy_ = cy, cw_ = cw, ch_ = ch, tw_ = tw, th_ = th, out_ = out, user_ = user;
    ty_ = 0;
    rows_ = 0;
    xs_ = Bytes(static_cast<uint8_t*>(store::bulkAlloc(sizeof(int) * (tw + 1))));
    sums_ = Bytes(static_cast<uint8_t*>(store::bulkAlloc(sizeof(uint32_t) * tw)));
    row_ = bulkBytes(static_cast<size_t>(tw));
    if (!xs_ || !sums_ || !row_) return false;
    int* xs = this->xs();
    for (int i = 0; i <= tw; ++i) xs[i] = cx + static_cast<int>(static_cast<int64_t>(i) * cw / tw);
    std::memset(sums_.get(), 0, sizeof(uint32_t) * tw);
    return true;
  }

  // Row `y` of the picture, `w` pixels.
  void row(int y, const uint8_t* px, int w) {
    while (ty_ < th_) {
      const int y0 = cy_ + static_cast<int>(static_cast<int64_t>(ty_) * ch_ / th_);
      const int y1 = std::max(y0 + 1, cy_ + static_cast<int>(static_cast<int64_t>(ty_ + 1) * ch_ / th_));
      if (y < y0) return;
      add(px, w);
      if (y < y1 - 1) return;
      emit();
    }
  }

  bool done() const { return ty_ >= th_; }

  // Makes the rows still owed from what came, for a picture cut short at
  // the bottom by a decoder that stopped early (a JPEG's last MCU row).
  void finish() {
    while (ty_ < th_) {
      if (rows_ == 0) {
        // Nothing came for this row: repeat the last one made.
        if (ty_ > 0) out_(user_, ty_, row_.get());
        else {
          std::memset(row_.get(), 255, static_cast<size_t>(tw_));
          out_(user_, ty_, row_.get());
        }
        ++ty_;
        continue;
      }
      emit();
    }
  }

 private:
  int* xs() { return reinterpret_cast<int*>(xs_.get()); }
  uint32_t* sums() { return reinterpret_cast<uint32_t*>(sums_.get()); }

  void add(const uint8_t* px, int w) {
    const int* xs = this->xs();
    uint32_t* sums = this->sums();
    for (int i = 0; i < tw_; ++i) {
      int a = xs[i], b = std::max(xs[i + 1], a + 1);
      a = std::min(a, w - 1);
      b = std::min(b, w);
      uint32_t s = 0;
      for (int x = a; x < b; ++x) s += px[x];
      // Kept as a sum of means of each source row's share, so a row's
      // weight is the same at every box column.
      sums[i] += static_cast<uint32_t>((s * 16 + (b - a) / 2) / std::max(1, b - a));
    }
    ++rows_;
  }

  void emit() {
    uint32_t* sums = this->sums();
    uint8_t* row = row_.get();
    for (int i = 0; i < tw_; ++i) {
      row[i] = static_cast<uint8_t>(std::min<uint32_t>(255, (sums[i] + rows_ * 8) / (rows_ * 16)));
      sums[i] = 0;
    }
    out_(user_, ty_, row);
    rows_ = 0;
    ++ty_;
  }

  int cx_ = 0, cy_ = 0, cw_ = 0, ch_ = 0, tw_ = 0, th_ = 0;
  int ty_ = 0;
  uint32_t rows_ = 0;
  Out out_ = nullptr;
  void* user_ = nullptr;
  Bytes xs_, sums_, row_;
};

// --- Atkinson's dither, a row at a time ---
//
// Each pixel goes to the nearest level and passes 6/8 of the difference on:
// 1/8 to each of the next two pixels, the three below and the one two rows
// down. Rows of error are kept for this row and the two after it.
class Dither {
 public:
  bool begin(Bitmap* out, int ox, int oy, int w, int bits) {
    out_ = out, ox_ = ox, oy_ = oy, w_ = w, bits_ = bits;
    err_ = Bytes(static_cast<uint8_t*>(store::bulkAlloc(sizeof(int16_t) * 3 * (w + 4))));
    if (!err_) return false;
    std::memset(err_.get(), 0, sizeof(int16_t) * 3 * (w + 4));
    return true;
  }

  void row(int y, const uint8_t* px) {
    int16_t* base = reinterpret_cast<int16_t*>(err_.get());
    const int span = w_ + 4;
    int16_t* e0 = base + (y % 3) * span + 2;
    int16_t* e1 = base + ((y + 1) % 3) * span + 2;
    int16_t* e2 = base + ((y + 2) % 3) * span + 2;
    const int top = bits_ == 1 ? 1 : 3;
    for (int x = 0; x < w_; ++x) {
      const int v = std::clamp(px[x] + e0[x], 0, 255);
      const int level = (v * top + 127) / 255;
      const int err = (v - level * 255 / top) / 8;
      out_->setLevel(ox_ + x, oy_ + y, static_cast<uint8_t>(level));
      e0[x + 1] = static_cast<int16_t>(e0[x + 1] + err);
      e0[x + 2] = static_cast<int16_t>(e0[x + 2] + err);
      e1[x - 1] = static_cast<int16_t>(e1[x - 1] + err);
      e1[x] = static_cast<int16_t>(e1[x] + err);
      e1[x + 1] = static_cast<int16_t>(e1[x + 1] + err);
      e2[x] = static_cast<int16_t>(e2[x] + err);
    }
    std::fill(e0 - 2, e0 - 2 + span, int16_t{0});
  }

 private:
  Bitmap* out_ = nullptr;
  int ox_ = 0, oy_ = 0, w_ = 0, bits_ = 1;
  Bytes err_;
};

struct Pipe {
  Scaler scaler;
  Dither dither;
  int width = 0;  // of the picture at its decoded size
  // JPEG: one MCU row of the picture, put together from its blocks.
  Bytes strip;
  int stripH = 0;
  const KeepGoing* keepGoing = nullptr;  // render()'s
  bool halted = false;                  // it said no
  bool stopAsked() {
    if (!halted && keepGoing && !(*keepGoing)()) halted = true;
    return halted;
  }
  // Whether the decoder goes on: not once the box is made, or told to stop.
  bool more() { return !scaler.done() && !stopAsked(); }
};

void toDither(void* user, int y, const uint8_t* px) { static_cast<Pipe*>(user)->dither.row(y, px); }

bool pngRow(void* user, int y, const uint8_t* px, int w) {
  Pipe* p = static_cast<Pipe*>(user);
  if (p->stopAsked()) return false;
  p->scaler.row(y, px, w);
  return p->more();
}

bool jpegBlock(void* user, int x, int y, int w, int h, const uint8_t* px, int stride) {
  Pipe* p = static_cast<Pipe*>(user);
  if (p->stopAsked()) return false;
  if (x < 0 || y < 0 || w <= 0 || h <= 0 || x >= p->width) return true;
  w = std::min(w, p->width - x);
  h = std::min(h, p->stripH);
  for (int j = 0; j < h; ++j)
    std::memcpy(p->strip.get() + static_cast<size_t>(j) * p->width + x, px + static_cast<size_t>(j) * stride,
                static_cast<size_t>(w));
  if (x + w < p->width) return true;  // more of this row of blocks to come
  for (int j = 0; j < h; ++j) p->scaler.row(y + j, p->strip.get() + static_cast<size_t>(j) * p->width, p->width);
  return p->more();
}

int pickShrink(int w, int h, int tw, int th, Fit fit) {
  // The largest of 8, 4, 2 that leaves the picture no smaller than the box
  // needs: both sides for Fill, which cuts one; the longer for Contain.
  // (Contain scales by the smaller of tw/w and th/h, so only the side that
  // sets it must stay at least the box's.)
  const bool widthSets = static_cast<int64_t>(w) * th >= static_cast<int64_t>(h) * tw;
  for (int s = 8; s > 1; s /= 2) {
    const bool wideEnough = (w + s - 1) / s >= tw, tallEnough = (h + s - 1) / s >= th;
    if (fit == Fit::Fill ? wideEnough && tallEnough : widthSets ? wideEnough : tallEnough) return s;
  }
  return 1;
}

}  // namespace

Result render(const uint8_t* data, size_t len, int tw, int th, Fit fit, int bits, Bitmap& out, Info* info,
              const KeepGoing* keepGoing) {
  out = Bitmap{};
  if (tw <= 0 || th <= 0 || tw > kMaxSide || th > kMaxSide || (bits != 1 && bits != 2)) return Result::Unsupported;
  const Format format = formatOf(data, len);
  if (info) *info = Info{format};
  codec::Header head;
  Result r;
  switch (format) {
    case Format::Jpeg:
      r = codec::jpegHeader(data, len, head);
      break;
    case Format::Png:
      r = codec::pngHeader(data, len, head);
      break;
    case Format::Gif:
      r = codec::gifHeader(data, len, head);
      break;
    default:
      return Result::Unsupported;
  }
  if (r != Result::Ok) return r;
  int shrink = 1;
  if (format == Format::Jpeg) shrink = head.progressive ? 8 : pickShrink(head.width, head.height, tw, th, fit);
  const int dw = (head.width + shrink - 1) / shrink, dh = (head.height + shrink - 1) / shrink;
  if (info) {
    info->width = head.width;
    info->height = head.height;
    info->shrink = shrink;
    info->progressive = head.progressive;
  }

  // The part of the picture used and where it lands in the box.
  int cx = 0, cy = 0, cw = dw, ch = dh, ox = 0, oy = 0, fw = tw, fh = th;
  const bool wider = static_cast<int64_t>(dw) * th > static_cast<int64_t>(dh) * tw;
  if (fit == Fit::Fill) {
    if (wider) {
      cw = std::max(1, static_cast<int>(static_cast<int64_t>(dh) * tw / th));
      cx = (dw - cw) / 2;
    } else {
      ch = std::max(1, static_cast<int>(static_cast<int64_t>(dw) * th / tw));
      cy = (dh - ch) / 2;
    }
  } else if (wider) {
    fh = std::max(1, static_cast<int>(static_cast<int64_t>(dh) * tw / dw));
    oy = (th - fh) / 2;
  } else {
    fw = std::max(1, static_cast<int>(static_cast<int64_t>(dw) * th / dh));
    ox = (tw - fw) / 2;
  }

  Bitmap made;
  if (!made.make(tw, th, bits)) return Result::NoMemory;
  Pipe pipe;
  pipe.width = dw;
  pipe.keepGoing = keepGoing;
  if (!pipe.scaler.begin(cx, cy, cw, ch, fw, fh, toDither, &pipe) || !pipe.dither.begin(&made, ox, oy, fw, bits))
    return Result::NoMemory;

  if (format == Format::Jpeg) {
    pipe.stripH = 16;
    pipe.strip = bulkBytes(static_cast<size_t>(dw) * pipe.stripH);
    if (!pipe.strip) return Result::NoMemory;
    r = codec::jpegGray(data, len, shrink, jpegBlock, &pipe);
  } else if (format == Format::Png) {
    r = codec::pngGray(data, len, pngRow, &pipe);
  } else {
    r = codec::gifGray(data, len, pngRow, &pipe);
  }
  // The decoder is told to stop once the box is made: that is a success.
  if (r == Result::Stopped && pipe.scaler.done()) r = Result::Ok;
  // Told to stop before the box was made, whatever the decoder answered.
  if (pipe.halted && !pipe.scaler.done()) r = Result::Stopped;
  if (r != Result::Ok) return r;
  pipe.scaler.finish();
  out = std::move(made);
  return Result::Ok;
}

// --- The size alone ---

namespace {

int be16(const uint8_t* p) { return p[0] << 8 | p[1]; }

// JPEG's markers to its first frame header (SOF0 to SOF15, but DHT, JPG
// and DAC, which share their numbers).
Result jpegSize(const uint8_t* d, size_t n, int& w, int& h) {
  size_t at = 2;
  for (;;) {
    if (at >= n) return Result::Short;
    if (d[at] != 0xFF) return Result::Damaged;
    while (at < n && d[at] == 0xFF) ++at;  // fill bytes
    if (at >= n) return Result::Short;
    const uint8_t m = d[at++];
    if (m == 0xD8 || m == 0x01 || (m >= 0xD0 && m <= 0xD7)) continue;  // no length
    if (m == 0xD9 || m == 0xDA) return Result::Damaged;  // the end, or a scan, before any frame
    if (at + 2 > n) return Result::Short;
    const int len = be16(d + at);
    if (len < 2) return Result::Damaged;
    if (m >= 0xC0 && m <= 0xCF && m != 0xC4 && m != 0xC8 && m != 0xCC) {
      if (at + 7 > n) return Result::Short;
      h = be16(d + at + 3);
      w = be16(d + at + 5);
      return w > 0 && h > 0 ? Result::Ok : Result::Damaged;
    }
    at += static_cast<size_t>(len);
  }
}

}  // namespace

Result measure(const uint8_t* d, size_t n, int& w, int& h, Format& format) {
  w = h = 0;
  format = formatOf(d, n);
  Result r = Result::Unsupported;
  switch (format) {
    case Format::Jpeg:
      r = jpegSize(d, n, w, h);
      break;
    case Format::Png:
      if (n < 24) return Result::Short;
      if (std::memcmp(d + 12, "IHDR", 4) != 0) return Result::Damaged;
      w = static_cast<int>(static_cast<uint32_t>(be16(d + 16)) << 16 | be16(d + 18));
      h = static_cast<int>(static_cast<uint32_t>(be16(d + 20)) << 16 | be16(d + 22));
      r = w > 0 && h > 0 ? Result::Ok : Result::Damaged;
      break;
    case Format::Gif: {
      // The screen, or the first frame's own size when the screen is 0 x 0,
      // which is further in: a walk that runs out is short of bytes.
      if (n < 10) return Result::Short;
      w = d[6] | d[7] << 8;
      h = d[8] | d[9] << 8;
      if (w > 0 && h > 0) {
        r = Result::Ok;
        break;
      }
      codec::Header head;
      r = codec::gifHeader(d, n, head);
      if (r == Result::Damaged) return Result::Short;
      w = head.width;
      h = head.height;
      break;
    }
    case Format::Unknown:
      // Fewer bytes than any format's signature: not yet known.
      return n < 8 ? Result::Short : Result::Unsupported;
  }
  if (r == Result::Ok && (w > kMaxSide || h > kMaxSide)) return Result::TooLarge;
  return r;
}

// --- BMP ---

namespace {

void put16(uint8_t* p, uint32_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}
void put32(uint8_t* p, uint32_t v) {
  put16(p, v);
  put16(p + 2, v >> 16);
}
uint32_t get16(const uint8_t* p) { return p[0] | static_cast<uint32_t>(p[1]) << 8; }
uint32_t get32(const uint8_t* p) { return get16(p) | get16(p + 2) << 16; }

constexpr uint32_t kHeader = 14 + 40;

// The file's bits a pixel for a picture's depth, and its colours.
int fileBits(int bits) { return bits == 1 ? 1 : 4; }
int colours(int bits) { return bits == 1 ? 2 : 4; }
uint32_t fileStride(int w, int bits) { return ((static_cast<uint32_t>(w) * fileBits(bits) + 31) / 32) * 4; }

}  // namespace

Bytes writeBmp(const Bitmap& b, size_t& len) {
  len = 0;
  if (b.empty()) return nullptr;
  const uint32_t stride = fileStride(b.w, b.bits);
  const uint32_t palette = 4u * colours(b.bits);
  const uint32_t offset = kHeader + palette;
  const uint32_t size = offset + stride * static_cast<uint32_t>(b.h);
  Bytes f = bulkBytes(size);
  if (!f) return nullptr;
  uint8_t* p = f.get();
  std::memset(p, 0, size);
  p[0] = 'B';
  p[1] = 'M';
  put32(p + 2, size);
  put32(p + 10, offset);
  put32(p + 14, 40);
  put32(p + 18, static_cast<uint32_t>(b.w));
  put32(p + 22, static_cast<uint32_t>(b.h));  // bottom-up, as BMP rows usually are
  put16(p + 26, 1);
  put16(p + 28, static_cast<uint32_t>(fileBits(b.bits)));
  put32(p + 34, stride * static_cast<uint32_t>(b.h));
  put32(p + 38, 2835);  // 72 dpi
  put32(p + 42, 2835);
  put32(p + 46, static_cast<uint32_t>(colours(b.bits)));
  for (int i = 0; i < colours(b.bits); ++i) {
    const uint8_t t = static_cast<uint8_t>(b.bits == 1 ? i * 255 : i * 85);
    uint8_t* c = p + kHeader + 4 * i;
    c[0] = c[1] = c[2] = t;
  }
  for (int y = 0; y < b.h; ++y) {
    uint8_t* row = p + offset + stride * static_cast<uint32_t>(b.h - 1 - y);
    if (b.bits == 1) {
      std::memcpy(row, b.data.get() + static_cast<size_t>(y) * b.stride(), static_cast<size_t>(b.stride()));
    } else {
      for (int x = 0; x < b.w; ++x) row[x >> 1] = static_cast<uint8_t>(row[x >> 1] | b.level(x, y) << ((x & 1) ? 0 : 4));
    }
  }
  len = size;
  return f;
}

bool readBmp(const uint8_t* p, size_t len, int wantW, int wantH, Bitmap& out) {
  out = Bitmap{};
  if (len < kHeader || p[0] != 'B' || p[1] != 'M' || get32(p + 14) != 40) return false;
  const int w = static_cast<int>(get32(p + 18)), h = static_cast<int>(get32(p + 22));
  const uint32_t fbits = get16(p + 28);
  const int bits = fbits == 1 ? 1 : fbits == 4 ? 2 : 0;
  if (!bits || get16(p + 26) != 1 || get32(p + 30) != 0 || w <= 0 || h <= 0 || w > kMaxSide || h > kMaxSide)
    return false;
  if ((wantW && w != wantW) || (wantH && h != wantH)) return false;
  const uint32_t offset = get32(p + 10), stride = fileStride(w, bits);
  if (get32(p + 46) != static_cast<uint32_t>(colours(bits)) || offset < kHeader + 4u * colours(bits)) return false;
  if (offset > len || (len - offset) / stride < static_cast<uint32_t>(h)) return false;
  for (int i = 0; i < colours(bits); ++i) {
    const uint8_t t = static_cast<uint8_t>(bits == 1 ? i * 255 : i * 85);
    const uint8_t* c = p + kHeader + 4 * i;
    if (c[0] != t || c[1] != t || c[2] != t) return false;
  }
  Bitmap b;
  if (!b.make(w, h, bits)) return false;
  for (int y = 0; y < h; ++y) {
    const uint8_t* row = p + offset + stride * static_cast<uint32_t>(h - 1 - y);
    if (bits == 1) {
      std::memcpy(b.data.get() + static_cast<size_t>(y) * b.stride(), row, static_cast<size_t>(b.stride()));
    } else {
      for (int x = 0; x < w; ++x) {
        const uint8_t v = (row[x >> 1] >> ((x & 1) ? 0 : 4)) & 15;
        if (v > 3) return false;
        b.setLevel(x, y, v);
      }
    }
  }
  out = std::move(b);
  return true;
}

}  // namespace picture
