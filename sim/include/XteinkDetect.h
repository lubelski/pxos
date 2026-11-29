// Host stand-in for FreeInk's panel-controller probe. The simulated unit
// carries the UC8279 that the one hardware unit reported (controller=6
// promoted=1 in the 2026-11-28 boot log), so this promotes the profile the
// same way. No bus is probed.
#pragma once

#include <BoardConfig.h>

namespace freeink {
inline bool applyXteinkDisplayController() {
  BoardConfig::ACTIVE.displayController = BoardConfig::DisplayController::UC8279;
  return true;
}
}  // namespace freeink
