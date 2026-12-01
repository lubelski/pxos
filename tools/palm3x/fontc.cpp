// The Palm-like 3x fonts' compiler: turns the glyph grids in fonts/palm3x/
// (docs/fonts.md) into 1-bit glyph data in C++, src/ui/palm3x_fonts.h and
// src/ui/palm3x_fonts.cpp. A host tool with no dependencies beyond the C++
// standard library; scripts/generate_palm3x_fonts.sh builds and runs it, and
// the host tests run it with --check so the committed C++ can never drift
// from the grids. Never talks to a device.
//
//   palm3x_fontc FONT_DIR OUT_DIR          write OUT_DIR/palm3x_fonts.{h,cpp}
//   palm3x_fontc --check FONT_DIR OUT_DIR  exit 1 if they would change
//
// Built with -DPALM3X_FONTC_NO_MAIN the host tests include it to call
// parseFont() on good and bad grids.
//
// MIT License, this project's own work.
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace palm3x {

struct ParsedGlyph {
  uint32_t codepoint = 0;
  int width = 0;                  // the advance, in pixels: every row's length
  std::vector<std::string> rows;  // `line` rows of '#' and '.', top first
};

struct ParsedFont {
  std::string name;  // "Large Bold"
  int line = 0, ascent = 0, caps = 0, xheight = 0, descent = 0;
  uint32_t fallback = 0;
  std::vector<ParsedGlyph> glyphs;  // in code order
};

// The fonts, in the order they are emitted: file stem and C++ name.
struct FontFile {
  const char* stem;
  const char* cppName;
};
constexpr FontFile kFontFiles[] = {
    {"standard", "kStandard"},          {"bold", "kBold"},
    {"large", "kLarge"},                {"large-bold", "kLargeBold"},
    {"digits-medium", "kDigitsMedium"}, {"digits-large", "kDigitsLarge"},
};

namespace detail {

inline bool fail(std::string& error, int lineNo, const std::string& what) {
  error = "line " + std::to_string(lineNo) + ": " + what;
  return false;
}

inline bool parseInt(const std::string& s, int& out) {
  if (s.empty() || s.size() > 6) return false;
  int v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + (c - '0');
  }
  out = v;
  return true;
}

// "U+0041" -> 0x41.
inline bool parseCodepoint(const std::string& s, uint32_t& out) {
  if (s.size() < 6 || s.size() > 8 || s[0] != 'U' || s[1] != '+') return false;
  uint32_t v = 0;
  for (size_t i = 2; i < s.size(); ++i) {
    const char c = s[i];
    v <<= 4;
    if (c >= '0' && c <= '9') {
      v |= static_cast<uint32_t>(c - '0');
    } else if (c >= 'A' && c <= 'F') {
      v |= static_cast<uint32_t>(c - 'A' + 10);
    } else {
      return false;
    }
  }
  if (v > 0xFFFF) return false;  // Glyph::codepoint is 16 bits
  out = v;
  return true;
}

inline std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
  return s.substr(a, b - a);
}

}  // namespace detail

