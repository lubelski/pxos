// Host tool: rasterizes the Inter faces and sizes the UI uses into
// src/ui/fonts.h and src/ui/fonts.cpp, as 4-bit coverage bitmaps. Run by
// scripts/generate_fonts.sh, which fetches the pinned Inter and FreeType
// releases first. The generated files are committed, so building the firmware
// or the simulator never needs this tool, the font files, FreeType, or the
// network.
//
// Three ways to rasterize a face (see "Launcher label text" in
// docs/launcher.md):
//   Standard  stb_truetype, unhinted, anti-aliased. Every UI font but the
//             launcher label options uses it.
//   Hinted    FreeType's auto-hinter in its 1-bit (mono) mode: stems and
//             heights snap to whole pixels, so a stem is the same width in
//             every letter. Inter's own TrueType instructions were tried
//             first and gave 1 px and 2 px stems side by side at 16 px.
//   Dark      stb_truetype as Standard, with each pixel's coverage doubled, so
//             Mono's cut at half coverage falls at a quarter.
//
// Usage: fontgen FONT_DIR OUT_DIR

#define STB_TRUETYPE_IMPLEMENTATION
#include "../third_party/stb/stb_truetype.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <string>
#include <vector>

namespace {

enum class Raster { Standard, Hinted, Dark };

struct Spec {
  std::string name;   // C++ identifier of the Font
  std::string file;   // TTF in FONT_DIR
  int px;             // size in pixels per em, as Figma's font size
  // The characters, in UTF-8 (any order: the glyphs are sorted), or
  // nullptr for all printable ASCII and the ellipsis.
  const char* chars;
  Raster raster = Raster::Standard;
  // More characters, in UTF-8, after all printable ASCII (chars nullptr):
  // Calc's operator signs in the font its Recent Calculations use.
  const char* extra = nullptr;
};

// Faces and sizes from the Figma design ("Remaster v2"). Comments say where
// each one is used.
const Spec kUiSpecs[] = {
    {"kBold30", "Inter-Bold.ttf", 30, nullptr},             // title tab
    {"kBold28", "Inter-Bold.ttf", 28, nullptr},             // dialog titles, alert headline
    {"kBold26", "Inter-Bold.ttf", 26, nullptr},             // list numbers
    {"kSemiBold28", "Inter-SemiBold.ttf", 28, nullptr},     // menu titles, title pickers
    {"kSemiBold26", "Inter-SemiBold.ttf", 26, nullptr},     // form labels, am/pm
    {"kSemiBold24", "Inter-SemiBold.ttf", 24, nullptr},     // command buttons
    {"kSemiBold22", "Inter-SemiBold.ttf", 22, nullptr},     // bottom bar time
    {"kMedium28", "Inter-Medium.ttf", 28, nullptr},         // menu and popup items
    {"kMedium26", "Inter-Medium.ttf", 26, nullptr, Raster::Standard,
     "\u00d7\u00f7\u2212"},  // list rows, field values; Calc's Recent Calculations
    {"kRegular20", "Inter-Regular.ttf", 20, nullptr},       // alert body
    {"kBold23Digits", "Inter-Bold.ttf", 23, "0123456789"},  // Calendar icon day
    {"kBold29Dollar", "Inter-Bold.ttf", 29, "$"},           // Expense icon
    {"kBold120Digits", "Inter-Bold.ttf", 120, "0123456789:"},  // Set Time digits
    {"kBold48", "Inter-Bold.ttf", 48,
     "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz.\u2212"},  // Set Date fields, Calc's display
    // Page "Keyboard and Memos".
    {"kRegular26", "Inter-Regular.ttf", 26, nullptr},  // memo text
    {"kMedium24", "Inter-Medium.ttf", 24, nullptr},    // keyboard keys
    {"kSemiBold18", "Inter-SemiBold.ttf", 18, " #+0123=ABC"},  // the layout keys: 123, ABC, #+= (in code order)
    {"kBold38Question", "Inter-Bold.ttf", 38, "?"},    // the Delete alert's question icon
    // Memos > Options > Preferences > Font: Small and Large beside Medium
    // (kRegular26 for the text, kMedium26 and kBold26 for the list). Small's
    // text is kRegular20.
    {"kRegular32", "Inter-Regular.ttf", 32, nullptr},       // memo text, Large
    {"kMedium20", "Inter-Medium.ttf", 20, nullptr},         // memo list, Small
    {"kMedium32", "Inter-Medium.ttf", 32, nullptr},         // memo list, Large
    {"kBold20Digits", "Inter-Bold.ttf", 20, ".0123456789"},  // memo list numbers, Small (in code order)
    {"kBold32Digits", "Inter-Bold.ttf", 32, ".0123456789"},  // memo list numbers, Large (in code order)
    // Preferences' index (design page "Prefs index", rows R2-1 and R2-2).
    {"kBold20", "Inter-Bold.ttf", 20, nullptr},        // section headings (the names are kMedium24)
    // Calc (docs/calc.md): its keys' labels, the pending sign in its display,
    // and a number too wide for the display's kBold48.
    {"kBold36Keys", "Inter-Bold.ttf", 36, "%+./0123456789=CEMRe\u00d7\u00f7\u2212"},
    {"kBold28Keys", "Inter-Bold.ttf", 28, "+/CEMR\u2212"},  // two-letter labels on narrow keys
};

// The launcher label options: every size, weight and rasterization the Text
// panel in Preferences offers, in the order of LabelSize, LabelWeight and
// LabelRendering in src/ui/settings.h. Letter spacing is applied when drawing
// and needs no fonts of its own. Only the characters of the app names are
// generated; test_ui checks that every name is covered.
constexpr int kLabelSizes[] = {16, 18, 20};
constexpr const char* kLabelWeights[] = {"Medium", "SemiBold", "Bold"};
constexpr struct {
  const char* name;
  Raster raster;
} kLabelRasters[] = {{"Standard", Raster::Standard}, {"Hinted", Raster::Hinted}, {"Dark", Raster::Dark}};
constexpr const char* kLabelChars = " CEFGJMNPRSTUWacdefhiklmnoprstuvxyz";

std::string labelName(int px, const char* weight, const char* raster) {
  return "kLabel" + std::to_string(px) + weight + raster;
}

std::vector<Spec> allSpecs() {
  std::vector<Spec> v(std::begin(kUiSpecs), std::end(kUiSpecs));
  for (int px : kLabelSizes)
    for (const char* w : kLabelWeights)
      for (const auto& r : kLabelRasters)
        v.push_back({labelName(px, w, r.name), std::string("Inter-") + w + ".ttf", px, kLabelChars, r.raster});
  return v;
}

constexpr int kEllipsis = 0x2026;

// The codepoints of a UTF-8 string, in order. The specs' strings are ours
// and well formed.
std::vector<int> codepoints(const char* s) {
  std::vector<int> out;
  for (const unsigned char* p = reinterpret_cast<const unsigned char*>(s); *p;) {
    int cp = *p, n = 0;
    if (cp >= 0xF0) {
      cp &= 0x07;
      n = 3;
    } else if (cp >= 0xE0) {
      cp &= 0x0F;
      n = 2;
    } else if (cp >= 0xC0) {
      cp &= 0x1F;
      n = 1;
    }
    ++p;
    for (; n > 0 && *p; --n, ++p) cp = (cp << 6) | (*p & 0x3F);
    out.push_back(cp);
  }
  return out;
}

std::vector<unsigned char> readFile(const std::string& path) {
  FILE* f = std::fopen(path.c_str(), "rb");
  if (!f) {
    std::fprintf(stderr, "fontgen: cannot read %s\n", path.c_str());
    std::exit(1);
  }
  std::vector<unsigned char> data;
  unsigned char buf[65536];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) data.insert(data.end(), buf, buf + n);
  std::fclose(f);
  return data;
}

