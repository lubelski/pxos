// Making pictures in the host tests, from patterns drawn here: a JPEG
// writer (baseline or progressive, gray or colour, 4:4:4 or 4:2:0) and a PNG
// writer (stored deflate). Every picture in the tests is made by these, so
// no picture file is checked in. Header only.
//
// The JPEG writer's Huffman tables are its own, not the standard's: every
// DC size has a 4-bit code and every AC symbol an 8-bit one. They are
// valid tables, which is all a decoder asks of them.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace picture_builder {

struct Rgb {
  uint8_t r, g, b;
};
// The colour of pixel (x, y) of a w x h picture.
using Pattern = std::function<Rgb(int x, int y)>;

inline Rgb gray(uint8_t v) { return {v, v, v}; }

// Patterns used across the tests.
// Black on the left half, white on the right.
inline Pattern halves(int w) {
  return [w](int x, int) { return gray(x < w / 2 ? 0 : 255); };
}
// Dark to light, top to bottom.
inline Pattern rampDown(int h) {
  return [h](int, int y) { return gray(static_cast<uint8_t>(y * 255 / std::max(1, h - 1))); };
}
// A dark frame `t` px wide around a light middle.
inline Pattern framed(int w, int h, int t) {
  return [=](int x, int y) { return gray(x < t || y < t || x >= w - t || y >= h - t ? 20 : 235); };
}

// --- JPEG ---

class JpegBits {
 public:
  void put(uint32_t code, int len) {
    for (int i = len - 1; i >= 0; --i) {
      cur_ = static_cast<uint8_t>(cur_ << 1 | ((code >> i) & 1));
      if (++used_ == 8) byte();
    }
  }
  void flush() {
    while (used_) put(1, 1);
  }
  std::vector<uint8_t> out;

 private:
  void byte() {
    out.push_back(cur_);
    if (cur_ == 0xFF) out.push_back(0);
    cur_ = 0;
    used_ = 0;
  }
  uint8_t cur_ = 0;
  int used_ = 0;
};

struct JpegSpec {
  int w = 64, h = 64;
  bool colour = false;
  bool subsample = false;    // 4:2:0 for colour
  bool progressive = false;  // a DC scan, then an AC scan for each component
  bool splitDc = false;      // progressive: each component's DC in its own scan
  int quality = 90;
};

