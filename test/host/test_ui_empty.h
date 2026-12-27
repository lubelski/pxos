// Screens with nothing to show (docs/design-notes.md): each says what is
// missing in the middle of the room its list would have, and nothing else on
// it moves. Included by test_ui.cpp.
#pragma once

namespace {

// Something is drawn in the area's `room`, and the middle of it is the middle
// of `room`, give or take what a line's letters leave of it.
bool saidInTheMiddle(const Rig& r, const Rect& room) {
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  s.setOrientation(r.app.orientation());
  r.app.draw(s, r.t);
  const Point zero = r.app.screenPoint({0, 0, 0, 0});  // the area's corner
  int x0 = 10000, x1 = -1, y0 = 10000, y1 = -1;
  for (int y = room.y; y < room.bottom(); ++y)
    for (int x = room.x; x < room.right(); ++x)
      if (s.at(zero.x + x, zero.y + y) == kBlack)
        x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
  if (x1 < 0) return false;
  const int dx = x0 + x1 - (room.x + room.right() - 1), dy = y0 + y1 - (room.y + room.bottom() - 1);
  const bool ok = std::abs(dx) <= 8 && std::abs(dy) <= 24;
  if (!ok) std::fprintf(stderr, "  off by %d, %d in %d,%d %dx%d\n", dx / 2, dy / 2, room.x, room.y, room.w, room.h);
  return ok;
}
// From the title row to the buttons, in an area of `w` by `h`.
Rect listRoom(int w = 480, int h = 800) {
  const int top = lay().titleH();
  return {0, top, w, actionBarTop(false, h) - top};
}
void noMemosLeft(TestStore& st) {
  { Rig first(&st); }  // the placeholders, once
  std::vector<uint32_t> ids;
  for (int i = 0; i < st.memos.count(); ++i) ids.push_back(st.memos.at(i).id);
  for (const uint32_t id : ids) st.memos.remove(id);
}
// The launcher on `category`.
void showApps(Rig& r, uint32_t category) {
  AppPrefs p = r.app.appPrefs();
  p.set(p.find("launcher", AppPrefsKind::Unsaved), 0, category + 1);
  r.app.setAppPrefs(p);
}

void test_empty_memos() {
  TestStore st;
  noMemosLeft(st);
  MemoRig r(&st);
  r.openMemos();
  CHECK(r.at("screen=memos page=1/1 overlay=none"));
  CHECK(saidInTheMiddle(r, listRoom()));
  renderBoth(r.app, r.t, "empty-memos");
  CHECK(r.tap(240, 300) == Refresh::None);
  // Above the keyboard.
  r.keyboardTap();
  const int top = lay().titleH();
  CHECK(saidInTheMiddle(r, {0, top, 480, actionBarTop(true) - top}));
  renderBoth(r.app, r.t, "empty-memos-keyboard");
  r.keyboardTap();
  // New is where it is, and its memo is in the list's place.
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);
  r.showEach = false;
  r.type("hi");
  r.tap(80, 506);  // Done
  CHECK(r.at("screen=memos page=1/1 overlay=none") && st.count() == 1);
  // A store that does not read does not say that there are none.
  for (const char* file : {"memos.db", "tasks.db"}) {
    TestStore bad;
    const std::string text = "not a store's file";
    bad.files.files[file].assign(text.begin(), text.end());
    Rig b(&bad);
    const bool memos = file[0] == 'm';
    b.tap(kAppX(memos ? AppId::Memos : AppId::Tasks), kAppY(memos ? AppId::Memos : AppId::Tasks));
    b.after();
    CHECK(saidInTheMiddle(b, listRoom()));
    renderBoth(b.app, b.t, memos ? "empty-memos-unreadable" : "empty-tasks-unreadable");
  }
  // Turned.
  for (const Orientation o : {Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    TestStore none;
    noMemosLeft(none);
    Rig t(heldAs(o), &none, nullptr);
    const Point p = screenToPortrait(o, kTurnedAppX(AppId::Memos),
                                     kTurnedAppY(AppId::Memos));
    t.tap(p.x, p.y);
    t.after();
    CHECK(t.at("screen=memos page=1/1") && saidInTheMiddle(t, listRoom(800, 480)));
    if (o == Orientation::RightEdgeUp) renderBoth(t.app, t.t, "empty-memos-turned");
  }
}

void test_empty_tasks() {
  TestStore st;
  TaskRig r(&st);
  r.openTasks();
  CHECK(saidInTheMiddle(r, {0, lay().titleH(), 480, actionBarTop() - lay().titleH()}));
  CHECK(r.tap(240, 300) == Refresh::None);
  // Some, and none of them in Work.
  TestStore some;
  seedTasks(some, {makeTask("Water the plants", 2, dayOf(2026, 12, 2)), makeTask("Mend the gate", 1, kNoDate, true)});
  TestStore done;
  seedTasks(done, {makeTask("Mend the gate", 1, kNoDate, true)});
  const auto shown = [&](const char* name, uint32_t category, TaskShow show, TaskCompleted completed) {
    const bool one = completed == TaskCompleted::Hidden;
    TaskRig t(one ? &done : &some);
    AppPrefs p = t.app.appPrefs();
    const int tp = p.find("tasks");
    p.set(tp, kTasksPrefShow, static_cast<uint32_t>(show));
    p.set(tp, kTasksPrefCompleted, static_cast<uint32_t>(completed));
    p.set(p.find("tasks", AppPrefsKind::Unsaved), kTasksStateCategory, category);
    t.app.setAppPrefs(p);
    t.openTasks();
    CHECK(t.at("screen=tasks page=1/1 overlay=none") && saidInTheMiddle(t, listRoom()));
    renderBoth(t.app, t.t, name);
    // Details… is there, as with a list.
    CHECK(t.app.lowerLeftButtonAt(1).h > 0);
  };
  Rig names(&some);
  const uint32_t work = catNumber(names.app, kCatTasks, "Work");
  CHECK(work > 0);
  shown("empty-tasks-category", work + 1, TaskShow::All, TaskCompleted::InPlace);
  shown("empty-tasks-unfiled-due", store::kUnfiled + 1, TaskShow::DueOnly, TaskCompleted::InPlace);
  shown("empty-tasks-due", 0, TaskShow::DueOnly, TaskCompleted::InPlace);
  shown("empty-tasks-to-do", 0, TaskShow::All, TaskCompleted::Hidden);
}

void test_empty_launcher() {
  TestStore st;
  Rig r(&st);
  bool stored;
  const uint32_t games = r.app.categories().add(kCatLauncher, "Games", stored);
  for (const bool named : {true, false}) {
    showApps(r, named ? games : static_cast<uint32_t>(store::kUnfiled));
    CHECK(r.at("screen=launcher page=1/1 overlay=none category="));
    const int top = lay().titleH();
    CHECK(saidInTheMiddle(r, {0, top, 480, 800 - top}));
    renderBoth(r.app, r.t, named ? "empty-launcher" : "empty-launcher-unfiled");
    CHECK(r.tap(kCell(0), kRow(0)) == Refresh::None);
  }
  // Home goes on past it, as ever.
  CHECK(r.key(Key::BottomButton) == Refresh::Fast && r.where().find("category=") == std::string::npos);
}

void test_empty_reader() {
  // Upright, above the keyboard, and turned: no books.
  ReaderCard rc;
  Rig r;
  r.app.setBooks(&rc.books);
  openReaderApp(r);
  const int top = lay().titleH();
  CHECK(r.at("screen=reader:library") && saidInTheMiddle(r, {0, top, 480, 800 - top}));
  CHECK(r.tap(240, 400) == Refresh::None);
  renderBoth(r.app, r.t, "empty-reader");
  r.keyboardTap();
  CHECK(saidInTheMiddle(r, {0, top, 480, 536 - top}));
  Rig t(heldAs(Orientation::RightEdgeUp));
  t.app.setBooks(&rc.books);
  tapSeen(t, kTurnedAppX(AppId::Reader), kTurnedAppY(AppId::Reader));
  t.after();
  CHECK(t.at("screen=reader:library") && saidInTheMiddle(t, {0, top, 800, 480 - top}));
  renderBoth(t.app, t.t, "empty-reader-turned");
  // The card's own words, as Files has them, and Files' screen itself.
  for (const bool ejected : {false, true}) {
    FilesSlot slot(ejected ? fake_card::Mode::Fat32 : fake_card::Mode::None);
    slot.isEjected = ejected;
    rc.ready = false;
    Rig c(testDefaults(), nullptr, &slot);
    c.app.setBooks(&rc.books);
    c.app.setFiles(&slot.files);
    openReaderApp(c);
    renderBoth(c.app, c.t, ejected ? "empty-reader-ejected" : "empty-reader-no-card");
    Screen a, b;
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    c.app.draw(sa, c.t);
    c.key(Key::BottomButton);
    c.tap(kAppX(AppId::Files), kAppY(AppId::Files));
    c.after();
    c.app.draw(sb, c.t);
    CHECK(sameRows(a.px, b.px, top, 800));
  }
  // Just awake: it is being looked at, and then it is known.
  FilesSlot slot(fake_card::Mode::None);
  slot.checking = true;
  Rig w(testDefaults(), nullptr, &slot);
  w.app.setBooks(&rc.books);
  w.app.setFiles(&slot.files);
  openReaderApp(w);
  CHECK(w.app.tick(w.t += 100) == Refresh::None);
  slot.checking = false;
  CHECK(w.app.tick(w.t += 100) == Refresh::Fast && w.app.tick(w.t += 100) == Refresh::None);
  slot.checking = true;
  CHECK(w.app.tick(w.t += 100) == Refresh::None);  // looked at again, and nothing moves
  slot.checking = false;
  CHECK(w.app.tick(w.t += 100) == Refresh::None);
  rc.ready = true;
  CHECK(w.app.tick(w.t += 100) == Refresh::Fast);
}

void test_empty_records() {
  SampleCard card;
  TestStore st;
  RecordsRig r(card, &st);
  CHECK(r.open("Contacts") && r.at("screen=card:contacts page=1/1 overlay=none"));
  CHECK(saidInTheMiddle(r, listRoom()));
  r.put("contacts", {"first: Ada\n\n"});
  CHECK(r.open("Contacts"));
  r.picker();
  r.item(2);  // Work
  CHECK(r.is("category=2") && saidInTheMiddle(r, listRoom()));
  renderBoth(r.app, r.t, "empty-records-category");
}

void test_empty_others() {
  // Sync's log, under its heading; Calc's tape; a clock that was never set;
  // and no categories.
  Rig y;
  y.tap(kAppX(AppId::Sync), kAppY(AppId::Sync));
  y.after();
  CHECK(y.at("screen=sync:idle") && saidInTheMiddle(y, {16, 478, 448, 800 - 478}));
  y.keyboardTap();
  renderBoth(y.app, y.t, "empty-sync-keyboard");
  Rig ty(heldAs(Orientation::RightEdgeUp));
  tapSeen(ty, kTurnedAppX(AppId::Sync), kTurnedAppY(AppId::Sync));
  ty.after();
  CHECK(ty.at("screen=sync:idle") && saidInTheMiddle(ty, {388, 108, 800 - 380 - 24, 480 - 108}));
  renderBoth(ty.app, ty.t, "empty-sync-turned");

  Rig c;
  c.tap(kAppX(AppId::Calc), kAppY(AppId::Calc));
  c.after();
  c.menuTap();
  tapMenu(c, 0);
  CHECK(c.at("screen=calc page=1/1 overlay=calc_tape"));
  // Inside its 2 px border, under the dialog's title, 56 px, as tall as
  // three lines, over the rule over OK (16 px over it, 2 px tall); the
  // dialog at the dialogs' top, 220, 444 px wide from 16.
  CHECK(saidInTheMiddle(c, {18, 220 + 56, 440, c.app.overlayButtonAt(0).y - 16 - 2 - (220 + 56)}));
  renderBoth(c.app, c.t, "empty-calc-tape");

  Rig k;
  FakeChip chip(&k.t);
  chip.state = ChipTime::NotSet;
  k.app.useClockChip(&chip, k.t);
  tapButton(k, 1);  // Cancel: later
  if (!over(k, "none")) tapButton(k, 1);
  k.tap(kAppX(AppId::Clock), kAppY(AppId::Clock));
  k.after();
  CHECK(k.at("screen=clock page=1/1 overlay=none") && saidInTheMiddle(k, {0, 56, 480, 800 - 56}));
  renderBoth(k.app, k.t, "empty-clock");

  TestStore st;
  Rig g(&st);
  bool stored;
  while (g.app.categories().list(kCatMemos).count() > 0)
    g.app.categories().remove(kCatMemos, g.app.categories().list(kCatMemos).at(0).number, stored);
  g.tap(kAppX(AppId::Memos), kAppY(AppId::Memos));
  g.after();
  const Point p = pickerAt("All");
  g.tap(p.x, p.y);
  const Point edit = g.app.tapPoint(g.app.popupItemRect(2));
  g.tap(edit.x, edit.y);
  CHECK(over(g, "edit_categories"));
  renderBoth(g.app, g.t, "empty-categories");
}

void test_empty_screens() {
  test_empty_memos();
  test_empty_tasks();
  test_empty_launcher();
  test_empty_reader();
  test_empty_records();
  test_empty_others();
}

}  // namespace
