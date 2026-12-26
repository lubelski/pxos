#include "draw.h"

#include <algorithm>

namespace picture {

void draw(ui::Surface& s, const Bitmap& b, int x, int y, bool turned) {
  if (b.empty()) return;
  const ui::Rect& clip = s.clip();
  const int j0 = std::max(0, clip.y - y), j1 = std::min(b.h, clip.bottom() - y);
  const int i0 = std::max(0, clip.x - x), i1 = std::min(b.w, clip.right() - x);
  if (i0 >= i1) return;
  constexpr int kChunk = 64;
  uint8_t run[kChunk];
  const uint8_t flip = turned ? 255 : 0;
  for (int j = j0; j < j1; ++j)
    for (int i = i0; i < i1; i += kChunk) {
      const int n = std::min(kChunk, i1 - i);
      for (int k = 0; k < n; ++k) run[k] = static_cast<uint8_t>(b.tone(i + k, j) ^ flip);
      s.tones(x + i, y + j, run, n);
    }
}

}  // namespace picture