namespace detail {

inline const int* zigzag() {
  static const int z[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48,
                            41, 34, 27, 20, 13, 6,  7,  14, 21, 28, 35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23,
                            30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
  return z;
}

inline void quantTable(int quality, bool chroma, int out[64]) {
  static const int luma[64] = {16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,
                               14, 13, 16, 24, 40,  57,  69,  56,  14, 17, 22, 29, 51,  87,  80,  62,
                               18, 22, 37, 56, 68,  109, 103, 77,  24, 35, 55, 64, 81,  104, 113, 92,
                               49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
  static const int chr[64] = {17, 18, 24, 47, 99, 99, 99, 99, 18, 21, 26, 66, 99, 99, 99, 99, 24, 26, 56, 99, 99, 99,
                              99, 99, 47, 66, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99,
                              99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99};
  const int s = quality < 50 ? 5000 / quality : 200 - quality * 2;
  for (int i = 0; i < 64; ++i) out[i] = std::clamp(((chroma ? chr : luma)[i] * s + 50) / 100, 1, 255);
}

// An 8x8 block's quantized coefficients, in natural order.
inline void fdct(const float in[64], const int q[64], int out[64]) {
  for (int v = 0; v < 8; ++v)
    for (int u = 0; u < 8; ++u) {
      double s = 0;
      for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x)
          s += in[y * 8 + x] * std::cos((2 * x + 1) * u * M_PI / 16) * std::cos((2 * y + 1) * v * M_PI / 16);
      const double cu = u ? 1 : M_SQRT1_2, cv = v ? 1 : M_SQRT1_2;
      out[v * 8 + u] = static_cast<int>(std::lround(s * cu * cv / 4 / q[v * 8 + u]));
    }
}

inline int sizeOf(int v) {
  int a = v < 0 ? -v : v, n = 0;
  while (a) {
    ++n;
    a >>= 1;
  }
  return n;
}
inline uint32_t magnitude(int v, int n) { return v < 0 ? static_cast<uint32_t>(v + (1 << n) - 1) : static_cast<uint32_t>(v); }

// The AC symbols in the order the table lists them: EOB, ZRL, then each
// (run, size) with size 1 to 10.
inline std::vector<uint8_t> acSymbols() {
  std::vector<uint8_t> s = {0x00, 0xF0};
  for (int run = 0; run < 16; ++run)
    for (int size = 1; size <= 10; ++size) s.push_back(static_cast<uint8_t>(run << 4 | size));
  return s;
}
inline int acCode(uint8_t sym) {
  static const std::vector<uint8_t> s = acSymbols();
  return static_cast<int>(std::find(s.begin(), s.end(), sym) - s.begin());
}

inline void dc(JpegBits& b, int diff) {
  const int n = sizeOf(diff);
  b.put(static_cast<uint32_t>(n), 4);
  if (n) b.put(magnitude(diff, n), n);
}
inline void ac(JpegBits& b, const int coef[64]) {
  const int* z = zigzag();
  int run = 0;
  for (int k = 1; k < 64; ++k) {
    const int v = coef[z[k]];
    if (!v) {
      ++run;
      continue;
    }
    while (run >= 16) {
      b.put(static_cast<uint32_t>(acCode(0xF0)), 8);
      run -= 16;
    }
    const int c = std::clamp(v, -1023, 1023);
    const int n = sizeOf(c);
    b.put(static_cast<uint32_t>(acCode(static_cast<uint8_t>(run << 4 | n))), 8);
    b.put(magnitude(c, n), n);
    run = 0;
  }
  if (run) b.put(static_cast<uint32_t>(acCode(0x00)), 8);
}

inline void marker(std::vector<uint8_t>& o, uint8_t m, const std::vector<uint8_t>& body) {
  o.push_back(0xFF);
  o.push_back(m);
  const size_t len = body.size() + 2;
  o.push_back(static_cast<uint8_t>(len >> 8));
  o.push_back(static_cast<uint8_t>(len));
  o.insert(o.end(), body.begin(), body.end());
}

}  // namespace detail

inline std::string makeJpeg(const JpegSpec& spec, const Pattern& pattern) {
  using namespace detail;
  const int nc = spec.colour ? 3 : 1;
  const int hmax = spec.colour && spec.subsample ? 2 : 1;
  const int mcu = 8 * hmax;
  const int mx = (spec.w + mcu - 1) / mcu, my = (spec.h + mcu - 1) / mcu;
  // Each component's samples at its own resolution, edges repeated.
  std::vector<std::vector<float>> planes(nc);
  std::vector<int> pw(nc), ph(nc);
  for (int c = 0; c < nc; ++c) {
    const int f = (c == 0) ? 1 : hmax;
    pw[c] = mx * mcu / f;
    ph[c] = my * mcu / f;
    planes[c].assign(static_cast<size_t>(pw[c]) * ph[c], 0);
    for (int y = 0; y < ph[c]; ++y)
      for (int x = 0; x < pw[c]; ++x) {
        float sum = 0;
        for (int j = 0; j < f; ++j)
          for (int i = 0; i < f; ++i) {
            const Rgb p = pattern(std::min(x * f + i, spec.w - 1), std::min(y * f + j, spec.h - 1));
            const float yv = 0.299f * p.r + 0.587f * p.g + 0.114f * p.b;
            const float v = c == 0 ? yv : c == 1 ? 128 + (p.b - yv) * 0.5643f : 128 + (p.r - yv) * 0.7133f;
            sum += v;
          }
        planes[c][static_cast<size_t>(y) * pw[c] + x] = sum / (f * f) - 128;
      }
  }
  int q[2][64];
  quantTable(spec.quality, false, q[0]);
  quantTable(spec.quality, true, q[1]);
  // Every block's coefficients, by component, in raster order of its plane.
  std::vector<std::vector<std::vector<int>>> blocks(nc);
  for (int c = 0; c < nc; ++c) {
    const int bw = pw[c] / 8, bh = ph[c] / 8;
    blocks[c].resize(static_cast<size_t>(bw) * bh, std::vector<int>(64));
    for (int by = 0; by < bh; ++by)
      for (int bx = 0; bx < bw; ++bx) {
        float in[64];
        for (int y = 0; y < 8; ++y)
          for (int x = 0; x < 8; ++x) in[y * 8 + x] = planes[c][static_cast<size_t>(by * 8 + y) * pw[c] + bx * 8 + x];
        fdct(in, q[c ? 1 : 0], blocks[c][static_cast<size_t>(by) * bw + bx].data());
      }
  }
  auto block = [&](int c, int bx, int by) -> const int* {
    return blocks[c][static_cast<size_t>(by) * (pw[c] / 8) + bx].data();
  };

  std::vector<uint8_t> o = {0xFF, 0xD8};
  const int* z = zigzag();
  for (int t = 0; t < (nc > 1 ? 2 : 1); ++t) {
    std::vector<uint8_t> body = {static_cast<uint8_t>(t)};
    for (int k = 0; k < 64; ++k) body.push_back(static_cast<uint8_t>(q[t][z[k]]));
    marker(o, 0xDB, body);
  }
  {
    std::vector<uint8_t> body = {8, static_cast<uint8_t>(spec.h >> 8), static_cast<uint8_t>(spec.h),
                                 static_cast<uint8_t>(spec.w >> 8), static_cast<uint8_t>(spec.w), static_cast<uint8_t>(nc)};
    for (int c = 0; c < nc; ++c) {
      body.push_back(static_cast<uint8_t>(c + 1));
      const int f = c == 0 ? hmax : 1;
      body.push_back(static_cast<uint8_t>(f << 4 | f));
      body.push_back(static_cast<uint8_t>(c ? 1 : 0));
    }
    marker(o, spec.progressive ? 0xC2 : 0xC0, body);
  }
  {
    // DC tables 0 and 1, AC tables 0 and 1: the same codes for both.
    std::vector<uint8_t> body;
    for (int t = 0; t < 2; ++t) {
      body.push_back(static_cast<uint8_t>(t));
      for (int l = 1; l <= 16; ++l) body.push_back(l == 4 ? 12 : 0);
      for (int s = 0; s < 12; ++s) body.push_back(static_cast<uint8_t>(s));
    }
    const std::vector<uint8_t> syms = acSymbols();
    for (int t = 0; t < 2; ++t) {
      body.push_back(static_cast<uint8_t>(0x10 | t));
      for (int l = 1; l <= 16; ++l) body.push_back(l == 8 ? static_cast<uint8_t>(syms.size()) : 0);
      body.insert(body.end(), syms.begin(), syms.end());
    }
    marker(o, 0xC4, body);
  }
  auto sos = [&](const std::vector<int>& comps, int ss, int se) {
    std::vector<uint8_t> body = {static_cast<uint8_t>(comps.size())};
    for (int c : comps) {
      body.push_back(static_cast<uint8_t>(c + 1));
      body.push_back(static_cast<uint8_t>(c ? 0x11 : 0x00));
    }
    body.push_back(static_cast<uint8_t>(ss));
    body.push_back(static_cast<uint8_t>(se));
    body.push_back(0);
    marker(o, 0xDA, body);
  };
  auto finish = [&](JpegBits& b) {
    b.flush();
    o.insert(o.end(), b.out.begin(), b.out.end());
  };
  // An interleaved scan of `comps`, MCU by MCU.
  auto interleaved = [&](const std::vector<int>& comps, bool withAc) {
    JpegBits b;
    std::vector<int> pred(nc, 0);
    for (int y = 0; y < my; ++y)
      for (int x = 0; x < mx; ++x)
        for (int c : comps) {
          const int f = c == 0 ? hmax : 1;
          for (int j = 0; j < f; ++j)
            for (int i = 0; i < f; ++i) {
              const int* k = block(c, x * f + i, y * f + j);
              dc(b, k[0] - pred[c]);
              pred[c] = k[0];
              if (withAc) ac(b, k);
            }
        }
    finish(b);
  };
  if (!spec.progressive) {
    std::vector<int> all;
    for (int c = 0; c < nc; ++c) all.push_back(c);
    sos(all, 0, 63);
    interleaved(all, true);
  } else {
    if (spec.splitDc || nc == 1) {
      for (int c = 0; c < nc; ++c) {
        sos({c}, 0, 0);
        // One component alone: its blocks in raster order of its plane.
        JpegBits b;
        int pred = 0;
        for (int by = 0; by < ph[c] / 8; ++by)
          for (int bx = 0; bx < pw[c] / 8; ++bx) {
            dc(b, block(c, bx, by)[0] - pred);
            pred = block(c, bx, by)[0];
          }
        finish(b);
      }
    } else {
      std::vector<int> all;
      for (int c = 0; c < nc; ++c) all.push_back(c);
      sos(all, 0, 0);
      interleaved(all, false);
    }
    // The AC scans: every block ends at once (EOB0, an end-of-band run of 1).
    for (int c = 0; c < nc; ++c) {
      sos({c}, 1, 63);
      JpegBits b;
      for (int n = 0; n < (pw[c] / 8) * (ph[c] / 8); ++n) b.put(static_cast<uint32_t>(acCode(0x00)), 8);
      finish(b);
    }
  }
  o.push_back(0xFF);
  o.push_back(0xD9);
  return std::string(o.begin(), o.end());
}

// --- PNG ---

inline uint32_t crc32(const uint8_t* p, size_t n, uint32_t c = 0) {
  c = ~c;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1)));
  }
  return ~c;
}

