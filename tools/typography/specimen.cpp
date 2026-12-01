// Host tool for the typography experiment (branch opus/typography-experiment,
// not merged): renders the organizer's text roles in 1-bit black and white
// with several fonts and rasterizers, so they can be compared at the panel's
// pixels. Writes PNGs and a flash-cost table; touches nothing in src/.
//
// Usage: specimen FONT_DIR SKELETON OUT_DIR
//   FONT_DIR  holds the fonts scripts/typography_specimen.sh fetched
//   SKELETON  tools/typography/pixel-skeleton.txt (the original pixel font)
//   OUT_DIR   where the PNGs go (dist/typography/)
//
// Rasterizers:
//   stb       stb_truetype, unhinted, anti-aliased, cut at half coverage after
//             fontgen's 4-bit quantization (the firmware's Standard)
//   auto      FreeType's auto-hinter, 1-bit (the firmware's Hinted)
//   native    the font's own TrueType instructions, 1-bit (FreeType's v40
//             interpreter does full hinting in mono mode)
//   bold+auto the outline made heavier by FT_Outline_EmboldenXY first, then
//             the auto-hinter in 1-bit, so stems land on whole pixels
//   light     the auto-hinter's light mode (vertical snapping only), anti-
//             aliased, cut at a chosen coverage
//   bdf       a bitmap font, drawn as is
//   pixel     the original skeleton, at 2x with a 1 px or 2 px pen

#define STB_TRUETYPE_IMPLEMENTATION
#include "../../third_party/stb/stb_truetype.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_OUTLINE_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace {

// ---------------------------------------------------------------- fonts --

struct Bmp {
  int w = 0, h = 0, left = 0, top = 0;  // top: from baseline, negative is up
  int adv64 = 0;
  std::vector<uint8_t> px;  // 1 = ink
};

struct PFont {
  std::string name;
  int ascent = 0;
  std::map<int, Bmp> g;
  const Bmp* find(int cp) const {
    auto it = g.find(cp);
    return it == g.end() ? nullptr : &it->second;
  }
};

std::vector<int> repertoire() {
  std::vector<int> v;
  for (int c = 32; c < 127; ++c) v.push_back(c);
  v.push_back(0x2026);
  return v;
}

std::vector<unsigned char> readFile(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    std::fprintf(stderr, "specimen: cannot read %s\n", path.c_str());
    std::exit(1);
  }
  return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

std::map<std::string, std::vector<unsigned char>> gFiles;
const std::vector<unsigned char>& fileData(const std::string& path) {
  auto it = gFiles.find(path);
  if (it == gFiles.end()) it = gFiles.emplace(path, readFile(path)).first;
  return it->second;
}

// stb_truetype as tools/fontgen.cpp does it, then Mono's cut: 4-bit q >= 8.
// `dark` doubles the coverage first (the firmware's Dark).
PFont loadStb(const std::string& path, int px, bool dark = false) {
  const auto& ttf = fileData(path);
  stbtt_fontinfo info;
  stbtt_InitFont(&info, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0));
  const float scale = stbtt_ScaleForMappingEmToPixels(&info, static_cast<float>(px));
  int asc, desc, gap;
  stbtt_GetFontVMetrics(&info, &asc, &desc, &gap);
  PFont f;
  f.ascent = static_cast<int>(std::lround(asc * scale));
  for (int cp : repertoire()) {
    Bmp b;
    int adv, lsb, x0, y0, x1, y1;
    stbtt_GetCodepointHMetrics(&info, cp, &adv, &lsb);
    stbtt_GetCodepointBitmapBox(&info, cp, scale, scale, &x0, &y0, &x1, &y1);
    b.w = x1 - x0;
    b.h = y1 - y0;
    b.left = x0;
    b.top = y0;
    b.adv64 = static_cast<int>(std::lround(adv * scale * 64));
    if (b.w > 0 && b.h > 0) {
      std::vector<unsigned char> cov(static_cast<size_t>(b.w) * b.h);
      stbtt_MakeCodepointBitmap(&info, cov.data(), b.w, b.h, b.w, scale, scale, cp);
      b.px.resize(cov.size());
      for (size_t i = 0; i < cov.size(); ++i) {
        int c = cov[i];
        if (dark) c = std::min(255, 2 * c);
        const int q = (c * 15 + 127) / 255;
        b.px[i] = q >= 8;
      }
    } else {
      b.w = b.h = 0;
    }
    f.g[cp] = std::move(b);
  }
  return f;
}

FT_Library gFt;

enum class FtMode { Auto, Native, BoldAuto, Light };

