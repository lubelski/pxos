// When a drive mode session ends (drive_session.h).

#include "drive_session.h"

namespace usb_drive {

const char* endName(End e) {
  switch (e) {
    case End::None:
      return "none";
    case End::Eject:
      return "eject";
    case End::Unplugged:
      return "unplugged";
    case End::NoHost:
      return "no_host";
    case End::Idle:
      return "idle";
    case End::Button:
      return "button";
    case End::Error:
      return "error";
  }
  return "unknown";
}

uint32_t elapsedMs(uint32_t nowMs, uint32_t sinceMs) {
  const uint32_t d = nowMs - sinceMs;
  return d > 0x7FFFFFFFu ? 0 : d;
}

void Session::start(uint32_t nowMs) {
  startedMs_ = activityMs_ = quietSinceMs_ = nowMs;
}

End Session::step(uint32_t nowMs, const SessionInputs& in) {
  if (in.failed) return End::Error;
  const bool busy = in.ioStarted != in.ioFinished;
  if (busy || in.ioFinished != ioFinished_) activityMs_ = nowMs;
  ioFinished_ = in.ioFinished;

  if (in.mounted && !hostSetUp_) {
    hostSetUp_ = true;
    activityMs_ = nowMs;
  }
  if (in.suspended && !wasSuspended_) ++suspends_;
  wasSuspended_ = in.suspended;
  if (!hostSetUp_ || busy || (in.mounted && !in.suspended)) quietSinceMs_ = nowMs;

  if (in.buttonDown) {
    if (!buttonWasDown_) buttonSinceMs_ = nowMs;
    buttonWasDown_ = true;
    if (elapsedMs(nowMs, buttonSinceMs_) >= t_.buttonMs) return End::Button;
  } else {
    buttonWasDown_ = false;
  }

  if (in.ejected && !ejectSeen_) {
    ejectSeen_ = true;
    ejectMs_ = nowMs;
  }
  if (busy) return End::None;
  if (ejectSeen_) return elapsedMs(nowMs, ejectMs_) >= t_.ejectGraceMs ? End::Eject : End::None;
  if (!hostSetUp_) return elapsedMs(nowMs, startedMs_) >= t_.noHostMs ? End::NoHost : End::None;
  if (elapsedMs(nowMs, quietSinceMs_) >= t_.goneMs) return End::Unplugged;
  if (elapsedMs(nowMs, activityMs_) >= t_.idleMs) return End::Idle;
  return End::None;
}

}  // namespace usb_drive
