// The 12-hour or 24-hour clock (Preferences > Date and Time, docs/clock.md): the
// toggle beside Set Time, Set Time and Event Time on each clock, and the
// screens that show a time of day drawn on the 24-hour clock (their
// 12-hour renders are the screens' own tests'). A part of test_ui.cpp
// kept in a file of its own: included there, after the helpers it uses
// (Rig, prefsCtl, the Datebook helpers in test_ui_datebook.h). Placeholder
// events only.
#pragma once

namespace {

Settings onClock(TimeFormat f) {
  Settings s = testDefaults();
  s.clockSeconds = toSeconds({2026, 11, 29, 13, 30, 0});
  s.timeFormat = f;
  return s;
}

void openDateTime(Rig& r) {
  r.tap(kAppX(AppId::Prefs), kAppY(AppId::Prefs));
  r.after();
  CHECK(r.panel("Date and Time") == Refresh::Fast);
  CHECK(r.at("screen=prefs:date_time"));
}

void test_clock_format_prefs() {
  // The toggle sits beside Set Time's field, its right edge the boxes',
  // and the field keeps room for the widest time, in every orientation.
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    Settings s = heldAs(o);
    s.clockSeconds = toSeconds({2026, 11, 29, 12, 59, 0});
    Rig r(s);
    ResumeState at;
    at.screen = 3;  // Preferences: 0, General before the eight panels, is Date and Time
    at.clockMs = s.clockSeconds * 1000;
    r.app.restore(at, r.t, at.clockMs);
    const Rect field = r.app.prefsControlAt(0), date = r.app.prefsControlAt(1), toggle = r.app.prefsToggleAt(2);
    CHECK(toggle.w > 0 && toggle.right() == date.right());
    CHECK(toggle.y >= field.y && toggle.bottom() <= field.bottom());
    CHECK(field.x == date.x && field.right() + 16 <= toggle.x && field.right() <= r.app.prefsToggleWordAt(2, 0).x);
    CHECK(16 + Surface::textWidth(fonts::kStandard, "12:59 pm") + 8 <= field.w);
    const Rect twelve = r.app.prefsToggleWordAt(2, 0), twentyFour = r.app.prefsToggleWordAt(2, 1);
    CHECK(twelve.w >= kTouchMin && twentyFour.w >= kTouchMin && twelve.h >= kTouchMin && twelve.right() == twentyFour.x);
  }

  Rig r(onClock(TimeFormat::TwelveHour));
  openDateTime(r);
  CHECK(r.app.timeFormat() == TimeFormat::TwelveHour);
  // 24-hr: the clock changes, is saved, and every time shown follows it.
  const Point on = r.app.tapPoint(r.app.prefsToggleWordAt(2, 1));
  CHECK(r.tap(on.x, on.y) == Refresh::Fast);
  CHECK(logged("ui: toggle name=clock on=1"));
  CHECK(logged("ui: time_format 24-hour why=preferences"));
  CHECK(r.app.timeFormat() == TimeFormat::TwentyFourHour && r.app.takeSettingsChanged());
  CHECK(r.tap(on.x, on.y) == Refresh::None);  // already chosen
  renderBoth(r.app, r.t, "prefs-date-time-24-hour");
  // A restart keeps it: the settings record carries it.
  {
    uint8_t bytes[kSettingsBytes];
    encodeSettings(r.app.settings(), bytes);
    Settings back = testDefaults();
    CHECK(decodeSettings(bytes, sizeof(bytes), back) && back.timeFormat == TimeFormat::TwentyFourHour);
    Rig again(back);
    CHECK(again.app.timeFormat() == TimeFormat::TwentyFourHour);
  }
  gApp = &r.app;

  // Set Time on the 24-hour clock: the hour 0 to 23, no am or pm. Up
  // eleven times from 13 is 0; the log keeps its 12-hour form.
  CHECK(r.tap(prefsCtl(0).x, prefsCtl(0).y) == Refresh::Fast);
  CHECK(r.at(dateTimeAt(uprightWindow(), " overlay=set_time").c_str()));
  renderBoth(r.app, r.t, "set-time-24-hour");
  CHECK(tapDialog(r, 95, 575) == Refresh::None);  // where am is on the 12-hour clock
  CHECK(tapDialog(r, 90, 450) == Refresh::Fast);  // the hour
  for (int i = 0; i < 11; ++i) tapDialog(r, 420, 400);
  CHECK(tapButton(r, 0) == Refresh::Fast);
  CHECK(logged("ui: set_time 12:30 am"));
  CHECK(r.app.now(r.t).hour == 0 && r.app.now(r.t).minute == 30);
  // Down from 0 is 23.
  r.tap(prefsCtl(0).x, prefsCtl(0).y);
  tapDialog(r, 90, 450);
  tapDialog(r, 420, 480);
  tapButton(r, 0);
  CHECK(logged("ui: set_time 11:30 pm"));
  CHECK(r.app.now(r.t).hour == 23);

  // 12-hr again.
  const Point off = r.app.tapPoint(r.app.prefsToggleWordAt(2, 0));
  CHECK(r.tap(off.x, off.y) == Refresh::Fast);
  CHECK(logged("ui: toggle name=clock on=0"));
  CHECK(logged("ui: time_format 12-hour why=preferences"));
  CHECK(r.app.timeFormat() == TimeFormat::TwelveHour);
}

