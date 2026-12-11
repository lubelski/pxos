// Scrolling by dragging near the right edge (docs/scrolling.md): what a
// touch in the strip there is, which page a drag is at, and the wide bar's
// parts. Pure C++. The App says where there is a strip, turns the page and
// draws the bar (app_scroll.cpp).
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>

#include "gfx.h"

namespace ui {

// --- To tune -----------------------------------------------------------------------

// The touch.
constexpr int kScrollStripW = 44;        // the strip's width, from the area's right edge
constexpr int kScrollDragPx = 12;        // a drag: moved this far, more up or down than across
constexpr uint32_t kScrollRestMs = 250;  // or down this long: the bar shows, at the page showing
constexpr int kScrollSlideOffPx = 44;    // this far left of the bar, lifting turns no page
constexpr int kScrollStickPx = 4;        // past a page's end before the next is taken ...
constexpr int kScrollStickPagePx = 16;   // ... where each page is at least this tall
constexpr uint32_t kScrollShowMs = 120;  // a drag this long shows the bar
// A step waits while the finger is only passing. Where it is headed is where
// it is, and as far again as it would go at its speed in the time a refresh
// takes; a step that it would be gone from by then is not drawn yet.
constexpr int kScrollSpeedMs = 60;       // its speed is over this long
constexpr int kScrollAheadMs = 400;      // where it is headed is this far on
constexpr int kScrollNearPx = 50;        // no further than half a page or this: it has settled
constexpr uint32_t kScrollSettleMs = 50;  // a step that waited is drawn once it has for this long
constexpr uint32_t kScrollHoldMs = 600;  // and a step waits no longer than this
constexpr uint32_t kScrollDropMs = 30000;  // a touch this long with no word of it is over
// The wide bar, white at the area's right edge.
constexpr int kWideBarW = 76;
constexpr int kWideBarLineW = 2;         // the black line down its left, outside it
constexpr int kWideBarMiddle = kWideBarW / 2;  // how far in its track and arrows are, behind the handle
constexpr int kWideBarGap = 5;           // white on both sides of the handle and its caret
constexpr int kWideBarEnds = 3;          // white above the first page's handle, and below the last's
constexpr int kScrollHandleMinH = 100;   // where a page is less than this, the caret shows its place
constexpr int kScrollHandleRadius = 6;
constexpr int kScrollOutlineW = 3;       // black, round the handle and the caret together
constexpr int kScrollCaretW = 10;        // how far it stands out; it is twice that tall
constexpr int kScrollCaretEnds = 17;     // its middle is at least this far from the handle's ends
constexpr int kScrollGripW = 24;         // three lines in the handle's middle
constexpr int kScrollGripLineH = 3;
constexpr int kScrollGripPitch = 9;
// The thin bar's thumb is at least this tall (chrome.cpp).
constexpr int kScrollThumbMinH = 12;

// --- The wide bar ------------------------------------------------------------------

struct WideBar {
  Rect all;     // the line too
  Rect line;    // down its left
  int middle;   // its track's and its arrows'
  Rect handle;  // as tall as a page's part of the bar, or easy to see beside a finger
  Rect caret;   // the box of the one on its right, at the middle of the page's part; or empty
};

// Page `page` of `pages`' bar, in an area `areaW` wide, from `top` to `bottom`.
constexpr WideBar wideBar(int areaW, int top, int bottom, int page, int pages) {
  const int x = areaW - kWideBarW, h = bottom - top, n = std::max(pages, 1);
  const int first = top + kWideBarEnds, room = h - 2 * kWideBarEnds;
  const int middle = first + (2 * page + 1) * room / (2 * n);
  const bool caret = room < kScrollHandleMinH * n;
  const int handleH = caret ? std::min(room, kScrollHandleMinH) : (room + n / 2) / n;
  const int handleY = std::clamp(middle - handleH / 2, first, first + room - handleH);
  const int caretY = std::clamp(middle, first + kScrollCaretEnds, first + room - kScrollCaretEnds);
  const int caretW = caret ? kScrollCaretW : 0;
  const int handleW = kWideBarW - 2 * kWideBarGap - caretW;
  const int handleX = x + kWideBarGap, lineX = x - kWideBarLineW;
  return {{lineX, top, kWideBarW + kWideBarLineW, h},
          {lineX, top, kWideBarLineW, h},
          x + kWideBarMiddle,
          {handleX, handleY, handleW, handleH},
          {handleX + handleW, caretY - caretW, caretW, 2 * caretW}};
}

// The page whose part of the bar `y` is beside, the first or the last past
// its ends. `at`, the page it was at, is kept a few pixels past its part.
constexpr int scrollPageAt(int y, int top, int bottom, int pages, int at) {
  const int h = bottom - top;
  if (pages <= 1 || h <= 0) return 0;
  const int page = std::clamp((y - top) * pages / h, 0, pages - 1);
  if (page == at || h / pages < kScrollStickPagePx) return page;
  const bool near = y >= top + h * at / pages - kScrollStickPx && y < top + h * (at + 1) / pages + kScrollStickPx;
  return near ? at : page;
}

// --- The touch ---------------------------------------------------------------------

// A touch that came down in the strip, in the area's coordinates. It waits,
// since a touch that lifts there is a tap, until it has moved far enough up
// or down to be a drag, or has been down for so long that it is no tap. That
// is a drag too, which stays at the page showing until it has moved as far.
class ScrollDrag {
 public:
  enum class State : uint8_t { Off, Waiting, Dragging };