// FreeType. `strength64` is the emboldening in 1/64 px (BoldAuto), `cut` the
// coverage 0..255 at or above which a pixel is ink (Light).
PFont loadFt(const std::string& path, int px, FtMode mode, int strength64 = 0, int cut = 128) {
  const auto& ttf = fileData(path);
  FT_Face face;
  if (FT_New_Memory_Face(gFt, ttf.data(), static_cast<FT_Long>(ttf.size()), 0, &face) ||
      FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(px))) {
    std::fprintf(stderr, "specimen: FreeType cannot open %s\n", path.c_str());
    std::exit(1);
  }
  PFont f;
  f.ascent = static_cast<int>((face->size->metrics.ascender + 32) >> 6);
  for (int cp : repertoire()) {
    Bmp b;
    FT_Int32 flags = 0;
    switch (mode) {
      case FtMode::Auto:
        flags = FT_LOAD_TARGET_MONO | FT_LOAD_FORCE_AUTOHINT;
        break;
      case FtMode::Native:
        flags = FT_LOAD_TARGET_MONO | FT_LOAD_NO_AUTOHINT;
        break;
      case FtMode::BoldAuto:
        flags = FT_LOAD_TARGET_MONO | FT_LOAD_FORCE_AUTOHINT;
        break;
      case FtMode::Light:
        flags = FT_LOAD_TARGET_LIGHT | FT_LOAD_FORCE_AUTOHINT;
        break;
    }
    const FT_UInt gi = FT_Get_Char_Index(face, static_cast<FT_ULong>(cp));
    if (!gi && cp != 32) continue;
    if (FT_Load_Glyph(face, gi, flags)) continue;
    FT_GlyphSlot slot = face->glyph;
    if (mode == FtMode::BoldAuto && slot->format == FT_GLYPH_FORMAT_OUTLINE) {
      FT_Outline_EmboldenXY(&slot->outline, strength64, 0);
      slot->advance.x += strength64;
    }
    const FT_Render_Mode rm = mode == FtMode::Light ? FT_RENDER_MODE_NORMAL : FT_RENDER_MODE_MONO;
    if (FT_Render_Glyph(slot, rm)) continue;
    const FT_Bitmap& bm = slot->bitmap;
    b.w = static_cast<int>(bm.width);
    b.h = static_cast<int>(bm.rows);
    b.left = slot->bitmap_left;
    b.top = -slot->bitmap_top;
    b.adv64 = static_cast<int>(slot->advance.x);
    b.px.resize(static_cast<size_t>(b.w) * b.h);
    for (int y = 0; y < b.h; ++y)
      for (int x = 0; x < b.w; ++x) {
        bool on;
        if (bm.pixel_mode == FT_PIXEL_MODE_MONO)
          on = bm.buffer[y * bm.pitch + x / 8] & (0x80 >> (x & 7));
        else
          on = bm.buffer[y * bm.pitch + x] >= cut;
        b.px[static_cast<size_t>(y) * b.w + x] = on;
      }
    f.g[cp] = std::move(b);
  }
  FT_Done_Face(face);
  return f;
}

// A BDF bitmap font (X11's 75 and 100 dpi sets).
PFont loadBdf(const std::string& path) {
  std::ifstream in(path);
  if (!in) {
    std::fprintf(stderr, "specimen: cannot read %s\n", path.c_str());
    std::exit(1);
  }
  PFont f;
  std::string line;
  int enc = -1, dw = 0, bw = 0, bh = 0, bx = 0, by = 0;
  while (std::getline(in, line)) {
    std::istringstream ss(line);
    std::string k;
    ss >> k;
    if (k == "FONT_ASCENT") ss >> f.ascent;
    else if (k == "ENCODING") ss >> enc;
    else if (k == "DWIDTH") ss >> dw;
    else if (k == "BBX") ss >> bw >> bh >> bx >> by;
    else if (k == "BITMAP") {
      Bmp b;
      b.w = bw;
      b.h = bh;
      b.left = bx;
      b.top = -(by + bh);
      b.adv64 = dw * 64;
      b.px.assign(static_cast<size_t>(bw) * bh, 0);
      for (int y = 0; y < bh; ++y) {
        std::getline(in, line);
        for (int x = 0; x < bw; ++x) {
          const int nib = x / 4;
          if (nib >= static_cast<int>(line.size())) break;
          const int v = std::stoi(line.substr(nib, 1), nullptr, 16);
          b.px[static_cast<size_t>(y) * bw + x] = (v >> (3 - x % 4)) & 1;
        }
      }
      if (enc >= 32 && enc < 127) f.g[enc] = std::move(b);
    }
  }
  return f;
}

// The glyph cut to its ink, as fontgen stores glyphs.
Bmp trim(Bmp b) {
  int x0 = b.w, y0 = b.h, x1 = -1, y1 = -1;
  for (int y = 0; y < b.h; ++y)
    for (int x = 0; x < b.w; ++x)
      if (b.px[static_cast<size_t>(y) * b.w + x]) {
        x0 = std::min(x0, x);
        x1 = std::max(x1, x);
        y0 = std::min(y0, y);
        y1 = std::max(y1, y);
      }
  Bmp t;
  t.adv64 = b.adv64;
  if (x1 < 0) return t;
  t.w = x1 - x0 + 1;
  t.h = y1 - y0 + 1;
  t.left = b.left + x0;
  t.top = b.top + y0;
  t.px.resize(static_cast<size_t>(t.w) * t.h);
  for (int y = 0; y < t.h; ++y)
    for (int x = 0; x < t.w; ++x) t.px[static_cast<size_t>(y) * t.w + x] = b.px[static_cast<size_t>(y + y0) * b.w + x + x0];
  return t;
}

// The original skeleton (pixel-skeleton.txt), rendered at 2x. Thin: each
// skeleton pixel is a point at (2x, 2y), and neighbouring points are joined
// by 1 px lines (a diagonal only where no orthogonal path joins them).
// Chunky: the same lines drawn with a 2x2 pen. Lone points (dots, periods)
// are 2x2 in both.
struct Skel {
  int w = 0;
  std::vector<std::string> rows;
};

