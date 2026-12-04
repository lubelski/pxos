// Tasks' host tests (src/ui/tasks.h, src/ui/app_tasks.cpp), a part of
// test_ui.cpp kept in a file of its own: included there, after the helpers
// it uses (Rig, MemoRig, TestStore, TestStorage, keyOf). Placeholder tasks
// only, from the design's illustration data.
#pragma once

namespace {

int32_t dayOf(int y, int m, int d) { return static_cast<int32_t>(daysFromCivil(y, m, d)); }

// Monday 30 November 2026, 9:41, as the design's list is drawn.
Settings onMonday() {
  Settings s = testDefaults();
  s.clockSeconds = toSeconds({2026, 11, 30, 9, 41, 0});
  return s;
}
// The same, with Rotation in the device bar's third slot.
Settings rotatable() {
  Settings s = onMonday();
  s.buttons[static_cast<int>(Control::BarSlot3)] = ButtonAction::Rotation;
  return s;
}
[[maybe_unused]] void dumpLog(const char* needle) {
  for (const std::string& l : logLines)
    if (l.find(needle) != std::string::npos) std::fprintf(stderr, "  log: %s\n", l.c_str());
}

std::string fieldsText(const store::Fields& f) {
  std::string out;
  for (const store::Field& x : f) out += std::string(x.key) + ": " + std::string(x.value) + "\n";
  return out;
}

Task makeTask(const char* desc, int priority, int32_t due, bool done = false, const char* note = "") {
  Task t;
  t.description = desc;
  t.priority = static_cast<uint8_t>(priority);
  t.due = due;
  t.done = done;
  t.note = note;
  return t;
}

// The design's twelve illustration tasks (page "Tasks", row 1d), and a
// thirteenth due the same day as another, made later.
std::vector<Task> designTasks() {
  return {
      makeTask("Call the plumber about the leak", 1, dayOf(2026, 11, 28)),
      makeTask("Renew the library books", 1, dayOf(2026, 11, 30)),
      makeTask("Pick up the dry cleaning", 2, dayOf(2026, 12, 1)),
      makeTask("Water the plants", 2, dayOf(2026, 12, 2)),
      makeTask("Write thank-you cards", 3, dayOf(2026, 12, 5), false,
               "Two for the neighbours, one for the school fair helpers.\nCards are in the hall drawer.\n"
               "Stamps are on the list too."),
      makeTask("Sort the recycling", 4, dayOf(2026, 12, 7)),
      makeTask("Book a dentist visit", 2, kNoDate),
      makeTask("Back up the photos", 3, kNoDate),
      makeTask("Look into a new bike lock", 5, kNoDate),
      makeTask("Pay the water bill", 1, dayOf(2026, 11, 27), true),
      makeTask("Return the ladder", 2, kNoDate, true),
      makeTask("Swap the winter tyres", 3, dayOf(2026, 11, 25), true),
      makeTask("Find the warranty card for the washing machine", 2, dayOf(2026, 12, 2)),
  };
}

// The list as "H:heading|index|...".
std::string listText(const std::vector<TaskRow>& rows) {
  std::string out;
  for (const TaskRow& r : rows) out += r.heading ? std::string("H:") + taskHeadingName(r.group) + "|" : std::to_string(r.task) + "|";
  return out;
}

// Saves `tasks` into the App's collection, in order. Their ids follow the
// nine placeholder memos': 10 (0000000a) on.
std::vector<uint32_t> seedTasks(TestStore& st, const std::vector<Task>& tasks) {
  TaskBook b(&st.tasks);
  std::vector<uint32_t> ids;
  for (const Task& t : tasks) {
    bool stored = false;
    ids.push_back(b.save(t, stored));
    CHECK(stored);
  }
  return ids;
}

Task storedTask(TestStore& st, uint32_t id) {
  TaskBook b(&st.tasks);
  Task t;
  CHECK(b.find(id, t));
  return t;
}

// What a restart would read from flash.
int tasksOnFlash(TestStore& st) {
  store::Collection c("tasks", &st.files);
  c.load();
  return c.count();
}

// The middle of item `item` of a popup opened with `sel` chosen over a
// value whose text starts at (ax, ay), as App::openPopup lays it out in an
// area of `fit`.
Point popupItemAt(int ax, int ay, const char* const* items, int n, int sel, Size fit, int item) {
  const int rows = chrome::popupColumnRows(n, fit);
  const Rect box0 = chrome::popupRect(0, 0, items, n, fit);
  const int colW = box0.w / ((n + rows - 1) / rows);
  const Rect box = chrome::popupRect(ax - 24 - colW * (sel / rows), ay - 21 - 60 * (sel % rows), items, n, fit);
  return {box.x + colW * (item / rows) + colW / 2, box.y + 6 + 60 * (item % rows) + 30};
}
const char* const kDueNames[5] = {"Today", "Tomorrow", "One week later", "No date", "Choose date…"};
const char* const kPriorities[5] = {"1", "2", "3", "4", "5"};

// Upright, a single task under its heading: the row under the heading
// (from y 104 in Classic's line), its middle, and its text's top (117).
int taskRowTop() { return lay().listTop() + lay().px(40); }
int taskRowY() { return taskRowTop() + lay().rowH() / 2; }
int taskTextTop() { return taskRowTop() + lay().rowTextTop(); }
// The design's list's pages, upright: three at Classic's line, two at
// Compact's.
int designPages() { return lay().line < kClassicLine ? 2 : 3; }
constexpr int kTaskBoxX = 30, kTaskPriorityX = 62, kTaskTextX = 150, kTaskDateX = 430;
constexpr Point kTasksNew = {80, 676}, kTasksDetails = {236, 676};
// Details, upright with the keyboard closed: the dialog from y 328.
// Details: 448 px tall, its rows 68 px apart (Priority, Due date,
// Category, Note), its buttons 80 px above its foot.
constexpr int kDetailsH = 448;
constexpr int kDetailsTop = 712 - kDetailsH;
constexpr Point kDetailsOk = {8 + 16 + 62, kDetailsTop + kDetailsH - 80 + 28},
                kDetailsCancel = {8 + 156 + 70, kDetailsTop + kDetailsH - 80 + 28},
                kDetailsDelete = {8 + 312 + 68, kDetailsTop + kDetailsH - 80 + 28};
constexpr Point detailsPriority(int p) { return {8 + 176 + 16 + 52 * (p - 1) + 26, kDetailsTop + 84 - 12 + 26}; }
constexpr Point kDetailsDue = {8 + 176 + 60, kDetailsTop + 152 + 14}, kDetailsCategory = {8 + 176 + 60, kDetailsTop + 220 + 14},
                kDetailsNote = {8 + 176 + 100, kDetailsTop + 288 + 14};

struct TaskRig : MemoRig {
  TestStore* st;
  explicit TaskRig(TestStore* s, Storage* storage = nullptr, const Settings& settings = onMonday())
      : MemoRig(settings, s, storage), st(s) {}
  // From the launcher, where Tasks is the fifth app, on the first page
  // with the keyboard open or not.
  void openTasks() {
    tap(kCell(2), kRow(1));
    after();
  }
};

}  // namespace