// Parses one grid file. False with `error` ("line N: what") when anything
// is malformed: a missing or bad header value, a glyph out of code order or
// repeated, a row of another length or with a character other than '#' and
// '.', the wrong number of rows, ink in a glyph's last column (every glyph
// ends in at least one blank column, its spacing), or no fallback glyph.
inline bool parseFont(const std::string& text, ParsedFont& out, std::string& error) {
  using namespace detail;
  out = ParsedFont{};
  std::istringstream in(text);
  std::string raw;
  int lineNo = 0;
  bool inGlyphs = false;
  ParsedGlyph* cur = nullptr;
  int curStart = 0;
  bool have[7] = {};
  const char* keys[7] = {"font", "line", "ascent", "caps", "xheight", "descent", "fallback"};

  auto finishGlyph = [&](int atLine) -> bool {
    if (!cur) return true;
    if (static_cast<int>(cur->rows.size()) != out.line)
      return fail(error, curStart,
                  "the glyph has " + std::to_string(cur->rows.size()) + " rows; the font's line is " +
                      std::to_string(out.line));
    for (const std::string& r : cur->rows)
      if (r.back() == '#')
        return fail(error, curStart, "a glyph's last column must be blank (its spacing)");
    (void)atLine;
    cur = nullptr;
    return true;
  };

  while (std::getline(in, raw)) {
    ++lineNo;
    const std::string line = trim(raw);
    if (!inGlyphs) {
      if (line.empty() || line[0] == '#') continue;
      if (line.rfind("glyph ", 0) != 0) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos) return fail(error, lineNo, "expected \"key: value\" or a glyph");
        const std::string key = trim(line.substr(0, colon)), value = trim(line.substr(colon + 1));
        int k = -1;
        for (int i = 0; i < 7; ++i)
          if (key == keys[i]) k = i;
        if (k < 0) return fail(error, lineNo, "unknown header key \"" + key + "\"");
        if (have[k]) return fail(error, lineNo, "header key \"" + key + "\" given twice");
        have[k] = true;
        bool ok = true;
        switch (k) {
          case 0:
            out.name = value;
            ok = !value.empty();
            break;
          case 1:
            ok = parseInt(value, out.line);
            break;
          case 2:
            ok = parseInt(value, out.ascent);
            break;
          case 3:
            ok = parseInt(value, out.caps);
            break;
          case 4:
            ok = parseInt(value, out.xheight);
            break;
          case 5:
            ok = parseInt(value, out.descent);
            break;
          case 6:
            ok = parseCodepoint(value, out.fallback);
            break;
        }
        if (!ok) return fail(error, lineNo, "bad value for \"" + key + "\"");
        continue;
      }
      for (int i = 0; i < 7; ++i)
        if (!have[i]) return fail(error, lineNo, std::string("header key \"") + keys[i] + "\" missing");
      if (out.line < 1 || out.line > 255 || out.ascent < 1 || out.ascent > out.line)
        return fail(error, lineNo, "the line and ascent must have 1 <= ascent <= line <= 255");
      if (out.ascent + out.descent != out.line) return fail(error, lineNo, "ascent + descent must equal line");
      if (out.caps > out.ascent || out.xheight > out.caps)
        return fail(error, lineNo, "xheight <= caps <= ascent");
      inGlyphs = true;
    }
    if (line.empty()) continue;
    if (line.rfind("glyph ", 0) == 0) {
      if (!finishGlyph(lineNo)) return false;
      std::istringstream words(line.substr(6));
      std::string code;
      words >> code;
      uint32_t cp = 0;
      if (!parseCodepoint(code, cp)) return fail(error, lineNo, "expected \"glyph U+XXXX\"");
      if (!out.glyphs.empty() && cp <= out.glyphs.back().codepoint)
        return fail(error, lineNo, "glyphs must be in code order, each once");
      out.glyphs.push_back({});
      cur = &out.glyphs.back();
      cur->codepoint = cp;
      curStart = lineNo;
      continue;
    }
    if (!cur) return fail(error, lineNo, "a row outside a glyph");
    for (char c : line)
      if (c != '#' && c != '.') return fail(error, lineNo, "a row holds only '#' and '.'");
    if (line.size() > 255) return fail(error, lineNo, "a glyph is at most 255 columns");
    if (cur->rows.empty()) {
      cur->width = static_cast<int>(line.size());
    } else if (static_cast<int>(line.size()) != cur->width) {
      return fail(error, lineNo, "every row of a glyph is the same width");
    }
    if (static_cast<int>(cur->rows.size()) >= out.line)
      return fail(error, lineNo, "more rows than the font's line");
    cur->rows.push_back(line);
  }
  if (!inGlyphs) return fail(error, lineNo, "no glyphs");
  if (!finishGlyph(lineNo)) return false;
  bool fallback = false;
  for (const ParsedGlyph& g : out.glyphs) fallback |= g.codepoint == out.fallback;
  if (!fallback) return fail(error, lineNo, "the fallback glyph is not in the font");
  return true;
}

// A glyph cropped to its ink, packed 1 bit a pixel, MSB first, row after row
// with no padding between rows.
struct Packed {
  int left = 0, top = 0, w = 0, h = 0;  // top: from the baseline, negative up
  std::vector<uint8_t> bits;
};

inline Packed pack(const ParsedFont& f, const ParsedGlyph& g) {
  Packed p;
  int x0 = g.width, x1 = -1, y0 = f.line, y1 = -1;
  for (int y = 0; y < f.line; ++y)
    for (int x = 0; x < g.width; ++x)
      if (g.rows[static_cast<size_t>(y)][static_cast<size_t>(x)] == '#') {
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
      }
  if (x1 < 0) return p;  // no ink
  p.left = x0;
  p.top = y0 - f.ascent;
  p.w = x1 - x0 + 1;
  p.h = y1 - y0 + 1;
  int bit = 0;
  for (int y = y0; y <= y1; ++y)
    for (int x = x0; x <= x1; ++x, ++bit) {
      if (bit % 8 == 0) p.bits.push_back(0);
      if (g.rows[static_cast<size_t>(y)][static_cast<size_t>(x)] == '#')
        p.bits.back() |= static_cast<uint8_t>(0x80 >> (bit % 8));
    }
  return p;
}

inline std::string emitHeader(const std::vector<ParsedFont>& fonts) {
  std::string s =
      "// Generated by tools/palm3x/fontc.cpp from fonts/palm3x/*.txt. Do not edit;\n"
      "// edit the grids and run scripts/generate_palm3x_fonts.sh (docs/fonts.md).\n"
      "// The fonts are this project's own drawing, under its MIT License.\n"
      "#pragma once\n\n#include \"font.h\"\n\nnamespace ui::fonts {\n\n";
  for (size_t i = 0; i < fonts.size(); ++i) {
    const ParsedFont& f = fonts[i];
    s += "extern const Font " + std::string(kFontFiles[i].cppName) + ";  // " + f.name + ": " +
         std::to_string(f.line) + " px line, caps " + std::to_string(f.caps) + ", x-height " +
         std::to_string(f.xheight) + ", " + std::to_string(f.glyphs.size()) + " glyphs\n";
  }
  s += "\n}  // namespace ui::fonts\n";
  return s;
}

