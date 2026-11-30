// The clock chip as the organizer sees it: the one source of the time. The
// firmware reads and writes the BM8563 on the touch controller's I2C bus
// (src/power/board.h); the host tests and the simulator use models. Pure
// C++.
#pragma once

#include <cstdint>

namespace ui {

// What a read of the chip found.
//   Good: a time the chip vouches for.
//   NotSet: the chip answered, but says its time is not good (it lost
//     power, or was stopped) or holds one that is not a date: it has to be
//     set before it is shown.
//   NoAnswer: nothing answered on the bus.
enum class ChipTime : uint8_t { Good, NotSet, NoAnswer };
const char* chipTimeName(ChipTime t);  // "good", "not_set", "no_answer"

class ClockChip {
 public:
  virtual ~ClockChip() = default;
  // Seconds since 2000-01-01 (clock.h), when Good.
  virtual ChipTime read(int64_t& seconds) = 0;
  // Sets the chip to `seconds`, which starts it again and tells it its
  // time is good. False when the write did not go through.
  virtual bool write(int64_t seconds) = 0;
};

inline const char* chipTimeName(ChipTime t) {
  switch (t) {
    case ChipTime::Good:
      return "good";
    case ChipTime::NotSet:
      return "not_set";
    case ChipTime::NoAnswer:
      return "no_answer";
  }
  return "?";
}

}  // namespace ui
