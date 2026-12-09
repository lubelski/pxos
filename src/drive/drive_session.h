// When a Drive session ends (docs/drive.md). Pure C++, so the host tests can
// drive it with any clock (test/host/test_drive.cpp).
//
// Every time here is the polling task's own clock. TinyUSB's callbacks run
// on another task and only count the reads and writes they start and
// finish; the session turns a change in those counts into "the computer
// did something, now". It never compares a time taken on another task with
// its own, since that time can be later than `now` and the unsigned
// difference then wraps to a huge one: that ended the probe's first device
// session as `idle` 17 s in, in the middle of a write (2026-12-07).
//
// While the computer holds the drive (it set the drive up, has not ejected
// it, and the bus is not suspended), no timer ends the session: to the
// computer, a drive that goes while mounted was pulled out unsafely
// (2026-12-08, the probe's idle end). Only the computer's eject, the bus
// going quiet (a pulled cable), a card error, or the power button held for
// kForceMs ends it then.
#pragma once

#include <cstdint>

namespace drive {

// Why a session ended. None while it goes on. Stored in the result record
// (drive_records.h) by number: new ones go at the end.
enum class End : uint8_t {
  None = 0,
  Eject = 1,      // the computer ejected the drive
  Unplugged = 2,  // the computer had it, then the bus went quiet: a pulled cable
  NoHost = 3,     // no computer set the drive up in time
  Idle = 4,       // nothing moved for idleMs after an eject or a suspend
  Button = 5,     // the power button: before the computer had it, or held kForceMs
  Error = 6,      // a card read or write failed
  Usb = 7,        // USB did not start
  NoCard = 8,     // the card did not open
};
constexpr int kEndCount = 9;
const char* endName(End e);

// Milliseconds from `sinceMs` to `nowMs` on a millis() clock, wrap and all.
// 0 when `sinceMs` is later than `nowMs` (up to 2^31 ms later), so a time
// that is a little ahead never reads as a long wait.
uint32_t elapsedMs(uint32_t nowMs, uint32_t sinceMs);

struct SessionTiming {
  // After the computer ejected the drive or the bus was suspended, the most
  // time with no read or write starting or finishing: a backstop for a
  // transfer that never finishes. Never counts while the computer holds the
  // drive.
  uint32_t idleMs = 5u * 60u * 1000u;
  // No computer has set the drive up after this long.
  uint32_t noHostMs = 3u * 60u * 1000u;
  // The computer had set the drive up, then the bus stayed suspended or
  // unconfigured this long: the cable is taken to be out (usb_drive.cpp
  // says why a pulled cable looks like a suspend).
  uint32_t goneMs = 3000;
  // After the computer's eject, time for TinyUSB to send its answer.
  uint32_t ejectGraceMs = 500;
  // The power button counts once held this long.
  uint32_t buttonMs = 200;
  // While the computer holds the drive, a press only says "eject on the
  // computer first"; held this long it ends the session anyway.
  uint32_t forceMs = 5000;
  // How long that notice stays after the button comes up.
  uint32_t noticeMs = 8000;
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

// What the screen says besides the session's state.
enum class Notice : uint8_t { None, EjectFirst };

class Session {
 public:
  explicit Session(const SessionTiming& timing = SessionTiming()) : t_(timing) {}

  void start(uint32_t nowMs);
  // Why the session should end now, or End::None. While a read or write is
  // running, nothing but a card error or the power button ends it: not the
  // unplug timer, and not the eject's grace.
  End step(uint32_t nowMs, const SessionInputs& in);

  bool hostSetUp() const { return hostSetUp_; }
  // The computer holds the drive: set up, not ejected, not suspended.
  bool holding() const { return holding_; }
  // The eject has been seen: the caller marks the medium not present.
  bool ejectSeen() const { return ejectSeen_; }
  // A read or write started or finished at the last step, or one is running.
  bool active() const { return active_; }
  uint32_t suspends() const { return suspends_; }
  // Ended by the power button held kForceMs while the computer held the
  // drive: to the computer, an unsafe removal.
  bool forced() const { return forced_; }
  // From the computer setting the drive up to its eject; UINT32_MAX when
  // either has not happened.
  uint32_t ejectAfterHostMs() const;
  Notice notice(uint32_t nowMs) const;

 private:
  SessionTiming t_;
  uint32_t startedMs_ = 0;
  uint32_t hostSetUpMs_ = 0;
  uint32_t quietSinceMs_ = 0;  // the bus quiet (suspended or unconfigured) since
  uint32_t progressMs_ = 0;    // a count last moved, or the computer last held the drive
  uint32_t ejectMs_ = 0;
  uint32_t buttonSinceMs_ = 0;
  uint32_t noticeMs_ = 0;
  uint32_t ioStarted_ = 0;
  uint32_t ioFinished_ = 0;
  uint32_t suspends_ = 0;
  bool hostSetUp_ = false;
  bool holding_ = false;
  bool ejectSeen_ = false;
  bool active_ = false;
  bool wasSuspended_ = false;
  bool buttonWasDown_ = false;
  bool noticeShown_ = false;
  bool forced_ = false;
};

}  // namespace drive
