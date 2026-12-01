#include "timer.h"

#include <cstdio>

namespace ui {

const char* timerStateName(TimerState s) {
  switch (s) {
    case TimerState::Idle:
      return "idle";
    case TimerState::Running:
      return "running";
    case TimerState::Paused:
      return "paused";
    case TimerState::Done:
      return "done";
  }
  return "?";
}

void formatTimer(int seconds, char* out, unsigned len) {
  if (seconds < 0) seconds = 0;
  std::snprintf(out, len, "%d:%02d", seconds / 60, seconds % 60);
}

bool parseTimerCommand(const char* line, int& seconds) {
  int n = 0;
  char extra = 0;
  if (std::sscanf(line, "timer %d %c", &n, &extra) != 1) return false;
  if (n < 1 || n > kTimerMaxSeconds) return false;
  seconds = n;
  return true;
}

bool Timer::setDuration(int seconds) {
  if (state_ != TimerState::Idle || seconds < 0 || seconds > kTimerMaxSeconds || seconds == duration_) return false;
  duration_ = seconds;
  return true;
}

bool Timer::start(int64_t now) {
  if (state_ == TimerState::Running || state_ == TimerState::Paused || duration_ <= 0) return false;
  state_ = TimerState::Running;
  refMs_ = static_cast<int64_t>(duration_) * 1000;
  endMs_ = now + refMs_;
  return true;
}

bool Timer::pause(int64_t now) {
  if (state_ != TimerState::Running) return false;
  leftMs_ = msLeft(now);
  state_ = TimerState::Paused;
  return true;
}

bool Timer::resume(int64_t now) {
  if (state_ != TimerState::Paused) return false;
  state_ = TimerState::Running;
  refMs_ = leftMs_;
  endMs_ = now + leftMs_;
  return true;
}

bool Timer::reset() {
  if (state_ == TimerState::Idle) return false;
  state_ = TimerState::Idle;
  endMs_ = leftMs_ = refMs_ = 0;
  return true;
}

void Timer::finish() {
  if (state_ == TimerState::Running) state_ = TimerState::Done;
}

int64_t Timer::msLeft(int64_t now) const {
  switch (state_) {
    case TimerState::Running:
      return endMs_ > now ? endMs_ - now : 0;
    case TimerState::Paused:
      return leftMs_;
    case TimerState::Idle:
      return static_cast<int64_t>(duration_) * 1000;
    case TimerState::Done:
      return 0;
  }
  return 0;
}

int Timer::shownSeconds(int64_t now) const {
  const int64_t left = msLeft(now);
  const int ceilLeft = static_cast<int>((left + 999) / 1000);
  if (state_ != TimerState::Running || left <= 60000) return ceilLeft;
  // Once a minute from the start: the seconds of the start stay, the
  // minutes count down.
  const int64_t gone = refMs_ - left;
  const int shown = static_cast<int>((refMs_ + 999) / 1000 - 60 * (gone / 60000));
  return shown < ceilLeft ? ceilLeft : shown;
}

void Timer::save(uint32_t out[kStateWords]) const {
  out[0] = static_cast<uint32_t>(state_);
  out[1] = static_cast<uint32_t>(duration_);
  out[2] = static_cast<uint32_t>(static_cast<uint64_t>(endMs_));
  out[3] = static_cast<uint32_t>(static_cast<uint64_t>(endMs_) >> 32);
  out[4] = static_cast<uint32_t>(leftMs_);
}

void Timer::load(const uint32_t in[kStateWords], int64_t now) {
  *this = Timer();
  if (in[0] > static_cast<uint32_t>(TimerState::Done) || in[1] > static_cast<uint32_t>(kTimerMaxSeconds)) return;
  const int64_t end = static_cast<int64_t>(static_cast<uint64_t>(in[3]) << 32 | in[2]);
  state_ = static_cast<TimerState>(in[0]);
  // Nothing saved yet (or 0:00 set): the default.
  duration_ = in[1] == 0 ? kTimerDefaultSeconds : static_cast<int>(in[1]);
  if (state_ == TimerState::Running || state_ == TimerState::Done) {
    if (end <= 0) {
      *this = Timer();
      return;
    }
    endMs_ = end;
    // The display counts its minutes from here.
    refMs_ = endMs_ > now ? endMs_ - now : 0;
  }
  if (state_ == TimerState::Paused) {
    if (in[4] > static_cast<uint32_t>(kTimerMaxSeconds) * 1000u) {
      *this = Timer();
      return;
    }
    leftMs_ = in[4];
  }
}

}  // namespace ui