// --- The record, the card file, Import's form ---------------------------------

void test_task_records() {
  int32_t d = 0;
  CHECK(parseIsoDay("2026-12-05", d) && d == dayOf(2026, 12, 5) && isoDay(d) == "2026-12-05");
  CHECK(!parseIsoDay("2026-02-29", d) && parseIsoDay("2028-02-29", d));
  CHECK(!parseIsoDay("2026-1-05", d) && !parseIsoDay("2026-13-01", d) && !parseIsoDay("1999-12-31", d));
  CHECK(!parseIsoDay("2026-12-05 ", d) && !parseIsoDay("", d));
  CHECK(weekdayOf(dayOf(2026, 11, 30)) == 1 && weekdayOf(dayOf(2027, 1, 1)) == 5 && weekdayOf(0) == 6);

  // A task with a note, through the store and back, and as its card file.
  TestStore st;
  st.tasks.load();
  TaskBook b(&st.tasks);
  b.load();
  Task t = designTasks()[4];
  bool stored = false;
  const uint32_t id = b.save(t, stored);
  CHECK(stored && id != 0);
  const std::string card(store::cardText(st.tasks.at(st.tasks.indexOf(id))));
  const std::string tail =
      "priority: 3\ndue: 2026-12-05\ndone: no\n\nWrite thank-you cards\n\nTwo for the neighbours, one for the school "
      "fair helpers.\nCards are in the hall drawer.\nStamps are on the list too.";
  CHECK(card.size() > tail.size() && card.compare(card.size() - tail.size(), tail.size(), tail) == 0);
  CHECK(card.rfind("id: ", 0) == 0);
  CHECK(std::string(st.tasks.at(0).title) == "Write thank-you cards");
  {
    store::Collection again("tasks", &st.files);
    again.load();
    TaskBook back(&again);
    Task u;
    CHECK(back.find(id, u));
    t.id = id;
    CHECK(u == t);
  }
  // Done, with the day ticked, and a field of a later build (a category):
  // kept, after Tasks' own.
  Task done = makeTask("Pay the water bill", 1, dayOf(2026, 11, 27), true);
  done.doneOn = dayOf(2026, 11, 26);
  done.extra = {{"category", "Personal"}};
  CHECK(fieldsText(taskFields(done)) == "priority: 1\ndue: 2026-11-27\ndone: yes\ndone-on: 2026-11-26\ncategory: Personal\n");
  CHECK(taskBody(done) == "Pay the water bill");
  Task parsed;
  parseTaskFields(taskFields(done), parsed);
  parseTaskBody(taskBody(done), parsed);
  CHECK(parsed == done);
  // No due date, not done: no due or done-on line. done-on is dropped
  // from a task not done.
  Task plain = makeTask("Book a dentist visit", 2, kNoDate);
  plain.doneOn = dayOf(2026, 11, 26);
  CHECK(fieldsText(taskFields(plain)) == "priority: 2\ndone: no\n");
  // The body: the first line, then the note after a blank line; a body
  // without one (a person's file) still reads.
  Task p;
  parseTaskBody("Buy stamps", p);
  CHECK(p.description == "Buy stamps" && p.note.empty());
  parseTaskBody("Buy stamps\n\nAt the post office\nTwo books", p);
  CHECK(p.description == "Buy stamps" && p.note == "At the post office\nTwo books");
  parseTaskBody("Buy stamps\nAt the post office", p);
  CHECK(p.description == "Buy stamps" && p.note == "At the post office");
  parseTaskBody("\n\nOnly a note", p);
  CHECK(p.description.empty() && p.note == "Only a note");

  // Import and Restore's form: a file with no header is priority 1, no
  // date, not done; bad values are the defaults.
  store::Incoming in;
  in.body = store::Text("Buy stamps\nAt the post office");
  normaliseTask(in);
  CHECK(fieldsText(in.fields) == "priority: 1\ndone: no\n");
  CHECK(std::string(in.body) == "Buy stamps\n\nAt the post office" && std::string(in.title) == "Buy stamps");
  store::Incoming bad;
  bad.fields.push_back({store::Text("priority"), store::Text("9")});
  bad.fields.push_back({store::Text("due"), store::Text("2026-02-30")});
  bad.fields.push_back({store::Text("done"), store::Text("maybe")});
  bad.fields.push_back({store::Text("category"), store::Text("Unfiled")});
  bad.body = store::Text("Water the plants");
  normaliseTask(bad);
  CHECK(fieldsText(bad.fields) == "priority: 1\ndone: no\ncategory: Unfiled\n");
  const store::AppRules rules = taskRules();
  CHECK(rules.maxBody == 4000 && std::string(rules.many) == "tasks" && rules.normalise == normaliseTask);
  CHECK(rules.title("Water the plants\n\nThe ferns too") == "Water the plants");

  // Purge removes every done task, in one write.
  TestStore ps;
  ps.tasks.load();
  TaskBook pb(&ps.tasks);
  for (const Task& x : designTasks()) pb.save(x, stored);
  CHECK(pb.count() == 13 && pb.doneCount() == 3);
  CHECK(pb.purgeDone(stored) == 3 && stored && pb.count() == 10 && pb.doneCount() == 0);
  CHECK(tasksOnFlash(ps) == 10);
}

// --- The list's order and headings ---------------------------------------------