std::map<int, Skel> readSkeleton(const std::string& path, int& spaceW) {
  std::ifstream in(path);
  if (!in) {
    std::fprintf(stderr, "specimen: cannot read %s\n", path.c_str());
    std::exit(1);
  }
  std::map<int, Skel> out;
  std::string line;
  int cur = -1;
  while (std::getline(in, line)) {
    if (line.empty() || line.rfind("//", 0) == 0) continue;
    if (line.rfind("= ", 0) == 0) {
      std::string c = line.substr(2);
      if (c.rfind("space", 0) == 0) {
        spaceW = std::stoi(c.substr(6));
        cur = -1;
        continue;
      }
      cur = c.rfind("U+", 0) == 0 ? std::stoi(c.substr(2), nullptr, 16) : static_cast<unsigned char>(c[0]);
      out[cur] = Skel{};
      continue;
    }
    if (cur < 0) continue;
    out[cur].rows.push_back(line);
    out[cur].w = static_cast<int>(line.size());
  }
  return out;
}

// `pw` x `ph` is the pen: 1x1 Thin, 2x2 Chunky, 3x2 Bold. Glyphs are 2 px
// apart.
PFont pixelFont(const std::map<int, Skel>& sk, int spaceW, int pw, int ph) {
  PFont f;
  constexpr int kRows = 13, kBaseRow = 9, kGap = 2;
  f.ascent = 2 * kBaseRow + ph;
  for (const auto& [cp, s] : sk) {
    auto on = [&](int x, int y) {
      return x >= 0 && y >= 0 && y < static_cast<int>(s.rows.size()) && x < s.w && s.rows[y][x] == '#';
    };
    const int W = 2 * s.w + pw, H = 2 * kRows + ph;
    std::vector<uint8_t> line(static_cast<size_t>(W) * H, 0);
    auto put = [&](int x, int y) {
      for (int dy = 0; dy < ph; ++dy)
        for (int dx = 0; dx < pw; ++dx) {
          const int X = x + dx, Y = y + dy;
          if (X >= 0 && X < W && Y >= 0 && Y < H) line[static_cast<size_t>(Y) * W + X] = 1;
        }
    };
    for (int y = 0; y < kRows; ++y)
      for (int x = 0; x < s.w; ++x) {
        if (!on(x, y)) continue;
        bool lone = true;
        for (int dy = -1; dy <= 1; ++dy)
          for (int dx = -1; dx <= 1; ++dx)
            if ((dx || dy) && on(x + dx, y + dy)) lone = false;
        if (lone) {
          // A dot is at least 2x2, so a Thin period still shows.
          for (int dy = 0; dy < std::max(2, ph); ++dy)
            for (int dx = 0; dx < std::max(2, pw); ++dx) line[static_cast<size_t>(2 * y + dy) * W + 2 * x + dx] = 1;
          continue;
        }
        put(2 * x, 2 * y);
        if (on(x + 1, y)) put(2 * x + 1, 2 * y);
        if (on(x, y + 1)) put(2 * x, 2 * y + 1);
        if (on(x + 1, y + 1) && !on(x + 1, y) && !on(x, y + 1)) put(2 * x + 1, 2 * y + 1);
        if (on(x - 1, y + 1) && !on(x - 1, y) && !on(x, y + 1)) put(2 * x - 1, 2 * y + 1);
      }
    Bmp b;
    b.w = W;
    b.h = H;
    b.left = 0;
    b.top = -(2 * kBaseRow + ph);  // skeleton row 9 sits on the baseline
    b.adv64 = (2 * s.w - 1 + (pw - 1) + kGap) * 64;
    b.px = std::move(line);
    f.g[cp] = trim(std::move(b));
  }
  Bmp sp;
  sp.adv64 = (2 * spaceW - 1 + (pw - 1) + kGap) * 64;
  f.g[' '] = sp;
  return f;
}

// --------------------------------------------------------------- canvas --

struct Canvas {
  int w, h;
  std::vector<uint8_t> px;  // 1 = black
  Canvas(int w_, int h_) : w(w_), h(h_), px(static_cast<size_t>(w_) * h_, 0) {}
  void set(int x, int y, uint8_t v) {
    if (x >= 0 && y >= 0 && x < w && y < h) px[static_cast<size_t>(y) * w + x] = v;
  }
  void rect(int x, int y, int rw, int rh, uint8_t v) {
    for (int j = y; j < y + rh; ++j)
      for (int i = x; i < x + rw; ++i) set(i, j, v);
  }
  void frame(int x, int y, int rw, int rh) {
    rect(x, y, rw, 1, 1);
    rect(x, y + rh - 1, rw, 1, 1);
    rect(x, y, 1, rh, 1);
    rect(x + rw - 1, y, 1, rh, 1);
  }
};

std::vector<int> cps(const std::string& s) {
  std::vector<int> out;
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    int cp = c, n = 0;
    if (c >= 0xE0) {
      cp = c & 0x0F;
      n = 2;
    } else if (c >= 0xC0) {
      cp = c & 0x1F;
      n = 1;
    }
    ++i;
    for (; n > 0; --n, ++i) cp = (cp << 6) | (s[i] & 0x3F);
    out.push_back(cp);
  }
  return out;
}

// As Surface::text: the pen in 1/64 px, each glyph at the rounded pen.
int textWidth(const PFont& f, const std::string& s) {
  int pen = 0;
  for (int cp : cps(s))
    if (const Bmp* b = f.find(cp)) pen += b->adv64;
  return (pen + 32) / 64;
}

