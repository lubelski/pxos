// Timer's countdown (docs/timer.md): a duration set in minutes and
// seconds, started, paused, resumed and reset, its end kept as a time on
// the organizer's clock (the clock chip's), so it runs on through sleep
// and a restart. Pure C++, with no drawing: the App's Timer screen
// (app_timer.cpp) and the firmware's sleep (src/main.cpp) use it.
#pragma once

#include <cstdint>

namespace ui {

constexpr int kTimerMaxSeconds = 99 * 60 + 59;  // 99:59
constexpr int kTimerDefaultSeconds = 5 * 60;

enum class TimerState : uint8_t { Idle, Running, Paused, Done };
const char* timerStateName(TimerState s);  // "idle", "running", "paused", "done"

// "5:00", "0:59", "25:00": minutes and two-digit seconds.
void formatTimer(int seconds, char* out, unsigned len);

// `timer <seconds>` typed at the serial console: true, with the seconds,
// for 1 to kTimerMaxSeconds. Anything else is false.
bool parseTimerCommand(const char* line, int& seconds);

class Timer {
 public:
  // Times are the organizer's clock in ms since 2000-01-01 (App::clockMs).
  TimerState state() const { return state_; }
  int duration() const { return duration_; }
  // Idle only: the duration, 0 to kTimerMaxSeconds. False when unchanged.
  bool setDuration(int seconds);

  // Idle (or Done) to Running, ending `duration()` from `now`. False with
  // a duration of 0.
  bool start(int64_t now);
  bool pause(int64_t now);
  bool resume(int64_t now);
  // Back to Idle, the duration kept.
  bool reset();
  // Running, and its end has come.
  bool due(int64_t now) const { return state_ == TimerState::Running && now >= endMs_; }
  // Running to Done.
  void finish();

  // The time left, in ms: running, to the end (0 once past it); paused,
  // what was left; idle, the duration; done, 0.
  int64_t msLeft(int64_t now) const;
  // When it ends (Running), or went off (Done).
  int64_t endMs() const { return endMs_; }

  // The seconds the screen shows. More than a minute left, the display
  // moves on once a minute from the start (or the resume): 2:30, 1:30,
  // then 1:00 and every second of the last minute, 0:59 to 0:01. What it
  // shows is never less than what is left, and never more by a minute.
  int shownSeconds(int64_t now) const;

  // Where it is, for as-timer: five 32-bit words (the state, the
  // duration, the end in ms as two words, what was left when paused).
  static constexpr int kStateWords = 5;
  void save(uint32_t out[kStateWords]) const;
  // Back from saved words; anything out of range, and a duration of 0
  // (nothing saved yet), is Idle at the default.
  void load(const uint32_t in[kStateWords], int64_t now);

 private:
  TimerState state_ = TimerState::Idle;
  int duration_ = kTimerDefaultSeconds;
  int64_t endMs_ = 0;
  int64_t leftMs_ = 0;  // paused: what was left
  int64_t refMs_ = 0;   // what was left at the start or the last resume
};

}  // namespace ui
