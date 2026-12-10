// Tests of "Not saved" when what was typed is left by another way than
// Done: the alert Done shows, over wherever it went. Included by
// test_ui.cpp, after the apps' own tests. A card app's page and form are
// in test_ui_records.h (test_records_not_saved).

// The alert is up over `screen`. OK closes it, and it does not come back.
template <class Rig>
void checkNotSaved(Rig& r, const char* screen, const char* title) {
  CHECK(logged("ok=0") || logged("saved=0"));
  CHECK(logged((std::string("ui: alert open title=\"") + title + "\"").c_str()));
  CHECK(r.at(screen) && over(r, "alert"));
  tapButton(r, 0);
  logLines.clear();
  r.app.tick(r.t += 1000);
  CHECK(r.at(screen) && over(r, "none") && !logged("ui: alert open"));
}

// Types a letter, with no room in the store from then on.
template <class Rig>
void typeNoRoom(Rig& r, TestStore& st) {
  CHECK(kbShown(r));
  r.showEach = false;
  r.type("x");
  st.files.failAll = true;
  logLines.clear();
}

// Leaves for the launcher or Calc, the alert over it.
template <class Rig>
void leaveNotSaved(Rig& r, bool home, const char* title) {
  if (home) {
    CHECK(r.key(Key::BottomButton) == Refresh::Full);
    return checkNotSaved(r, "screen=launcher", title);
  }
  bool found = false;
  CHECK(r.app.devOpenApp("calc", r.t += 1000, found) != Refresh::None && found);
  checkNotSaved(r, "screen=calc", title);
}

// Item `item`, called `name`, of the first menu or the Options menu.
template <class Rig>
void menuNotSaved(Rig& r, bool options, int item, const char* name, const char* screen, const char* title) {
  r.tap(kBarMenu, kBarY);
  if (options) r.tap(200, 26);
  tapMenu(r, item);
  CHECK(logged((std::string("ui: menu item=\"") + name + "\"").c_str()));
  checkNotSaved(r, screen, title);
}

void test_memo_not_saved_on_the_way_out() {
  for (const char* how : {"home", "app", "new", "sync", "sync under About"}) {
    const std::string h = how;
    TestStore st;
    MemoRig r(&st);
    r.openMemos();
    r.tap(200, 64 + 30);
    r.tap(300, kMemoRowY(7));
    CHECK(r.at("screen=memo:1/9"));
    typeNoRoom(r, st);
    if (h == "home" || h == "app") leaveNotSaved(r, h == "home", "Memo");
    if (h == "new") menuNotSaved(r, false, 0, "New Memo", "screen=memo:", "Memo");
    if (h == "sync" || h == "sync under About") {
      // The memo stays open; a dialog over it goes first.
      const bool under = h != "sync";
      if (under) {
        r.tap(kBarMenu, kBarY);
        r.tap(200, 26);
        tapMenu(r, 1);
        CHECK(over(r, "alert"));
      }
      logLines.clear();
      r.app.beforeSync();
      r.app.afterSync();
      r.app.tick(r.t += 1000);
      CHECK(logged("ui: alert open title=\"Memo\"") == !under);
      if (under) tapButton(r, 0);
      checkNotSaved(r, "screen=memo:1/9", "Memo");
    }
    // It is not in flash, and the next save writes it.
    std::string body;
    CHECK(st.stored(1, &body) && body == seedMemoText(0));
    st.files.failAll = false;
    CHECK(st.memos.flush() && st.stored(1, &body) && body == std::string(seedMemoText(0)) + "x");
  }
  // One that is saved says nothing.
  TestStore st;
  MemoRig r(&st);
  r.openMemos();
  r.tap(200, 64 + 30);
  r.tap(300, kMemoRowY(7));
  r.type("x");
  r.key(Key::BottomButton);
  r.app.tick(r.t += 1000);
  CHECK(r.at("screen=launcher page=1/1 overlay=none"));
  // The alert, over the launcher.
  r.openMemos();
  typeNoRoom(r, st);
  r.key(Key::BottomButton);
  renderBoth(r.app, r.t, "memo-not-saved-home");
}

