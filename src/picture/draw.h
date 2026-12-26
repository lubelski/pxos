// Drawing a picture (picture.h) on a ui::Surface. Shared by the PxOS and
// WxOS builds.
#pragma once

#include "../ui/gfx.h"
#include "picture.h"

namespace picture {

// Draws `b` with its top-left at (x, y), inside the surface's clip, each
// pixel the tone its level stands for. `turned` draws each tone as 255
// minus it: a screen drawn dark-on-light and turned over at the end (the
// UI's dark mode, App::darkRect()) draws its pictures turned, so the turn
// puts them back as they are, not as their negative.
void draw(ui::Surface& s, const Bitmap& b, int x, int y, bool turned = false);

}  // namespace picture