inline std::string emitSource(const std::vector<ParsedFont>& fonts) {
  std::string s =
      "// Generated by tools/palm3x/fontc.cpp from fonts/palm3x/*.txt. Do not edit;\n"
      "// edit the grids and run scripts/generate_palm3x_fonts.sh (docs/fonts.md).\n"
      "// The fonts are this project's own drawing, under its MIT License.\n"
      "// Bitmaps are 1 bit a pixel, MSB first, each glyph's rows packed with no\n"
      "// padding between them.\n"
      "#include \"palm3x_fonts.h\"\n\nnamespace ui::fonts {\nnamespace {\n\n";
  char buf[160];
  std::string fontsOut;
  for (size_t i = 0; i < fonts.size(); ++i) {
    const ParsedFont& f = fonts[i];
    const std::string name = kFontFiles[i].cppName;
    std::vector<Packed> packed;
    std::vector<uint8_t> all;
    std::vector<size_t> offsets;
    for (const ParsedGlyph& g : f.glyphs) {
      packed.push_back(pack(f, g));
      offsets.push_back(all.size());
      all.insert(all.end(), packed.back().bits.begin(), packed.back().bits.end());
    }
    if (all.empty()) all.push_back(0);
    s += "const uint8_t " + name + "Bits[] = {\n";
    for (size_t b = 0; b < all.size(); ++b) {
      if (b % 24 == 0) s += "    ";
      std::snprintf(buf, sizeof(buf), "0x%02x,", all[b]);
      s += buf;
      s += (b % 24 == 23 || b + 1 == all.size()) ? "\n" : " ";
    }
    s += "};\n\nconst Glyph " + name + "Glyphs[] = {\n";
    size_t fallbackIndex = 0;
    for (size_t k = 0; k < f.glyphs.size(); ++k) {
      const Packed& p = packed[k];
      if (f.glyphs[k].codepoint == f.fallback) fallbackIndex = k;
      std::snprintf(buf, sizeof(buf), "    {0x%04x, %zu, %d, %d, %d, %d, %d},\n", f.glyphs[k].codepoint, offsets[k], p.w,
                    p.h, p.left, p.top, f.glyphs[k].width * 64);
      s += buf;
    }
    s += "};\n\n";
    std::snprintf(buf, sizeof(buf), "const Font %s = {%sGlyphs, %zu, %sBits, %d, %d, %d, 1, &%sGlyphs[%zu]};\n",
                  name.c_str(), name.c_str(), f.glyphs.size(), name.c_str(), f.line, f.ascent, f.line, name.c_str(),
                  fallbackIndex);
    fontsOut += buf;
  }
  s += "}  // namespace\n\n" + fontsOut + "\n}  // namespace ui::fonts\n";
  return s;
}

}  // namespace palm3x

#ifndef PALM3X_FONTC_NO_MAIN

namespace {

bool readFile(const std::string& path, std::string& out) {
  std::ifstream f(path, std::ios::binary);
  if (!f) return false;
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  bool check = false;
  int a = 1;
  if (a < argc && std::string(argv[a]) == "--check") {
    check = true;
    ++a;
  }
  if (argc - a != 2) {
    std::fprintf(stderr, "usage: palm3x_fontc [--check] FONT_DIR OUT_DIR\n");
    return 2;
  }
  const std::string fontDir = argv[a], outDir = argv[a + 1];
  std::vector<palm3x::ParsedFont> fonts;
  for (const palm3x::FontFile& ff : palm3x::kFontFiles) {
    const std::string path = fontDir + "/" + ff.stem + ".txt";
    std::string text, error;
    if (!readFile(path, text)) {
      std::fprintf(stderr, "palm3x_fontc: cannot read %s\n", path.c_str());
      return 1;
    }
    palm3x::ParsedFont f;
    if (!palm3x::parseFont(text, f, error)) {
      std::fprintf(stderr, "palm3x_fontc: %s: %s\n", path.c_str(), error.c_str());
      return 1;
    }
    fonts.push_back(std::move(f));
  }
  const std::string outs[2][2] = {{outDir + "/palm3x_fonts.h", palm3x::emitHeader(fonts)},
                                   {outDir + "/palm3x_fonts.cpp", palm3x::emitSource(fonts)}};
  int stale = 0;
  for (const auto& o : outs) {
    if (check) {
      std::string have;
      if (!readFile(o[0], have) || have != o[1]) {
        std::fprintf(stderr, "palm3x_fontc: %s is not what fonts/palm3x/ compiles to; run "
                             "scripts/generate_palm3x_fonts.sh\n", o[0].c_str());
        stale = 1;
      }
      continue;
    }
    std::ofstream f(o[0], std::ios::binary);
    f << o[1];
    if (!f) {
      std::fprintf(stderr, "palm3x_fontc: cannot write %s\n", o[0].c_str());
      return 1;
    }
  }
  if (!check) {
    for (size_t i = 0; i < fonts.size(); ++i)
      std::printf("%s: %zu glyphs\n", fonts[i].name.c_str(), fonts[i].glyphs.size());
  }
  return stale;
}

#endif