int drawText(Canvas& c, const PFont& f, int x, int baseline, const std::string& s, uint8_t ink = 1) {
  int pen = x * 64;
  for (int cp : cps(s)) {
    const Bmp* b = f.find(cp);
    if (!b) {
      std::fprintf(stderr, "specimen: %s lacks U+%04X\n", f.name.c_str(), cp);
      continue;
    }
    const int gx = (pen + 32) / 64 + b->left, gy = baseline + b->top;
    for (int y = 0; y < b->h; ++y)
      for (int x2 = 0; x2 < b->w; ++x2)
        if (b->px[static_cast<size_t>(y) * b->w + x2]) c.set(gx + x2, gy + y, ink);
    pen += b->adv64;
  }
  return (pen + 32) / 64;
}

std::vector<std::string> wrap(const PFont& f, const std::string& text, int width) {
  std::vector<std::string> lines;
  std::istringstream ss(text);
  std::string word, cur;
  while (ss >> word) {
    std::string t = cur.empty() ? word : cur + " " + word;
    if (textWidth(f, t) > width && !cur.empty()) {
      lines.push_back(cur);
      cur = word;
    } else {
      cur = t;
    }
  }
  if (!cur.empty()) lines.push_back(cur);
  return lines;
}

// ------------------------------------------------------------------ png --

uint32_t crcTable[256];
void initCrc() {
  for (uint32_t n = 0; n < 256; ++n) {
    uint32_t c = n;
    for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    crcTable[n] = c;
  }
}
uint32_t crc(const uint8_t* d, size_t n, uint32_t c = 0xFFFFFFFFu) {
  for (size_t i = 0; i < n; ++i) c = crcTable[(c ^ d[i]) & 0xFF] ^ (c >> 8);
  return c;
}

// 8-bit grayscale PNG, deflate stored blocks (no compression needed here).
void writePng(const std::string& path, int w, int h, const std::vector<uint8_t>& gray) {
  std::vector<uint8_t> raw;
  raw.reserve(static_cast<size_t>(w + 1) * h);
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    raw.insert(raw.end(), gray.begin() + static_cast<long>(y) * w, gray.begin() + static_cast<long>(y + 1) * w);
  }
  std::vector<uint8_t> z = {0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (uint8_t v : raw) {
    a = (a + v) % 65521;
    b = (b + a) % 65521;
  }
  for (size_t off = 0; off < raw.size() || off == 0;) {
    const size_t n = std::min<size_t>(65535, raw.size() - off);
    const bool last = off + n >= raw.size();
    z.push_back(last ? 1 : 0);
    z.push_back(n & 0xFF);
    z.push_back(n >> 8);
    z.push_back(~n & 0xFF);
    z.push_back((~n >> 8) & 0xFF);
    z.insert(z.end(), raw.begin() + static_cast<long>(off), raw.begin() + static_cast<long>(off + n));
    off += n;
    if (last) break;
  }
  const uint32_t ad = (b << 16) | a;
  for (int i = 3; i >= 0; --i) z.push_back((ad >> (8 * i)) & 0xFF);

  std::vector<uint8_t> out = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  auto chunk = [&](const char* type, const std::vector<uint8_t>& data) {
    const uint32_t n = static_cast<uint32_t>(data.size());
    for (int i = 3; i >= 0; --i) out.push_back((n >> (8 * i)) & 0xFF);
    std::vector<uint8_t> td(type, type + 4);
    td.insert(td.end(), data.begin(), data.end());
    out.insert(out.end(), td.begin(), td.end());
    const uint32_t c = crc(td.data(), td.size()) ^ 0xFFFFFFFFu;
    for (int i = 3; i >= 0; --i) out.push_back((c >> (8 * i)) & 0xFF);
  };
  std::vector<uint8_t> ihdr;
  for (int v : {w, h})
    for (int i = 3; i >= 0; --i) ihdr.push_back((v >> (8 * i)) & 0xFF);
  ihdr.insert(ihdr.end(), {8, 0, 0, 0, 0});
  chunk("IHDR", ihdr);
  chunk("IDAT", z);
  chunk("IEND", {});
  FILE* fp = std::fopen(path.c_str(), "wb");
  if (!fp || std::fwrite(out.data(), 1, out.size(), fp) != out.size() || std::fclose(fp) != 0) {
    std::fprintf(stderr, "specimen: cannot write %s\n", path.c_str());
    std::exit(1);
  }
}

// The canvas at 1:1, and a crop of it scaled `k` times with no smoothing.
void writeCanvas(const std::string& path, const Canvas& c) {
  std::vector<uint8_t> g(c.px.size());
  for (size_t i = 0; i < g.size(); ++i) g[i] = c.px[i] ? 0 : 255;
  writePng(path, c.w, c.h, g);
}
void writeCrop(const std::string& path, const Canvas& c, int x0, int y0, int cw, int ch, int k) {
  std::vector<uint8_t> g(static_cast<size_t>(cw) * k * ch * k);
  for (int y = 0; y < ch * k; ++y)
    for (int x = 0; x < cw * k; ++x) {
      const int sx = x0 + x / k, sy = y0 + y / k;
      const bool ink = sx < c.w && sy < c.h && c.px[static_cast<size_t>(sy) * c.w + sx];
      g[static_cast<size_t>(y) * cw * k + x] = ink ? 0 : 255;
    }
  writePng(path, cw * k, ch * k, g);
}

// ----------------------------------------------------------- candidates --

// The fonts one candidate uses per text role. A null role is one the
// candidate does not cover.
struct Candidate {
  std::string id, name;
  const PFont* body[3] = {};  // memo text Small, Medium, Large (20, 26, 32 px in Inter)
  const PFont* listText = nullptr;
  const PFont* listNum = nullptr;
  const PFont* prefLabel = nullptr;
  const PFont* label[3] = {};  // launcher labels 16, 18, 20 px
  const PFont* tab = nullptr;     // title tab, Bold 30
  const PFont* dialog = nullptr;  // dialog title, Bold 28
  const PFont* button = nullptr;  // command buttons, SemiBold 24
};

