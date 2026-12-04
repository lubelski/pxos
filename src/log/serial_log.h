// The serial log: every "ui: ..." line the organizer prints goes through
// here, to a sink that never waits. Pure C++, so the host tests and the
// simulator build it as the firmware does.
//
// Why: the device's Serial is the ESP32-S3's USB Serial/JTAG port. On the
// cable, with no program on the computer reading it, the core's write
// waits for room in its 256-byte transmit buffer, up to 20 times its
// transmit timeout (100 ms) per call, on the UI loop (docs/serial-log.md
// cites the core's lines). The board's sink (power::board::serialWrite)
// sets that timeout to 0, so a write that finds no room returns short at
// once. This file counts what was lost and says so in a line of its own
// once the port takes output again, and times every write so the stall can
// be read back with the `log` serial command.
#pragma once

#include <cstddef>
#include <cstdint>

namespace serial_log {

// Sends up to `len` bytes without waiting and returns how many it took.
using Sink = size_t (*)(const char* text, size_t len);
// A microsecond clock; it may wrap.
using Clock = uint32_t (*)();

// A write that takes this long or longer counts as slow.
constexpr uint32_t kSlowWriteUs = 10000;

struct Stats {
  uint32_t lines = 0;         // writes offered (one or more whole lines each)
  uint32_t droppedLines = 0;  // writes the sink did not take whole
  uint32_t droppedBytes = 0;  // bytes the sink did not take
  uint64_t writeUs = 0;       // time inside the sink, in total
  uint32_t writeMaxUs = 0;    // the longest single call to the sink
  uint32_t slowWrites = 0;    // calls of kSlowWriteUs or longer
  uint32_t notes = 0;         // "ui: log dropped" lines sent
};

// The log itself, over a sink and a clock. Not thread-safe: the global
// print() below locks around it.
class Log {
 public:
  Log(Sink sink, Clock clock) : sink_(sink), clock_(clock) {}

  // Sends `text`, which ends with a newline. When earlier output was
  // dropped, first sends "ui: log dropped bytes=N lines=N" for what was
  // lost since the last such line (on a line of its own, after a newline
  // if a write stopped partway through a line). When that note does not go
  // out whole, `text` is not tried and counts as dropped too, so the note
  // always comes before the first line after a gap.
  void write(const char* text, size_t len);

  const Stats& stats() const { return stats_; }
  // Zeroes the counters. What is still to be reported stays.
  void resetStats() { stats_ = Stats(); }
  // Dropped since the last note went out.
  uint32_t unreportedBytes() const { return unreportedBytes_; }
  uint32_t unreportedLines() const { return unreportedLines_; }

 private:
  size_t send(const char* text, size_t len);
  void dropped(size_t len, size_t sent);

  Sink sink_;
  Clock clock_;
  Stats stats_;
  uint32_t unreportedBytes_ = 0;
  uint32_t unreportedLines_ = 0;
  bool midLine_ = false;  // the last byte sent was not a newline
};

// The organizer's log. Until install() it drops everything (uncounted).
void install(Sink sink, Clock clock);
// Formats and sends one or more whole lines through the installed log,
// under a lock, so the workers' lines do not interleave with the UI's.
void print(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
// The installed log's counters, read and reset under the same lock.
Stats stats();
void resetStats();

}  // namespace serial_log