  bool on() const { return state_ != State::Off; }
  bool dragging() const { return state_ == State::Dragging; }
  void down(int x, int y, uint32_t nowMs, int areaW, int top, int bottom, int page, int pages) {
    *this = ScrollDrag();
    state_ = State::Waiting;
    x_ = x;
    startY_ = y_ = y;
    startX_ = x;
    downMs_ = heardMs_ = nowMs;
    places_[0] = {nowMs, y};
    placeCount_ = 1;
    areaW_ = areaW;
    top_ = top;
    bottom_ = bottom;
    from_ = target_ = page;
    pages_ = pages;
  }
  // The same along a line of `pages` px that starts at `top`: a book's
  // (docs/reader.md). A page is a pixel, and `stops`, which outlives the
  // touch, is where each is taken to: itself, or one near it. The touch is
  // slid off once `x` is less than `off`.
  void downOnLine(int x, int y, uint32_t nowMs, int off, int top, int page, int pages, const int16_t* stops) {
    down(x, y, nowMs, off + kWideBarW + kScrollSlideOffPx, top, top + pages, page, pages);
    stops_ = stops;
  }
  void off() { state_ = State::Off; }

  void move(int x, int y, uint32_t nowMs) {
    if (!on()) return;
    if (x != x_ || y != y_) heardMs_ = nowMs;
    if (y != y_) places_[placeCount_++ % kPlaces] = {nowMs, y};
    x_ = x;
    y_ = y;
    if (!follows_) {
      const int dx = std::abs(x - startX_), dy = std::abs(y - startY_);
      if (dy < kScrollDragPx || dy <= dx) return;
      if (state_ == State::Waiting) dragMs_ = nowMs;
      state_ = State::Dragging;
      follows_ = true;
    }
    const int target = slidOff() ? from_ : stops_ ? stopAt(y) : scrollPageAt(y, top_, bottom_, pages_, target_);
    if (target != target_) ++passed_;
    target_ = target;
  }

  // It has been down for a while. True when this made it a drag.
  bool rest(uint32_t nowMs) {
    if (state_ != State::Waiting || nowMs - downMs_ < kScrollRestMs) return false;
    state_ = State::Dragging;
    dragMs_ = nowMs;
    return rested_ = true;
  }

