// Host stand-in for FreeInk's FreeInkDisplay (EInkDisplay alias), with the
// same signatures for the calls the firmware makes. The framebuffer has the
// driver's layout: native panel frame, 1 bit per pixel, MSB first, 1 = white.
// displayBuffer() copies it to the simulated glass, which is what SHOT saves,
// and blocks the virtual clock for as long as the call took on hardware.
#pragma once

#include <BoardConfig.h>

#include <cstdint>

class EInkDisplay {
 public:
  enum RefreshMode { FULL_REFRESH, HALF_REFRESH, FAST_REFRESH };

  EInkDisplay(int, int, int, int, int, int) {}
  void begin();
  uint16_t getDisplayWidth() const { return BoardConfig::ACTIVE.displayWidth; }
  uint16_t getDisplayHeight() const { return BoardConfig::ACTIVE.displayHeight; }
  uint16_t getDisplayWidthBytes() const { return static_cast<uint16_t>((getDisplayWidth() + 7) / 8); }
  uint8_t* getFrameBuffer() const;
  void displayBuffer(RefreshMode mode = FAST_REFRESH, bool turnOffScreen = false);
};
