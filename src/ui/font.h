// Bitmap fonts for the UI layer. The glyphs are generated from Inter by
// tools/fontgen.cpp into fonts.h and fonts.cpp. Pure C++.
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
  const uint8_t* bits;  // 4-bit coverage, high nibble first, rows padded to bytes
  uint8_t size;         // pixels per em
  uint8_t ascent;       // from a text box's top to the baseline, as Figma lays out text
  uint8_t lineHeight;   // Figma's "normal" line height
};

// The glyph for a codepoint, or nullptr when the font lacks it.
const Glyph* findGlyph(const Font& f, uint32_t codepoint);

}  // namespace ui
