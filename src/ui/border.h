// The black border along the panel's four edges (docs/display.md, "The
// black border"): each edge Off, 4, 8 or 12 px wide (Settings::border),
// set in PxOS's Preferences > Display and in WxOS's device menu. Both
// shells lay their screens out inside it, so nothing is drawn under it,
// and draw it last. Shared by PxOS's chrome (chrome.h) and WxOS's shell
// (src/wx/), which does not include chrome.h. Pure C++.
#pragma once

#include "gfx.h"
#include "settings.h"

namespace ui {

// The border's widths on the sides of the screen as held. The edges are
// the panel's, so each keeps its width when the screen turns: right edge
// up, the device's right edge is the reader's top and its bottom edge,
// with the bar, the reader's right (orientation.h).
struct Insets {
  int top = 0, bottom = 0, left = 0, right = 0;
  constexpr bool operator==(const Insets& o) const {
    return top == o.top && bottom == o.bottom && left == o.left && right == o.right;
  }
};
constexpr Insets heldBorder(const Border& b, Orientation o) {
  const int t = b.width(Edge::Top), bo = b.width(Edge::Bottom), l = b.width(Edge::Left), r = b.width(Edge::Right);
  return o == Orientation::Upright       ? Insets{t, bo, l, r}
         : o == Orientation::RightEdgeUp ? Insets{r, l, t, bo}
                                         : Insets{l, r, bo, t};
}
// The whole screen as held inside the border: what PxOS's full-screen
// apps (the Reader's page) and every WxOS screen lay out in. Upright
// 480 x 800 with no border, turned 800 x 480.
constexpr Rect borderedScreenRect(Orientation o, const Border& b) {
  const Insets in = heldBorder(b, o);
  const int w = turned(o) ? kScreenH : kScreenW, h = turned(o) ? kScreenW : kScreenH;
  return {in.left, in.top, w - in.left - in.right, h - in.top - in.bottom};
}
// Draws the border: each side of the screen as held its width of black,
// in the screen's coordinates (no shift).
inline void blackBorder(Surface& s, const Insets& in) {
  const int w = s.width(), h = s.height();
  if (in.top) s.fill({0, 0, w, in.top}, kBlack);
  if (in.bottom) s.fill({0, h - in.bottom, w, in.bottom}, kBlack);
  if (in.left) s.fill({0, 0, in.left, h}, kBlack);
  if (in.right) s.fill({w - in.right, 0, in.right, h}, kBlack);
}

}  // namespace ui
