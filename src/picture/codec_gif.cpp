// GIF (codecs.h): the first frame of a GIF 87a or 89a file, as gray rows.
// Original code for this project, from the GIF89a specification (W3C,
// 1990): the screen descriptor, the colour tables, the extensions skipped
// but for the first frame's transparent index, and the variable-length LZW
// of its image data, interlaced or not. An animated GIF shows its first
// frame, as CrossPoint Reader's does.
//
// The frame's palette indices are decoded whole into bulk memory (one byte
// a pixel, at most kMaxGifPixels of them), so an interlaced frame's rows,
// which come out of order, can be given top to bottom; then each row of the
// picture goes to the callback, white outside the frame and where it is
// transparent. The LZW tables, about 16 KB, are bulk memory too: nothing
// large is on the stack.
#include <cstring>

#include "../store/memory.h"
#include "codecs.h"

namespace picture::codec {

namespace {

// The most pixels a GIF's first frame may have: its indices are held whole.
constexpr int64_t kMaxGifPixels = 4 * 1024 * 1024;

int u16(const uint8_t* p) { return p[0] | p[1] << 8; }

// Bulk memory given back on leaving.
struct Block {
  void* p = nullptr;
  explicit Block(size_t n) : p(store::bulkAlloc(n)) {}
  ~Block() {
    if (p) store::bulkFree(p);
  }
  Block(const Block&) = delete;
  Block& operator=(const Block&) = delete;
};

// What the walk to the first frame found.
struct Frame {
  int screenW = 0, screenH = 0;
  int x = 0, y = 0, w = 0, h = 0;
  bool interlaced = false;
  const uint8_t* palette = nullptr;  // 3 bytes an entry
  int colors = 0;
  int transparent = -1;
  size_t data = 0;  // the LZW minimum code size's byte
};

// Walks the file to the first image descriptor.
Result findFrame(const uint8_t* d, size_t len, Frame& f) {
  if (len < 6 || std::memcmp(d, "GIF8", 4) != 0 || (d[4] != '7' && d[4] != '9') || d[5] != 'a')
    return Result::Unsupported;
  if (len < 13) return Result::Damaged;
  f.screenW = u16(d + 6);
  f.screenH = u16(d + 8);
  size_t at = 13;
  if (d[10] & 0x80) {
    f.colors = 2 << (d[10] & 7);
    f.palette = d + at;
    at += static_cast<size_t>(f.colors) * 3;
  }
  while (at < len) {
    const uint8_t kind = d[at++];
    if (kind == 0x3B) return Result::Damaged;  // the trailer, and no frame
    if (kind == 0x21) {
      if (at >= len) return Result::Damaged;
      const uint8_t label = d[at++];
      // The graphic control extension: the transparent index, if it has one.
      if (label == 0xF9 && at + 5 <= len && d[at] == 4) f.transparent = (d[at + 1] & 1) ? d[at + 4] : -1;
      while (at < len && d[at] != 0) at += static_cast<size_t>(d[at]) + 1;
      ++at;
      continue;
    }
    if (kind != 0x2C || at + 9 > len) return Result::Damaged;
    f.x = u16(d + at);
    f.y = u16(d + at + 2);
    f.w = u16(d + at + 4);
    f.h = u16(d + at + 6);
    const uint8_t packed = d[at + 8];
    at += 9;
    f.interlaced = (packed & 0x40) != 0;
    if (packed & 0x80) {
      f.colors = 2 << (packed & 7);
      f.palette = d + at;
      at += static_cast<size_t>(f.colors) * 3;
    }
    if (at >= len) return Result::Damaged;
    f.data = at;
    // A screen of 0 x 0, which some writers leave, is the frame's own.
    if (f.screenW == 0 || f.screenH == 0) {
      f.screenW = f.x + f.w;
      f.screenH = f.y + f.h;
    }
    if (f.screenW <= 0 || f.screenH <= 0) return Result::Damaged;
    if (f.screenW > kMaxSide || f.screenH > kMaxSide) return Result::TooLarge;
    if (static_cast<int64_t>(f.w) * f.h > kMaxGifPixels) return Result::TooLarge;
    return f.palette ? Result::Ok : Result::Damaged;
  }
  return Result::Damaged;
}

// The LZW codes of the frame's sub-blocks, a bit at a time, low bits first.
class Bits {
 public:
  Bits(const uint8_t* d, size_t len, size_t at) : d_(d), len_(len), at_(at) {}
  // The next `n`-bit code, or -1 when the data runs out.
  int read(int n) {
    while (count_ < n) {
      if (left_ == 0) {
        if (at_ >= len_ || d_[at_] == 0) return -1;
        left_ = d_[at_++];
      }
      if (at_ >= len_) return -1;
      bits_ |= static_cast<uint32_t>(d_[at_++]) << count_;
      count_ += 8;
      --left_;
    }
    const int code = static_cast<int>(bits_ & ((1u << n) - 1));
    bits_ >>= n;
    count_ -= n;
    return code;
  }

