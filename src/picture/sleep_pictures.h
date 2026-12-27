// The sleep pictures (docs/wxos.md, "Sleep pictures"; docs/power.md, "The
// sleep screen"): what the panel shows while the device sleeps, a picture
// filling the whole 480 x 800 upright screen in black and white, with no
// text over it and no border. WxOS shows one at every sleep; PxOS when
// Preferences > Display > Sleep screen is Pictures, or Book cover with no
// cover to show.
//
// A picture is anything behind SleepPicture: something that fills the
// screen. The built-in set is a few patterns drawn by code, which cost no
// flash, and a few works of art in the public domain, dithered to 1 bit by
// scripts/sleep_picture.py and stored deflated, 48,000 bytes each in 21 to
// 38 KB of flash (src/picture/sleep/, whose SOURCES.md says where each came
// from), inflated (book/inflate.h) into bulk memory each time one is drawn.
// PxOS's book cover is a picture::Bitmap drawn by picture::draw(), not one
// of these. Pure C++.
#pragma once

#include <cstdint>
#include <vector>

#include "../ui/gfx.h"

namespace picture {

class SleepPicture {
 public:
  virtual ~SleepPicture() = default;
  // Kept in WxOS's NVS and logged: lower case and hyphens, "great-wave".
  virtual const char* key() const = 0;
  // As the quick settings list it: "The Great Wave".
  virtual const char* name() const = 0;
  // Fills the whole of `s`, upright and 480 x 800, every pixel kBlack or
  // kWhite, and returns true. The surface's clip and shifts are its own to
  // set. A stored picture can fail, leaving `s` all white and returning
  // false with `why` (book::inflateResultName(): "no_memory" when the
  // 48,000 bytes it inflates into could not be had, "damaged" and the like
  // for its data); a pattern never does.
  virtual bool draw(ui::Surface& s, const char** why = nullptr) const = 0;
};

// The built-in pictures, in the order the quick settings list them.
const std::vector<const SleepPicture*>& builtInSleepPictures();
// The built-in picture with `key`, or null.
const SleepPicture* findSleepPicture(const char* key);
// Shuffle: one of the built-in pictures at random, never `last` (the one
// the last sleep showed, or null). `state` is the generator's, never 0:
// xorshift32, enough to look unplanned from one sleep to the next.
const SleepPicture* shuffledSleepPicture(uint32_t& state, const SleepPicture* last);

// A 1-bit picture as scripts/sleep_picture.py stores it: rows top to
// bottom, 60 bytes a row, the leftmost pixel in a byte's high bit, 1 black.
constexpr int kPictureRowBytes = ui::kScreenW / 8;
constexpr int kPictureBytes = kPictureRowBytes * ui::kScreenH;  // 48,000

// Draws a stored picture, `packed` its kPictureBytes deflated (raw
// deflate), as SleepPicture::draw() does: inflated into a block of bulk
// memory (store/memory.h, PSRAM on the device) freed before it returns.
// True when it filled `s`; else `s` is all white and `why` says what failed.
bool drawPackedPicture(ui::Surface& s, const uint8_t* packed, size_t packedLen, const char** why = nullptr);

}  // namespace picture
