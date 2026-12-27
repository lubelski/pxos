// The last crash, as the core dump in flash holds it (docs/serial-log.md,
// "After a crash"): ESP-IDF writes one to the coredump partition at every
// panic, task watchdog and interrupt watchdog. PxOS reads a short summary
// of it, never its memory: the task that crashed, where (the program
// counter), the exception's cause and address, the panic's reason, and the
// return addresses of the calls that led there. A backtrace is addresses
// in the firmware's code, which say nothing of what is on the device; the
// dump's copies of the tasks' stacks and of the heap are left in flash
// unread. Pure C++: power::board::readCrash() fills it on the device.
#pragma once

#include <cstddef>
#include <cstdint>

namespace power {

struct Crash {
  static constexpr int kMaxBacktrace = 16;  // ESP-IDF's summary keeps 16
  char task[17] = "";    // FreeRTOS's name for it: "loopTask", "IDLE0", ...
  uint32_t pc = 0;       // where it stopped
  uint32_t cause = 0;    // Xtensa's EXCCAUSE (29: a store to a bad address)
  uint32_t vaddr = 0;    // EXCVADDR: the address a load or store faulted on
  uint32_t backtrace[kMaxBacktrace] = {};
  int depth = 0;         // how many of `backtrace` are filled
  bool corrupted = false;  // the walk up the stack met a frame it could not read
  char reason[128] = "";   // the panic's own words, "" when the dump has none
  char elf[17] = "";       // the start of the crashed image's ELF SHA-256, in hex
  bool sameBuild = false;  // that image is the one running now
};

// The reset reasons a core dump is written for (power::board::resetReason()):
// "panic", "task_wdt", "int_wdt". Any other leaves the last dump as it was,
// perhaps from an earlier crash.
bool crashReset(const char* resetReason);

// `crash` as one log line's fields, no newline: task, pc, cause, vaddr, the
// backtrace's addresses joined by spaces in one quoted field, whether it
// was cut short, the build, and the reason, quoted, with any quote, control
// character or byte past ASCII in it made a `?`. Returns what snprintf
// returns.
int formatCrash(const Crash& crash, char* out, size_t len);

}  // namespace power
