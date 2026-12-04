// The serial log (serial_log.h).

#include "serial_log.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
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

uint32_t fnv(uint32_t h, uint32_t v) {
  for (int i = 0; i < 4; ++i) {
    h ^= (v >> (8 * i)) & 0xffu;
    h *= 16777619u;
  }
  return h;
}

}  // namespace

uint32_t buildHash(const char* buildId) {
  uint32_t h = 2166136261u;
  for (const char* p = buildId; p && *p; ++p) {
    h ^= static_cast<uint8_t>(*p);
    h *= 16777619u;
  }
  return h;
}

uint32_t carriedCheck(const Carried& r) {
  uint32_t h = 2166136261u;
  for (uint32_t v : {r.magic, r.build, r.boot, r.since, r.blocking, r.stats.lines, r.stats.droppedLines,
                     r.stats.droppedBytes, static_cast<uint32_t>(r.stats.writeUs),
                     static_cast<uint32_t>(r.stats.writeUs >> 32), r.stats.writeMaxUs, r.stats.slowWrites,
                     r.stats.notes, r.unreportedBytes, r.unreportedLines})
    h = fnv(h, v);
  return h;
}

bool carriedValid(const Carried& r, uint32_t build) {
  return r.magic == kCarriedMagic && r.build == build && r.boot >= 1 && r.since >= 1 && r.since <= r.boot &&
         r.blocking <= 1 && r.check == carriedCheck(r);
}

bool resumeCarried(Carried& r, uint32_t build, bool poweredOn) {
  if (!poweredOn && carriedValid(r, build) && r.boot < 0xffffffffu) {
    ++r.boot;
    r.check = carriedCheck(r);
    return true;
  }
  r = Carried();
  r.magic = kCarriedMagic;
  r.build = build;
  r.boot = 1;
  r.since = 1;
  r.check = carriedCheck(r);
  return false;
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
Carried* record = nullptr;

// Under the lock: the log's counters into the record.
void keep() {
  if (!record) return;
  record->stats = global().stats();
  record->unreportedBytes = global().unreportedBytes();
  record->unreportedLines = global().unreportedLines();
  record->check = carriedCheck(*record);
}

}  // namespace

void install(Sink sink, Clock clock, Carried* rec) {
  std::lock_guard<std::mutex> g(lock());
  global() = Log(sink, clock);
  record = rec;
  if (record) global().restore(record->stats, record->unreportedBytes, record->unreportedLines);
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
    if (installed) {
      global().write(text, len);
      keep();
    }
  }
  if (text != local) std::free(text);
}

Stats stats() {
  std::lock_guard<std::mutex> g(lock());
  return global().stats();
}

namespace {
// Under the lock.
void zero() {
  global().resetStats();
  if (record) record->since = record->boot;
  keep();
}
}  // namespace

void resetStats() {
  std::lock_guard<std::mutex> g(lock());
  zero();
}

Carried carried() {
  std::lock_guard<std::mutex> g(lock());
  return record ? *record : Carried();
}

void setBlocking(bool blocking) {
  std::lock_guard<std::mutex> g(lock());
  if (record) record->blocking = blocking ? 1 : 0;
  zero();
}

}  // namespace serial_log
