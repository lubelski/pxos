// What a contact on the device bar's Scroll slot does (an experiment, see
// docs/launcher.md): a flick up pages up and a flick down pages down; a tap
// on the slot's upper half pages up and on its lower half pages down, as
// the icon's two triangles show. Pure C++.
//
// Decided when the finger lifts, from where it came down, the last point
// the touch controller reported, and how long it was down. The thresholds
// come from the device's log ("ui: flick ..."). Upright the bar is 80 px
// tall at the bottom of the screen, and the last point reported before a
// finger runs off the bottom edge has never been below about y 782, so a
// flick down that starts on the bar showed only 8 to 38 px of travel there,
// where a flick up has the whole screen. So a flick down needs far less
// travel than a flick up. The same two thresholds hold turned, where the
// bar is a vertical strip: its bottom slot meets the screen's edge in the
// same way, and the other slots lose nothing by it.
#pragma once

#include <cstdint>

namespace ui {

constexpr int kFlickUpMinPx = 24;      // a flick up: moved at least this far up
constexpr int kFlickDownMinPx = 8;     // a flick down: moved at least this far down
constexpr int kTapMaxAcrossPx = 16;    // a tap: moved at most this far across
constexpr uint32_t kFlickMaxMs = 600;  // a flick or a tap: down at most this long
enum class Flick : uint8_t { None, Up, Down };

struct FlickResult {
  Flick flick;
  // Which rule decided it, for the log:
  //   "flick"      moved far enough up or down, and more up or down than across
  //   "tap_upper"  too short for a flick; came down on the slot's upper half
  //   "tap_lower"  the same, on its lower half (the middle row counts as lower)
  //   "sideways"   moved more across than up or down, or too far across for a tap
  //   "slow"       down longer than kFlickMaxMs
  const char* reason;
};

// From the contact's first and last points, how long it was down, and the
// y of the slot's middle, all on the screen as the reader holds it. Up is
// toward a smaller y.
constexpr FlickResult classifyFlick(int startX, int startY, int endX, int endY, uint32_t heldMs, int slotMiddleY) {
  const int dx = endX - startX, dy = endY - startY;
  const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
  if (heldMs > kFlickMaxMs) return {Flick::None, "slow"};
  if (dy <= -kFlickUpMinPx || dy >= kFlickDownMinPx) {
    if (ax > ay) return {Flick::None, "sideways"};
    return {dy < 0 ? Flick::Up : Flick::Down, "flick"};
  }
  // Too short to be a flick: a tap, on the half the finger came down on.
  if (ax > kTapMaxAcrossPx) return {Flick::None, "sideways"};
  return startY < slotMiddleY ? FlickResult{Flick::Up, "tap_upper"} : FlickResult{Flick::Down, "tap_lower"};
}

constexpr const char* flickName(Flick f) { return f == Flick::Up ? "up" : f == Flick::Down ? "down" : "none"; }

// --- The 5-way navigator (docs/navigator.md) --------------------------------
//
// A contact on the Navigator layout's square control: a flick up, down,
// left or right moves the focus; a tap anywhere on it is Go. Its edges take
// no taps of their own (owner's round 2: flicks and a middle tap). Decided
// when the finger lifts, as a Scroll slot's contact is, on the screen as
// the reader holds it, so up is the reader's up however the device is held.
//
// The control sits in the middle of the bar, against the screen's edge
// where the bar is (the device's bottom edge). A flick toward that edge
// runs off the glass after a few pixels, for the reason a flick down on a
// Scroll slot gets little travel (above): so that one direction needs only
// kFlickDownMinPx, and the other three, which have the screen or the bar
// before them, kFlickUpMinPx. Upright that edge is below (down is short);
// turned right edge up it is the reader's right; right edge down, the
// reader's left. Left and right had never been measured when these were
// set: the device's log ("ui: nav ...") is how to tune them.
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
// the screen as held; `shortWay` is the direction toward the screen's edge
// the bar sits on (Down upright).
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

}  // namespace ui