  // The bar, at the page last drawn, is out of date, and there is to be one.
  bool due(uint32_t nowMs) const {
    return dragging() && target_ != drawn_ && (drawn_ >= 0 || rested_ || nowMs - dragMs_ >= kScrollShowMs);
  }
  // The finger has slowed or stopped where it is, as far as a refresh goes.
  // One that keeps still says nothing, so its last place is its place now.
  bool settled(uint32_t nowMs) const {
    if (slidOff() || !follows_) return true;
    const int ahead = std::abs(movedLately(nowMs)) * kScrollAheadMs / kScrollSpeedMs;
    return ahead <= std::max((bottom_ - top_) / pages_ / 2, kScrollNearPx);
  }
  // Asked when the panel is free: a step is to be drawn now. One that is
  // due and not drawn is being held, from the first time this says so.
  bool ready(uint32_t nowMs) {
    if (!due(nowMs)) {
      endHold(nowMs);
      return false;
    }
    const bool calm = settled(nowMs);
    if (!holding_) {
      if (calm) return true;
      holding_ = true;
      ++holds_;
      holdFromMs_ = nowMs;
    }
    // A finger that turns back is slow for a moment, and one that has slowed
    // is often about to lift.
    if (!calm || !calm_) calmFromMs_ = nowMs;
    calm_ = calm;
    return (calm && nowMs - calmFromMs_ >= kScrollSettleMs) || nowMs - holdFromMs_ >= kScrollHoldMs;
  }
  // It is being drawn now; from then on the bar is shown. How long it was held.
  uint32_t draw(uint32_t nowMs) {
    const uint32_t held = endHold(nowMs);
    drawn_ = target_;
    ++steps_;
    return held;
  }
  // No step is held any longer.
  uint32_t endHold(uint32_t nowMs) {
    const uint32_t held = holding_ ? nowMs - holdFromMs_ : 0;
    heldMs_ += held;
    holding_ = calm_ = false;
    return held;
  }
  bool shown() const { return dragging() && drawn_ >= 0; }
  // No word of it for so long that its lift was missed.
  bool lost(uint32_t nowMs) const { return on() && nowMs - heardMs_ >= kScrollDropMs; }

  int startX() const { return startX_; }
  int startY() const { return startY_; }
  int movedY() const { return y_ - startY_; }
  int from() const { return from_; }
  int target() const { return target_; }
  int pages() const { return pages_; }
  int passed() const { return passed_; }  // how often the target changed
  int steps() const { return steps_; }    // how often the bar was drawn
  int holds() const { return holds_; }    // how often a step was held
  uint32_t heldMs() const { return heldMs_; }  // and for how long in all
  int top() const { return top_; }
  int bottom() const { return bottom_; }
  int areaW() const { return areaW_; }
  uint32_t downMs() const { return downMs_; }
  uint32_t dragMs() const { return dragMs_; }
  WideBar bar() const { return wideBar(areaW_, top_, bottom_, target_, pages_); }

 private:
  struct Place {
    uint32_t ms = 0;
    int y = 0;
  };
  static constexpr int kPlaces = 32;  // more than the touch controller gives in kScrollSpeedMs

  // A finger that keeps still still wavers by a pixel, which is no move.
  int stopAt(int y) {
    const int px = std::clamp(y - top_, 0, pages_ - 1);
    if (std::abs(px - stopPx_) > 1) stopPx_ = px;
    return stops_[stopPx_];
  }
  bool slidOff() const { return x_ < areaW_ - kWideBarW - kScrollSlideOffPx; }
  // How far down it has moved in the last kScrollSpeedMs.
  int movedLately(uint32_t nowMs) const {
    int from = y_;
    for (int i = placeCount_ - 1; i >= 0 && i >= placeCount_ - kPlaces; --i) {
      from = places_[i % kPlaces].y;
      if (nowMs - places_[i % kPlaces].ms >= static_cast<uint32_t>(kScrollSpeedMs)) break;
    }
    return y_ - from;
  }

  State state_ = State::Off;
  bool rested_ = false;   // it became a drag by keeping still
  bool follows_ = false;  // its page is the finger's
  int startX_ = 0, startY_ = 0, x_ = 0, y_ = 0;
  int areaW_ = 0, top_ = 0, bottom_ = 0;
  int from_ = 0, target_ = 0, pages_ = 1;
  int drawn_ = -1;  // the page the bar was last drawn at, or none yet
  int passed_ = 0, steps_ = 0;
  uint32_t downMs_ = 0, dragMs_ = 0, heardMs_ = 0;
  const int16_t* stops_ = nullptr;
  int stopPx_ = -10;
  Place places_[kPlaces];  // where it has been, the oldest written over
  int placeCount_ = 0;
  bool holding_ = false;  // a step is due, and the panel free, and it is not drawn yet
  int holds_ = 0;
  bool calm_ = false;     // and the finger has settled since
  uint32_t holdFromMs_ = 0, calmFromMs_ = 0, heldMs_ = 0;
};

}  // namespace ui
