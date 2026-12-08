// The focus the 5-way navigator moves (docs/navigator.md): which item of a
// screen's page is focused, and where a move takes it. Pure C++.
//
// A screen that takes focus gives its page's items in reading order, laid
// out `cols` across (the launcher's grid; 1 for a list). A move goes to
// the next item that way in the same row or column, or stops when there is
// none: right at a row's end and down into a shorter row stop, and nothing
// wraps (the coordinator's default for v1). Down from the page's last row
// carries on to the next page, and up from its first row to the previous
// one (owner, round 1, 4c: A), when there is one.
//
// Only the launcher and the Memos and Tasks lists take focus in v1. A
// dialog's buttons or another app's items join by giving their items the
// same way; a layout that is not a grid would give its own step function.
#pragma once

#include "flick.h"
#include "gfx.h"

namespace ui {

// How far the focus block stays from the screen's edges (owner's choice,
// round 3: 8 px). The grid does not move; the block is drawn smaller,
// equally on both sides, so it stays centered on its item.
constexpr int kFocusEdgeGap = 8;
// The block's corner radius (owner, round 1: "a few px of rounding").
constexpr float kFocusRadius = 3;

struct FocusStep {
  enum Kind : uint8_t { Stop, To, PrevPage, NextPage } kind;
  // To: the item. PrevPage and NextPage: the column to land in.
  int index;
};

// Where `m` (Up, Down, Left or Right) takes the focus from item `index` of
// `count` on a page `cols` across. `prev` and `next`: there is a page
// before or after this one.
constexpr FocusStep focusStep(int index, int count, int cols, NavMove m, bool prev, bool next) {
  if (cols < 1 || index < 0 || index >= count) return {FocusStep::Stop, index};
  const int col = index % cols, row = index / cols, lastRow = (count - 1) / cols;
  switch (m) {
    case NavMove::Right:
      return col + 1 < cols && index + 1 < count ? FocusStep{FocusStep::To, index + 1} : FocusStep{FocusStep::Stop, index};
    case NavMove::Left:
      return col > 0 ? FocusStep{FocusStep::To, index - 1} : FocusStep{FocusStep::Stop, index};
    case NavMove::Down:
      if (index + cols < count) return {FocusStep::To, index + cols};
      if (row == lastRow && next) return {FocusStep::NextPage, col};
      return {FocusStep::Stop, index};
    case NavMove::Up:
      if (row > 0) return {FocusStep::To, index - cols};
      if (prev) return {FocusStep::PrevPage, col};
      return {FocusStep::Stop, index};
    default:
      return {FocusStep::Stop, index};
  }
}

// The item a page move lands on, on a page of `count` items `cols` across:
// coming down, column `col` of its first row; coming up, of its last row;
// the row's last item when it is shorter.
constexpr int focusOnPage(FocusStep::Kind k, int col, int count, int cols) {
  if (count <= 0 || cols < 1) return -1;
  const int rowStart = k == FocusStep::PrevPage ? (count - 1) / cols * cols : 0;
  const int i = rowStart + col;
  return i < count ? i : count - 1;
}

// The focus block for an item whose own block is `r`, kept kFocusEdgeGap
// from the edges of `screen` (both in the same coordinates): where it
// would come closer, it is narrowed or shortened by the same amount on
// both sides, so it stays centered on the item (owner, round 3: "ensure
// that the selection graphic is symmetric over the icon").
constexpr Rect focusBlock(const Rect& r, const Rect& screen) {
  const int left = r.x - screen.x, right = screen.right() - r.right();
  const int top = r.y - screen.y, bottom = screen.bottom() - r.bottom();
  const int inX = kFocusEdgeGap - (left < right ? left : right);
  const int inY = kFocusEdgeGap - (top < bottom ? top : bottom);
  const int dx = inX > 0 ? inX : 0, dy = inY > 0 ? inY : 0;
  return {r.x + dx, r.y + dy, r.w - 2 * dx, r.h - 2 * dy};
}

}  // namespace ui
