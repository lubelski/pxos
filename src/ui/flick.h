// How a contact that lifts somewhere else is read: a flick on a paged
// screen's content (docs/scrolling.md), and the same rules WxOS's shell
// uses. Pure C++.
//
// Decided when the finger lifts, from where it came down, the last point
// the touch controller reported, and how long it was down. The thresholds
// come from the device's log of the device bar's Scroll slot, an
// experiment the bar took with it (docs/without-the-device-bar.md): the
// last point reported before a finger runs off the bottom edge was never
// below about y 782, so a flick toward the glass's edge gets far less
// travel than one away from it.
#pragma once

#include <cstdint>

namespace ui {

constexpr int kFlickUpMinPx = 24;      // a flick up: moved at least this far up
constexpr int kFlickDownMinPx = 8;     // a flick down: moved at least this far down
constexpr int kTapMaxAcrossPx = 16;    // a tap: moved at most this far across
constexpr uint32_t kFlickMaxMs = 600;  // a flick or a tap: down at most this long

// --- A flick or a tap -----------------------------------------------------
//
// A flick up, down, left or right, or a tap, decided on the screen as the
// reader holds it, so up is the reader's up however the device is held.
// The names are from the 5-way navigator the device bar once held
// (docs/navigator.md), whose control these rules read first. A flick
// toward the glass's edge (`shortWay`) needs only kFlickDownMinPx, the
// others kFlickUpMinPx; content and WxOS pass None, so every way needs
// kFlickUpMinPx.
enum class NavMove : uint8_t { None, Up, Down, Left, Right, Go };

struct NavResult {
  NavMove move;
  // Which rule decided it, for the log:
  //   "flick"  moved far enough along its longer axis that way
  //   "tap"    moved at most kTapMaxAcrossPx either way: Go
  //   "short"  moved more than a tap, less than a flick
  //   "slow"   down longer than kFlickMaxMs
  const char* reason;
};

// From the contact's first and last points and how long it was down, on
// the screen as held; `shortWay` is the direction toward the glass's edge,
// or None.
constexpr NavResult classifyNav(int startX, int startY, int endX, int endY, uint32_t heldMs, NavMove shortWay) {
  const int dx = endX - startX, dy = endY - startY;
  const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
  if (heldMs > kFlickMaxMs) return {NavMove::None, "slow"};
  // The longer axis says which way; ties go to up and down.
  const NavMove way = ax > ay ? (dx < 0 ? NavMove::Left : NavMove::Right) : (dy < 0 ? NavMove::Up : NavMove::Down);
  const int travel = ax > ay ? ax : ay;
  const int need = way == shortWay ? kFlickDownMinPx : kFlickUpMinPx;
  if (travel >= need) return {way, "flick"};
  if (ax <= kTapMaxAcrossPx && ay <= kTapMaxAcrossPx) return {NavMove::Go, "tap"};
  return {NavMove::None, "short"};
}

constexpr const char* navMoveName(NavMove m) {
  return m == NavMove::Up      ? "up"
         : m == NavMove::Down  ? "down"
         : m == NavMove::Left  ? "left"
         : m == NavMove::Right ? "right"
         : m == NavMove::Go    ? "go"
                               : "none";
}

// --- Flicks on a paged screen's content (docs/scrolling.md) ----------------
//
// Wherever a screen draws its scroll bar, a flick up or down on what it
// shows turns a page: up shows the next page, as the content follows the
// finger (WxOS's way, docs/wxos.md "Paging"); down the one before. A
// contact there does nothing as it comes down, so that a flick does not
// also tap the row under it: it is decided when the finger lifts, by the
// rules of classifyNav() with no short direction, since content sits clear
// of the glass's edge (24 px either way, more up or down than across, at
// most kFlickMaxMs). One that stays within kTapMaxAcrossPx of where it came
// down is a tap there, taken when it lifts, or once it has kept still for
// kContentRestMs if that comes first, so a slow press is not left waiting.

constexpr uint32_t kContentRestMs = 200;  // kept still this long: a tap, taken then

// From the contact's first and last points and how long it was down;
// `wandered` says it went further than a tap's reach on the way. Reasons,
// for the log: classifyNav()'s, and "wandered" for one that came back to
// where it began.
constexpr NavResult classifyContent(int startX, int startY, int endX, int endY, uint32_t heldMs, bool wandered) {
  const int dx = endX - startX, dy = endY - startY;
  const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
  // A still finger is a tap however long it stayed.
  if (!wandered && ax <= kTapMaxAcrossPx && ay <= kTapMaxAcrossPx) return {NavMove::Go, "tap"};
  const NavResult r = classifyNav(startX, startY, endX, endY, heldMs, NavMove::None);
  if (r.move == NavMove::Go) return {NavMove::None, "wandered"};
  return r;
}

// A contact on content, from its touch-down to its lift. The App says where
// it may begin (App::beginContentFlick()) and does what it turns out to be.
class ContentFlick {
 public:
  bool on() const { return on_; }
  // Its tap or its flick is still to come.
  bool waiting() const { return on_ && !tapped_; }
  bool tapped() const { return tapped_; }
  bool wandered() const { return wandered_; }
  void down(int x, int y, uint32_t nowMs, int page) {
    *this = ContentFlick();
    on_ = true;
    startX_ = x;
    startY_ = y;
    downMs_ = nowMs;
    page_ = page;
  }
  void move(int x, int y) {
    if (!on_) return;
    const int dx = x - startX_, dy = y - startY_;
    if (dx > kTapMaxAcrossPx || dx < -kTapMaxAcrossPx || dy > kTapMaxAcrossPx || dy < -kTapMaxAcrossPx) wandered_ = true;
  }
  // True once, when a finger that has kept still has been down long enough
  // to be a tap now.
  bool takeRest(uint32_t nowMs) {
    if (!on_ || tapped_ || wandered_ || restTaken_ || nowMs - downMs_ < kContentRestMs) return false;
    return restTaken_ = true;
  }
  // Its tap has been taken: its lift does nothing.
  void tap() { tapped_ = true; }
  void off() { on_ = false; }

  int startX() const { return startX_; }
  int startY() const { return startY_; }
  int page() const { return page_; }
  uint32_t downMs() const { return downMs_; }

 private:
  bool on_ = false, wandered_ = false, restTaken_ = false, tapped_ = false;
  int startX_ = 0, startY_ = 0, page_ = 0;
  uint32_t downMs_ = 0;
};

}  // namespace ui