void test_task_list_order() {
  const std::vector<Task> tasks = designTasks();
  TaskListOptions o;
  o.today = dayOf(2026, 11, 30);  // a Monday
  // Due date (the default), completed in place: done tasks stay under
  // their date's heading. Within a heading, by priority, then date, then
  // the order made.
  CHECK(listText(buildTaskList(tasks, nullptr, o)) ==
        "H:Past due|9|0|11|H:Today|1|H:This week|2|3|12|4|H:Later|5|H:No date|6|10|7|8|");
  o.completed = TaskCompleted::AtBottom;
  CHECK(listText(buildTaskList(tasks, nullptr, o)) ==
        "H:Past due|0|H:Today|1|H:This week|2|3|12|4|H:Later|5|H:No date|6|7|8|H:Done|9|10|11|");
  o.completed = TaskCompleted::Hidden;
  CHECK(listText(buildTaskList(tasks, nullptr, o)) ==
        "H:Past due|0|H:Today|1|H:This week|2|3|12|4|H:Later|5|H:No date|6|7|8|");
  // Priority: one list by priority, then date (none last), then made.
  o.sort = TaskSort::Priority;
  o.completed = TaskCompleted::InPlace;
  CHECK(listText(buildTaskList(tasks, nullptr, o)) == "9|0|1|2|3|12|6|10|11|4|7|5|8|");
  o.completed = TaskCompleted::AtBottom;
  CHECK(listText(buildTaskList(tasks, nullptr, o)) == "0|1|2|3|12|6|4|7|5|8|H:Done|9|10|11|");
  o.completed = TaskCompleted::Hidden;
  CHECK(listText(buildTaskList(tasks, nullptr, o)) == "0|1|2|3|12|6|4|7|5|8|");
  // Due only: due today or before.
  o.sort = TaskSort::DueDate;
  o.completed = TaskCompleted::InPlace;
  o.show = TaskShow::DueOnly;
  CHECK(listText(buildTaskList(tasks, nullptr, o)) == "H:Past due|9|0|11|H:Today|1|");
  o.show = TaskShow::All;
  // After midnight: Monday's task is past due, and the 7th is this week.
  o.today = dayOf(2026, 12, 1);
  CHECK(listText(buildTaskList(tasks, nullptr, o)) ==
        "H:Past due|9|0|1|11|H:Today|2|H:This week|3|12|4|5|H:No date|6|10|7|8|");
  // A new task, priority 1 and no date, goes under No date, first there.
  const Task fresh = makeTask("", 1, kNoDate);
  o.today = dayOf(2026, 11, 30);
  CHECK(listText(buildTaskList(tasks, &fresh, o)) ==
        "H:Past due|9|0|11|H:Today|1|H:This week|2|3|12|4|H:Later|5|H:No date|-1|6|10|7|8|");
  // Due only keeps the new task shown while it is typed.
  o.show = TaskShow::DueOnly;
  CHECK(listText(buildTaskList(tasks, &fresh, o)) == "H:Past due|9|0|11|H:Today|1|H:No date|-1|");
  o.show = TaskShow::All;
  // No tasks: no headings.
  CHECK(buildTaskList({}, nullptr, o).empty());

  // Across a month's end and a year's: six days after today are this
  // week, the seventh later.
  const std::vector<Task> turn = {makeTask("A", 1, dayOf(2027, 1, 1)), makeTask("B", 1, dayOf(2027, 1, 6)),
                                  makeTask("C", 1, dayOf(2027, 1, 7)), makeTask("D", 1, dayOf(2026, 12, 30))};
  o.today = dayOf(2026, 12, 31);
  CHECK(listText(buildTaskList(turn, nullptr, o)) == "H:Past due|3|H:This week|0|1|H:Later|2|");
  o.today = dayOf(2027, 2, 28);
  const std::vector<Task> feb = {makeTask("E", 1, dayOf(2027, 3, 6)), makeTask("F", 1, dayOf(2027, 3, 7))};
  CHECK(listText(buildTaskList(feb, nullptr, o)) == "H:This week|0|H:Later|1|");

  // The date column.
  o.today = dayOf(2026, 11, 30);
  CHECK(taskDateText(tasks[0], TaskHeading::PastDue, o, false) == "28 Nov");
  CHECK(taskDateText(tasks[1], TaskHeading::Today, o, false).empty());
  CHECK(taskDateText(tasks[2], TaskHeading::ThisWeek, o, false) == "Tue");
  CHECK(taskDateText(tasks[4], TaskHeading::ThisWeek, o, false) == "Sat");
  CHECK(taskDateText(tasks[5], TaskHeading::Later, o, false) == "7 Dec");
  CHECK(taskDateText(tasks[6], TaskHeading::NoDate, o, false).empty());
  CHECK(taskDateText(tasks[9], TaskHeading::Done, o, false) == "27 Nov");
  CHECK(taskDateText(turn[0], TaskHeading::Later, o, false) == "1 Jan 27");
  Task ticked = tasks[9];
  ticked.doneOn = dayOf(2026, 11, 26);
  CHECK(taskDateText(ticked, TaskHeading::Done, o, true) == "26 Nov");
  CHECK(taskDateText(ticked, TaskHeading::Done, o, false) == "27 Nov");
  o.sort = TaskSort::Priority;
  CHECK(taskDateText(tasks[0], TaskHeading::None, o, false) == "28 Nov!");
  CHECK(taskDateText(tasks[9], TaskHeading::None, o, false) == "27 Nov");  // done: no "!"
  CHECK(taskDateText(tasks[1], TaskHeading::None, o, false) == "30 Nov");
  CHECK(taskDateText(tasks[6], TaskHeading::None, o, false) == "\xE2\x80\x93");
}

// --- The list on screen ------------------------------------------------------------

