// Clock's host tests (src/ui/app_clock.cpp), a part of test_ui.cpp kept in
// a file of its own: included there, after the helpers it uses (Rig,
// FakeChip, heldAs, renderBoth).
#pragma once

namespace {

// Rows of the screen where two draws differ, upright.
void differingRows(const App& app, uint32_t a, uint32_t b, int& first, int& last) {
  Screen x, y;
  Surface sx = x.surface(RenderMode::Mono), sy = y.surface(RenderMode::Mono);
  app.draw(sx, a);
  app.draw(sy, b);
  first = -1;
  last = -1;
  for (int row = 0; row < kScreenH; ++row)
    for (int col = 0; col < kScreenW; ++col)
      if (sx.at(col, row) != sy.at(col, row)) {
        if (first < 0) first = row;
        last = row;
      }
}

void test_clock_app() {
  Rig r;
  // Clock is the fourth icon. It opens on the face: 9:41 am, Sunday, 29
  // November 2026, the design's time.
  r.tap(kCell(1), kRow(0));
  CHECK(r.after() == Refresh::Fast);
  CHECK(r.at("screen=clock page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "clock");
  // The same minute: nothing to draw.
  CHECK(r.app.tick(r.t + 10) == Refresh::None);
  // The next minute: one fast refresh, logged.
  const uint32_t clockAt = r.t;  // the clock is 9:41:0x here
  const uint32_t next = clockAt + 60000;
  CHECK(r.app.tick(next) == Refresh::Fast);
  CHECK(logged("ui: clock minute 9:42 refresh=fast"));
  CHECK(r.app.tick(next + 100) == Refresh::None);
  // Only the time changes: the face's time row and the device bar's time.
  // The title row, the date and the rest stay as they were.
  int first, last;
  differingRows(r.app, next, next + 60000, first, last);
  CHECK(first >= 56 && last < 800);
  {
    Screen x, y;
    Surface sx = x.surface(RenderMode::Mono), sy = y.surface(RenderMode::Mono);
    r.app.draw(sx, next);
    r.app.draw(sy, next + 60000);
    int dateRows = 0;
    // The date's line, 152 px under the time's top: (720 - 56 - 186) / 2 + 56 = 295.
    for (int row = 295 + 152; row < 295 + 152 + 34; ++row)
      for (int col = 0; col < kScreenW; ++col) dateRows += sx.at(col, row) != sy.at(col, row) ? 1 : 0;
    CHECK(dateRows == 0);
    int titleRows = 0;
    for (int row = 0; row < 56; ++row)
      for (int col = 0; col < kScreenW; ++col) titleRows += sx.at(col, row) != sy.at(col, row) ? 1 : 0;
    CHECK(titleRows == 0);
  }
  // Ten o'clock: a full refresh on the hour clears an hour of fast ones.
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  r.app.draw(s, next);
  const uint32_t ten = clockAt + 19 * 60000;
  CHECK(r.app.tick(ten) == Refresh::Full);
  CHECK(logged("ui: clock minute 10:00 refresh=full"));
  r.app.draw(s, ten);
  // Not while something is drawn over it: the close redraws it.
  r.t = ten;
  r.tap(kBarMenu, kBarY);
  CHECK(r.at("screen=clock page=1/1 overlay=menu"));
  CHECK(logged("ui: menu open title=Options"));
  renderBoth(r.app, r.t, "clock-menu");
  CHECK(r.app.tick(ten + 60000) == Refresh::None);
  // Options > Set Time…: Preferences' dialog, which sets the clock.
  CHECK(r.tap(150, 54 + 6 + 30) == Refresh::Fast);
  CHECK(r.at("screen=clock page=1/1 overlay=set_time"));
  CHECK(logged("ui: dialog open name=set_time from=menu"));
  r.tap(kSpinUpAt.x, kSpinUpAt.y);  // the minute, one on
  r.tap(kDialogOk.x, kDialogOk.y);
  CHECK(r.at("screen=clock page=1/1 overlay=none"));
  CHECK(logged("ui: set_time 10:01 am"));
  r.app.draw(s, r.t);
  CHECK(r.app.tick(r.t + 10) == Refresh::None);
  // Options > Set Date….
  r.tap(kBarMenu, kBarY);
  CHECK(r.tap(150, 54 + 6 + 60 + 30) == Refresh::Fast);
  CHECK(r.at("screen=clock page=1/1 overlay=set_date"));
  CHECK(logged("ui: dialog open name=set_date from=menu"));
  r.tap(kDialogCancel.x, kDialogCancel.y);
  CHECK(r.at("screen=clock page=1/1 overlay=none"));
  // Another screen: no ticks.
  r.key(Key::BottomButton);
  CHECK(r.app.tick(r.t + 600000) == Refresh::None);
  // Asleep: none either.
  r.tap(kCell(1), kRow(0));
  r.after();
  r.app.draw(s, r.t);
  r.app.sleep(r.t, 80);
  CHECK(r.app.tick(r.t + 600000) == Refresh::None);
  CHECK(r.app.resumeState(r.t).screen == 9);
  {
    Rig w;
    w.app.restore(r.app.resumeState(r.t), w.t, r.app.resumeState(r.t).clockMs);
    CHECK(w.at("screen=clock page=1/1 overlay=none"));
  }
  r.app.wake(r.t + 1000, r.app.clockMs(r.t));

  // With the keyboard open, above it; and turned.
  r.tap(kBarKeyboard, kBarY);
  CHECK(r.at("screen=clock page=1/1 overlay=none kb=letters"));
  renderBoth(r.app, r.t, "clock-keyboard");
  {
    Rig t(heldAs(Orientation::RightEdgeUp));
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 1 * 115 + 57, 56 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=clock page=1/1 overlay=none held=right_edge_up"));
    renderBoth(t.app, t.t, "turned-clock");
  }

  // A clock chip that lost its time: the face says so, and Set Time… asks
  // for the time and then the date, as at the first start.
  {
    Rig u;
    FakeChip chip(&u.t);
    chip.state = ChipTime::NotSet;
    u.app.useClockChip(&chip, u.t);
    u.tap(kDialogCancel.x, kDialogCancel.y);  // the boot's question, put off
    u.tap(kCell(1), kRow(0));
    u.after();
    CHECK(u.at("screen=clock page=1/1 overlay=none"));
    renderBoth(u.app, u.t, "clock-not-set");
    CHECK(u.app.tick(u.t + 600000) == Refresh::None);
    u.tap(kBarMenu, kBarY);
    u.tap(150, 54 + 6 + 30);
    CHECK(u.at("screen=clock page=1/1 overlay=set_time"));
    CHECK(logged("ui: dialog open name=set_time why=menu"));
  }
}

}  // namespace
