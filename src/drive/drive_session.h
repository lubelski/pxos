// When a drive mode session ends (usb_drive.h). Pure C++, so the host tests
// can drive it with any clock (test/host/test_drive_session.cpp).
//
// Every time here is the polling task's own clock. TinyUSB's callbacks run
// on another task and only count the reads and writes they start and
// finish; the session turns a change in those counts into "the computer
// did something, now". It never compares a time taken on another task with
// its own, since that time can be later than `now` and the unsigned
// difference then wraps to a huge one: that ended the first device session
// as `idle` 17 s in, in the middle of a write (2026-12-07).
#pragma once

#include <cstdint>

namespace usb_drive {

// Why a drive mode ended. None while it goes on.
enum class End : uint8_t { None, Eject, Unplugged, NoHost, Idle, Button, Error };
const char* endName(End e);

// Milliseconds from `sinceMs` to `nowMs` on a millis() clock, wrap and all.
// 0 when `sinceMs` is later than `nowMs` (up to 2^31 ms later), so a time
// that is a little ahead never reads as a long wait.
uint32_t elapsedMs(uint32_t nowMs, uint32_t sinceMs);

struct SessionTiming {
  // No read or write from the computer this long, once it has set the
  // drive up.
  uint32_t idleMs = 5u * 60u * 1000u;
  // No computer has set the drive up after this long.
  uint32_t noHostMs = 60u * 1000u;
  // The computer had set the drive up, then the bus stayed suspended or
  // unconfigured this long: the cable is taken to be out (usb_drive.cpp
  // says why a pulled cable looks like a suspend).
  uint32_t goneMs = 3000;
  // After the computer's eject, time for TinyUSB to send its answer.
  uint32_t ejectGraceMs = 500;
  // The power button counts once held this long.
  uint32_t buttonMs = 200;
};

// What the poll sees, each time.
struct SessionInputs {
  bool mounted = false;    // tud_mounted(): the computer configured the device
  bool suspended = false;  // tud_suspended()
  bool buttonDown = false;
  bool ejected = false;    // the computer sent START STOP UNIT with LoEj
  bool failed = false;     // a card read or write failed
  // Reads and writes the callbacks have started and finished, counted on
  // their task. started != finished means one is running now.
  uint32_t ioStarted = 0;
  uint32_t ioFinished = 0;
};

class Session {
 public:
  explicit Session(const SessionTiming& timing = SessionTiming()) : t_(timing) {}

  void start(uint32_t nowMs);
  // Why the session should end now, or End::None. While a read or write is
  // running, nothing but a card error or the power button ends it: not the
  // idle or unplug timers, and not the eject's grace.
  End step(uint32_t nowMs, const SessionInputs& in);

  bool hostSetUp() const { return hostSetUp_; }
  // The eject has been seen: the caller marks the medium not present.
  bool ejectSeen() const { return ejectSeen_; }
  uint32_t suspends() const { return suspends_; }

 private:
  SessionTiming t_;
  uint32_t startedMs_ = 0;
  uint32_t activityMs_ = 0;  // the last poll that saw a read or write
  uint32_t quietSinceMs_ = 0;
  uint32_t ejectMs_ = 0;
  uint32_t buttonSinceMs_ = 0;
  uint32_t ioFinished_ = 0;
  uint32_t suspends_ = 0;
  bool hostSetUp_ = false;
  bool ejectSeen_ = false;
  bool wasSuspended_ = false;
  bool buttonWasDown_ = false;
};

}  // namespace usb_drive
