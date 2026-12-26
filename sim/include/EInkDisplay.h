// Host stand-in for FreeInk's FreeInkDisplay (EInkDisplay alias), with the
// same signatures for the calls the firmware makes. The framebuffer has the
// driver's layout: native panel frame, 1 bit per pixel, MSB first, 1 = white.
// displayBuffer() copies it to the simulated glass, which is what SHOT saves,
// and blocks the virtual clock for as long as the call took on hardware.
// displayBufferAsync() copies it at once and leaves the panel busy for that
// long while the clock runs on; displayWindow() copies one rectangle.
//
// The 4-level calls (absolute mode only) keep the planes as the glass. They
// model the call order the firmware uses, not the controller: a real panel's
// gray levels, timing and ghosting are unknown.
#pragma once

#include <BoardConfig.h>
#include <GrayscaleCapabilities.h>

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
  // Non-blocking refresh: returns at once while the panel refreshes for the
  // modeled time. Blocking calls wait it out first, as FreeInk's do.
  void displayBufferAsync(RefreshMode mode = FAST_REFRESH);
  bool refreshBusy();
  bool supportsAsyncRefresh() const { return true; }
  void waitRefreshComplete();
  // Windowed update of a native-frame rectangle. Blocking.
  void displayWindow(uint16_t x, uint16_t y, uint16_t w, uint16_t h, bool turnOffScreen = false);

  // Absolute mode is the only one modeled, with its base shown as its own
  // refresh (a separate base, as FreeInk's UC8179 has); others return false
  // and report no capability, as FreeInk does for a mode the panel lacks.
  freeink::GrayscaleCapabilities grayscaleCapabilities(
      freeink::GrayscaleMode mode = freeink::GrayscaleMode::Overlay) const {
    if (mode != freeink::GrayscaleMode::Absolute) return {};
    return {freeink::GrayscaleEncoding::AbsolutePlanes, freeink::GrayscaleBase::Separate, false, false, false};
  }
  bool displayGrayscaleBase(freeink::GrayscaleMode mode, RefreshMode fallback = HALF_REFRESH,
                            bool turnOffScreen = false);
  void copyGrayscaleBuffers(const uint8_t* lsbBuffer, const uint8_t* msbBuffer);
  void displayGrayBuffer(bool turnOffScreen = false, const unsigned char* lut = nullptr, bool factoryMode = false);
  void cleanupGrayscaleBuffers(const uint8_t* bwBuffer);
  // The controller's own deep sleep, before the chip's: nothing to model.
  void deepSleep() {}
};