std::vector<std::unique_ptr<PFont>> gFonts;
const PFont* keep(PFont f, const std::string& name) {
  f.name = name;
  gFonts.push_back(std::make_unique<PFont>(std::move(f)));
  return gFonts.back().get();
}

// --------------------------------------------------------------- scenes --

const char* kMemo =
    "Pick up bread, eggs and coffee on the way home. Call the garage about the car on Monday; "
    "ask if the brakes need work and what it costs. Is the 9:41 train still running? Water the plants!";
const int kBodyLine[3] = {40, 52, 64};

// Where words land, for the board's captions: in 1:1 canvas pixels.
struct Anchor {
  std::string scene, word;
  int x0, y0, x1, y1;
};
std::vector<Anchor> gAnchors;
void anchorWords(const std::string& scene, const PFont& f, int x, int base, const std::string& line) {
  size_t start = 0;
  while (start < line.size()) {
    size_t end = line.find(' ', start);
    if (end == std::string::npos) end = line.size();
    const int a = x + textWidth(f, line.substr(0, start));
    const int b = x + textWidth(f, line.substr(0, end));
    gAnchors.push_back({scene, line.substr(start, end - start), a, base - f.ascent, b, base + f.ascent / 3});
    start = end + 1;
  }
}

// Memo text at Small, Medium and Large, three lines each, 14 px margins.
Canvas sceneMemo(const Candidate& c, int& cropY) {
  Canvas cv(480, 3 * 3 * 64 + 40);
  int y = 8;
  cropY = 0;
  for (int i = 0; i < 3; ++i) {
    const PFont* f = c.body[i];
    if (i == 1) cropY = y;
    if (!f) {
      y += 3 * kBodyLine[i] + 12;
      continue;
    }
    auto lines = wrap(*f, kMemo, 480 - 28);
    for (int l = 0; l < 3 && l < static_cast<int>(lines.size()); ++l) {
      const int top = y + l * kBodyLine[i];
      // Text sits in its line as the memo view does: the font's ascent
      // below the line's top, plus half the line's spare height.
      const int base = top + (kBodyLine[i] - kBodyLine[i] * 10 / 16) / 2 + f->ascent - 2;
      drawText(cv, *f, 14, base, lines[l]);
      if (l == 0) anchorWords(i == 0 ? "memo S" : i == 1 ? "memo M" : "memo L", *f, 14, base, lines[l]);
    }
    y += 3 * kBodyLine[i] + 12;
    if (i < 2) cv.rect(0, y - 6, 480, 1, 1);
  }
  cv.h = y;
  cv.px.resize(static_cast<size_t>(cv.w) * cv.h);
  return cv;
}

// The Memos list: a title tab, nine rows, and a Preferences row below.
Canvas sceneList(const Candidate& c) {
  Canvas cv(480, 640);
  // Title bar: a black tab with the title in white, a rule to the right.
  if (c.tab) {
    const int tw = textWidth(*c.tab, "Memos");
    cv.rect(0, 0, tw + 28, 48, 1);
    drawText(cv, *c.tab, 14, 37, "Memos", 0);
    cv.rect(0, 46, 480, 2, 1);
  }
  const char* rows[] = {"Grocery list",   "Book ideas", "Packing for the trip", "Sample memo",      "Gift ideas",
                        "Meeting notes", "Garden plan", "Recipes to try",       "Car service dates"};
  const PFont* t = c.listText;
  const PFont* n = c.listNum ? c.listNum : c.listText;
  if (t) {
    for (int i = 0; i < 9; ++i) {
      const int base = 92 + i * 46;
      const std::string num = std::to_string(i + 1) + ".";
      drawText(cv, *n, 54 - textWidth(*n, num), base, num);
      drawText(cv, *t, 64, base, rows[i]);
      if (i == 0) {
        anchorWords("list", *t, 64, base, rows[i]);
        anchorWords("list", *n, 54 - textWidth(*n, num), base, num);
      }
    }
    // A Preferences row: label, then three choices, the current one boxed
    // black.
    const int py = 92 + 9 * 46 + 30;
    cv.rect(0, py - 40, 480, 1, 1);
    const PFont* lab = c.prefLabel ? c.prefLabel : t;
    drawText(cv, *lab, 14, py + 10, "Font:");
    int x = 14 + textWidth(*lab, "Font:") + 14;
    const char* opts[] = {"Small", "Medium", "Large"};
    for (int i = 0; i < 3; ++i) {
      const int w = textWidth(*t, opts[i]) + 16;
      if (i == 1) {
        cv.rect(x, py - 24, w, 44, 1);
        drawText(cv, *t, x + 8, py + 10, opts[i], 0);
      } else {
        cv.frame(x, py - 24, w, 44);
        drawText(cv, *t, x + 8, py + 10, opts[i]);
      }
      x += w + 8;
    }
  }
  return cv;
}

