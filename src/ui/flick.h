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

}  // namespace ui