 private:
  const uint8_t* d_;
  size_t len_, at_;
  int left_ = 0;  // bytes left in this sub-block
  uint32_t bits_ = 0;
  int count_ = 0;
};

// Decodes the frame's indices into `out` (w * h of them), in the order the
// file has its rows. Damaged when the codes do not hold together; a frame
// cut short keeps what it had, the rest index 0, as browsers show one.
Result decodeLzw(const uint8_t* d, size_t len, const Frame& f, uint8_t* out) {
  const int minSize = d[f.data];
  if (minSize < 2 || minSize > 8) return Result::Damaged;
  constexpr int kCodes = 4096;
  Block table(kCodes * 5 + 16);  // prefix (2 bytes), suffix, first byte, and the string's stack
  if (!table.p) return Result::NoMemory;
  uint16_t* prefix = static_cast<uint16_t*>(table.p);
  uint8_t* suffix = reinterpret_cast<uint8_t*>(prefix + kCodes);
  uint8_t* firstOf = suffix + kCodes;
  uint8_t* stack = firstOf + kCodes;
  const int clear = 1 << minSize, end = clear + 1;
  for (int i = 0; i < clear; ++i) {
    prefix[i] = 0xFFFF;
    suffix[i] = static_cast<uint8_t>(i);
    firstOf[i] = static_cast<uint8_t>(i);
  }
  Bits bits(d, len, f.data + 1);
  const size_t total = static_cast<size_t>(f.w) * f.h;
  size_t put = 0;
  int size = minSize + 1, next = end + 1, prev = -1;
  while (put < total) {
    const int code = bits.read(size);
    if (code < 0 || code == end) break;
    if (code == clear) {
      size = minSize + 1;
      next = end + 1;
      prev = -1;
      continue;
    }
    int c = code;
    int n = 0;
    if (prev < 0) {
      if (code >= clear) return Result::Damaged;
      stack[n++] = suffix[code];
    } else {
      if (code > next || (code == next && next >= kCodes)) return Result::Damaged;
      // The code not yet in the table: the last string and its first byte.
      if (code == next) {
        stack[n++] = firstOf[prev];
        c = prev;
      }
      while (c >= clear) {
        if (n >= kCodes + 8) return Result::Damaged;
        stack[n++] = suffix[c];
        c = prefix[c];
      }
      stack[n++] = suffix[c];
      if (next < kCodes) {
        prefix[next] = static_cast<uint16_t>(prev);
        suffix[next] = stack[n - 1];
        firstOf[next] = firstOf[prev];
        ++next;
        if (next == (1 << size) && size < 12) ++size;
      }
    }
    while (n > 0 && put < total) out[put++] = stack[--n];
    prev = code;
  }
  return put > 0 ? Result::Ok : Result::Damaged;
}

// Row `y` of the frame's indices as they were decoded, for row `y` of the
// frame top to bottom: GIF's four interlace passes, else itself.
int decodedRow(int y, int h, bool interlaced) {
  if (!interlaced) return y;
  const int p1 = (h + 7) / 8, p2 = (h + 3) / 8, p3 = (h + 1) / 4;
  if (y % 8 == 0) return y / 8;
  if (y % 8 == 4) return p1 + y / 8;
  if (y % 4 == 2) return p1 + p2 + y / 4;
  return p1 + p2 + p3 + y / 2;
}

}  // namespace

Result gifHeader(const uint8_t* data, size_t len, Header& out) {
  Frame f;
  const Result r = findFrame(data, len, f);
  if (r != Result::Ok) return r;
  out.width = f.screenW;
  out.height = f.screenH;
  out.progressive = false;
  return Result::Ok;
}

Result gifGray(const uint8_t* data, size_t len, GrayRow row, void* user) {
  Frame f;
  if (const Result r = findFrame(data, len, f); r != Result::Ok) return r;
  const size_t n = static_cast<size_t>(f.w) * f.h;
  Block indices(n > 0 ? n : 1);
  Block line(static_cast<size_t>(f.screenW));
  if (!indices.p || !line.p) return Result::NoMemory;
  uint8_t* px = static_cast<uint8_t*>(indices.p);
  std::memset(px, 0, n);
  if (n > 0)
    if (const Result r = decodeLzw(data, len, f, px); r != Result::Ok) return r;
  uint8_t gray[256];
  for (int i = 0; i < 256; ++i) {
    if (i >= f.colors || i == f.transparent) {
      gray[i] = 255;
      continue;
    }
    const uint8_t* c = f.palette + i * 3;
    gray[i] = static_cast<uint8_t>((c[0] * 299 + c[1] * 587 + c[2] * 114) / 1000);
  }
  uint8_t* out = static_cast<uint8_t*>(line.p);
  for (int y = 0; y < f.screenH; ++y) {
    std::memset(out, 255, static_cast<size_t>(f.screenW));
    const int fy = y - f.y;
    if (fy >= 0 && fy < f.h) {
      const uint8_t* src = px + static_cast<size_t>(decodedRow(fy, f.h, f.interlaced)) * f.w;
      for (int x = 0; x < f.w; ++x) {
        const int sx = f.x + x;
        if (sx >= 0 && sx < f.screenW) out[sx] = gray[src[x]];
      }
    }
    if (!row(user, y, out, f.screenW)) return Result::Stopped;
  }
  return Result::Ok;
}

}  // namespace picture::codec
