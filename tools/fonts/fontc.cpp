// The pixel fonts' compiler: turns the glyph grids in fonts/<set>/
// (docs/fonts.md) into 1-bit glyph data in C++: src/ui/font_data.h, which
// declares every font, and src/ui/font_data_<set>.cpp for each set (a
// family's four text styles, or the display digits every family shares). A
// host tool with no dependencies beyond the C++ standard library;
// scripts/generate_fonts.sh builds and runs it, and the host tests run it
// with --check so the committed C++ can never drift from the grids. Never
// talks to a device.
//
//   fontc FONTS_DIR OUT_DIR          write OUT_DIR/font_data.h and font_data_<set>.cpp
//   fontc --check FONTS_DIR OUT_DIR  exit 1 if they would change
//
// Built with -DFONTC_NO_MAIN the host tests include it to call parseFont()
// on good and bad grids.
//
// MIT License, this project's own work.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fontc {

struct ParsedGlyph {
  uint32_t codepoint = 0;
  int width = 0;                  // the advance, in pixels: every row's length
  std::vector<std::string> rows;  // `line` rows of '#' and '.', top first
};

// A kerning pair: `right` drawn `px` px from where it would be after `left`
// (negative is closer).
struct ParsedKern {
  uint32_t left = 0, right = 0;
  int px = 0;
  int lineNo = 0;  // in its file, for an error
};

struct ParsedFont {
  std::string name;  // "Large Bold"
  int line = 0, ascent = 0, caps = 0, xheight = 0, descent = 0;
  uint32_t fallback = 0;
  bool spacingBoth = false;         // "spacing: both": a glyph's ink may reach its last column
  std::vector<ParsedKern> kerns;    // sorted by left, then right
  std::vector<ParsedGlyph> glyphs;  // in code order
};

// A font's file stem in its set's folder and its C++ name.
struct FontFile {
  const char* stem;
  const char* cppName;
};
// A set of fonts: a folder of fonts/, the C++ namespace its fonts go in
// (inside ui::fonts; "" for ui::fonts itself) and its files, in the order
// they are emitted. A family is the four text styles; the display digits
// are one set every family shares.
struct FontSet {
  const char* folder;
  const char* ns;
  const char* about;  // the comment on its namespace in font_data.h
  std::vector<FontFile> files;
};
inline const std::vector<FontSet>& fontSets() {
  // A font of the collection is its reading weight and the interface's
  // bold (docs/fonts.md); Palm's Large and Large Bold were dropped on
  // 2026-12-03.
  static const std::vector<FontFile> kStyles = {{"standard", "kStandard"}, {"bold", "kBold"}};
  static const std::vector<FontSet> kSets = {
      {"classic", "classic", "The Classic family: the default font, Palm's metrics tripled.", kStyles},
      {"thin", "thin", "The Thin family: lighter strokes on Classic's metrics.", kStyles},
      {"compact", "compact", "The Compact family: smaller, a 22 px line (Palm x 2).", kStyles},
      {"block", "block", "The Block family: one 3 px pen, wide and square.", kStyles},
      {"digits", "", "The display digits, the same in every family.",
       {{"digits-medium", "kDigitsMedium"}, {"digits-large", "kDigitsLarge"}}},
      // Glance: small text to glance at (Datebook's week bars), Palm x 1.5;
      // one style, a limited set, never the System font.
      {"glance", "", "Glance, for text to glance at: a 16 px line (Palm x 1.5), a limited set.",
       {{"glance", "kGlance"}}},
      // Drafts are shown only in the Fonts app, never the System font; each
      // is a family's Standard alone (docs/fonts-app.md).
      {"drafts", "drafts", "Round 2's draft families, Standard only, and the Fonts app's test card.",
       {{"nouveau/standard", "kNouveau"},
        {"test-card", "kTestCard"}}},
  };
  return kSets;
}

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