struct PngSpec {
  int w = 64, h = 64;
  // 0 gray, 2 RGB, 3 palette (of the pattern's grays, 1 byte an index), 4
  // gray and alpha, 6 RGB and alpha. Alpha comes from `alpha`.
  int type = 0;
  std::function<uint8_t(int x, int y)> alpha;
};

inline std::string makePng(const PngSpec& spec, const Pattern& pattern) {
  std::vector<uint8_t> raw;
  for (int y = 0; y < spec.h; ++y) {
    raw.push_back(0);  // no filter
    for (int x = 0; x < spec.w; ++x) {
      const Rgb p = pattern(x, y);
      const uint8_t a = spec.alpha ? spec.alpha(x, y) : 255;
      const uint8_t g = static_cast<uint8_t>((p.r * 77 + p.g * 150 + p.b * 29 + 128) >> 8);
      switch (spec.type) {
        case 0:
        case 3:
          raw.push_back(g);
          break;
        case 2:
          raw.insert(raw.end(), {p.r, p.g, p.b});
          break;
        case 4:
          raw.insert(raw.end(), {g, a});
          break;
        default:
          raw.insert(raw.end(), {p.r, p.g, p.b, a});
          break;
      }
    }
  }
  // zlib: stored blocks of at most 65,535 bytes, then the Adler-32.
  std::vector<uint8_t> z = {0x78, 0x01};
  for (size_t at = 0; at < raw.size() || at == 0;) {
    const size_t n = std::min<size_t>(65535, raw.size() - at);
    const bool last = at + n >= raw.size();
    z.push_back(last ? 1 : 0);
    z.insert(z.end(), {static_cast<uint8_t>(n), static_cast<uint8_t>(n >> 8), static_cast<uint8_t>(~n),
                       static_cast<uint8_t>(~n >> 8)});
    z.insert(z.end(), raw.begin() + static_cast<long>(at), raw.begin() + static_cast<long>(at + n));
    at += n;
    if (last) break;
  }
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  const uint32_t adler = b << 16 | a;
  z.insert(z.end(), {static_cast<uint8_t>(adler >> 24), static_cast<uint8_t>(adler >> 16), static_cast<uint8_t>(adler >> 8),
                     static_cast<uint8_t>(adler)});

  std::vector<uint8_t> o = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  auto chunk = [&](const char* type, const std::vector<uint8_t>& body) {
    const uint32_t n = static_cast<uint32_t>(body.size());
    o.insert(o.end(), {static_cast<uint8_t>(n >> 24), static_cast<uint8_t>(n >> 16), static_cast<uint8_t>(n >> 8),
                       static_cast<uint8_t>(n)});
    std::vector<uint8_t> tb(type, type + 4);
    tb.insert(tb.end(), body.begin(), body.end());
    const uint32_t c = crc32(tb.data(), tb.size());
    o.insert(o.end(), tb.begin(), tb.end());
    o.insert(o.end(), {static_cast<uint8_t>(c >> 24), static_cast<uint8_t>(c >> 16), static_cast<uint8_t>(c >> 8),
                       static_cast<uint8_t>(c)});
  };
  const uint32_t w = static_cast<uint32_t>(spec.w), h = static_cast<uint32_t>(spec.h);
  chunk("IHDR", {static_cast<uint8_t>(w >> 24), static_cast<uint8_t>(w >> 16), static_cast<uint8_t>(w >> 8),
                 static_cast<uint8_t>(w), static_cast<uint8_t>(h >> 24), static_cast<uint8_t>(h >> 16),
                 static_cast<uint8_t>(h >> 8), static_cast<uint8_t>(h), 8, static_cast<uint8_t>(spec.type), 0, 0, 0});
  if (spec.type == 3) {
    std::vector<uint8_t> pal;
    for (int i = 0; i < 256; ++i) pal.insert(pal.end(), {static_cast<uint8_t>(i), static_cast<uint8_t>(i), static_cast<uint8_t>(i)});
    chunk("PLTE", pal);
  }
  chunk("IDAT", z);
  chunk("IEND", {});
  return std::string(o.begin(), o.end());
}

