// WxOS's five type sizes (docs/wxos.md, "Type"), each drawn for now in the
// nearest PxOS font. The design's line heights stay the layout's; a
// stand-in font is placed in a line by its capitals (capsTop()), so the
// screens keep their spacing when the real 1-bit fonts are drawn.
//
//   Display  64 px  Digits Medium (a 58 px line, figures and a few marks only)
//   Title    32 px  Classic Bold (33 px)
//   Main     28 px  Classic Standard, and Bold (33 px)
//   Small    22 px  Compact Standard and Bold (22 px)
//   Mini     18 px  Glance (16 px: a-z, A-Z, 0-9 and a little punctuation)
//
// Fixed fonts, not PxOS's default font (Preferences > Text): WxOS has no
// choice of family. Pure C++.
#pragma once

#include "../ui/font_data.h"
#include "../ui/gfx.h"

namespace wx::type {

constexpr int kDisplayLine = 64, kTitleLine = 32, kMainLine = 28, kSmallLine = 22, kMiniLine = 18;

inline const ui::Font& display() { return ui::fonts::kDigitsMedium; }
inline const ui::Font& title() { return ui::fonts::classic::kBold; }
inline const ui::Font& main() { return ui::fonts::classic::kStandard; }
inline const ui::Font& mainBold() { return ui::fonts::classic::kBold; }
inline const ui::Font& small() { return ui::fonts::compact::kStandard; }
inline const ui::Font& smallBold() { return ui::fonts::compact::kBold; }
inline const ui::Font& mini() { return ui::fonts::kGlance; }

// The top of font `f`'s line that puts its capitals in the middle of the
// band from `y`, `h` tall.
constexpr int capsTop(const ui::Font& f, int y, int h) { return y + (h - f.caps + 1) / 2 + f.caps - f.ascent; }

}  // namespace wx::type
