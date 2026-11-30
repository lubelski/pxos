// Recognising a flick on the device bar's Scroll slot (an experiment, see
// docs/launcher.md): a contact that starts on the slot, moves mostly up or
// down far enough, and lifts soon enough. Pure C++.
//
// The thresholds are first guesses, to be tuned from the device's log
// ("ui: flick ..."). The bar is 80 px tall at the bottom of the screen, so
// a flick down has at most the distance from where it starts to the
// screen's bottom edge (y 799) before the finger leaves the glass; the
// distance is kept small for that.
#pragma once

#include <cstdint>

namespace ui {

constexpr int kFlickMinPx = 24;          // |dy| at least this
constexpr uint32_t kFlickMaxMs = 600;    // contact at most this long
enum class Flick : uint8_t { None, Up, Down };

struct FlickResult {
  Flick flick;
  // Why it was not one: "short" (moved less than kFlickMinPx up or down),
  // "slow" (held longer than kFlickMaxMs), "sideways" (moved more across
  // than up or down); "flick" when it was.
  const char* reason;
};

// From the contact's first and last points and how long it was down. A
// flick up has the finger end higher on the screen (a smaller y).
constexpr FlickResult classifyFlick(int startX, int startY, int endX, int endY, uint32_t heldMs) {
  const int dx = endX - startX, dy = endY - startY;
  const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
  if (ay < kFlickMinPx) return {Flick::None, "short"};
  if (ax > ay) return {Flick::None, "sideways"};
  if (heldMs > kFlickMaxMs) return {Flick::None, "slow"};
  return {dy < 0 ? Flick::Up : Flick::Down, "flick"};
}

constexpr const char* flickName(Flick f) { return f == Flick::Up ? "up" : f == Flick::Down ? "down" : "none"; }

}  // namespace ui
