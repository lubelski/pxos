// State shared between the host stand-ins and the simulator's runner.
#pragma once

#include <cstdint>
#include <string>

namespace sim {

constexpr uint8_t kGt911Address = 0x5D;  // the address that answered on hardware

uint32_t now();
void advance(uint32_t ms);

// The contact the simulated GT911 reports at time t, in raw controller
// coordinates. False when no finger is on the glass.
bool touchAt(uint32_t t, uint16_t& rawX, uint16_t& rawY);
bool homeAt(uint32_t t);
// Bit mask of the side buttons held at time t (bit = InputManager BTN_*).
uint8_t buttonsAt(uint32_t t);

// The folder behind the simulated littlefs partition (--flash-dir), or
// empty to keep it in memory for one run.
const std::string& flashDir();
// --flash-unreadable: the data partition does not mount and is not blank.
bool flashUnreadable();

// Called by the display stand-in.
uint8_t* frameBuffer();
void onRefresh(int mode);
// An async refresh: the glass changes now, and the panel is busy for the
// refresh's time while the virtual clock runs on.
void onRefreshAsync(int mode);
bool refreshBusy();
// Advances the clock to the end of a pending async refresh.
void waitRefresh();
// A windowed refresh of panel rectangle (x, y, w, h), x and w multiples of 8.
void onWindowRefresh(int x, int y, int w, int h);
// A 4-level pass: the planes FreeInk's absolute mode takes, then the gray
// waveform. The glass shows the planes until the next 1-bit refresh.
void onGrayPlanes(const uint8_t* lsb, const uint8_t* msb);
void onGrayRefresh();

}  // namespace sim
