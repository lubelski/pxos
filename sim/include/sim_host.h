// State shared between the host stand-ins and the simulator's runner.
#pragma once

#include <cstdint>

namespace sim {

constexpr uint8_t kGt911Address = 0x5D;  // the address that answered on hardware

uint32_t now();
void advance(uint32_t ms);

// The contact the simulated GT911 reports at time t, in raw controller
// coordinates. False when no finger is on the glass.
bool touchAt(uint32_t t, uint16_t& rawX, uint16_t& rawY);
bool homeAt(uint32_t t);

// Called by the display stand-in.
uint8_t* frameBuffer();
void onRefresh(int mode);

}  // namespace sim