// Event Time's am and pm, on the 12-hour clock: Start's moves End with it;
// End's before Start ends the next day. On the 24-hour clock they are not
// there.
void test_clock_format_event_time() {
  TestStore store;
  seedEvents(store, designEvents());
  const int32_t sat = dayOf(2026, 12, 5);
  EventBook book(&store.events);
  book.load();
  const std::vector<DaySlot> slots = daySlots(book.all(), sat, 8, 20);
  {
    Rig r(onSaturday(), &store, nullptr);
    openDatebookApp(r);
    r.tap(40, dayRowY(slotRow(slots, 9 * 60), 1));  // Swim, 9:00 to 10:00 am
    tapRow(r, 1);
    CHECK(over(r, "event_time"));
    CHECK(tapRow(r, 8) == Refresh::None);  // am: already
    CHECK(tapRow(r, 9) == Refresh::Fast);  // pm: 9:00 to 10:00 pm
    renderBoth(r.app, r.t, "datebook-event-time-pm");
    CHECK(tapRow(r, 9) == Refresh::None);
    tapRow(r, 1);  // End
    CHECK(tapRow(r, 8) == Refresh::Fast);  // am: 10:00 am, the next day
    // Up on End's hour runs on through the day: 11 am, then 12 pm.
    tapRow(r, 5);
    tapRow(r, 5);
    tapButton(r, 0);
    CHECK(logged("ui: event time 21:00 – 12:00 Sun"));
  }
  {
    Settings s = onSaturday();
    s.timeFormat = TimeFormat::TwentyFourHour;
    Rig t(s, &store, nullptr);
    openDatebookApp(t);
    t.tap(40, dayRowY(slotRow(slots, 9 * 60), 1));
    renderBoth(t.app, t.t, "datebook-details-24-hour");
    tapRow(t, 1);
    renderBoth(t.app, t.t, "datebook-event-time-24-hour");
    CHECK(tapRow(t, 9) == Refresh::None);
    for (int i = 0; i < 4; ++i) tapRow(t, 5);  // Start's hour: 13:00 to 14:00
    tapButton(t, 0);
    CHECK(logged("ui: event time 13:00 – 14:00"));
  }
}

// The screens that show a time of day, on the 24-hour clock.
void test_clock_format_screens() {
  TestStore store;
  seedEvents(store, designEvents());
  Settings s = onSaturday();
  s.timeFormat = TimeFormat::TwentyFourHour;
  Rig r(s, &store, nullptr);
  openDatebookApp(r);
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/") && over(r, "none"));
  renderBoth(r.app, r.t, "datebook-day-24-hour");
  tapArrow(r, 0);
  tapArrow(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-03 page=1/2"));
  renderBoth(r.app, r.t, "datebook-day-busy-24-hour");
  tapLowerLeft(r, 2);
  CHECK(r.at("screen=datebook:week:2026-12-03 page=1/1"));
  renderBoth(r.app, r.t, "datebook-week-24-hour");
  const Point swim = weekPoint(r, 5, 9 * 60 + 30, 7, 22);
  CHECK(r.tap(swim.x, swim.y) == Refresh::Fast);
  CHECK(logged("ui: datebook week shows id="));
  renderBoth(r.app, r.t, "datebook-week-shown-24-hour");
  r.tap(30, 20);
  r.tap(200, 30);
  tapMenu(r, 2);  // Preferences…
  CHECK(over(r, "app_prefs"));
  renderBoth(r.app, r.t, "datebook-prefs-24-hour");
  // Day starts' popup: the stored words, as before.
  CHECK(tapRow(r, 1) == Refresh::Fast);
  renderBoth(r.app, r.t, "datebook-prefs-day-starts-24-hour");

  // On the 12-hour clock the popup shows the same hours with am or pm, and
  // the log and settings.txt keep the stored word.
  {
    Rig t(onSaturday(), &store, nullptr);
    openDatebookApp(t);
    t.tap(30, 20);
    t.tap(200, 30);
    tapMenu(t, 2);
    CHECK(tapRow(t, 1) == Refresh::Fast);
    renderBoth(t.app, t.t, "datebook-prefs-day-starts");
    CHECK(t.tap(kPopupX(), kPopupItem(0, 4, 2, 9)) != Refresh::None);  // 6:00 am
    CHECK(logged("ui: popup choose=\"6:00\""));
    tapButton(t, 0);
    CHECK(appPrefsText(t.app.appPrefs()).find("datebook-day-starts: 6:00\n") != std::string::npos);
  }

  // Clock's face: the time alone.
  {
    Rig c(onClock(TimeFormat::TwentyFourHour));
    c.tap(kAppX(AppId::Clock), kAppY(AppId::Clock));
    c.after();
    CHECK(c.at("screen=clock page=1/1 overlay=none"));
    renderBoth(c.app, c.t, "clock-24-hour");
  }
  // The sleep screen's time.
  {
    Settings late = testDefaults();
    late.clockSeconds = toSeconds({2027, 9, 22, 23, 58, 0});
    late.timeFormat = TimeFormat::TwentyFourHour;
    Rig z(late);
    z.app.sleep(z.t, 5);
    renderBoth(z.app, z.t, "sleep-24-hour");
  }
}

void test_clock_format() {
  test_clock_format_prefs();
  test_clock_format_event_time();
  test_clock_format_screens();
}

}  // namespace
