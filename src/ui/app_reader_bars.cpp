// What is over and beside a book's page (docs/reader.md): the side keys,
// in its margins, which turn it.
#include "app.h"

namespace ui {

namespace {

// The side keys: on each side a short one that goes back over a long one
// that goes on, in a page kKeyPageH tall, as the design has them. In a page
// of another height, as far down it.
constexpr int kKeyW = 12, kKeyPageH = 788;
constexpr int kBackY = 270, kBackH = 100, kNextY = 402, kNextH = 218;
// A touch is on one this far in from the screen's edge, and past its ends.
constexpr int kKeyReach = 60, kKeyPast = 8;
constexpr int kKeyRadius = 5;

}  // namespace

// The page's part of the screen, in the area's coordinates.
Rect App::readerPageRect() const {
  if (fullScreen()) return fullScreenRect();
  const int top = layout().titleH();
  return {0, top, area().w, contentBottom() - top};
}

Rect App::readerKeyRect(bool left, bool next) const {
  const Rect p = readerPageRect();
  const int y = (next ? kNextY : kBackY) * p.h / kKeyPageH, h = (next ? kNextH : kBackH) * p.h / kKeyPageH;
  return {left ? p.x : p.right() - kKeyW, p.y + y, kKeyW, h};
}

int App::readerKeyAt(int x, int y) const {
  if (readerSideKeys() == SideKeys::Off) return 0;
  // From the screen's edge, so over the black border, but not over the
  // device bar.
  const Rect p = readerPageRect();
  const chrome::Insets border = chrome::heldBorder(settings_.border, orientation());
  const bool full = fullScreen();
  const int l = full || orientation() != Orientation::RightEdgeDown ? border.left : 0;
  const int r = full || orientation() != Orientation::RightEdgeUp ? border.right : 0;
  if (x >= p.x - l + kKeyReach && x < p.right() + r - kKeyReach) return 0;
  const Rect back = readerKeyRect(true, false), next = readerKeyRect(true, true);
  if (y < back.y - kKeyPast || y >= next.bottom() + kKeyPast) return 0;
  return y < (back.bottom() + next.y) / 2 ? -1 : +1;
}

void App::drawReaderKeys(Surface& s) const {
  const SideKeys look = readerSideKeys();
  if (look == SideKeys::Off) return;
  for (const bool left : {true, false})
    for (const bool next : {false, true}) {
      const Rect k = readerKeyRect(left, next);
      if (look == SideKeys::Outline) {
        // Open at the page's edge, past which nothing is drawn.
        s.strokeRoundRect(left ? k.x - kKeyW : k.x, k.y, 2 * kKeyW, k.h, Corners::all(kKeyRadius), 1, kBlack);
      } else {
        // Its inner side alone, every other pixel.
        const Rect edge = {left ? k.right() - 1 : k.x, k.y + kKeyRadius, 1, k.h - 2 * kKeyRadius};
        if (s.gray()) {
          s.fill(edge, kLight);
        } else {
          s.checker(edge, kBlack, kWhite);
        }
      }
      // A chevron in its middle.
      const int cx = left ? k.x + kKeyW / 2 - 1 : k.right() - kKeyW / 2, cy = k.y + k.h / 2;
      for (int d = -4; d <= 4; ++d) {
        const int out = 4 - (d < 0 ? -d : d);
        s.fill({next ? cx - 2 + out : cx + 1 - out, cy + d, 2, 1}, kBlack);
      }
    }
}

}  // namespace ui
