// The one place the render mode is chosen (see gfx.h). The firmware draws in
// Mono until the panel's 4-level gray path has been tried on the device.
// Build with -DX4_UI_RENDER_GRAY=1 to draw in Gray4 instead; the simulator
// builds both.
#pragma once

#include "gfx.h"

#ifndef X4_UI_RENDER_GRAY
#define X4_UI_RENDER_GRAY 0
#endif

namespace ui {
constexpr RenderMode kRenderMode = X4_UI_RENDER_GRAY ? RenderMode::Gray4 : RenderMode::Mono;
}