// "-12" -> -12: a kerning pair's pixels, -127 to 127.
inline bool parseSignedPx(const std::string& s, int& out) {
  const bool neg = !s.empty() && s[0] == '-';
  int v = 0;
  if (!parseInt(neg ? s.substr(1) : s, v) || v > 127) return false;
  out = neg ? -v : v;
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
// "kern U+XXXX U+YYYY n" lines, among the header's, set kerning pairs:
// each pair once, n not 0, both characters in the font. An optional
// "spacing: both" says a glyph's blank columns are on both sides of it, so
// a glyph whose ink fills its advance (a T, a /) is allowed; without it,
// the last column must be blank.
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
      if (r.back() == '#' && !out.spacingBoth)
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
      if (line.rfind("kern ", 0) == 0) {
        std::istringstream words(line.substr(5));
        std::string a, b, n, extra;
        words >> a >> b >> n >> extra;
        ParsedKern k;
        k.lineNo = lineNo;
        if (!parseCodepoint(a, k.left) || !parseCodepoint(b, k.right) || !parseSignedPx(n, k.px) || k.px == 0 ||
            !extra.empty())
          return fail(error, lineNo, "expected \"kern U+XXXX U+YYYY n\", n from -127 to 127 and not 0");
        for (const ParsedKern& o : out.kerns)
          if (o.left == k.left && o.right == k.right) return fail(error, lineNo, "a kerning pair given twice");
        out.kerns.push_back(k);
        continue;
      }
      if (line.rfind("glyph ", 0) != 0) {
        const size_t colon = line.find(':');
        if (colon == std::string::npos) return fail(error, lineNo, "expected \"key: value\" or a glyph");
        const std::string key = trim(line.substr(0, colon)), value = trim(line.substr(colon + 1));
        int k = -1;
        for (int i = 0; i < 7; ++i)
          if (key == keys[i]) k = i;
        if (key == "spacing") {
          if (value != "both" && value != "right") return fail(error, lineNo, "spacing is \"both\" or \"right\"");
          out.spacingBoth = value == "both";
          continue;
        }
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
  auto has = [&](uint32_t cp) {
    for (const ParsedGlyph& g : out.glyphs)
      if (g.codepoint == cp) return true;
    return false;
  };
  for (const ParsedKern& k : out.kerns)
    if (!has(k.left) || !has(k.right)) return fail(error, k.lineNo, "a kerning pair names a character the font lacks");
  std::sort(out.kerns.begin(), out.kerns.end(), [](const ParsedKern& a, const ParsedKern& b) {
    return a.left != b.left ? a.left < b.left : a.right < b.right;
  });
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

inline const char* kGeneratedNote =
    "// Generated by tools/fonts/fontc.cpp from fonts/*/*.txt. Do not edit; edit\n"
    "// the grids and run scripts/generate_fonts.sh (docs/fonts.md). The fonts are\n"
    "// this project's own drawing, under its MIT License.\n";

inline std::string declare(const ParsedFont& f, const FontFile& file) {
  return "extern const Font " + std::string(file.cppName) + ";  // " + f.name + ": " + std::to_string(f.line) +
         " px line, caps " + std::to_string(f.caps) + ", x-height " + std::to_string(f.xheight) + ", " +
         std::to_string(f.glyphs.size()) + " glyphs" +
         (f.kerns.empty() ? std::string() : ", " + std::to_string(f.kerns.size()) + " kerning pairs") + "\n";
}

inline std::string nsOpen(const FontSet& set) {
  return std::string("namespace ui::fonts") + (set.ns[0] ? std::string("::") + set.ns : "") + " {\n";
}
inline std::string nsClose(const FontSet& set) {
  return std::string("}  // namespace ui::fonts") + (set.ns[0] ? std::string("::") + set.ns : "") + "\n";
}

// font_data.h: every set's fonts, `fonts[i]` being set i's, in file order.
inline std::string emitHeader(const std::vector<FontSet>& sets, const std::vector<std::vector<ParsedFont>>& fonts) {
  std::string s = std::string(kGeneratedNote) + "#pragma once\n\n#include \"font.h\"\n";
  for (size_t k = 0; k < sets.size(); ++k) {
    s += "\n// " + std::string(sets[k].about) + "\n" + nsOpen(sets[k]) + "\n";
    for (size_t i = 0; i < fonts[k].size(); ++i) s += declare(fonts[k][i], sets[k].files[i]);
    s += "\n" + nsClose(sets[k]);
  }
  return s;
}

// font_data_<folder>.cpp: one set's glyphs and fonts.
inline std::string emitSource(const FontSet& set, const std::vector<ParsedFont>& fonts) {
  std::string s = std::string(kGeneratedNote) +
                  "// Bitmaps are 1 bit a pixel, MSB first, each glyph's rows packed with no\n"
                  "// padding between them.\n"
                  "#include \"font_data.h\"\n\n" +
                  nsOpen(set) + "namespace {\n\n";
  char buf[160];
  std::string fontsOut;
  for (size_t i = 0; i < fonts.size(); ++i) {
    const ParsedFont& f = fonts[i];
    const std::string name = set.files[i].cppName;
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
    std::string kerns = "nullptr, 0";
    if (!f.kerns.empty()) {
      s += "const KernPair " + name + "Kerns[] = {\n";
      for (size_t k = 0; k < f.kerns.size(); ++k) {
        if (k % 4 == 0) s += "   ";
        std::snprintf(buf, sizeof(buf), " {0x%04x, 0x%04x, %d},", f.kerns[k].left, f.kerns[k].right, f.kerns[k].px);
        s += buf;
        if (k % 4 == 3 || k + 1 == f.kerns.size()) s += "\n";
      }
      s += "};\n\n";
      kerns = name + "Kerns, " + std::to_string(f.kerns.size());
    }
    std::snprintf(buf, sizeof(buf), "const Font %s = {%sGlyphs, %zu, %sBits, %d, %d, %d, %d, &%sGlyphs[%zu], ",
                  name.c_str(), name.c_str(), f.glyphs.size(), name.c_str(), f.ascent, f.line, f.caps, f.descent,
                  name.c_str(), fallbackIndex);
    fontsOut += buf + kerns + "};\n";
  }
  s += "}  // namespace\n\n" + fontsOut + "\n" + nsClose(set);
  return s;
}

}  // namespace fontc

#ifndef FONTC_NO_MAIN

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
    std::fprintf(stderr, "usage: fontc [--check] FONTS_DIR OUT_DIR\n");
    return 2;
  }
  const std::string fontsDir = argv[a], outDir = argv[a + 1];
  const std::vector<fontc::FontSet>& sets = fontc::fontSets();
  std::vector<std::vector<fontc::ParsedFont>> fonts(sets.size());
  for (size_t k = 0; k < sets.size(); ++k) {
    for (const fontc::FontFile& ff : sets[k].files) {
      const std::string path = fontsDir + "/" + sets[k].folder + "/" + ff.stem + ".txt";
      std::string text, error;
      if (!readFile(path, text)) {
        std::fprintf(stderr, "fontc: cannot read %s\n", path.c_str());
        return 1;
      }
      fontc::ParsedFont f;
      if (!fontc::parseFont(text, f, error)) {
        std::fprintf(stderr, "fontc: %s: %s\n", path.c_str(), error.c_str());
        return 1;
      }
      fonts[k].push_back(std::move(f));
    }
  }
  std::vector<std::pair<std::string, std::string>> outs;
  outs.push_back({outDir + "/font_data.h", fontc::emitHeader(sets, fonts)});
  for (size_t k = 0; k < sets.size(); ++k)
    outs.push_back({outDir + "/font_data_" + sets[k].folder + ".cpp", fontc::emitSource(sets[k], fonts[k])});
  int stale = 0;
  for (const auto& o : outs) {
    if (check) {
      std::string have;
      if (!readFile(o.first, have) || have != o.second) {
        std::fprintf(stderr, "fontc: %s is not what fonts/ compiles to; run scripts/generate_fonts.sh\n",
                     o.first.c_str());
        stale = 1;
      }
      continue;
    }
    std::ofstream f(o.first, std::ios::binary);
    f << o.second;
    if (!f) {
      std::fprintf(stderr, "fontc: cannot write %s\n", o.first.c_str());
      return 1;
    }
  }
  if (!check) {
    for (size_t k = 0; k < sets.size(); ++k)
      for (const fontc::ParsedFont& f : fonts[k])
        std::printf("%s/%s: %zu glyphs\n", sets[k].folder, f.name.c_str(), f.glyphs.size());
  }
  return stale;
}

#endif
