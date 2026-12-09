// The Drive image's own screens (docs/drive.md): the whole panel is Drive's
// while the card is shared, since PxOS is not running. Pure C++ over the
// same Surface and fonts PxOS draws with, so the host tests render them
// (test/host/test_ui_drive.h) and they look like PxOS's: its title tab, its
// fonts, held as PxOS was held.
//
// One screen, its words chosen by the phase: Opening (the card is being
// opened), Waiting (no computer yet), Connected (the computer has the
// drive), Copying (a read or write in the last moments), Ending (the
// session is over and the device restarts into PxOS), and two that never
// share: NoHandoff (started some other way than from PxOS's Drive app) and
// NoPxOS (PxOS could not be set to start again).
#pragma once

#include <cstdint>
#include <string>

#include "../ui/gfx.h"
#include "drive_session.h"

namespace drive {

enum class Phase : uint8_t { Opening, Waiting, Connected, Copying, Ending, NoHandoff, NoPxOS };
const char* phaseName(Phase p);

struct ScreenState {
  Phase phase = Phase::Opening;
  Notice notice = Notice::None;  // Connected and Copying: "eject on the computer first"
  End end = End::None;           // Ending: why
  uint64_t readBytes = 0;
  uint64_t writtenBytes = 0;
  uint32_t noHostMinutes = 3;    // Waiting: how long it waits
};

// The screen for `st`, on the whole surface (the surface's orientation is
// how PxOS was held).
void drawScreen(ui::Surface& s, const ScreenState& st);

// What the screen shows changed: a new phase or notice, or a count that
// reads differently ("12.3 MB"). Counts that change within their shown
// figure do not redraw.
bool screenDiffers(const ScreenState& a, const ScreenState& b);

// "0 KB", "850 KB", "12.3 MB", "1.9 GB": bytes as a person reads them
// (1 KB = 1024 bytes).
std::string sizeText(uint64_t bytes);

}  // namespace drive
