// When a Drive session ends (drive_session.h).

#include "drive_session.h"

namespace drive {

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
    case End::Usb:
      return "usb";
    case End::NoCard:
      return "no_card";
  }
  return "unknown";
}

uint32_t elapsedMs(uint32_t nowMs, uint32_t sinceMs) {
  const uint32_t d = nowMs - sinceMs;
  return d > 0x7FFFFFFFu ? 0 : d;
}

void Session::start(uint32_t nowMs) { startedMs_ = quietSinceMs_ = progressMs_ = nowMs; }

uint32_t Session::ejectAfterHostMs() const {
  if (!hostSetUp_ || !ejectSeen_) return UINT32_MAX;
  return elapsedMs(ejectMs_, hostSetUpMs_);
}

Notice Session::notice(uint32_t nowMs) const {
  if (!noticeShown_) return Notice::None;
  if (buttonWasDown_ || elapsedMs(nowMs, noticeMs_) < t_.noticeMs) return Notice::EjectFirst;
  return Notice::None;
}

End Session::step(uint32_t nowMs, const SessionInputs& in) {
  if (in.failed) return End::Error;
  const bool busy = in.ioStarted != in.ioFinished;
  const bool moved = in.ioStarted != ioStarted_ || in.ioFinished != ioFinished_;
  active_ = busy || moved;
  ioStarted_ = in.ioStarted;
  ioFinished_ = in.ioFinished;

  if (in.mounted && !hostSetUp_) {
    hostSetUp_ = true;
    hostSetUpMs_ = nowMs;
  }
  if (in.suspended && !wasSuspended_) ++suspends_;
  wasSuspended_ = in.suspended;
  if (in.ejected && !ejectSeen_) {
    ejectSeen_ = true;
    ejectMs_ = nowMs;
  }
  holding_ = hostSetUp_ && in.mounted && !in.suspended && !ejectSeen_;

  // The bus is quiet once the computer had the drive and it is suspended
  // or unconfigured; a transfer running counts as not quiet.
  if (!hostSetUp_ || busy || (in.mounted && !in.suspended)) quietSinceMs_ = nowMs;
  // The idle backstop counts only while the computer does not hold the
  // drive, from the last count that moved. A transfer that hangs does not
  // move the counts, so it cannot hold the session open for ever.
  if (holding_ || moved) progressMs_ = nowMs;

  // The power button. Before the computer has the drive, or after it let go
  // (ejected, suspended), a press ends the session: nothing is mounted. While
  // it holds the drive, a press shows "eject on the computer first", and
  // only a hold of kForceMs ends it.
  if (in.buttonDown) {
    if (!buttonWasDown_) buttonSinceMs_ = nowMs;
    buttonWasDown_ = true;
    const uint32_t held = elapsedMs(nowMs, buttonSinceMs_);
    if (!holding_) {
      if (held >= t_.buttonMs) return End::Button;
    } else {
      if (held >= t_.buttonMs) {
        noticeShown_ = true;
        noticeMs_ = nowMs;  // the notice stays noticeMs after the button comes up
      }
      if (held >= t_.forceMs) {
        forced_ = true;
        return End::Button;
      }
    }
  } else {
    buttonWasDown_ = false;
  }

  // The backstop first: a transfer that hangs after the eject or a suspend
  // would otherwise hold the eject's grace and the unplug rule off for ever.
  if (hostSetUp_ && !holding_ && elapsedMs(nowMs, progressMs_) >= t_.idleMs) return End::Idle;
  if (ejectSeen_) {
    if (busy) return End::None;
    return elapsedMs(nowMs, ejectMs_) >= t_.ejectGraceMs ? End::Eject : End::None;
  }
  if (!hostSetUp_) return !busy && elapsedMs(nowMs, startedMs_) >= t_.noHostMs ? End::NoHost : End::None;
  if (!busy && elapsedMs(nowMs, quietSinceMs_) >= t_.goneMs) return End::Unplugged;
  return End::None;
}

}  // namespace drive