struct OutGlyph {
  int codepoint;
  size_t offset;
  int w, h, left, top, advance64;
};

}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    std::fprintf(stderr, "usage: fontgen FONT_DIR OUT_DIR\n");
    return 2;
  }
  const std::string fontDir = argv[1], outDir = argv[2];

  std::string header =
      "// Generated by tools/fontgen.cpp from Inter 4.1 (SIL Open Font License 1.1,\n"
      "// third_party/inter/LICENSE.txt). Do not edit; run scripts/generate_fonts.sh.\n"
      "#pragma once\n\n#include \"font.h\"\n\nnamespace ui::fonts {\n\n";
  std::string body =
      "// Generated by tools/fontgen.cpp from Inter 4.1 (SIL Open Font License 1.1,\n"
      "// third_party/inter/LICENSE.txt). Do not edit; run scripts/generate_fonts.sh.\n"
      "// Bitmaps are 4-bit coverage, two pixels per byte, high nibble first, rows\n"
      "// padded to whole bytes.\n"
      "#include \"fonts.h\"\n\nnamespace ui::fonts {\nnamespace {\n\n";
  std::string defs;

  FT_Library ft;
  if (FT_Init_FreeType(&ft)) {
    std::fprintf(stderr, "fontgen: FreeType did not start\n");
    return 1;
  }

  for (const Spec& s : allSpecs()) {
    std::vector<unsigned char> ttf = readFile(fontDir + "/" + s.file);
    stbtt_fontinfo info;
    if (!stbtt_InitFont(&info, ttf.data(), stbtt_GetFontOffsetForIndex(ttf.data(), 0))) {
      std::fprintf(stderr, "fontgen: bad font %s\n", s.file.c_str());
      return 1;
    }
    const float scale = stbtt_ScaleForMappingEmToPixels(&info, static_cast<float>(s.px));
    int ascent, descent, lineGap;
    stbtt_GetFontVMetrics(&info, &ascent, &descent, &lineGap);

    FT_Face face = nullptr;
    if (s.raster == Raster::Hinted &&
        (FT_New_Memory_Face(ft, ttf.data(), static_cast<FT_Long>(ttf.size()), 0, &face) ||
         FT_Set_Pixel_Sizes(face, 0, static_cast<FT_UInt>(s.px)))) {
      std::fprintf(stderr, "fontgen: FreeType cannot open %s at %d px\n", s.file.c_str(), s.px);
      return 1;
    }

    std::vector<int> cps;
    if (s.chars) {
      cps = codepoints(s.chars);
    } else {
      for (int c = 32; c < 127; ++c) cps.push_back(c);
      cps.push_back(kEllipsis);
      if (s.extra)
        for (int c : codepoints(s.extra)) cps.push_back(c);
    }
    // findGlyph() searches by codepoint.
    std::sort(cps.begin(), cps.end());
    cps.erase(std::unique(cps.begin(), cps.end()), cps.end());

    std::vector<unsigned char> bits;
    std::vector<OutGlyph> glyphs;
    for (int cp : cps) {
      // Coverage 0..255, row by row, w x h, and the glyph's metrics.
      std::vector<unsigned char> cov;
      OutGlyph g{cp, bits.size(), 0, 0, 0, 0, 0};
      if (s.raster == Raster::Hinted) {
        constexpr FT_Int32 kFlags = FT_LOAD_RENDER | FT_LOAD_TARGET_MONO | FT_LOAD_FORCE_AUTOHINT;
        if (FT_Load_Char(face, static_cast<FT_ULong>(cp), kFlags)) {
          std::fprintf(stderr, "fontgen: FreeType cannot render U+%04X in %s\n", cp, s.file.c_str());
          return 1;
        }
        const FT_GlyphSlot slot = face->glyph;
        const FT_Bitmap& bm = slot->bitmap;
        g.w = static_cast<int>(bm.width);
        g.h = static_cast<int>(bm.rows);
        g.left = slot->bitmap_left;
        g.top = -slot->bitmap_top;
        g.advance64 = static_cast<int>(slot->advance.x);  // 26.6: already 1/64 px
        cov.resize(static_cast<size_t>(g.w) * g.h);
        for (int y = 0; y < g.h; ++y)
          for (int x = 0; x < g.w; ++x) {
            const unsigned char b = bm.buffer[y * bm.pitch + x / 8];
            cov[static_cast<size_t>(y) * g.w + x] = (b & (0x80 >> (x & 7))) ? 255 : 0;
          }
      } else {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&info, cp, &adv, &lsb);
        int x0, y0, x1, y1;
        stbtt_GetCodepointBitmapBox(&info, cp, scale, scale, &x0, &y0, &x1, &y1);
        g.w = x1 - x0;
        g.h = y1 - y0;
        g.left = x0;
        g.top = y0;
        g.advance64 = static_cast<int>(std::lround(adv * scale * 64));
        if (g.w > 0 && g.h > 0) {
          cov.resize(static_cast<size_t>(g.w) * g.h);
          stbtt_MakeCodepointBitmap(&info, cov.data(), g.w, g.h, g.w, scale, scale, cp);
          if (s.raster == Raster::Dark)
            for (unsigned char& c : cov) c = static_cast<unsigned char>(std::min(255, 2 * c));
        }
      }
      if (g.w > 0 && g.h > 0) {
        const int w = g.w, h = g.h;
        const int rowBytes = (w + 1) / 2;
        for (int y = 0; y < h; ++y) {
          for (int xb = 0; xb < rowBytes; ++xb) {
            auto q = [&](int x) -> int {
              if (x >= w) return 0;
              return (cov[static_cast<size_t>(y) * w + x] * 15 + 127) / 255;
            };
            bits.push_back(static_cast<unsigned char>((q(2 * xb) << 4) | q(2 * xb + 1)));
          }
        }
      } else {
        g.w = g.h = 0;
      }
      glyphs.push_back(g);
    }
    if (face) FT_Done_Face(face);

    char line[256];
    body += "const uint8_t " + s.name + "Bits[] = {";
    for (size_t i = 0; i < bits.size(); ++i) {
      if (i % 24 == 0) body += "\n   ";
      std::snprintf(line, sizeof(line), " 0x%02x,", bits[i]);
      body += line;
    }
    if (bits.empty()) body += "0";
    body += "\n};\n";
    body += "const Glyph " + s.name + "Glyphs[] = {\n";
    for (const OutGlyph& g : glyphs) {
      std::snprintf(line, sizeof(line), "    {0x%04x, %zu, %d, %d, %d, %d, %d},\n", g.codepoint, g.offset, g.w, g.h,
                    g.left, g.top, g.advance64);
      body += line;
    }
    body += "};\n\n";

    const int asc = static_cast<int>(std::lround(ascent * scale));
    const int lh = static_cast<int>(std::lround((ascent - descent + lineGap) * scale));
    std::snprintf(line, sizeof(line), "const Font %s = {%sGlyphs, %zu, %sBits, %d, %d, %d};\n", s.name.c_str(),
                  s.name.c_str(), glyphs.size(), s.name.c_str(), s.px, asc, lh);
    defs += line;
    const char* how = s.raster == Raster::Hinted ? ", hinted 1-bit" : s.raster == Raster::Dark ? ", dark cut" : "";
    std::snprintf(line, sizeof(line), "extern const Font %s;  // %s %d px%s\n", s.name.c_str(), s.file.c_str(), s.px,
                  how);
    header += line;
  }
  FT_Done_FreeType(ft);

  // The launcher label options as one table, indexed like the settings.
  const int nSizes = static_cast<int>(std::size(kLabelSizes)), nWeights = static_cast<int>(std::size(kLabelWeights));
  const int nRasters = static_cast<int>(std::size(kLabelRasters));
  char line[256];
  std::snprintf(line, sizeof(line),
                "\n// The launcher label fonts, [size][weight][rendering] in the order of\n"
                "// LabelSize, LabelWeight and LabelRendering (settings.h).\n"
                "extern const Font* const kLabelFonts[%d][%d][%d];\n",
                nSizes, nWeights, nRasters);
  header += line;
  std::snprintf(line, sizeof(line), "\nconst Font* const kLabelFonts[%d][%d][%d] = {\n", nSizes, nWeights, nRasters);
  defs += line;
  for (int px : kLabelSizes) {
    defs += "    {\n";
    for (const char* w : kLabelWeights) {
      defs += "        {";
      for (int r = 0; r < nRasters; ++r)
        defs += "&" + labelName(px, w, kLabelRasters[r].name) + (r + 1 < nRasters ? ", " : "");
      defs += "},\n";
    }
    defs += "    },\n";
  }
  defs += "};\n";

  body += "}  // namespace\n\n" + defs + "\n}  // namespace ui::fonts\n";
  header += "\n}  // namespace ui::fonts\n";

  for (auto [name, text] : {std::pair<const char*, std::string*>{"fonts.h", &header}, {"fonts.cpp", &body}}) {
    const std::string path = outDir + "/" + name;
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f || std::fwrite(text->data(), 1, text->size(), f) != text->size() || std::fclose(f) != 0) {
      std::fprintf(stderr, "fontgen: cannot write %s\n", path.c_str());
      return 1;
    }
    std::printf("wrote %s\n", path.c_str());
  }
  return 0;
}
