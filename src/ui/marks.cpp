#include "marks.h"

#include <algorithm>
#include <vector>

namespace ui::marks {

void scrollTrack(Surface& s, int top, int bottom, int ci, const ScrollBarShape& b) {
  const float c = static_cast<float>(ci) + b.arrowCx, w = b.arrowHalfW;
  s.fillTriangle(c, top + b.arrowTip, c + w, top + b.arrowTip + b.arrowH, c - w, top + b.arrowTip + b.arrowH, kBlack);
  const int down = bottom - b.arrowTipDown;
  s.fillTriangle(c - w, down - b.arrowH, c + w, down - b.arrowH, c, down, kBlack);
  const int railTop = top + b.trackIn, railLen = bottom - top - 2 * b.trackIn;
  // Lighter and thinner (owner, 2026-12-01: "the stippled line is a lot.
  // we can use just gray ... make the bar 1/3 or so of the width of the
  // arrow head. the full length of the bar should be a very light gray.
  // the filled in area of the bar should be a medium gray"). Gray4: the
  // track a 2 px line of the lightest gray the panel has. Mono has no
  // gray: the track a 1 px solid line, no dots.
  if (s.gray()) {
    s.fill({ci - 1, railTop, 2, railLen}, kLight);
  } else {
    s.fill({ci, railTop, 1, railLen}, kBlack);
  }
}

void scrollBar(Surface& s, float start, float size, int top, int bottom, int ci, const ScrollBarShape& b) {
  scrollTrack(s, top, bottom, ci, b);
  const int railTop = top + b.trackIn, railLen = bottom - top - 2 * b.trackIn;
  float y = railTop + railLen * start, h = railLen * size;
  if (h < b.thumbMinH && size < 1) {
    y = railTop + (railLen - b.thumbMinH) * start / (1 - size);
    h = static_cast<float>(b.thumbMinH);
  }
  s.fillRoundRect(ci - b.thumbW / 2, y, b.thumbW, h, Corners::all(2), s.gray() ? kDark : kBlack);
}

void lightStipple(Surface& s, const Rect& r) {
  const Rect& clip = s.clip();
  const int x0 = std::max(r.x, clip.x), y0 = std::max(r.y, clip.y);
  const int x1 = std::min(r.right(), clip.right()), y1 = std::min(r.bottom(), clip.bottom());
  if (x1 <= x0 || y1 <= y0) return;
  // What is drawn in `r` is read back from the screen, whose coordinates
  // are the drawing's moved by the shifts.
  const int sx = s.shiftX(), sy = s.shiftY();
  const auto inkAt = [&](int x, int y) {
    return x >= r.x && x < r.right() && y >= r.y && y < r.bottom() && s.at(x + sx, y + sy) != kWhite;
  };
  // Where the background goes, worked out before any of it is drawn, so
  // it is clear of the ink and not of itself.
  const int w = x1 - x0;
  std::vector<uint8_t> clear(static_cast<size_t>(w) * (y1 - y0), 0);
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x) {
      const int px = x + sx, py = y + sy;
      if (!s.gray() && (py % 2 != 0 || (px + py) % 4 != 0)) continue;
      bool near = false;
      for (int dy = -1; dy <= 1 && !near; ++dy)
        for (int dx = -1; dx <= 1 && !near; ++dx) near = inkAt(x + dx, y + dy);
      if (!near) clear[static_cast<size_t>(y - y0) * w + (x - x0)] = 1;
    }
  const uint8_t tone = s.gray() ? kLight : kBlack;
  for (int y = y0; y < y1; ++y)
    for (int x = x0; x < x1; ++x)
      if (clear[static_cast<size_t>(y - y0) * w + (x - x0)]) s.fill({x, y, 1, 1}, tone);
}

}  // namespace ui::marks
