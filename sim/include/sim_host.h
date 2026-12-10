// State shared between the host stand-ins and the simulator's runner.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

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
// A file in the simulated flash being written, as POSIX's calls write one
// on the device (src/main.cpp, sim/littlefs.cpp). What is written gets
// there when it is synced or closed, and only then is it found that there
// is no room.
int flashOpen(const std::string& path, bool append);
long flashWrite(int file, const uint8_t* data, size_t len);
bool flashSync(int file);
bool flashClose(int file);
// After FLASH:full, until FLASH:room: no file there can grow.
bool flashFull();
// --flash-unreadable: the data partition does not mount and is not blank.
bool flashUnreadable();
// --keep-nvs: NVS (Preferences) is kept next to --flash-dir, as
// FLASH_DIR.nvs, for the next run. Off by default, so the scenarios
// written before it still start every run with an empty NVS.
bool keepNvs();

// The power side's options, for sim/power_board.cpp: the gauge's level
// (-1: no answer) and whether it holds a battery profile, the charger's
// STAT line, the clock chip, and how long the last deep sleep lasted
// (--slept-ms). The level and the STAT line can change mid-run (BATTERY,
// CHARGING).
int battery();
bool gaugeProfile();
bool charging();
// A computer on the USB cable (--usb, USB:on|off), off by default.
bool usbHost();
// The clock chip at the start of the run: answering with a good time, not
// answering, or answering without a good time until it is set.
enum class ClockChipModel : uint8_t { Set, None, Unset };
ClockChipModel clockChip();
uint32_t sleptMs();
// The radio's model (sim/wifi_model.cpp, --wifi): a join that works, with
// made-up times, or one that finds no network and times out. The link
// itself is a real TCP socket on this computer (sim/sync_link.cpp).
enum class WifiModel : uint8_t { Joins, NoNetwork };
WifiModel wifi();
// The Macs running PxOS Sync that the radio's model finds on the network
// (--mac NAME=HOST:PORT, repeated): what a lookup answers, in order.
struct ModelMac {
  std::string name, host;
  uint16_t port = 0;
};
const std::vector<ModelMac>& macs();
// --pair-code NNNNNN: the code the device pairs with, for the tests (the
// serial "sync" command pairs only with it; the Sync app shows it instead of
// a random one). Empty when not given.
const std::string& pairCode();
// --splash: the boot shows the splash screen, as the device's does. Off by
// default, so a scenario starts with the first screen.
bool splash();
// Runs the script's steps that are due, as between two loop() calls. The
// light-sleep model calls it while the firmware sleeps.
void pumpScript();
// Ends the run as QUIT does, with `why` on the stderr line.
[[noreturn]] void endRun(const char* why);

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
