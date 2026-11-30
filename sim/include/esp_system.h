// Host stand-ins for esp_restart() and esp_random().
//
// The simulator cannot restart the firmware in place (its statics keep
// their state), so a restart ends the run: it logs "sim: restart" with the
// refresh counts on stderr and exits 0, as QUIT does. A later run with the
// same --flash-dir is the boot after it.
//
// esp_random() counts 1, 2, 3, ... so a run's record ids are the same every
// time, and easy to read in the log. A later run on the same --flash-dir
// starts at 1 again; the store draws again for every id it already holds.
#pragma once

#include <cstdint>

[[noreturn]] void esp_restart();
uint32_t esp_random();
