// Timer's host tests (src/ui/timer.h, src/ui/app_timer.cpp), a part of
// test_ui.cpp kept in a file of its own: included there, after the helpers
// it uses (Rig, heldAs, takeStateWrites, renderBoth).
#pragma once

namespace {

std::string timerText(int seconds) {
  char b[16];
  formatTimer(seconds, b, sizeof(b));
  return b;
}

void test_timer_model() {
  CHECK(timerText(300) == "5:00" && timerText(59) == "0:59" && timerText(5999) == "99:59" && timerText(-3) == "0:00");
  int s = 0;
  CHECK(parseTimerCommand("timer 90", s) && s == 90);
  CHECK(parseTimerCommand("timer 5999", s) && s == 5999);
  CHECK(!parseTimerCommand("timer 0", s) && !parseTimerCommand("timer 6000", s) && !parseTimerCommand("timer -3", s));
  CHECK(!parseTimerCommand("timer 5 x", s) && !parseTimerCommand("timer", s) && !parseTimerCommand("timerx", s));

  Timer t;
  CHECK(t.state() == TimerState::Idle && t.duration() == kTimerDefaultSeconds);
  CHECK(t.msLeft(0) == 300000);
  CHECK(t.setDuration(150) && !t.setDuration(150) && !t.setDuration(6000) && !t.setDuration(-1));
  const int64_t t0 = 1000000;
  CHECK(t.start(t0) && !t.start(t0) && t.state() == TimerState::Running);
  CHECK(!t.setDuration(60));  // not while running
  CHECK(t.endMs() == t0 + 150000);
  // Once a minute from the start, then every second of the last minute.
  CHECK(t.shownSeconds(t0) == 150);
  CHECK(t.shownSeconds(t0 + 30000) == 150);
  CHECK(t.shownSeconds(t0 + 59999) == 150);
  CHECK(t.shownSeconds(t0 + 60000) == 90);
  CHECK(t.shownSeconds(t0 + 89500) == 90);  // 60.5 s left: still 1:30
  CHECK(t.shownSeconds(t0 + 90000) == 60);  // the last minute: 1:00
  CHECK(t.shownSeconds(t0 + 91000) == 59);
  CHECK(t.shownSeconds(t0 + 149001) == 1);
  CHECK(!t.due(t0 + 149999) && t.due(t0 + 150000) && t.msLeft(t0 + 160000) == 0);
  // Pause and resume.
  CHECK(t.pause(t0 + 100000) && t.state() == TimerState::Paused && t.msLeft(t0 + 500000) == 50000);
  CHECK(!t.due(t0 + 900000) && t.shownSeconds(t0 + 900000) == 50);
  CHECK(t.resume(t0 + 200000) && t.endMs() == t0 + 250000);
  CHECK(t.due(t0 + 250000));
  t.finish();
  CHECK(t.state() == TimerState::Done && t.msLeft(t0 + 250000) == 0);
  CHECK(t.reset() && t.state() == TimerState::Idle && t.duration() == 150 && !t.reset());
  // A duration of 0 does not start.
  Timer z;
  z.setDuration(0);
  CHECK(!z.start(t0));
  // A minute and a half from a resume: its seconds stay.
  Timer r;
  r.setDuration(600);
  r.start(t0);
  r.pause(t0 + 25000);  // 575 s left: 9:35
  r.resume(t0 + 40000);
  CHECK(r.shownSeconds(t0 + 40000) == 575 && r.shownSeconds(t0 + 99999) == 575 && r.shownSeconds(t0 + 100000) == 515);

  // Saved and loaded, as across a restart: the end is a time on the
  // clock, so the countdown goes on from where it is now.
  uint32_t w[Timer::kStateWords];
  Timer a;
  a.setDuration(1500);
  a.start(t0);
  a.save(w);
  Timer b;
  b.load(w, t0 + 600000);
  CHECK(b.state() == TimerState::Running && b.endMs() == t0 + 1500000 && b.msLeft(t0 + 600000) == 900000);
  CHECK(b.shownSeconds(t0 + 600000) == 900);
  // Past its end at the load: due at once.
  b.load(w, t0 + 2000000);
  CHECK(b.due(t0 + 2000000));
  // Paused, and Done, come back as they were.
  a.pause(t0 + 1000);
  a.save(w);
  b.load(w, t0 + 99999999);
  CHECK(b.state() == TimerState::Paused && b.msLeft(0) == 1499000);
  Timer d;
  d.start(t0);
  d.finish();
  d.save(w);
  b.load(w, t0);
  CHECK(b.state() == TimerState::Done && b.endMs() == t0 + 300000);
  // Nothing saved: 5:00, idle. Nonsense: the same.
  const uint32_t zeros[Timer::kStateWords] = {};
  b.load(zeros, t0);
  CHECK(b.state() == TimerState::Idle && b.duration() == 300);
  const uint32_t bad[Timer::kStateWords] = {9, 60, 0, 0, 0};
  b.load(bad, t0);
  CHECK(b.state() == TimerState::Idle && b.duration() == 300);
  const uint32_t runningNoEnd[Timer::kStateWords] = {1, 60, 0, 0, 0};
  b.load(runningNoEnd, t0);
  CHECK(b.state() == TimerState::Idle);
}

// Upright with the keyboard closed: the fields from y 96, the spinners at
// x 400, the presets from y 274, Start and Reset at the foot.
constexpr Point kTimerMinutes = {96, 166}, kTimerSeconds = {304, 166};
constexpr Point kTimerUp = {434, 129}, kTimerDown = {434, 203};
constexpr Point kTimerPreset(int i) { return {12 + i * 93 + 42, 302}; }
constexpr Point kTimerFirst = {81, 676}, kTimerReset = {237, 676};
constexpr Point kTimerIcon = {399, 640};  // the launcher's 20th cell
constexpr Point kTimerOk = {110, 660};

void openTimerApp(Rig& r) {
  r.tap(kTimerIcon.x, kTimerIcon.y);
  r.after();
  CHECK(r.at("screen=timer"));
}

// A Screen drawn as the firmware draws it after each refresh.
void drawNow(Rig& r, uint32_t at) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  r.app.draw(s, at);
}

