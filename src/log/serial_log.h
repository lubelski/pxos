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

// What the log keeps across a reset, in memory a reset leaves alone
// (power::board::logRecord(), RTC memory the boot does not set). Opening the
// USB port from a computer can reset the chip (docs/serial-log.md), so the
// counters and the chosen mode must outlive one to be read at all. `boot`
// counts boots since the last power-on, and `since` is the boot the
// counters started in. `check` covers every other field.
struct Carried {
  uint32_t magic = 0;
  uint32_t build = 0;  // buildHash() of the build that wrote it
  uint32_t boot = 0;
  uint32_t since = 0;
  uint32_t blocking = 0;
  Stats stats;
  uint32_t unreportedBytes = 0;
  uint32_t unreportedLines = 0;
  uint32_t check = 0;
};
constexpr uint32_t kCarriedMagic = 0x50534c31;  // "PSL1"

// A hash of the build id, so a record written by another build is not read.
uint32_t buildHash(const char* buildId);
// The check value for `rec` as it stands.
uint32_t carriedCheck(const Carried& rec);
// True when `rec` was written by `build` and is whole.
bool carriedValid(const Carried& rec, uint32_t build);
// At boot. When `rec` is valid for `build` and this boot is not a power-on,
// counts this boot and returns true: the counters and mode go on. Otherwise
// starts it afresh (boot 1, since 1, not blocking, counters zero) and
// returns false.
bool resumeCarried(Carried& rec, uint32_t build, bool poweredOn);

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
  // Takes up counters and unreported drops kept across a reset.
  void restore(const Stats& stats, uint32_t unreportedBytes, uint32_t unreportedLines) {
    stats_ = stats;
    unreportedBytes_ = unreportedBytes;
    unreportedLines_ = unreportedLines;
  }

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
// With `record` (already through resumeCarried()), the log starts from the
// counters it holds and writes them back to it after every line, so they
// outlive a reset.
void install(Sink sink, Clock clock, Carried* record = nullptr);
// Formats and sends one or more whole lines through the installed log,
// under a lock, so the workers' lines do not interleave with the UI's.
void print(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
// The installed log's counters, read and reset under the same lock.
// resetStats() also makes this boot the one they start in.
Stats stats();
void resetStats();
// The record as it stands (a zero record without one).
Carried carried();
// Notes the mode chosen (power::board::setSerialBlocking() applies it) and
// zeroes the counters, so a measurement starts clean.
void setBlocking(bool blocking);

}  // namespace serial_log
