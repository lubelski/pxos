// A card's picture on Home (docs/wxos.md, "Not known until tried"): the
// app's screen made smaller. Three ways, kept side by side for comparing:
//
//   Scaled    the whole screen drawn at full size, averaged down to the
//             card (0.6), and cut at half: plain 1 bit
//   Dithered  the same average, dithered to 1 bit (Atkinson's error
//             diffusion, as the first Macintosh's pictures were)
//   Drawn     the app drawn again at card size, in Mini type
//
// The first two need the screen drawn into a second 480 x 800 tone buffer
// (384,000 bytes) for each card, the third none. Pure C++.
#pragma once

#include <cstdint>
#include <vector>

#include "../ui/gfx.h"

namespace wx {

enum class CardWay : uint8_t { Scaled, Dithered, Drawn };
const char* cardWayName(CardWay w);  // "scaled", "dithered", "drawn"

// Averages a sw x sh picture of tones down to dw x dh, each pixel of the
// result the mean of the source area it covers (parts of pixels counted
// by the part covered).
std::vector<uint8_t> scaleDown(const uint8_t* src, int sw, int sh, int dw, int dh);
// To black and white in place: cut at 128, or with Atkinson's dither.
void cutAtHalf(std::vector<uint8_t>& px);
void ditherAtkinson(std::vector<uint8_t>& px, int w, int h);
// Copies a w x h picture to the surface with its top-left at (x, y), inside
// the surface's clip.
void blit(ui::Surface& s, const std::vector<uint8_t>& px, int w, int h, int x, int y);

}  // namespace wx
