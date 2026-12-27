#include "crash_report.h"

#include <cstdio>
#include <cstring>

namespace power {

bool crashReset(const char* r) {
  return r && (std::strcmp(r, "panic") == 0 || std::strcmp(r, "task_wdt") == 0 || std::strcmp(r, "int_wdt") == 0);
}

int formatCrash(const Crash& c, char* out, size_t len) {
  char reason[sizeof(c.reason)];
  size_t n = 0;
  for (; n + 1 < sizeof(reason) && c.reason[n]; ++n) {
    const unsigned char ch = static_cast<unsigned char>(c.reason[n]);
    reason[n] = ch < 0x20 || ch >= 0x7F || ch == '"' ? '?' : static_cast<char>(ch);
  }
  reason[n] = '\0';
  // 16 addresses at 11 characters each, with the spaces between.
  char trace[Crash::kMaxBacktrace * 11 + 1] = "";
  size_t at = 0;
  const int depth = c.depth < 0 ? 0 : c.depth > Crash::kMaxBacktrace ? Crash::kMaxBacktrace : c.depth;
  for (int i = 0; i < depth; ++i) {
    const int w = std::snprintf(trace + at, sizeof(trace) - at, "%s0x%08lx", i ? " " : "",
                                static_cast<unsigned long>(c.backtrace[i]));
    if (w < 0 || static_cast<size_t>(w) >= sizeof(trace) - at) break;
    at += static_cast<size_t>(w);
  }
  char task[sizeof(c.task)];
  std::memcpy(task, c.task, sizeof(task));
  task[sizeof(task) - 1] = '\0';
  for (char* p = task; *p; ++p)
    if (static_cast<unsigned char>(*p) <= 0x20 || static_cast<unsigned char>(*p) >= 0x7F || *p == '"') *p = '?';
  return std::snprintf(out, len,
                       "task=%s pc=0x%08lx cause=%lu vaddr=0x%08lx backtrace=\"%s\" depth=%d corrupted=%d elf=%s "
                       "same_build=%d reason=\"%s\"",
                       task[0] ? task : "?", static_cast<unsigned long>(c.pc), static_cast<unsigned long>(c.cause),
                       static_cast<unsigned long>(c.vaddr), trace, depth, c.corrupted ? 1 : 0, c.elf[0] ? c.elf : "?",
                       c.sameBuild ? 1 : 0, reason);
}

}  // namespace power