void test_tasks_list_screens() {
  // Empty: only New.
  {
    TestStore st;
    TaskRig r(&st);
    r.openTasks();
    CHECK(r.at("screen=tasks page=1/1 overlay=none"));
    CHECK(logged("ui: app state load app=tasks task=00000000 offset=0 typing=0 note=0 list_page=1 result=list"));
    renderBoth(r.app, r.t, "tasks-empty");
    // Details… is not there to tap.
    CHECK(r.tap(kTasksDetails.x, kTasksDetails.y) == Refresh::None);
  }
  // The design's list: three pages at Classic's line, two at Compact's,
  // headings repeated where a page starts inside one.
  TestStore st;
  TaskRig r(&st);
  seedTasks(st, designTasks());
  r.openTasks();
  const int pages = designPages();
  CHECK(r.at(("screen=tasks page=1/" + std::to_string(pages) + " overlay=none").c_str()));
  renderBoth(r.app, r.t, "tasks-list");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at(("screen=tasks page=2/" + std::to_string(pages)).c_str()));
  renderBoth(r.app, r.t, "tasks-list-page2");
  for (int p = 3; p <= pages; ++p) CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at(("screen=tasks page=" + std::to_string(pages) + "/" + std::to_string(pages)).c_str()));
  CHECK(r.tap(kBarDown, kBarY) == Refresh::None);
  for (int p = 2; p <= pages; ++p) r.tap(kBarUp, kBarY);
  CHECK(r.at(("screen=tasks page=1/" + std::to_string(pages)).c_str()));
  // Completed: At the bottom puts the done tasks under Done, last.
  AppPrefs p = r.app.appPrefs();
  const int tp = p.find("tasks");
  p.set(tp, kTasksPrefCompleted, static_cast<uint32_t>(TaskCompleted::AtBottom));
  r.app.setAppPrefs(p);
  r.tap(kBarDown, kBarY);
  r.tap(kBarDown, kBarY);
  renderBoth(r.app, r.t, "tasks-done-at-bottom");
  // Sort by Priority: one list with no headings but Done.
  p.set(tp, kTasksPrefSortBy, static_cast<uint32_t>(TaskSort::Priority));
  p.set(tp, kTasksPrefCompleted, static_cast<uint32_t>(TaskCompleted::InPlace));
  r.app.setAppPrefs(p);
  CHECK(r.at("screen=tasks page=1/"));
  renderBoth(r.app, r.t, "tasks-by-priority");
  // Due dates and priorities hidden: the description takes their room.
  p.set(tp, kTasksPrefDueDates, 1);
  p.set(tp, kTasksPrefPriorities, 1);
  r.app.setAppPrefs(p);
  renderBoth(r.app, r.t, "tasks-columns-hidden");
  // Each font of the collection as Tasks' own: the list in it, the title
  // bar and the headings in the default font.
  p = organizerAppPrefs();
  for (int i = 1; i < fonts::kAppFontChoiceCount; ++i) {
    p.set(tp, kTasksPrefFont, static_cast<uint32_t>(i));
    r.app.setAppPrefs(p);
    std::string name = fonts::kAppFontChoices[i];
    for (char& c : name) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    renderBoth(r.app, r.t, ("tasks-font-" + name).c_str());
  }
  r.app.setAppPrefs(organizerAppPrefs());

  // Turned: the area 720 wide, and the strip beside the list.
  TestStore ts;
  TaskRig t(&ts, nullptr, rotatable());
  seedTasks(ts, designTasks());
  t.openTasks();
  CHECK(t.tap(kBarTime, kBarY) == Refresh::Full);  // Rotation, on slot 3
  CHECK(t.at("screen=tasks page=1/") && t.where().find("held=right_edge_up") != std::string::npos);
  renderBoth(t.app, t.t, "turned-tasks-list");
  CHECK(t.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  renderBoth(t.app, t.t, "turned-tasks-keyboard");
}

