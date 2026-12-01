// The UI's bitmap fonts: the Palm-like 3x pixel fonts every screen draws
// in (palm3x_fonts.h, docs/fonts.md), compiled from the grids in
// fonts/palm3x/ by tools/palm3x/fontc.cpp. 1 bit a pixel. Pure C++.
#pragma once

#include <cstdint>

namespace ui {

struct Glyph {
  uint16_t codepoint;
  uint32_t offset;   // into Font::bits
  uint8_t w, h;      // bitmap size in pixels
  int16_t left;      // from the pen position to the bitmap's left edge
  int16_t top;       // from the baseline to the bitmap's top edge (negative is up)
  uint16_t advance;  // pen advance in 1/64 px
};

struct Font {
  const Glyph* glyphs;  // sorted by codepoint
  uint16_t count;
  const uint8_t* bits;  // ink, 1 bit a pixel, MSB first, each glyph's rows packed with no padding
  uint8_t ascent;       // from a text box's top to the baseline
  uint8_t lineHeight;   // the font's line
  const Glyph* fallback;  // what a character the font lacks draws as: the empty box
};

// The glyph for a codepoint, or nullptr when the font lacks it.
const Glyph* findGlyph(const Font& f, uint32_t codepoint);
// What text draws for a codepoint: its glyph, else the font's fallback.
inline const Glyph* drawnGlyph(const Font& f, uint32_t codepoint) {
  const Glyph* g = findGlyph(f, codepoint);
  return g ? g : f.fallback;
}

}  // namespace ui