// --- GIF ---------------------------------------------------------------------

struct GifSpec {
  int w = 64, h = 64;
  bool interlaced = false;
  int transparent = -1;  // a palette index (a gray) drawn as transparent
  // The frame's place on a larger screen; 0 x 0 is the frame's own size.
  int left = 0, top = 0, screenW = 0, screenH = 0;
  bool localPalette = false;  // the palette the frame's own, not the screen's
};

// A GIF89a of one frame, its palette the 256 grays, each pixel the gray of
// `pattern` there. Its LZW codes are all 9 bits wide, with a clear code
// before the table would need 10: valid, if not small.
inline std::string makeGif(const GifSpec& spec, const Pattern& pattern) {
  std::vector<uint8_t> o = {'G', 'I', 'F', '8', '9', 'a'};
  auto u16 = [&](int v) {
    o.push_back(static_cast<uint8_t>(v));
    o.push_back(static_cast<uint8_t>(v >> 8));
  };
  const int sw = spec.screenW ? spec.screenW : spec.w, sh = spec.screenH ? spec.screenH : spec.h;
  u16(sw);
  u16(sh);
  o.push_back(spec.localPalette ? 0x00 : 0xF7);  // a global table of 256, or none
  o.push_back(0);
  o.push_back(0);
  auto palette = [&] {
    for (int i = 0; i < 256; ++i) o.insert(o.end(), {static_cast<uint8_t>(i), static_cast<uint8_t>(i), static_cast<uint8_t>(i)});
  };
  if (!spec.localPalette) palette();
  if (spec.transparent >= 0)
    o.insert(o.end(), {0x21, 0xF9, 4, 1, 0, 0, static_cast<uint8_t>(spec.transparent), 0});
  o.push_back(0x2C);
  u16(spec.left);
  u16(spec.top);
  u16(spec.w);
  u16(spec.h);
  o.push_back(static_cast<uint8_t>((spec.interlaced ? 0x40 : 0) | (spec.localPalette ? 0x87 : 0)));
  if (spec.localPalette) palette();
  o.push_back(8);  // the minimum code size
  // The rows in the file's order.
  std::vector<int> rows;
  if (spec.interlaced) {
    for (int y = 0; y < spec.h; y += 8) rows.push_back(y);
    for (int y = 4; y < spec.h; y += 8) rows.push_back(y);
    for (int y = 2; y < spec.h; y += 4) rows.push_back(y);
    for (int y = 1; y < spec.h; y += 2) rows.push_back(y);
  } else {
    for (int y = 0; y < spec.h; ++y) rows.push_back(y);
  }
  std::vector<uint8_t> data;
  uint32_t bits = 0;
  int count = 0;
  auto code = [&](int c) {
    bits |= static_cast<uint32_t>(c) << count;
    count += 9;
    while (count >= 8) {
      data.push_back(static_cast<uint8_t>(bits));
      bits >>= 8;
      count -= 8;
    }
  };
  int run = 0;
  code(256);
  for (const int y : rows)
    for (int x = 0; x < spec.w; ++x) {
      if (run == 250) {
        code(256);
        run = 0;
      }
      const Rgb p = pattern(x, y);
      code((p.r * 299 + p.g * 587 + p.b * 114) / 1000);
      ++run;
    }
  code(257);
  if (count > 0) data.push_back(static_cast<uint8_t>(bits));
  for (size_t at = 0; at < data.size(); at += 255) {
    const size_t n = std::min<size_t>(255, data.size() - at);
    o.push_back(static_cast<uint8_t>(n));
    o.insert(o.end(), data.begin() + static_cast<long>(at), data.begin() + static_cast<long>(at + n));
  }
  o.push_back(0);
  o.push_back(0x3B);
  return std::string(o.begin(), o.end());
}

}  // namespace picture_builder
