// Host tests for src/log/serial_log.h: lines a full port does not take are
// counted, never waited on, and reported in a line of their own once the
// port takes output again; the time inside the sink is totalled, with its
// longest call and the slow ones counted.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "../../src/log/serial_log.h"

using namespace serial_log;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

// A model port: takes up to `room` bytes, either whole writes only (as the
// core's ring buffer does for a write that fits in one item) or as much as
// fits. Each call moves the clock by `callUs`.
std::string out;
size_t room = 1000;
bool wholeOnly = true;
uint32_t nowUs = 0;
uint32_t callUs = 5;
int calls = 0;

size_t sink(const char* text, size_t len) {
  ++calls;
  nowUs += callUs;
  size_t n = len <= room ? len : (wholeOnly ? 0 : room);
  out.append(text, n);
  room -= n;
  return n;
}

uint32_t fakeClock() { return nowUs; }

void reset(size_t r, bool whole = true) {
  out.clear();
  room = r;
  wholeOnly = whole;
  nowUs = 0;
  callUs = 5;
  calls = 0;
}

void put(Log& log, const char* s) { log.write(s, std::strlen(s)); }

void test_all_taken() {
  reset(1000);
  Log log(sink, fakeClock);
  put(log, "ui: a\n");
  put(log, "ui: b\n");
  CHECK(out == "ui: a\nui: b\n");
  CHECK(log.stats().lines == 2);
  CHECK(log.stats().droppedLines == 0);
  CHECK(log.stats().droppedBytes == 0);
  CHECK(log.stats().notes == 0);
  CHECK(log.stats().writeUs == 10);
  CHECK(log.stats().writeMaxUs == 5);
  CHECK(log.stats().slowWrites == 0);
}

void test_full_port_drops_and_reports() {
  reset(8);
  Log log(sink, fakeClock);
  put(log, "ui: a\n");      // 6 bytes, fits
  put(log, "ui: bbbb\n");   // 9 bytes, no room: dropped whole
  put(log, "ui: cc\n");     // 7 bytes: the note is tried first and does not fit, so this is dropped too
  CHECK(out == "ui: a\n");
  CHECK(log.stats().droppedLines == 2);
  CHECK(log.stats().droppedBytes == 16);
  CHECK(log.unreportedLines() == 2);
  CHECK(log.unreportedBytes() == 16);
  CHECK(calls == 3);  // a, b, then the note for c; c itself is not tried

  // The host reads: room again. The note goes first, then the line.
  out.clear();
  room = 1000;
  put(log, "ui: d\n");
  CHECK(out == "ui: log dropped bytes=16 lines=2\nui: d\n");
  CHECK(log.stats().notes == 1);
  CHECK(log.unreportedLines() == 0);
  CHECK(log.unreportedBytes() == 0);
  // Totals since the start stay.
  CHECK(log.stats().droppedLines == 2);
  CHECK(log.stats().lines == 4);

  // No new drops: no second note.
  out.clear();
  put(log, "ui: e\n");
  CHECK(out == "ui: e\n");
  CHECK(log.stats().notes == 1);
}

void test_partial_write_ends_the_line() {
  // A port that takes part of a write: the rest is counted, and the note
  // starts on a new line.
  reset(10, false);
  Log log(sink, fakeClock);
  put(log, "ui: hello world\n");  // 16 bytes, 10 taken
  CHECK(out == "ui: hello ");
  CHECK(log.stats().droppedLines == 1);
  CHECK(log.stats().droppedBytes == 6);
  room = 1000;
  put(log, "ui: x\n");
  CHECK(out == "ui: hello \nui: log dropped bytes=6 lines=1\nui: x\n");
}

void test_partial_note_is_retried() {
  // The note itself goes out in part: it is sent again whole, on a new
  // line, before the next line that gets through.
  reset(5, false);
  Log log(sink, fakeClock);
  put(log, "ui: a\n");  // 6 bytes, 5 taken
  CHECK(out == "ui: a");
  room = 10;
  put(log, "ui: b\n");  // the note starts, is cut; b is dropped
  CHECK(out == "ui: a\nui: log d");
  CHECK(log.unreportedLines() == 2);
  CHECK(log.unreportedBytes() == 7);
  room = 1000;
  put(log, "ui: c\n");
  CHECK(out == "ui: a\nui: log d\nui: log dropped bytes=7 lines=2\nui: c\n");
}

void test_timing() {
  reset(1000);
  Log log(sink, fakeClock);
  callUs = 3;
  put(log, "ui: a\n");
  callUs = kSlowWriteUs;
  put(log, "ui: b\n");
  callUs = 2000000;  // a 2 s stall, as the core's blocking write can make
  put(log, "ui: c\n");
  CHECK(log.stats().writeUs == 3u + kSlowWriteUs + 2000000u);
  CHECK(log.stats().writeMaxUs == 2000000);
  CHECK(log.stats().slowWrites == 2);
  log.resetStats();
  CHECK(log.stats().writeUs == 0);
  CHECK(log.stats().writeMaxUs == 0);
  CHECK(log.stats().lines == 0);
}

void test_clock_wraps() {
  reset(1000);
  nowUs = 0xFFFFFFF0u;
  callUs = 0x20;
  Log log(sink, fakeClock);
  put(log, "ui: a\n");
  CHECK(log.stats().writeMaxUs == 0x20);
}

void test_reset_keeps_unreported() {
  reset(0);
  Log log(sink, fakeClock);
  put(log, "ui: a\n");
  log.resetStats();
  CHECK(log.stats().droppedLines == 0);
  CHECK(log.unreportedLines() == 1);
  room = 1000;
  put(log, "ui: b\n");
  CHECK(out == "ui: log dropped bytes=6 lines=1\nui: b\n");
}

void test_global_print() {
  // Before install() lines go nowhere; after, they are formatted, long ones
  // included.
  reset(100000);
  print("ui: before\n");
  CHECK(out.empty());
  install(sink, fakeClock);
  print("ui: n=%d s=%s\n", 7, "x");
  CHECK(out == "ui: n=7 s=x\n");
  std::string longText(600, 'z');
  out.clear();
  print("ui: memo text=\"%s\"\n", longText.c_str());
  CHECK(out == "ui: memo text=\"" + longText + "\"\n");
  CHECK(stats().lines == 2);
  room = 0;
  print("ui: lost\n");
  CHECK(stats().droppedLines == 1);
  resetStats();
  CHECK(stats().droppedLines == 0);
}

}  // namespace

int main() {
  test_all_taken();
  test_full_port_drops_and_reports();
  test_partial_write_ends_the_line();
  test_partial_note_is_retried();
  test_timing();
  test_clock_wraps();
  test_reset_keeps_unreported();
  test_global_print();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