void test_task_not_saved_on_the_way_out() {
  for (const char* how : {"home", "app", "delete", "purge", "details"}) {
    const std::string h = how;
    TestStore st;
    TaskRig r(&st);
    seedTasks(st, {makeTask("Buy stamps", 1, kNoDate)});
    r.openTasks();
    r.tap(kTaskTextX, taskRowY());
    typeNoRoom(r, st);
    if (h == "home" || h == "app") leaveNotSaved(r, h == "home", "Task");
    // In place of what it would have opened, which the next try does.
    if (h == "delete") menuNotSaved(r, false, 1, "Delete Task…", "screen=tasks", "Task");
    if (h == "purge") menuNotSaved(r, false, 2, "Purge…", "screen=tasks", "Task");
    if (h == "details") {
      tapLowerLeft(r, 1);
      checkNotSaved(r, "screen=tasks", "Task");
      tapLowerLeft(r, 1);
      CHECK(over(r, "task_details"));
    }
    CHECK(st.tasks.count() == 1 && st.tasks.unsaved(st.tasks.at(0).id));
  }
  for (const bool home : {true, false}) {
    TestStore st;
    TaskRig r(&st);
    seedTasks(st, {makeTask("Buy stamps", 1, kNoDate, false, "Two books")});
    r.openTasks();
    tapLowerLeft(r, 1);
    tapRow(r, 2);  // Details' Note
    CHECK(r.at("screen=note"));
    r.tap(200, kMemoRowY(0));
    typeNoRoom(r, st);
    leaveNotSaved(r, home, "Note");
  }
}

void test_event_not_saved_on_the_way_out() {
  const int32_t day = dayOf(2026, 12, 5);
  for (const char* how : {"home", "app", "view", "today", "date", "note home", "note app"}) {
    const std::string h = how;
    TestStore st;
    seedEvents(st, {timedAt("Lunch", day, 12, 0, 13, 0)});
    MemoRig r(onSaturday(), &st, nullptr);
    openDatebookApp(r);
    if (h.rfind("note", 0) == 0) {
      EventBook book(&st.events);
      book.load();
      const std::vector<DaySlot> slots = daySlots(book.all(), day, 8, 20);
      r.tap(40, dayRowY(slotRow(slots, 12 * 60), allDayRows(slots)));
      tapRow(r, 2);  // Details' Note
      CHECK(r.at("screen=event_note"));
      typeNoRoom(r, st);
      leaveNotSaved(r, h == "note home", "Note");
      continue;
    }
    tapLowerLeft(r, 0);  // New
    typeNoRoom(r, st);
    if (h == "home" || h == "app") leaveNotSaved(r, h == "home", "Event");
    if (h == "view") {
      tapLowerLeft(r, 3);
      checkNotSaved(r, "screen=datebook:month", "Event");
    }
    if (h == "today") menuNotSaved(r, true, 0, "Go to Today", "screen=datebook:day", "Event");
    if (h == "date") menuNotSaved(r, true, 1, "Go to Date…", "screen=datebook:day", "Event");
    CHECK(st.events.count() == 2);
  }
}

// A card app's record, where its note and a sync are what its page and
// form did not cover.
void test_record_not_saved_on_the_way_out() {
  SampleCard card;
  card.copy("apps/counter");
  for (const char* how : {"home", "app", "sync"}) {
    const std::string h = how;
    TestStore st;
    RecordsRig r(card, &st);
    r.put("contacts", {"first: Ada\n\nA note"});
    r.open("Contacts");
    r.row(0);
    r.button(1);
    r.field(kFirst);
    if (h != "sync") {
      for (int k = 0; k < 8 && r.app.recordFieldAt(kNote).h == 0; ++k) r.tapKeyDown();
      r.field(kNote);
      CHECK(r.at("screen=card:contacts:note"));
    }
    typeNoRoom(r, st);
    if (h == "sync") {
      r.app.beforeSync();
      r.app.afterSync();
      r.app.tick(r.t += 1000);
      checkNotSaved(r, "screen=card:contacts:", "Contacts");
    } else {
      leaveNotSaved(r, h == "home", "Contacts");
    }
    CHECK(r.count("contacts") == 1 && r.held("contacts")->unsaved(r.held("contacts")->at(0).id));
  }
}

void test_not_saved() {
  test_memo_not_saved_on_the_way_out();
  test_task_not_saved_on_the_way_out();
  test_event_not_saved_on_the_way_out();
  test_record_not_saved_on_the_way_out();
}
