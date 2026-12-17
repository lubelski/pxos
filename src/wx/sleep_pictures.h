// WxOS's sleep pictures (docs/wxos.md, "Sleep"): what the panel shows while
// the device sleeps, a picture filling the whole 480 x 800 upright screen
// in black and white, with no text over it and no border.
//
// A picture is anything behind SleepPicture: something that fills the
// screen. The built-in set is a few patterns drawn by code, which cost no
// flash, and a few works of art in the public domain, dithered to 1 bit by
// scripts/sleep_picture.py and stored raw, 48,000 bytes each
// (src/wx/pictures/, whose SOURCES.md says where each came from). A
// picture from the microSD card would be another SleepPicture. Pure C++.
#pragma once

#include <cstdint>
#include <vector>

#include "../ui/gfx.h"

namespace wx {

class SleepPicture {
 public:
  virtual ~SleepPicture() = default;
  // Kept in NVS and logged: lower case and hyphens, "great-wave".
  virtual const char* key() const = 0;
  // As the quick settings list it: "The Great Wave".
  virtual const char* name() const = 0;
  // Fills the whole of `s`, upright and 480 x 800, every pixel kBlack or
  // kWhite. The surface's clip and shifts are its own to set.
  virtual void draw(ui::Surface& s) const = 0;
};

// The built-in pictures, in the order the quick settings list them.
const std::vector<const SleepPicture*>& builtInSleepPictures();
// The built-in picture with `key`, or null.
const SleepPicture* findSleepPicture(const char* key);

// A 1-bit picture as scripts/sleep_picture.py stores it: rows top to
// bottom, 60 bytes a row, the leftmost pixel in a byte's high bit, 1 black.
constexpr int kPictureRowBytes = ui::kScreenW / 8;
constexpr int kPictureBytes = kPictureRowBytes * ui::kScreenH;  // 48,000

}  // namespace wx
