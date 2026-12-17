// Marks that more than one shell draws (PxOS's chrome.h, WxOS's src/wx/):
// the thin scroll bar and the light stipple. Each shell keeps its own
// geometry for them; the drawing is here once. Pure C++.
#pragma once

#include "gfx.h"

namespace ui::marks {

// The thin scroll bar's shape: an arrowhead at each end, a rail between
// them and a thumb on the rail. All in px from the bar's ends and middle.
struct ScrollBarShape {
  float arrowHalfW;  // half the arrowhead's width
  int arrowTip;      // from the bar's top to the upper arrowhead's tip
  int arrowTipDown;  // from the bar's bottom to the lower one's
  int arrowH;        // the arrowhead's height, tip to base
  float arrowCx;     // the arrowheads' middle, from the rail's pixel's left edge
  int trackIn;       // from the bar's ends to the rail's
  int thumbW;
  int thumbMinH;     // a page of a long list is still a thumb this tall
};

// The arrowheads and the rail of a bar between `top` and `bottom` whose
// rail is the 1 px column `ci`. Mono: a 1 px black rail. Gray4: a 2 px
// rail of the lightest gray.
void scrollTrack(Surface& s, int top, int bottom, int ci, const ScrollBarShape& shape);
// The same with a thumb covering `size` of the rail from `start`
// (fractions of 1): black in Mono, the dark gray in Gray4.
void scrollBar(Surface& s, float start, float size, int top, int bottom, int ci, const ScrollBarShape& shape);

// A light background over `r`, around what is already drawn there: in
// Mono a dot where the screen's y is even and x + y a multiple of 4 (one
// pixel in eight), in Gray4 light gray. It is kept 1 px clear of anything
// not white in `r` (text, marks), so it never touches them. Draw it after
// what it lies under.
void lightStipple(Surface& s, const Rect& r);

}  // namespace ui::marks
