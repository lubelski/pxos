// The UI's bitmap fonts: the pixel fonts every screen draws in (fonts.h,
// docs/fonts.md), compiled from the grids in fonts/ by tools/fonts/fontc.cpp
// into font_data.h. 1 bit a pixel. Pure C++.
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

// A kerning pair: `right` drawn `px` px from where it would be after
// `left` (negative is closer), on top of the advance and any tracking.
struct KernPair {
  uint16_t left, right;
  int8_t px;
};

struct Font {
  const Glyph* glyphs;  // sorted by codepoint
  uint16_t count;
  const uint8_t* bits;  // ink, 1 bit a pixel, MSB first, each glyph's rows packed with no padding
  uint8_t ascent;       // from a text box's top to the baseline
  uint8_t lineHeight;   // the font's line
  uint8_t caps;         // the capitals' height, up from the baseline
  uint8_t descent;      // below the baseline to the line's foot: lineHeight - ascent
  const Glyph* fallback;  // what a character the font lacks draws as: the empty box
  const KernPair* kerns;  // sorted by left, then right; nullptr when kernCount is 0
  uint16_t kernCount;
};

// The glyph for a codepoint, or nullptr when the font lacks it.
const Glyph* findGlyph(const Font& f, uint32_t codepoint);

// The letter a Latin letter is built on, one step: "ő" gives "o", "ǖ"
// gives "ü". 0 for a character with none: anything outside Latin-1's
// letters, Latin Extended-A, -B and Extended Additional, and a ligature
// such as "ĳ". Generated from Unicode's decompositions, with a few letters by
// hand (tools/fonts/base_letters.py).
uint32_t baseLetter(uint32_t codepoint);

// What text draws for a codepoint. The font's own glyph when it has one.
// Else, for a letter built on one the font has, that letter's glyph,
// `marked` to draw a mark under it (Surface::text): the first letter the
// font has, following baseLetter() step by step. Else the fallback, the
// empty box. `codepoint` is the character drawn, for kerning.
struct Shown {
  const Glyph* glyph;
  uint32_t codepoint;
  bool marked;
};
Shown shownGlyph(const Font& f, uint32_t codepoint);

// The glyph text draws for a codepoint, as shownGlyph() gives it: a
// substitute measures exactly as its base letter does.
inline const Glyph* drawnGlyph(const Font& f, uint32_t codepoint) { return shownGlyph(f, codepoint).glyph; }

// The kerning between two characters, in pixels: 0 for a pair the font
// does not kern, and for any font without pairs. A substitute (shownGlyph)
// kerns as its base letter.
int kerning(const Font& f, uint32_t left, uint32_t right);

}  // namespace ui
