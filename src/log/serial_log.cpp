// The serial log (serial_log.h).

#include "serial_log.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>

namespace serial_log {

size_t Log::send(const char* text, size_t len) {
  const uint32_t start = clock_();
  size_t sent = sink_(text, len);
  const uint32_t us = clock_() - start;
  if (sent > len) sent = len;
  stats_.writeUs += us;
  if (us > stats_.writeMaxUs) stats_.writeMaxUs = us;
  if (us >= kSlowWriteUs) ++stats_.slowWrites;
  if (sent > 0) midLine_ = text[sent - 1] != '\n';
  return sent;
}

void Log::dropped(size_t len, size_t sent) {
  const uint32_t lost = static_cast<uint32_t>(len - sent);
  ++stats_.droppedLines;
  stats_.droppedBytes += lost;
  ++unreportedLines_;
  unreportedBytes_ += lost;
}

void Log::write(const char* text, size_t len) {
  if (len == 0) return;
  ++stats_.lines;
  if (unreportedLines_ > 0) {
    char note[96];
    const int n = std::snprintf(note, sizeof(note), "%sui: log dropped bytes=%lu lines=%lu\n", midLine_ ? "\n" : "",
                                static_cast<unsigned long>(unreportedBytes_),
                                static_cast<unsigned long>(unreportedLines_));
    const size_t noteLen = n < 0 ? 0 : static_cast<size_t>(n) < sizeof(note) ? static_cast<size_t>(n) : sizeof(note) - 1;
    if (send(note, noteLen) < noteLen) {
      dropped(len, 0);
      return;
    }
    ++stats_.notes;
    unreportedLines_ = 0;
    unreportedBytes_ = 0;
  }
  const size_t sent = send(text, len);
  if (sent < len) dropped(len, sent);
}

namespace {

size_t dropAll(const char*, size_t) { return 0; }
uint32_t noClock() { return 0; }

std::mutex& lock() {
  static std::mutex m;
  return m;
}

Log& global() {
  static Log log(dropAll, noClock);
  return log;
}

bool installed = false;

}  // namespace

void install(Sink sink, Clock clock) {
  std::lock_guard<std::mutex> g(lock());
  global() = Log(sink, clock);
  installed = true;
}

void print(const char* fmt, ...) {
  char local[256];
  va_list ap;
  va_start(ap, fmt);
  va_list again;
  va_copy(again, ap);
  const int n = std::vsnprintf(local, sizeof(local), fmt, ap);
  va_end(ap);
  if (n <= 0) {
    va_end(again);
    return;
  }
  char* text = local;
  if (static_cast<size_t>(n) >= sizeof(local)) {
    text = static_cast<char*>(std::malloc(static_cast<size_t>(n) + 1));
    if (text) std::vsnprintf(text, static_cast<size_t>(n) + 1, fmt, again);
  }
  va_end(again);
  // Out of memory: the line is cut to what fit, ending in a newline.
  size_t len = static_cast<size_t>(n);
  if (!text) {
    text = local;
    len = sizeof(local) - 1;
    local[len - 1] = '\n';
  }
  {
    std::lock_guard<std::mutex> g(lock());
    if (installed) global().write(text, len);
  }
  if (text != local) std::free(text);
}

Stats stats() {
  std::lock_guard<std::mutex> g(lock());
  return global().stats();
}

void resetStats() {
  std::lock_guard<std::mutex> g(lock());
  global().resetStats();
}

}  // namespace serial_log
