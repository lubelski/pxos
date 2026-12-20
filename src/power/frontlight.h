// Setting the frontlight on the board (docs/light.md), shared by both
// glues: PxOS's src/main.cpp (applyLight()) and WxOS's src/wx/wx_main.cpp.
// The duties are power::lightDuty()'s from the steps the settings hold;
// off is both pins detached and driven low, not a PWM at 0. Each glue logs
// the result its own way.
#pragma once

#include <cstdint>

#include "board.h"
#include "power.h"

namespace power {

struct LightSet {
  LightDuty duty;
  bool ok = false;  // the PWM attached (true for off on a board with a light)
};

// Sets the board's light: on or off, `brightness` and `warmth` 0 to 4.
inline LightSet setLight(bool on, int brightness, int warmth) {
  const int bits = board::frontlightBits();
  LightSet r;
  r.duty = lightDuty(on, brightness, warmth, bits > 0 ? bits : 10);
  r.ok = bits > 0;
  if (r.duty.cool == 0 && r.duty.warm == 0) {
    board::frontlightOff(false);
  } else if (r.ok) {
    r.ok = board::setFrontlight(r.duty.cool, r.duty.warm);
  }
  return r;
}

}  // namespace power