// Launcher labels: three lines of four 120 px cells, at 16, 18 and 20 px.
Canvas sceneLabels(const Candidate& c) {
  Canvas cv(480, 3 * 44 + 8);
  const char* names[3][4] = {{"Calendar", "Contacts", "Memos", "Security"},
                             {"Card Game", "Converter", "Weather", "Journal"},
                             {"World Clock", "Expense", "Puzzle", "Sketch"}};
  for (int s = 0; s < 3; ++s) {
    const PFont* f = c.label[s];
    if (!f) continue;
    for (int i = 0; i < 4; ++i) {
      const int w = textWidth(*f, names[s][i]);
      drawText(cv, *f, i * 120 + (120 - w) / 2, 8 + s * 44 + f->ascent, names[s][i]);
      anchorWords("labels " + std::to_string(16 + 2 * s), *f, i * 120 + (120 - w) / 2, 8 + s * 44 + f->ascent,
                  names[s][i]);
    }
  }
  return cv;
}

// Titles: two title tabs, a dialog with its title and two command buttons.
Canvas sceneTitles(const Candidate& c) {
  Canvas cv(480, 300);
  if (c.tab) {
    int x = 0;
    for (const char* t : {"Preferences", "Tasks"}) {
      const int tw = textWidth(*c.tab, t);
      cv.rect(x, 0, tw + 28, 48, 1);
      drawText(cv, *c.tab, x + 14, 37, t, 0);
      x += tw + 28 + 16;
    }
  }
  if (c.dialog) {
    cv.frame(20, 70, 440, 220);
    cv.rect(20, 70, 440, 50, 1);
    const int tw = textWidth(*c.dialog, "Delete Memo");
    drawText(cv, *c.dialog, 240 - tw / 2, 106, "Delete Memo", 0);
    if (c.button) {
      int x = 40;
      for (const char* b : {"Delete", "Cancel"}) {
        const int w = textWidth(*c.button, b) + 32;
        cv.frame(x, 226, w, 44);
        cv.frame(x + 1, 227, w - 2, 42);
        drawText(cv, *c.button, x + 16, 256, b);
        x += w + 16;
      }
    }
    if (c.body[1]) drawText(cv, *c.body[1], 40, 172, "Delete this memo?");
  }
  return cv;
}

// The alphabet, digits and punctuation at the memo's Medium size.
Canvas sceneAlphabet(const Candidate& c) {
  Canvas cv(480, 5 * 44 + 16);
  const PFont* f = c.body[1];
  if (!f) return cv;
  const char* lines[] = {"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "abcdefghijklm", "nopqrstuvwxyz",
                         "0123456789 .,;:!?'()-/\xE2\x80\xA6"};
  for (int i = 0; i < 5; ++i) drawText(cv, *f, 14, 8 + i * 44 + f->ascent, lines[i]);
  return cv;
}

// ---------------------------------------------------------------- stems --

// The ink runs across a glyph's row at mid x-height (lowercase) or mid cap
// height (capitals): the widths of its vertical stems, left to right.
std::string stems(const PFont& f, int cp) {
  const Bmp* b = f.find(cp);
  if (!b || !b->h) return "-";
  // Mid x-height for lowercase: two thirds of the way down a glyph whose
  // top is the ascender ('h', 'l', 'd'), half way otherwise.
  const int y = (cp == 'h' || cp == 'l' || cp == 'd' || cp == 'H') ? b->h * 2 / 3 : b->h / 2;
  std::string out;
  int run = 0;
  for (int x = 0; x <= b->w; ++x) {
    const bool ink = x < b->w && b->px[static_cast<size_t>(y) * b->w + x];
    if (ink) ++run;
    else if (run) {
      if (!out.empty()) out += "+";
      out += std::to_string(run);
      run = 0;
    }
  }
  return out.empty() ? "0" : out;
}

// ------------------------------------------------------------ flash cost --

