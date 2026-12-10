// The splash screen: "PxOS" large with a stippled shadow, "Starting…" under
// it and the build's number near the foot. It is on the panel while the
// device starts, after a restart or a power-on and never after a wake from
// sleep, so it always means the device restarted (docs/power.md).
//
// It is drawn before anything else is up, straight into the panel's 1-bit
// framebuffer: no App, no tone buffer, and Classic's compiled fonts whatever
// the default font is. Pure C++.
#pragma once

#include <cstdint>

#include "orientation.h"

namespace ui {

// Whether this start of the firmware shows the splash: every one but a wake
// from deep sleep, which runs setup() as a restart does but is no restart to
// the reader.
constexpr bool splashShows(bool wokeFromDeepSleep) { return !wokeFromDeepSleep; }

// Draws the splash over the whole of `frame`, in the panel's own layout
// (presentMono() in gfx.h), held as `o`. `buildId` is X4_BUILD_ID, of which
// the build's number, up to the first space, is shown ("b169").
void drawSplash(uint8_t* frame, int widthBytes, Orientation o, const char* buildId);

}  // namespace ui
