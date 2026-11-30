// Host stand-in for esp_restart(). The simulator cannot restart the
// firmware in place (its statics keep their state), so a restart ends the
// run: it logs "sim: restart" with the refresh counts on stderr and exits 0,
// as QUIT does. A later run with the same --flash-dir is the boot after it.
#pragma once

[[noreturn]] void esp_restart();
