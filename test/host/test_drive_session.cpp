// Host tests for src/drive/drive_session.h: when a drive mode session ends.
// The first device session ended as `idle` 17 s in, during a write, because
// the poll compared its own time with a later one the USB task had taken
// and the unsigned difference wrapped (docs/drive-mode.md). These tests
// keep that from coming back, and check every other way a session ends.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../src/drive/drive_session.h"

using namespace usb_drive;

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

// A computer and a card, as the poll sees them.
struct Host {
  SessionInputs in;
  void mount() { in.mounted = true; }
  // A read or write that starts and finishes between two polls.
  void io() {
    ++in.ioStarted;
    ++in.ioFinished;
  }
  void begin() { ++in.ioStarted; }
  void end() { ++in.ioFinished; }
};

// Polls every 20 ms from `from` until before `to` (both on a clock that may
// wrap), or until the session ends. Returns why it ended (End::None if it
// did not) and when, in `at`.
End run(Session& s, Host& h, uint32_t from, uint32_t to, uint32_t& at, bool ioEachPoll = false) {
  const uint32_t polls = (to - from + 19) / 20;
  for (uint32_t i = 0; i < polls; ++i) {
    const uint32_t t = from + i * 20;
    if (ioEachPoll) h.io();
    const End e = s.step(t, h.in);
    if (e != End::None) {
      at = t;
      return e;
    }
  }
  at = to;
  return End::None;
}

void test_elapsed() {
  CHECK(elapsedMs(1000, 400) == 600);
  CHECK(elapsedMs(400, 400) == 0);
  // millis() wrapping past 2^32.
  CHECK(elapsedMs(5, 0xFFFFFFF0u) == 21);
  // A time a little later than now (another task's millis() taken after
  // the poll's): no wait at all, not 4 294 967 295 ms.
  CHECK(elapsedMs(1000, 1001) == 0);
  CHECK(elapsedMs(1000, 1000 + 60000) == 0);
}

// The device session's case: a 10 MB write that takes 11 s, polled every
// 20 ms, with the reads and writes counted on the other task. Nothing ends
// it, and the idle timer runs from the last write.
void test_long_write_does_not_end() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(1000);
  h.mount();
  uint32_t at = 0;
  CHECK(s.step(1020, h.in) == End::None && s.hostSetUp());
  // A write running at almost every poll, and between them.
  for (uint32_t now = 1040; now < 12000; now += 20) {
    h.begin();
    CHECK(s.step(now, h.in) == End::None);
    h.end();
    h.io();
  }
  // Then quiet: idle only after idleMs from the last poll that saw a write.
  CHECK(run(s, h, 12000, 12000 + t.idleMs + 100, at) == End::Idle);
  CHECK(at >= 11980 + t.idleMs && at <= 12000 + t.idleMs);
}

// The same across millis() wrapping, which a running device reaches after
// 49.7 days.
void test_wrap_during_session() {
  SessionTiming t;
  t.idleMs = 60000;
  Session s(t);
  Host h;
  const uint32_t start = 0xFFFFFFFFu - 5000;
  s.start(start);
  h.mount();
  uint32_t at = 0;
  CHECK(run(s, h, start, start + 20000, at, true) == End::None);  // wraps at +5000
  CHECK(run(s, h, start + 20000, start + 20000 + t.idleMs + 100, at) == End::Idle);
  CHECK(at - (start + 20000) >= t.idleMs - 40 && at - (start + 20000) <= t.idleMs);
}

// A read or write in progress holds off eject, unplug and idle; a card
// error and the power button still end it.
void test_busy_holds_off_timers() {
  SessionTiming t;
  t.idleMs = 1000;
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    s.step(20, h.in);
    h.begin();  // a write that runs long (a slow card)
    h.in.suspended = true;
    h.in.ejected = true;
    uint32_t at = 0;
    CHECK(run(s, h, 40, 10000, at) == End::None);
    h.end();
    h.in.suspended = false;
    // Finished: the eject, long past its grace, ends it at the next poll.
    CHECK(run(s, h, 10000, 11000, at) == End::Eject);
    CHECK(at == 10000);
    CHECK(s.ejectSeen());
  }
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    h.begin();
    h.in.failed = true;
    CHECK(s.step(20, h.in) == End::Error);
  }
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    h.begin();
    h.in.buttonDown = true;
    uint32_t at = 0;
    CHECK(run(s, h, 20, 2000, at) == End::Button);
    CHECK(at >= 20 + t.buttonMs && at <= 40 + t.buttonMs);
  }
}

void test_no_host() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(500);
  uint32_t at = 0;
  CHECK(run(s, h, 500, 500 + t.noHostMs + 100, at) == End::NoHost);
  CHECK(at == 500 + t.noHostMs);
  // A computer in time: no no_host.
  Session s2(t);
  Host h2;
  s2.start(500);
  CHECK(run(s2, h2, 500, 30000, at) == End::None);
  h2.mount();
  CHECK(run(s2, h2, 30000, 500 + t.noHostMs + 5000, at, true) == End::None);
}

void test_eject() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(0);
  h.mount();
  uint32_t at = 0;
  CHECK(run(s, h, 0, 2000, at, true) == End::None);
  h.in.ejected = true;
  CHECK(s.step(2000, h.in) == End::None && s.ejectSeen());
  CHECK(run(s, h, 2020, 4000, at) == End::Eject);
  CHECK(at == 2000 + t.ejectGraceMs);
}

void test_unplugged() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(0);
  h.mount();
  uint32_t at = 0;
  CHECK(run(s, h, 0, 1000, at, true) == End::None);
  // A short suspend, then back: no end, one suspend counted.
  h.in.suspended = true;
  CHECK(run(s, h, 1000, 1000 + t.goneMs - 100, at) == End::None);
  h.in.suspended = false;
  CHECK(run(s, h, 1000 + t.goneMs - 100, 6000, at, true) == End::None);
  CHECK(s.suspends() == 1);
  // A suspend that lasts: the cable is out.
  h.in.suspended = true;
  CHECK(run(s, h, 6000, 20000, at) == End::Unplugged);
  // From the last poll that saw it awake (5980).
  CHECK(at == 5980 + t.goneMs);
  CHECK(s.suspends() == 2);
  // Unconfigured after set-up (a bus reset that does not come back) too.
  Session s2(t);
  Host h2;
  s2.start(0);
  h2.mount();
  CHECK(s2.step(20, h2.in) == End::None);
  h2.in.mounted = false;
  CHECK(run(s2, h2, 40, 10000, at) == End::Unplugged);
  CHECK(at == 20 + t.goneMs);
}

void test_button_bounce() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(0);
  h.mount();
  uint32_t at = 0;
  h.in.buttonDown = true;
  CHECK(run(s, h, 0, t.buttonMs - 20, at) == End::None);
  h.in.buttonDown = false;
  CHECK(s.step(t.buttonMs, h.in) == End::None);
  h.in.buttonDown = true;
  CHECK(run(s, h, 1000, 2000, at) == End::Button);
  CHECK(at == 1000 + t.buttonMs);
}

void test_names() {
  CHECK(std::strcmp(endName(End::Idle), "idle") == 0);
  CHECK(std::strcmp(endName(End::Unplugged), "unplugged") == 0);
  CHECK(std::strcmp(endName(End::NoHost), "no_host") == 0);
}

}  // namespace

int main() {
  test_elapsed();
  test_long_write_does_not_end();
  test_wrap_during_session();
  test_busy_holds_off_timers();
  test_no_host();
  test_eject();
  test_unplugged();
  test_button_bounce();
  test_names();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
