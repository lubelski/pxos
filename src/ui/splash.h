// The splash screen: the shell's name, "PxOS" or "WxOS", large with a
// stippled shadow, "Starting…" under it and the build's number near the
// foot. It is on the panel while the device starts, after a restart or a
// power-on and never after a wake from sleep, so it always means the device
// restarted (docs/power.md, docs/wxos.md). Both shells draw it with this.
//
// It is drawn before anything else is up, straight into the panel's 1-bit
// framebuffer: no App, no tone buffer, and Classic's compiled fonts whatever
// the default font is. Pure C++.
#pragma once

#include <cstdint>

#include "border.h"
#include "orientation.h"

namespace ui {

// Whether this start of the firmware shows the splash: every one but a wake
// from deep sleep, which runs setup() as a restart does but is no restart to
// the reader.
constexpr bool splashShows(bool wokeFromDeepSleep) { return !wokeFromDeepSleep; }

// Draws the splash over the whole of `frame`, in the panel's own layout
// (presentMono() in gfx.h), held as `o`. `buildId` is X4_BUILD_ID, of which
// the build's number, up to the first space, is shown ("b169"). `name` is
// the shell's. `border`, the black border as held (border.h): the splash
// draws it, and lays itself out inside it as the shell's screens do, its
// name and "Starting…" about the middle of what is left and the number
// its distance from that's foot. PxOS's splash has none. `dark`: light on
// black inside the border, every pixel there turned over (WxOS's, when its
// appearance is Dark; PxOS's splash is always light).
void drawSplash(uint8_t* frame, int widthBytes, Orientation o, const char* buildId, const char32_t* name = U"PxOS",
                const Insets& border = {}, bool dark = false);

}  // namespace ui
