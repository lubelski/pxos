// Draws the probe screens into the panel's native 1-bit framebuffer, taking
// portrait coordinates. Pure C++ so the host tests can render the same
// screens to PNG.
#pragma once

#include <cstdint>

#include "geometry.h"

namespace probe {

// Native 800x480 framebuffer: 1 bit per pixel, MSB first, 1 = white. This is
// the FreeInk FreeInkDisplay layout. Every write is clipped to the panel.
class Canvas {
 public:
  Canvas(uint8_t* fb, int widthBytes) : fb_(fb), widthBytes_(widthBytes) {}

  void clear();
  void set(int px, int py, bool black);  // portrait coordinates
  void flip(int px, int py);             // invert one pixel
  bool isBlack(int px, int py) const;    // false outside the screen
  void fillRect(const Rect& r, bool black);
  void flipRect(const Rect& r);
  void strokeRect(const Rect& r, int thickness, bool black);
  // Diagonal stripes `width` px wide every `period` px.
  void hatch(const Rect& r, int period, int width);
  // 5x7 glyphs scaled by `scale`. Unknown characters draw as blanks.
  void text(const char* s, int px, int py, int scale, bool black);
  static int textWidth(const char* s, int scale);
  static int textHeight(int scale) { return 7 * scale; }
  void textCentered(const char* s, int centerX, int top, int scale, bool black);

 private:
  uint8_t* fb_;
  int widthBytes_;
};

// The whole screen for a session state.
void renderSession(Canvas& c, const Session& s, int sdkCandidate);

}  // namespace probe