// Bytes of glyph bitmaps for printable ASCII and the ellipsis: in the
// firmware's current format (4-bit, rows padded to bytes) and as 1-bit
// (rows padded to bytes). The glyph table (16 bytes a glyph) is the same
// for both and counted separately.
struct Cost {
  size_t fourBit = 0, oneBit = 0, table = 0;
};
Cost cost(const PFont& f) {
  Cost c;
  for (const auto& [cp, b] : f.g) {
    c.fourBit += static_cast<size_t>((b.w + 1) / 2) * b.h;
    c.oneBit += static_cast<size_t>((b.w + 7) / 8) * b.h;
    c.table += 16;
  }
  return c;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc != 4) {
    std::fprintf(stderr, "usage: specimen FONT_DIR SKELETON OUT_DIR\n");
    return 2;
  }
  const std::string dir = argv[1], skelPath = argv[2], out = argv[3];
  initCrc();
  if (FT_Init_FreeType(&gFt)) return 1;

  const std::string I = dir + "/Inter-";
  auto inter = [&](const char* w) { return I + w + ".ttf"; };
  std::vector<Candidate> cands;

  // 1. Inter Standard, as the firmware draws it today.
  {
    Candidate c{"inter-standard", "Inter, Standard"};
    c.body[0] = keep(loadStb(inter("Regular"), 20), "Inter Regular 20 stb");
    c.body[1] = keep(loadStb(inter("Regular"), 26), "Inter Regular 26 stb");
    c.body[2] = keep(loadStb(inter("Regular"), 32), "Inter Regular 32 stb");
    c.listText = keep(loadStb(inter("Medium"), 26), "Inter Medium 26 stb");
    c.listNum = keep(loadStb(inter("Bold"), 26), "Inter Bold 26 stb");
    c.prefLabel = keep(loadStb(inter("SemiBold"), 26), "Inter SemiBold 26 stb");
    for (int i = 0; i < 3; ++i) c.label[i] = keep(loadStb(inter("Medium"), 16 + 2 * i), "Inter Medium label stb");
    c.tab = keep(loadStb(inter("Bold"), 30), "Inter Bold 30 stb");
    c.dialog = keep(loadStb(inter("Bold"), 28), "Inter Bold 28 stb");
    c.button = keep(loadStb(inter("SemiBold"), 24), "Inter SemiBold 24 stb");
    cands.push_back(c);
  }
  // 2. Inter Hinted: FreeType's auto-hinter, 1-bit (today's Hinted labels).
  auto ftCand = [&](const std::string& id, const std::string& title, auto load) {
    Candidate c{id, title};
    c.body[0] = keep(load("Regular", 20), title + " body S");
    c.body[1] = keep(load("Regular", 26), title + " body M");
    c.body[2] = keep(load("Regular", 32), title + " body L");
    c.listText = keep(load("Medium", 26), title + " list");
    c.listNum = keep(load("Bold", 26), title + " list numbers");
    c.prefLabel = keep(load("SemiBold", 26), title + " pref label");
    for (int i = 0; i < 3; ++i) c.label[i] = keep(load("Medium", 16 + 2 * i), title + " label");
    c.tab = keep(load("Bold", 30), title + " title");
    c.dialog = keep(load("Bold", 28), title + " dialog");
    c.button = keep(load("SemiBold", 24), title + " button");
    return c;
  };
  cands.push_back(ftCand("inter-hinted", "Inter, Hinted",
                         [&](const char* w, int px) { return loadFt(inter(w), px, FtMode::Auto); }));
  // 3. Inter with stems made whole: emboldened by a fraction of a pixel that
  // grows with size, then auto-hinted in 1-bit.
  cands.push_back(ftCand("inter-hinted-heavier", "Inter, Hinted, heavier", [&](const char* w, int px) {
    return loadFt(inter(w), px, FtMode::BoldAuto, px * 64 / 40);
  }));
  // 3b. Inter, light hinting (heights only), cut at 40 % coverage.
  cands.push_back(ftCand("inter-light-cut", "Inter, light hinting, 40% cut", [&](const char* w, int px) {
    return loadFt(inter(w), px, FtMode::Light, 0, 102);
  }));

  // 4. DejaVu Sans with its own TrueType instructions.
  {
    const std::string dj = dir + "/DejaVuSans.ttf", djb = dir + "/DejaVuSans-Bold.ttf";
    Candidate c{"dejavu-native", "DejaVu Sans, own hinting"};
    c.body[0] = keep(loadFt(dj, 20, FtMode::Native), "DejaVu 20");
    c.body[1] = keep(loadFt(dj, 26, FtMode::Native), "DejaVu 26");
    c.body[2] = keep(loadFt(dj, 32, FtMode::Native), "DejaVu 32");
    c.listText = c.body[1];
    c.listNum = keep(loadFt(djb, 26, FtMode::Native), "DejaVu Bold 26");
    c.prefLabel = c.listNum;
    for (int i = 0; i < 3; ++i) c.label[i] = keep(loadFt(dj, 16 + 2 * i, FtMode::Native), "DejaVu label");
    c.tab = keep(loadFt(djb, 30, FtMode::Native), "DejaVu Bold 30");
    c.dialog = keep(loadFt(djb, 28, FtMode::Native), "DejaVu Bold 28");
    c.button = keep(loadFt(djb, 24, FtMode::Native), "DejaVu Bold 24");
    cands.push_back(c);
  }
  // 5. Ubuntu with its own TrueType instructions (CrossPoint's UI face).
  {
    auto u = [&](const char* w) { return dir + "/Ubuntu-" + w + ".ttf"; };
    Candidate c{"ubuntu-native", "Ubuntu, own hinting"};
    c.body[0] = keep(loadFt(u("R"), 20, FtMode::Native), "Ubuntu 20");
    c.body[1] = keep(loadFt(u("R"), 26, FtMode::Native), "Ubuntu 26");
    c.body[2] = keep(loadFt(u("R"), 32, FtMode::Native), "Ubuntu 32");
    c.listText = keep(loadFt(u("M"), 26, FtMode::Native), "Ubuntu Medium 26");
    c.listNum = keep(loadFt(u("B"), 26, FtMode::Native), "Ubuntu Bold 26");
    c.prefLabel = c.listNum;
    for (int i = 0; i < 3; ++i) c.label[i] = keep(loadFt(u("M"), 16 + 2 * i, FtMode::Native), "Ubuntu label");
    c.tab = keep(loadFt(u("B"), 30, FtMode::Native), "Ubuntu Bold 30");
    c.dialog = keep(loadFt(u("B"), 28, FtMode::Native), "Ubuntu Bold 28");
    c.button = keep(loadFt(u("M"), 24, FtMode::Native), "Ubuntu Medium 24");
    cands.push_back(c);
  }
  // 6. X11's Adobe Helvetica bitmaps, 75 and 100 dpi: drawn per pixel.
  {
    auto b75 = [&](const char* n) { return keep(loadBdf(dir + "/75dpi/" + n + ".bdf"), n); };
    auto b100 = [&](const char* n) { return keep(loadBdf(dir + "/100dpi/" + n + ".bdf"), n); };
    Candidate c{"x11-helvetica-bitmap", "X11 Adobe Helvetica bitmaps"};
    c.body[0] = b100("helvR14");  // 20 px, cap 14
    c.body[1] = b100("helvR18");  // 25 px, cap 19
    c.body[2] = b100("helvR24");  // 34 px, cap 25
    c.listText = c.body[1];
    c.listNum = b100("helvB18");
    c.prefLabel = c.listNum;
    c.label[0] = b100("helvR12");  // 17 px, cap 12
    c.label[1] = b75("helvR18");   // 18 px, cap 14
    c.label[2] = b100("helvR14");  // 20 px, cap 14
    c.tab = c.listNum;
    c.dialog = c.listNum;
    c.button = c.listNum;
    cands.push_back(c);
  }
  // 7. The original pixel font, Thin and Chunky, at the Medium body size.
  {
    int spaceW = 3;
    const auto sk = readSkeleton(skelPath, spaceW);
    const PFont* thin = keep(pixelFont(sk, spaceW, 1, 1), "Pixel Thin");
    const PFont* chunky = keep(pixelFont(sk, spaceW, 2, 2), "Pixel Chunky");
    const PFont* bold = keep(pixelFont(sk, spaceW, 3, 2), "Pixel Bold");
    Candidate t{"pixel-thin", "Original pixel font, Thin"};
    t.body[1] = thin;
    t.listText = thin;
    t.listNum = bold;
    t.prefLabel = bold;
    t.tab = bold;
    t.dialog = bold;
    t.button = chunky;
    cands.push_back(t);
    Candidate k{"pixel-chunky", "Original pixel font, Chunky"};
    k.body[1] = chunky;
    k.listText = chunky;
    k.listNum = bold;
    k.prefLabel = bold;
    k.tab = bold;
    k.dialog = bold;
    k.button = bold;
    cands.push_back(k);
  }

  // Render every scene for every candidate, with a 3x crop of each.
  FILE* costs = std::fopen((out + "/flash-cost.tsv").c_str(), "w");
  std::fprintf(costs, "candidate\tfont\tglyphs\t4-bit bytes\t1-bit bytes\ttable bytes\n");
  FILE* an = std::fopen((out + "/anchors.tsv").c_str(), "w");
  std::fprintf(an, "candidate\tscene\tword\tx0\ty0\tx1\ty1\n");
  for (const Candidate& c : cands) {
    gAnchors.clear();
    int memoCropY = 0;
    Canvas memo = sceneMemo(c, memoCropY);
    writeCanvas(out + "/memo-" + c.id + ".png", memo);
    writeCrop(out + "/memo-" + c.id + "-3x.png", memo, 8, memoCropY, 160, 110, 3);
    Canvas list = sceneList(c);
    writeCanvas(out + "/list-" + c.id + ".png", list);
    writeCrop(out + "/list-" + c.id + "-3x.png", list, 0, 0, 160, 110, 3);
    Canvas labels = sceneLabels(c);
    writeCanvas(out + "/labels-" + c.id + ".png", labels);
    writeCrop(out + "/labels-" + c.id + "-3x.png", labels, 0, 0, 160, 110, 3);
    Canvas titles = sceneTitles(c);
    writeCanvas(out + "/titles-" + c.id + ".png", titles);
    writeCrop(out + "/titles-" + c.id + "-3x.png", titles, 0, 0, 160, 110, 3);
    for (const Anchor& a : gAnchors)
      std::fprintf(an, "%s\t%s\t%s\t%d\t%d\t%d\t%d\n", c.id.c_str(), a.scene.c_str(), a.word.c_str(), a.x0, a.y0,
                   a.x1, a.y1);
    std::fprintf(an, "%s\tmemo crop\t-\t8\t%d\t168\t%d\n", c.id.c_str(), memoCropY, memoCropY + 110);
    Canvas abc = sceneAlphabet(c);
    writeCanvas(out + "/alphabet-" + c.id + ".png", abc);
    writeCrop(out + "/alphabet-" + c.id + "-3x.png", abc, 0, 0, 160, 110, 3);
    std::vector<const PFont*> seen;
    for (const PFont* f : {c.body[0], c.body[1], c.body[2], c.listText, c.listNum, c.prefLabel, c.label[0],
                           c.label[1], c.label[2], c.tab, c.dialog, c.button}) {
      if (!f || std::find(seen.begin(), seen.end(), f) != seen.end()) continue;
      seen.push_back(f);
      const Cost k = cost(*f);
      std::fprintf(costs, "%s\t%s\t%zu\t%zu\t%zu\t%zu\n", c.id.c_str(), f->name.c_str(), f->g.size(), k.fourBit,
                   k.oneBit, k.table);
    }
    std::printf("rendered %s\n", c.id.c_str());
  }
  std::fclose(costs);
  std::fclose(an);
  FILE* st = std::fopen((out + "/stems.tsv").c_str(), "w");
  std::fprintf(st, "candidate\trole\tfont\tn\tu\th\tm\tl\tH\to\n");
  for (const Candidate& c : cands) {
    const std::pair<const char*, const PFont*> roles[] = {{"body S", c.body[0]}, {"body M", c.body[1]},
                                                         {"body L", c.body[2]}, {"list", c.listText},
                                                         {"label 16", c.label[0]}, {"label 18", c.label[1]},
                                                         {"title", c.tab}};
    for (const auto& [role, f] : roles) {
      if (!f) continue;
      std::fprintf(st, "%s\t%s\t%s", c.id.c_str(), role, f->name.c_str());
      for (int cp : {'n', 'u', 'h', 'm', 'l', 'H', 'o'}) std::fprintf(st, "\t%s", stems(*f, cp).c_str());
      std::fprintf(st, "\n");
    }
  }
  std::fclose(st);
  FT_Done_FreeType(gFt);
  return 0;
}