void test_timer_screen() {
  TestStore store;
  Rig r(&store);
  openTimerApp(r);
  CHECK(r.at("screen=timer page=1/1 overlay=none"));
  CHECK(logged("ui: timer open state=idle duration=300"));
  renderBoth(r.app, r.t, "timer");
  // Its Options: About only.
  r.tap(kBarMenu, kBarY);
  CHECK(logged("ui: menu open title=Options"));
  r.tap(110, 660);
  // A preset, then the seconds up by 5: 25:05.
  CHECK(r.tap(kTimerPreset(4).x, kTimerPreset(4).y) == Refresh::Fast);
  CHECK(logged("ui: timer preset minutes=25"));
  CHECK(r.tap(kTimerPreset(4).x, kTimerPreset(4).y) == Refresh::None);  // already 25
  CHECK(r.tap(kTimerSeconds.x, kTimerSeconds.y) == Refresh::Fast);
  CHECK(r.tap(kTimerUp.x, kTimerUp.y) == Refresh::Fast);
  CHECK(logged("ui: timer set duration=1505"));
  renderBoth(r.app, r.t, "timer-set");
  // The minutes wrap: 25 down 26 times is 99.
  r.tap(kTimerMinutes.x, kTimerMinutes.y);
  for (int i = 0; i < 26; ++i) r.tap(kTimerDown.x, kTimerDown.y);
  CHECK(r.app.timer().duration() == 99 * 60 + 5);
  for (int i = 0; i < 26; ++i) r.tap(kTimerUp.x, kTimerUp.y);
  CHECK(r.app.timer().duration() == 1505);
  // Its state is written at every change, wherever the person is.
  const uint32_t timerBit = 1u << r.app.appPrefs().find("timer", AppPrefsKind::Unsaved);
  CHECK((takeStateWrites(r) & timerBit) != 0);

  // Start: what is left, large, and when it ends.
  CHECK(r.tap(kTimerFirst.x, kTimerFirst.y) == Refresh::Fast);
  CHECK(logged("ui: timer start seconds=1505 end=2026-11-29T10:07:"));
  CHECK(r.at("screen=timer page=1/1 overlay=none"));
  drawNow(r, r.t);
  renderBoth(r.app, r.t, "timer-running");
  // Nothing to draw within the minute; the next minute, one fast refresh.
  const uint32_t started = r.t;
  CHECK(r.app.tick(started + 30000) == Refresh::None);
  CHECK(r.app.tick(started + 60000) == Refresh::Fast);
  drawNow(r, started + 60000);
  CHECK(r.app.tick(started + 61000) == Refresh::None);
  // Pause, Resume, Reset.
  r.t = started + 65000;
  CHECK(r.tap(kTimerFirst.x, kTimerFirst.y) == Refresh::Fast);
  CHECK(logged("ui: timer pause left_ms=1439000"));
  renderBoth(r.app, r.t, "timer-paused");
  CHECK(r.app.tick(r.t + 600000) == Refresh::None);  // paused: nothing moves
  CHECK(r.tap(kTimerFirst.x, kTimerFirst.y) == Refresh::Fast);
  CHECK(logged("ui: timer resume left_ms="));
  CHECK(r.tap(kTimerReset.x, kTimerReset.y) == Refresh::Fast);
  CHECK(logged("ui: timer reset duration=1505"));
  CHECK(r.app.timer().state() == TimerState::Idle);

  // It goes off wherever the person is: one minute, then Home.
  r.tap(kTimerPreset(0).x, kTimerPreset(0).y);
  r.tap(kTimerFirst.x, kTimerFirst.y);
  const uint32_t go = r.t;
  r.key(Key::BottomButton);
  CHECK(r.at("screen=launcher"));
  CHECK(r.app.tick(go + 59000) == Refresh::None);
  CHECK(!r.app.timerAlerting());
  // The end: the alert over the launcher, inverted at once, the light on.
  CHECK(r.app.tick(go + 60000) == Refresh::Fast);
  CHECK(logged("ui: timer done late_ms=0 screen=launcher"));
  CHECK(r.at("screen=launcher page=1/2 overlay=timer_done"));
  CHECK(r.app.timerAlerting() && r.app.timerLightPulse());
  renderBoth(r.app, go + 60000, "timer-done-inverted");
  CHECK(r.app.tick(go + 60100) == Refresh::None);
  CHECK(r.app.tick(go + 60700) == Refresh::Fast && !r.app.timerLightPulse());
  renderBoth(r.app, go + 60700, "timer-done");
  // The blinks: two to a burst, a burst every 5 s, for a minute: 24, the
  // light on with each and off between.
  int blinks = 1, pulses = 1, refreshes = 2;
  bool light = false;
  for (uint32_t ms = 60800; ms < 60000 + 60000; ms += 100) {
    const Refresh f = r.app.tick(go + ms);
    if (f != Refresh::None) ++refreshes;
    if (r.app.timerLightPulse() && !light) ++pulses;
    light = r.app.timerLightPulse();
    CHECK(r.app.timerAlerting());
  }
  for (const std::string& l : logLines) blinks += l.rfind("ui: timer blink n=", 0) == 0 ? 1 : 0;
  CHECK(pulses == 24 && refreshes == 48);
  // A minute on: the blinks stop, a full refresh, the alert stays up.
  CHECK(r.app.tick(go + 120000) == Refresh::Full);
  CHECK(logged("ui: timer blink stop why=timeout blinks=24"));
  CHECK(!r.app.timerAlerting() && !r.app.timerLightPulse());
  CHECK(r.at("screen=launcher page=1/2 overlay=timer_done"));
  // Other taps do nothing; OK: back to its duration, a full refresh.
  r.t = go + 125000;
  CHECK(r.tap(240, 200) == Refresh::None);
  CHECK(r.tap(kTimerOk.x, kTimerOk.y) == Refresh::Full);
  CHECK(logged("ui: timer dismissed why=ok"));
  CHECK(r.at("screen=launcher page=1/2 overlay=none"));
  CHECK(r.app.timer().state() == TimerState::Idle && r.app.timer().duration() == 60);
  (void)blinks;

  // Over a menu, the menu gives way. Over a dialog, the alert waits for
  // it and the screen blinks all the same; Home is its OK.
  {
    Rig m;
    m.app.startTimer(5, m.t, "serial");
    m.tap(kBarMenu, kBarY);
    CHECK(m.app.tick(m.t + 5000) == Refresh::Fast);
    CHECK(logged("ui: close overlay=menu why=timer"));
    CHECK(m.at("screen=launcher page=1/2 overlay=timer_done"));
    CHECK(m.key(Key::BottomButton) == Refresh::Full);
    CHECK(logged("ui: timer dismissed why=home"));
    CHECK(m.at("screen=launcher page=1/2 overlay=none"));

    Rig d;
    d.tap(kCell(3), kRow(0));  // Clock
    d.after();
    d.tap(kBarMenu, kBarY);
    d.tap(150, 54 + 6 + 30);  // Set Time…
    CHECK(d.at("screen=clock page=1/1 overlay=set_time"));
    d.app.startTimer(3, d.t, "serial");
    CHECK(d.app.tick(d.t + 3000) == Refresh::Fast);
    CHECK(logged("ui: timer alert waits overlay=open"));
    CHECK(d.at("screen=clock page=1/1 overlay=set_time") && d.app.timerAlerting());
    d.t += 3000;
    d.tap(kDialogCancel.x, kDialogCancel.y);
    CHECK(d.at("screen=clock page=1/1 overlay=timer_done"));
  }

  // The serial command: anywhere, and refused out of range.
  {
    Rig q;
    CHECK(q.app.startTimer(90, q.t, "serial") == Refresh::None);  // the launcher shows nothing of it
    CHECK(logged("ui: timer start seconds=90 end=2026-11-29T09:42:30 from=serial"));
    CHECK(q.app.timerMsLeft(q.t) == 90000 && q.app.timerMsLeft(q.t + 100000) == 0);
    CHECK(q.app.startTimer(0, q.t, "serial") == Refresh::None);
    CHECK(logged("ui: timer refused reason=range seconds=0 from=serial"));
    openTimerApp(q);
    drawNow(q, q.t);
    CHECK(q.app.startTimer(30, q.t, "serial") == Refresh::Fast);
    Rig idle;
    CHECK(idle.app.timerMsLeft(idle.t) == -1);
  }

  // Asleep with it running: the sleep screen says when it ends; a wake
  // after its end, as the timer's wake brings, sets it off.
  {
    Rig s(&store);
    s.app.setAppPrefs(organizerAppPrefs());
    s.app.startTimer(600, s.t, "serial");
    s.app.sleep(s.t, 80);
    renderBoth(s.app, s.t, "sleep-timer");
    CHECK(s.app.tick(s.t + 700000) == Refresh::None);  // asleep: nothing
    const int64_t woke = s.app.clockMs(s.t) + 600000 - 18750;  // the early wake (power.h)
    s.app.wake(s.t + 1000, woke);
    CHECK(s.app.tick(s.t + 1000) == Refresh::None);  // 18.75 s early: it waits, awake
    CHECK(s.app.timerMsLeft(s.t + 1000) == 18750);
    CHECK(s.app.tick(s.t + 1000 + 18750) == Refresh::Fast);
    CHECK(logged("ui: timer done late_ms=0"));
    // A sleep before OK: the alert comes back at the wake, without blinks.
    s.app.sleep(s.t + 30000, 80);
    CHECK(logged("ui: timer blink stop why=sleep"));
    renderBoth(s.app, s.t + 30000, "sleep-timer-done");
    s.app.wake(s.t + 40000, s.app.clockMs(s.t + 40000));
    CHECK(s.at("screen=launcher page=1/2 overlay=timer_done") && !s.app.timerAlerting());
  }

  // A deep sleep (a boot): the state as NVS holds it. Running, it goes off
  // at the first tick past its end; done and not seen, its alert opens.
  {
    Rig a(&store);
    openTimerApp(a);
    a.app.startTimer(120, a.t, "serial");
    a.app.sleep(a.t, 80);
    const ResumeState rs = a.app.resumeState(a.t);
    CHECK(rs.screen == 10);
    Rig b(&store);
    b.app.setAppPrefs(a.app.appPrefs());
    CHECK(logged("ui: timer load state=running duration=120"));
    b.app.restore(rs, b.t, rs.clockMs + 130000);
    CHECK(b.at("screen=timer page=1/1 overlay=none"));
    CHECK(b.app.tick(b.t) == Refresh::Fast);
    CHECK(logged("ui: timer done late_ms=10000 screen=timer"));
    CHECK(b.at("screen=timer page=1/1 overlay=timer_done"));
    b.app.sleep(b.t + 100, 80);
    Rig c(&store);
    c.app.setAppPrefs(b.app.appPrefs());
    c.app.restore(b.app.resumeState(b.t + 100), c.t, b.app.clockMs(b.t + 100));
    CHECK(c.at("screen=timer page=1/1 overlay=timer_done") && !c.app.timerAlerting());
    CHECK(c.tap(kTimerOk.x, kTimerOk.y) == Refresh::Full);
    CHECK(c.app.timer().state() == TimerState::Idle && c.app.timer().duration() == 120);
  }

  // With the keyboard open, and turned.
  r.tap(kTimerIcon.x, kTimerIcon.y);
  r.after();
  r.tap(kBarKeyboard, kBarY);
  CHECK(r.at("screen=timer page=1/1 overlay=none kb=letters"));
  renderBoth(r.app, r.t, "timer-keyboard");
  {
    Rig t(heldAs(Orientation::RightEdgeUp));
    // The Timer icon: turned, page 1 holds 18; the 20th is on page 2.
    t.app.key(Key::LeftButton, t.t += 1000);  // the lower button, Page down
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 1 * 115 + 57, 56 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=timer page=1/1 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-timer");
    t.app.startTimer(45, t.t, "serial");
    renderBoth(t.app, t.t, "turned-timer-running");
    t.app.tick(t.t + 45000);
    t.app.tick(t.t + 45700);
    renderBoth(t.app, t.t + 45700, "turned-timer-done");
  }
}

}  // namespace
