// How the device is held, and the one transform between what the reader
// sees and the panel and touch controller underneath (docs/orientation.md).
// Pure C++, constexpr, so the host tests can check every corner.
//
// Three coordinate systems:
//   - portrait: the device upright, 480 x 800, x to the right, y down. The
//     GT911 reports touch in it (FreeInk's X4 Pro profile swaps and flips
//     the raw axes so), and the UI drew in it before the turned layouts.
//   - panel: the display's native frame, 800 x 480, as FreeInk stores it.
//     Portrait (x, y) is panel (y, 479 - x).
//   - screen: what the reader sees, x to their right and y down, as the
//     device is held: 480 x 800 upright, 800 x 480 turned.
//
// Turned right edge up, the device has made a quarter turn anticlockwise:
// its right edge (portrait x 479) is the reader's top, and its bottom edge,
// with the device bar, the reader's right. That is the panel's own frame,
// so screen and panel coordinates are the same. Right edge down is the
// opposite quarter turn: the bottom edge is the reader's left.
#pragma once

#include <cstdint>

namespace ui {

enum class Orientation : uint8_t { Upright, RightEdgeUp, RightEdgeDown };
constexpr int kOrientationCount = 3;
constexpr bool turned(Orientation o) { return o != Orientation::Upright; }

constexpr int kPortraitW = 480, kPortraitH = 800;
constexpr int kPanelW = 800, kPanelH = 480;

struct Point {
  int x, y;
  constexpr bool operator==(const Point& o) const { return x == o.x && y == o.y; }
};

// The screen's size held this way.
constexpr int screenWidth(Orientation o) { return turned(o) ? kPortraitH : kPortraitW; }
constexpr int screenHeight(Orientation o) { return turned(o) ? kPortraitW : kPortraitH; }

// A screen pixel's place on the portrait frame, and the inverse. Touch
// comes in portrait coordinates and goes through toScreen(); drawing goes
// to the panel through toPanel(). Both are this one rotation.
constexpr Point screenToPortrait(Orientation o, int x, int y) {
  switch (o) {
    case Orientation::Upright:
      return {x, y};
    case Orientation::RightEdgeUp:
      return {kPortraitW - 1 - y, x};
    case Orientation::RightEdgeDown:
      return {y, kPortraitH - 1 - x};
  }
  return {x, y};
}
constexpr Point portraitToScreen(Orientation o, int x, int y) {
  switch (o) {
    case Orientation::Upright:
      return {x, y};
    case Orientation::RightEdgeUp:
      return {y, kPortraitW - 1 - x};
    case Orientation::RightEdgeDown:
      return {kPortraitH - 1 - y, x};
  }
  return {x, y};
}
constexpr Point portraitToPanel(int x, int y) { return {y, kPortraitW - 1 - x}; }
constexpr Point screenToPanel(Orientation o, int x, int y) {
  const Point p = screenToPortrait(o, x, y);
  return portraitToPanel(p.x, p.y);
}

// The ways the Orientation row and the logs name them.
constexpr const char* orientationName(Orientation o) {
  return o == Orientation::RightEdgeUp ? "Right edge up" : o == Orientation::RightEdgeDown ? "Right edge down" : "Upright";
}
constexpr const char* orientationLogName(Orientation o) {
  return o == Orientation::RightEdgeUp ? "right_edge_up" : o == Orientation::RightEdgeDown ? "right_edge_down" : "upright";
}

}  // namespace ui