void test_tasks_tick_priority_due() {
  TestStore st;
  TaskRig r(&st);
  const uint32_t id = seedTasks(st, {makeTask("Water the plants", 2, dayOf(2026, 12, 2))})[0];
  CHECK(id == 10);
  r.openTasks();
  CHECK(r.at("screen=tasks page=1/1"));
  // The box: done, and again: not done. In place, it stays where it is.
  CHECK(r.tap(kTaskBoxX, taskRowY()) == Refresh::Fast);
  CHECK(logged("ui: task tick id=0000000a done=1"));
  CHECK(storedTask(st, id).done && storedTask(st, id).doneOn == kNoDate);
  renderBoth(r.app, r.t, "tasks-ticked");
  CHECK(r.tap(kTaskBoxX, taskRowY()) == Refresh::Fast);
  CHECK(!storedTask(st, id).done);
  // Date done Recorded: the day ticked is kept, and shown.
  AppPrefs p = r.app.appPrefs();
  p.set(p.find("tasks"), kTasksPrefDateDone, 1);
  r.app.setAppPrefs(p);
  r.tap(kTaskBoxX, taskRowY());
  CHECK(storedTask(st, id).doneOn == dayOf(2026, 11, 30));
  r.tap(kTaskBoxX, taskRowY());
  CHECK(storedTask(st, id).doneOn == kNoDate);
  r.app.setAppPrefs(organizerAppPrefs());

  // The priority: 1 to 5 pop up at the row.
  CHECK(r.tap(kTaskPriorityX, taskRowY()) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/1 overlay=popup"));
  CHECK(logged("ui: popup open kind=task_priority"));
  renderBoth(r.app, r.t, "tasks-priority-popup");
  const Point four = popupItemAt(56, taskTextTop(), kPriorities, 5, 1, {480, 720}, 3);
  CHECK(r.tap(four.x, four.y) == Refresh::Fast);
  CHECK(logged("ui: task priority id=0000000a priority=4"));
  CHECK(storedTask(st, id).priority == 4);
  // The date: the due pick list.
  CHECK(r.tap(kTaskDateX, taskRowY()) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=task_due"));
  renderBoth(r.app, r.t, "tasks-due-list");
  const int wedX = 480 - 36 - Surface::textWidth(fonts::kStandard, "Wed");
  const Point tomorrow = popupItemAt(wedX, taskTextTop(), kDueNames, 5, 4, {480, 720}, 1);
  CHECK(r.tap(tomorrow.x, tomorrow.y) == Refresh::Fast);
  CHECK(storedTask(st, id).due == dayOf(2026, 12, 1));
  CHECK(logged("ui: task due id=0000000a due=2026-12-01"));
  // Today: its row, under Today, shows no date, and the blank spot opens
  // the pick list all the same, as every row's date does (2026-12-01;
  // until then it was reached only through Details).
  const int tueX0 = 480 - 36 - Surface::textWidth(fonts::kStandard, "Tue");
  const Point todayItem = popupItemAt(tueX0, taskTextTop(), kDueNames, 5, 1, {480, 720}, 0);
  r.tap(kTaskDateX, taskRowY());
  CHECK(r.tap(todayItem.x, todayItem.y) == Refresh::Fast);
  CHECK(storedTask(st, id).due == dayOf(2026, 11, 30));
  logLines.clear();
  CHECK(r.tap(kTaskDateX, taskRowY()) == Refresh::Fast);
  CHECK(logged("ui: popup open kind=task_due"));
  renderBoth(r.app, r.t, "tasks-today-due-list");
  const int blankX = 480 - 36 - Surface::textWidth(fonts::kStandard, "30 Nov");
  const Point backToTomorrow = popupItemAt(blankX, taskTextTop(), kDueNames, 5, 0, {480, 720}, 1);
  CHECK(r.tap(backToTomorrow.x, backToTomorrow.y) == Refresh::Fast);
  CHECK(storedTask(st, id).due == dayOf(2026, 12, 1));
  // No date, from Details' pick list.
  // Choose date…: Set Date, titled Due Date, on the task's date.
  r.tap(kTaskDateX, taskRowY());
  const Point choose = popupItemAt(wedX - 4, taskTextTop(), kDueNames, 5, 1, {480, 720}, 4);
  const int tueX = 480 - 36 - Surface::textWidth(fonts::kStandard, "Tue");
  const Point chooseTue = popupItemAt(tueX, taskTextTop(), kDueNames, 5, 1, {480, 720}, 4);
  (void)choose;
  CHECK(r.tap(chooseTue.x, chooseTue.y) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/1 overlay=set_date"));
  CHECK(logged("ui: dialog open name=due_date"));
  renderBoth(r.app, r.t, "tasks-due-date");
  CHECK(r.tap(420, 400) == Refresh::Fast);  // the day up: 2 Dec
  CHECK(r.tap(110, 660) != Refresh::None);  // OK
  CHECK(logged("ui: due_date 2026-12-02"));
  CHECK(storedTask(st, id).due == dayOf(2026, 12, 2));
  CHECK(r.at("screen=tasks page=1/1 overlay=none"));
  // The clock was not touched.
  CHECK(r.app.settings().clockSeconds == onMonday().clockSeconds);
}

void test_tasks_typing_in_place() {
  TestStore st;
  TaskRig r(&st);
  const uint32_t id = seedTasks(st, {makeTask("Water the plants", 2, dayOf(2026, 12, 2))})[0];
  r.openTasks();
  // Tapping the description: the keyboard, the cursor where the tap was.
  const int afterWater = 90 + Surface::textWidth(fonts::kStandard, "Water") + 1;
  CHECK(r.tap(afterWater, taskRowY()) == Refresh::Fast);
  CHECK(logged("ui: task edit id=0000000a cursor=5"));
  CHECK(r.at("screen=tasks page=1/1 overlay=none kb=letters"));
  r.showEach = false;
  r.type("ing");
  renderBoth(r.app, r.t, "tasks-editing");
  CHECK(storedTask(st, id).description == "Water the plants");  // nothing saved while typing
  // The Keyboard control closes the keys and saves.
  CHECK(r.tap(kBarKeyboard, kBarY) == Refresh::Fast);
  CHECK(logged("ui: task saved id=0000000a bytes=19 ok=1 why=keyboard text=\"Watering the plants\""));
  CHECK(storedTask(st, id).description == "Watering the plants");
  CHECK(r.at("screen=tasks page=1/1 overlay=none"));

  // New: priority 1, no date, under No date, the keyboard open.
  CHECK(r.tap(kTasksNew.x, kTasksNew.y) == Refresh::Fast);
  CHECK(logged("ui: task new"));
  CHECK(r.at("screen=tasks page=1/1 overlay=none kb=letters"));
  r.press(kShift);
  r.type("buy stamps");
  renderBoth(r.app, r.t, "tasks-new-keyboard");
  // Return ends it and starts the next.
  CHECK(r.press(kReturn) == Refresh::Fast);
  CHECK(logged("ui: task saved id=0000000b bytes=10 ok=1 why=return text=\"Buy stamps\""));
  Task bought = storedTask(st, 11);
  CHECK(bought.priority == 1 && bought.due == kNoDate && !bought.done);
  CHECK(logged("ui: task new"));
  // An empty new task is thrown away: Return on it ends there.
  logLines.clear();
  r.press(kReturn);
  CHECK(logged("ui: task discarded id=new reason=empty why=return"));
  CHECK(st.tasks.count() == 2 && tasksOnFlash(st) == 2);
  // A letter on the list with the keyboard open starts a new task.
  r.type("p");
  CHECK(logged("ui: tasks typed new task"));
  r.type("ost");
  // Tapping another task's text moves the typing there; the new one is
  // saved.
  CHECK(r.tap(kTaskTextX, taskRowY()) == Refresh::Fast);
  CHECK(logged("ui: task saved id=0000000c bytes=4 ok=1 why=tap text=\"post\""));
  CHECK(logged("ui: task edit id=0000000a"));
  // Emptied, with no note: thrown away, as an empty memo is.
  r.tap(kBarKeyboard, kBarY);
  r.tap(kTaskTextX, taskRowY());
  r.app.key(Key::BottomButton, r.t += 1000);  // Home saves on the way out
  CHECK(st.tasks.count() == 3);
  r.openTasks();
  // The new task left empty by Home is dropped. (New sits above the keys.)
  r.tap(kTasksNew.x, 426);
  r.key(Key::BottomButton);
  CHECK(logged("ui: task discarded id=new reason=empty why=leave"));
  CHECK(st.tasks.count() == 3);
}

void test_tasks_details_and_note() {
  TestStore st;
  TaskRig r(&st);
  const uint32_t id = seedTasks(st, {makeTask("Write thank-you cards", 3, dayOf(2026, 12, 5), false,
                                               "Two for the neighbours, one for the school fair helpers.")})[0];
  r.openTasks();
  // Details… acts on the task last tapped, or the first on the page.
  CHECK(r.tap(kTasksDetails.x, kTasksDetails.y) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/1 overlay=task_details"));
  CHECK(logged("ui: dialog open name=task_details id=0000000a"));
  renderBoth(r.app, r.t, "tasks-details");
  // Priority 1; the due date's pick list over the dialog: Tomorrow.
  CHECK(r.tap(detailsPriority(1).x, detailsPriority(1).y) == Refresh::Fast);
  CHECK(r.tap(kDetailsDue.x, kDetailsDue.y) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/1 overlay=popup"));
  renderBoth(r.app, r.t, "tasks-details-due-list");
  const Point tomorrow = popupItemAt(8 + 176 + 48, kDetailsTop + 152, kDueNames, 5, 4, {480, 720}, 1);
  CHECK(r.tap(tomorrow.x, tomorrow.y) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/1 overlay=task_details"));
  // Nothing is stored until OK; Cancel drops it.
  CHECK(storedTask(st, id).priority == 3);
  CHECK(r.tap(kDetailsCancel.x, kDetailsCancel.y) != Refresh::None);
  CHECK(storedTask(st, id).priority == 3);
  r.tap(kTasksDetails.x, kTasksDetails.y);
  r.tap(detailsPriority(1).x, detailsPriority(1).y);
  r.tap(kDetailsDue.x, kDetailsDue.y);
  // Choose date…: Due Date over Details, and back to it.
  const Point choose = popupItemAt(8 + 176 + 48, kDetailsTop + 152, kDueNames, 5, 4, {480, 720}, 4);
  CHECK(r.tap(choose.x, choose.y) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/1 overlay=set_date"));
  r.tap(420, 400);  // 6 Dec
  r.tap(110, 660);  // OK
  CHECK(r.at("screen=tasks page=1/1 overlay=task_details"));
  renderBoth(r.app, r.t, "tasks-details-edited");
  CHECK(r.tap(kDetailsOk.x, kDetailsOk.y) != Refresh::None);
  CHECK(logged("ui: dialog ok name=task_details id=0000000a changed=1"));
  CHECK(storedTask(st, id).priority == 1 && storedTask(st, id).due == dayOf(2026, 12, 6));

  // The note, from Details' Note field: the memo editor, Done back to
  // Details.
  r.tap(kTasksDetails.x, kTasksDetails.y);
  CHECK(r.tap(kDetailsNote.x, kDetailsNote.y) == Refresh::Fast);
  CHECK(r.at("screen=note page=1/1 overlay=none kb=off"));
  CHECK(logged("ui: note open id=0000000a bytes=56 from=details"));
  renderBoth(r.app, r.t, "tasks-note");
  CHECK(r.tap(200, kMemoRowY(0)) == Refresh::Fast);  // the text: typing
  CHECK(r.at("screen=note page=1/1 overlay=none kb=letters"));
  r.showEach = false;
  r.type(" ok");
  renderBoth(r.app, r.t, "tasks-note-typing");
  CHECK(r.tap(80, 426) == Refresh::Fast);  // Done, above the keys
  CHECK(logged("ui: note saved id=0000000a"));
  CHECK(r.at("screen=tasks page=1/1 overlay=task_details"));
  CHECK(storedTask(st, id).note.find(" ok") != std::string::npos);
  r.tap(kDetailsCancel.x, kDetailsCancel.y);
  // The note mark in the list opens it too; Delete… removes the note only.
  const int noteX = 480 - 36 - std::max(Surface::textWidth(fonts::kStandard, "30 Nov!"),
                                         Surface::textWidth(fonts::kStandard, "Sun")) - 8 - 9;
  CHECK(r.tap(noteX, taskRowY()) == Refresh::Fast);
  CHECK(r.at("screen=note"));
  CHECK(logged("from=list"));
  CHECK(r.tap(236, 676) == Refresh::Fast);  // Delete…
  CHECK(r.at("screen=note page=1/1 overlay=confirm_delete"));
  renderBoth(r.app, r.t, "tasks-note-delete");
  r.tap(107, 502);  // Delete
  CHECK(logged("ui: note deleted id=0000000a stored=1"));
  CHECK(r.at("screen=tasks"));
  CHECK(storedTask(st, id).note.empty() && storedTask(st, id).description == "Write thank-you cards");
  // A note is limited with its description to 4,000 bytes.
  r.app.key(Key::BottomButton, r.t += 1000);

  // Details' Delete…: asks, Cancel back to Details, Delete removes it.
  r.openTasks();
  r.tap(kTasksDetails.x, kTasksDetails.y);
  CHECK(r.tap(kDetailsDelete.x, kDetailsDelete.y) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/1 overlay=confirm_delete"));
  renderBoth(r.app, r.t, "tasks-delete-alert");
  r.tap(273, 502);  // Cancel
  CHECK(r.at("screen=tasks page=1/1 overlay=task_details"));
  r.tap(kDetailsDelete.x, kDetailsDelete.y);
  r.tap(107, 502);
  CHECK(logged("ui: task deleted id=0000000a stored=1 count=0"));
  CHECK(st.tasks.count() == 0 && tasksOnFlash(st) == 0);

  // Record > Delete Task…, on the task last tapped.
  const uint32_t two = seedTasks(st, {makeTask("Sort the recycling", 4, dayOf(2026, 12, 7))})[0];
  r.tap(kTaskTextX, taskRowY());  // tapped (and typed in)
  r.tap(kBarKeyboard, kBarY);
  r.tap(kBarMenu, kBarY);
  CHECK(r.at("screen=tasks page=1/1 overlay=menu"));
  renderBoth(r.app, r.t, "tasks-menu-record");
  r.tap(100, 150);  // Delete Task…
  CHECK(r.at("screen=tasks page=1/1 overlay=confirm_delete"));
  r.tap(107, 502);
  CHECK(st.tasks.indexOf(two) < 0);
}

void test_tasks_preferences() {
  TestStore st;
  TaskRig r(&st);
  seedTasks(st, designTasks());
  r.openTasks();
  r.tap(kBarMenu, kBarY);
  r.tap(200, 30);  // Options
  CHECK(logged("ui: menu open title=Options"));
  r.tap(330, 90);  // Preferences…
  CHECK(r.at("screen=tasks page=1/") && r.where().find("overlay=app_prefs") != std::string::npos);
  CHECK(logged("ui: dialog open name=app_prefs app=tasks"));
  renderBoth(r.app, r.t, "tasks-prefs");
  // Eight rows do not fit 72 px apart: compact, 46 px apart from 72 px
  // down, 510 px tall. Sort by: Priority (the second row).
  const int top = 712 - (72 + 46 * 7 + 116);
  CHECK(r.tap(8 + 176 + 60, top + 72 + 46 + 14) == Refresh::Fast);
  const char* const sorts[2] = {"Due date", "Priority"};
  const Point prio = popupItemAt(8 + 176 + 48, top + 72 + 46, sorts, 2, 0, {480, 720}, 1);
  CHECK(r.tap(prio.x, prio.y) == Refresh::Fast);
  CHECK(r.tap(110, 712 - 68 + 28) != Refresh::None);  // OK
  CHECK(logged("ui: app prefs app=tasks font=Default sort-by=Priority completed=\"In place\" show=\"All tasks\" "
               "due-dates=Shown priorities=Shown date-done=\"Not recorded\" categories=Hidden why=ok"));
  const int tp = r.app.appPrefs().find("tasks");
  CHECK(r.app.takeAppPrefsChanged() & (1u << tp));
  // In settings.txt, and back from it.
  const std::string text = r.app.settingsFileText();
  CHECK(text.find("\ntasks-font: Default\ntasks-sort-by: Priority\ntasks-completed: In place\ntasks-show: All tasks\n"
                  "tasks-due-dates: Shown\ntasks-priorities: Shown\ntasks-date-done: Not recorded\n"
                  "tasks-categories: Hidden\n") !=
        std::string::npos);
  AppPrefs back = organizerAppPrefs();
  CHECK(applyAppPrefsText(text.data(), text.size(), back) && back == r.app.appPrefs());
  std::vector<uint8_t> rec;
  r.app.appPrefs().encode(tp, rec);
  AppPrefs stored = organizerAppPrefs();
  CHECK(stored.decode(tp, rec.data(), rec.size()) == AppPrefsLoad::Loaded && stored == r.app.appPrefs());

  // With the keyboard open, the seven rows do not fit above it: the
  // dialog sits over the keys. Turned, it is compact.
  r.tap(kBarKeyboard, kBarY);
  r.tap(kBarMenu, kBarY);
  r.tap(200, 30);
  r.tap(330, 90);
  CHECK(r.at("screen=tasks page=1/") && logged("ui: dialog open name=app_prefs app=tasks"));
  renderBoth(r.app, r.t, "tasks-prefs-keyboard");
  r.tap(110, 712 - 68 + 28);  // OK
  TestStore ts;
  TaskRig t(&ts, nullptr, rotatable());
  seedTasks(ts, designTasks());
  t.openTasks();
  CHECK(t.tap(kBarTime, kBarY) == Refresh::Full);  // Rotation
  tapSeen(t, 760, 432);                             // slot 1, Menu, at the bottom turned
  CHECK(t.at("screen=tasks page=1/") && t.where().find("overlay=menu") != std::string::npos);
  tapSeen(t, 200, 26);
  CHECK(tapSeen(t, 338, 54 + 6 + 30) == Refresh::Fast);
  CHECK(t.where().find("overlay=app_prefs held=right_edge_up") != std::string::npos);
  // Eight rows in 480 px: compact at 40 px apart, 468 px tall from y 6,
  // centered across.
  renderBoth(t.app, t.t, "turned-tasks-prefs");
  CHECK(tapSeen(t, 128 + 102, 6 + 468 - 68 + 28) != Refresh::None);  // OK
  CHECK(t.where().find("overlay=none") != std::string::npos);
  // Details, centered turned.
  CHECK(tapSeen(t, 236, 480 - 72 + 28) == Refresh::Fast);
  CHECK(t.where().find("overlay=task_details") != std::string::npos);
  renderBoth(t.app, t.t, "turned-tasks-details");
  CHECK(tapSeen(t, 128 + 156 + 70, 16 + 448 - 80 + 28) != Refresh::None);  // Cancel
  CHECK(t.where().find("overlay=none") != std::string::npos);
}

void test_tasks_purge() {
  TestStore st;
  TestStorage storage(fake_card::Mode::Fat32, &st);
  TaskRig r(&st, &storage);
  settingsApp = &r.app;
  seedTasks(st, designTasks());
  storage.boot();
  r.openTasks();
  // Nothing done: says so.
  // The question.
  r.tap(kBarMenu, kBarY);
  r.tap(100, 150);  // Purge… (no task tapped yet: New Task, Purge…)
  CHECK(r.at("screen=tasks page=1/") && r.where().find("overlay=confirm_purge") != std::string::npos);
  CHECK(logged("ui: alert open title=\"Purge\" done=3"));
  renderBoth(r.app, r.t, "tasks-purge");
  // Purge: a snapshot first, then the done tasks are deleted.
  logLines.clear();
  CHECK(r.tap(107, 502) == Refresh::Fast);
  CHECK(r.at("screen=tasks page=1/") && r.where().find("overlay=busy") != std::string::npos);
  CHECK(r.pump(storage) == Refresh::Fast);
  CHECK(logged("ui: snapshot reason=purge taken="));
  CHECK(logged("ui: tasks purged count=3 stored=1"));
  CHECK(r.at("screen=tasks page=1/") && r.where().find("overlay=alert") != std::string::npos);
  renderBoth(r.app, r.t, "tasks-purged");
  CHECK(st.tasks.count() == 10 && tasksOnFlash(st) == 10);
  // The snapshot holds the tasks as they were, in tasks.txt.
  bool held = false;
  for (const auto& f : storage.fake.files) {
    if (f.first.find("/backups/") == std::string::npos || f.first.find("tasks.txt") == std::string::npos) continue;
    const std::string text(f.second.begin(), f.second.end());
    held = held || (text.find("Swap the winter tyres") != std::string::npos && text.find("13 records") != std::string::npos);
  }
  CHECK(held);
  r.tap(110, 660);
  // Again: nothing done, nothing to purge.
  r.tap(kBarMenu, kBarY);
  r.tap(100, 150);
  CHECK(logged("ui: alert open title=\"Purge\""));
  CHECK(r.where().find("overlay=alert") != std::string::npos);
  r.tap(110, 660);
  // The card copy keeps the tasks' files: ten, after the catch-up.
  storage.settle();
  int files = 0;
  for (const auto& f : storage.fake.files) files += f.first.rfind("/pxos/tasks/", 0) == 0 ? 1 : 0;
  CHECK(files == 10);
  // No card: nothing purged, and it says why.
  TestStore st2;
  TestStorage none(fake_card::Mode::None, &st2);
  TaskRig n(&st2, &none);
  seedTasks(st2, designTasks());
  none.boot();
  n.openTasks();
  n.tap(kBarMenu, kBarY);
  n.tap(100, 150);
  n.tap(107, 502);
  n.pump(none);
  CHECK(logged("ui: purge failed=not_ready"));
  CHECK(st2.tasks.count() == 13);
  settingsApp = nullptr;
}

void test_tasks_import_restore() {
  TestStore st;
  TestStorage storage(fake_card::Mode::Fat32, &st);
  Rig r(&st, &storage);
  settingsApp = &r.app;
  const std::vector<uint32_t> ids = seedTasks(st, {makeTask("Water the plants", 2, dayOf(2026, 12, 2)),
                                                   makeTask("Book a dentist visit", 2, kNoDate)});
  storage.boot();  // snapshot 1, with tasks.txt; the tasks' card files
  const std::string folder = "/pxos/tasks/";
  const std::string path = folder + store::cardName(ids[0]);
  CHECK(storage.fake.files.count(path) == 1);
  // On a computer: the first task done and priority 1, and a new file
  // with no header.
  std::string text(storage.fake.files[path].begin(), storage.fake.files[path].end());
  text.replace(text.find("priority: 2"), 11, "priority: 1");
  text.replace(text.find("done: no"), 8, "done: yes");
  storage.fake.files[path].assign(text.begin(), text.end());
  const std::string mine = "Buy stamps\r\nAt the post office\r\nTwo books\r\n";
  storage.fake.files[folder + "stamps.txt"].assign(mine.begin(), mine.end());
  openStoragePanel(r);
  r.tap(kScrollDownX, kScrollDownY);
  r.tap(storeImport().x, storeImport().y);
  CHECK(r.pump(storage) == Refresh::Fast);
  CHECK(logged("ui: alert open title=\"Import\" changed=1 new=1 skipped=0"));
  renderBoth(r.app, r.t, "tasks-import-question");
  r.tap(107, 572);
  r.pump(storage);
  CHECK(logged("ui: import done app=tasks changed=1 new=1 "));
  TaskBook b(&st.tasks);
  Task w;
  CHECK(b.find(ids[0], w) && w.done && w.priority == 1);
  bool found = false;
  for (const Task& t : b.all()) {
    if (t.description != "Buy stamps") continue;
    found = true;
    CHECK(t.note == "At the post office\nTwo books" && t.priority == 1 && t.due == kNoDate && !t.done);
    // Its file now has our header and the task's name.
    storage.settle();
    const std::string named = folder + store::cardName(t.id);
    CHECK(storage.fake.files.count(named) == 1 && storage.fake.files.count(folder + "stamps.txt") == 0);
    const std::string card(storage.fake.files[named].begin(), storage.fake.files[named].end());
    CHECK(card.find("priority: 1\ndone: no\n\nBuy stamps\n\nAt the post office\nTwo books") != std::string::npos);
  }
  CHECK(found && b.count() == 3);
  r.tap(110, 660);
  // Restore snapshot 1: the first task as it was, the new one removed.
  r.tap(storeRestore().x, storeRestore().y);
  r.pump(storage);
  CHECK(r.at("screen=restore"));
  // Snapshot 1 is the only one: it held the store as it was before Import.
  r.tap(200, 64 + 31);
  r.tap(107, 572);
  r.pump(storage);
  CHECK(logged("ui: restore number=1 app=tasks changed=1 added=0 removed=1 "));
  CHECK(b.find(ids[0], w) && !w.done && w.priority == 2 && b.count() == 2);
  settingsApp = nullptr;
}

void test_tasks_reopen() {
  TestStore st;
  TaskRig r(&st);
  seedTasks(st, {makeTask("Water the plants", 2, dayOf(2026, 12, 2))});
  r.openTasks();
  // Typing in place, Home: reopened with the keyboard open, typing resumes
  // at the cursor.
  r.tap(90 + Surface::textWidth(fonts::kStandard, "Water") + 1, taskRowY());
  r.key(Key::BottomButton);
  CHECK(logged("ui: app state save app=tasks task=0000000a offset=5 typing=1 note=0 list_page=1 changed=1 why=home"));
  r.openTasks();
  CHECK(logged("ui: app state load app=tasks task=0000000a offset=5 typing=1 note=0 list_page=1 result=task"));
  CHECK(logged("ui: task edit id=0000000a cursor=5"));
  CHECK(r.at("screen=tasks page=1/1 overlay=none kb=letters"));
  // The note, read, then Home: the note again.
  r.tap(kBarKeyboard, kBarY);
  r.tap(kTasksDetails.x, kTasksDetails.y);
  r.tap(kDetailsNote.x, kDetailsNote.y);  // empty: opens to be typed in
  r.showEach = false;
  r.type("ferns");
  r.tap(kBarKeyboard, kBarY);
  CHECK(r.at("screen=note page=1/1 overlay=none kb=off"));
  r.key(Key::BottomButton);
  CHECK(logged("ui: app state save app=tasks task=0000000a offset=0 typing=0 note=1 "));
  r.openTasks();
  CHECK(logged(" note=1 list_page=1 result=note"));
  CHECK(r.at("screen=note page=1/1"));
  // Through the stored form into a new App (a restart).
  std::vector<uint8_t> rec;
  const int ts = r.app.appPrefs().find("tasks", AppPrefsKind::Unsaved);
  r.app.appPrefs().encode(ts, rec);
  AppPrefs loaded = organizerAppPrefs();
  CHECK(loaded.decode(ts, rec.data(), rec.size()) == AppPrefsLoad::Loaded);
  TaskRig again(&st);
  again.app.setAppPrefs(loaded);
  again.openTasks();
  CHECK(again.at("screen=note"));
  // A task deleted since: the list.
  TaskBook(&st.tasks).remove(10);
  TaskRig gone(&st);
  gone.app.setAppPrefs(loaded);
  gone.openTasks();
  CHECK(logged("result=missing") && gone.at("screen=tasks"));
  // Deep sleep in the note: the sleep record says Tasks, and as-tasks where.
  const ResumeState rs = r.app.resumeState(r.t);
  CHECK(rs.screen == 7 && rs.memoId == 10);
}
