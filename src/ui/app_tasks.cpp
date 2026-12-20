// Tasks: the list grouped by due date, typing a description in place, the
// priority and due pick lists, Details, the note, Purge, and where Tasks
// was left. The App's other screens are in app.cpp; the tasks themselves
// and the list's order in tasks.h. docs/tasks.md says it for people.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "app.h"
#include "app_layout.h"
#include "fonts.h"
#include "text_fit.h"

namespace ui {

namespace {

constexpr AppPref kTasksStateList[] = {{"task", nullptr, nullptr, 0, 0},
                                       {"offset", nullptr, nullptr, 0, 0},
                                       {"typing", nullptr, nullptr, 0, 0},
                                       {"list-page", nullptr, nullptr, 0, 0},
                                       {"note", nullptr, nullptr, 0, 0},
                                       {"category", nullptr, nullptr, 0, 0}};

// A heading: its name 4 px down, a 2 px rule 34 px down (design page
// "Tasks", row 1d), 40 px in all, at Classic's line; Tasks' font's line
// scales them (TaskType).
// The list's right edge: the date ends here, 36 px in from the area's
// right, clear of the scroll bar.
constexpr int kListRightInset = 36;
constexpr int kNoteW = 18, kNoteH = 22;

// Details: a dialog as Memos' Preferences is, with a row each for the
// priority, the due date, the category and the note, 68 px apart, and OK,
// Cancel and Delete…. 448 px tall, so with the keyboard open upright it
// still ends above the keys.
constexpr int kDetailsW = 464, kDetailsH = 448;
constexpr int kDetailsLabelRight = 176;  // from the dialog's left
constexpr int kDetailsPriorityTop = 84, kDetailsDueTop = 152, kDetailsCategoryTop = 220, kDetailsNoteTop = 288;
// The category column (Tasks Preferences > Categories: Shown), left of the
// date column: about 100 px, as the design draws it, upright and turned.
constexpr int kCategoryColW = 100;
constexpr int kDetailsBoxW = 52;
constexpr const char* kPriorityNames[kTaskPriorities] = {"1", "2", "3", "4", "5"};

// `text` cut with an ellipsis to fit `width`.
std::string fitLine(const Font& f, std::string text, int width) {
  if (Surface::textWidth(f, text.c_str()) <= width) return text;
  while (!text.empty() && Surface::textWidth(f, (text + "…").c_str()) > width) dropLastCharacter(text);
  while (!text.empty() && text.back() == ' ') text.pop_back();
  return text + "…";
}

}  // namespace

const AppPrefsSpec kTasksState = {"tasks", nullptr, 1, kTasksStateList, 6, AppPrefsKind::Unsaved};

// A row's parts in Tasks' font (docs/fonts.md): the description and the
// date in its reading style, the priority and the headings in its bold. A
// row is rowH tall for one line of description, and linePitch (the font's
// line) more for each line it wraps to. The sizes follow the font's line
// (line_layout.h): at Classic's, 62 px rows from y 64, a 28 px box, and
// 40 px headings.
struct App::TaskType {
  const Font* text;
  const Font* number;
  const Font* date;
  int rowH, linePitch, box, priorityX, descX;
  int listTop, headingH, headingText, headingRule;
};

App::TaskType App::taskType() const {
  const fonts::Family& fam = fonts::family(tasksFont());
  const LineLayout l = fonts::lineLayout(tasksFont());
  return {fam.standard, fam.bold, fam.standard, l.rowH(), l.line, l.px(28), 56, 90,
          l.listTop(), l.px(40), l.px(4), l.px(34)};
}

uint32_t App::taskPref(int pref) const { return tasksPrefs_ < 0 ? kTasksPrefs.prefs[pref].initial : appPrefs_.get(tasksPrefs_, pref); }

int32_t App::today() const {
  const DateTime t = now(nowMs_);
  return static_cast<int32_t>(daysFromCivil(t.year, t.month, t.day));
}

TaskListOptions App::taskOptions() const {
  TaskListOptions o;
  o.sort = static_cast<TaskSort>(taskPref(kTasksPrefSortBy));
  o.completed = static_cast<TaskCompleted>(taskPref(kTasksPrefCompleted));
  o.show = static_cast<TaskShow>(taskPref(kTasksPrefShow));
  o.today = today();
  o.category = tasksShowing_;
  return o;
}

bool App::taskCategoriesShown() const { return taskPref(kTasksPrefCategories) == 1; }

const Task& App::rowTask(const TaskRow& r) const {
  if (r.task < 0) return taskEdit_;
  const Task& t = tasks_.all()[static_cast<size_t>(r.task)];
  // The task being typed shows its text as typed.
  if (taskEditing_ && taskEdit_.id == t.id) return taskEdit_;
  return t;
}

int App::taskListBottom() const { return buttonsTop() - 4; }

void App::wrapTaskText(const std::string& text, int width, std::vector<TextLine>& out) const {
  wrapText(*taskType().text, text, std::max(40, width), out);
}

App::TaskRowGeom App::taskRowGeom(const TaskRow& r, int top) const {
  const TaskType& tt = taskType();
  const Task& t = rowTask(r);
  const TaskListOptions o = taskOptions();
  TaskRowGeom g;
  g.top = top;
  const int lh = tt.text->lineHeight;
  g.lineTop = top + (tt.rowH - lh) / 2 - 1;
  g.box = {16, g.lineTop + (lh - tt.box) / 2, tt.box, tt.box};
  const bool priorities = taskPref(kTasksPrefPriorities) == 0;
  g.descX = priorities ? tt.descX : tt.priorityX;
  g.priority = priorities ? Rect{tt.priorityX - 6, top, tt.descX - tt.priorityX, tt.rowH} : Rect{0, 0, 0, 0};
  const int right = area().w - kListRightInset;
  const bool dates = taskPref(kTasksPrefDueDates) == 0;
  if (dates) g.dateText = taskDateText(t, r.group, o, taskPref(kTasksPrefDateDone) == 1);
  int colRight = right;
  if (dates) {
    // The date column on every row, its text or not: a task under Today or
    // No date shows none, and a tap on the blank spot still opens its due
    // pick list, so every row works the same way (design axiom 1). Until
    // 2026-12-01 such rows had no column, and their due date could be
    // changed only from Details.
    const int colW = std::max(Surface::textWidth(*tt.date, "30 Nov!"), Surface::textWidth(*tt.date, g.dateText.c_str()));
    colRight = right - colW - 8;
    g.date = {colRight + 4, top, area().w - 28 - colRight - 4, tt.rowH};
  }
  if (taskCategoriesShown()) {
    // Left of the date column, whether this row has a date or not, so the
    // column lines up.
    const int dateW = taskPref(kTasksPrefDueDates) == 0 ? Surface::textWidth(*tt.date, "30 Nov!") + 8 : 0;
    const int catRight = std::min(colRight, right - dateW);
    g.category = {catRight - kCategoryColW, top, kCategoryColW, tt.rowH};
    colRight = catRight - kCategoryColW - 8;
  }
  g.hasNote = !t.note.empty();
  int descRight = colRight;
  if (g.hasNote) {
    g.note = {colRight - kNoteW, g.lineTop + (lh - kNoteH) / 2, kNoteW, kNoteH};
    descRight = colRight - kNoteW - 12;
  }
  g.descW = descRight - g.descX;
  std::vector<TextLine> lines;
  wrapTaskText(t.description, g.descW, lines);
  g.h = tt.rowH + (static_cast<int>(lines.size()) - 1) * tt.linePitch;
  return g;
}

int App::taskRowHeight(const TaskRow& r) const { return r.heading ? taskType().headingH : taskRowGeom(r, 0).h; }

const App::TaskLayout& App::taskLayout() const {
  // Everything the rows and the pages depend on.
  const TaskListOptions o = taskOptions();
  char head[160];
  std::snprintf(head, sizeof(head), "%u/%d/%ld/%d%d%d%d%d%d%d%d/%lx/%d,%d,%d,%d/%d/%lx/%d/",
                static_cast<unsigned>(tasks_.collection().changes()), tasks_.count(), static_cast<long>(o.today),
                static_cast<int>(taskPref(0)), static_cast<int>(taskPref(1)), static_cast<int>(taskPref(2)),
                static_cast<int>(taskPref(3)), static_cast<int>(taskPref(4)), static_cast<int>(taskPref(5)),
                static_cast<int>(taskPref(6)), static_cast<int>(taskPref(7)), static_cast<unsigned long>(tasksShowing_),
                area().w, area().h, taskListBottom(), kbOpen_ ? 1 : 0, taskEditing_ ? 1 : 0,
                static_cast<unsigned long>(taskEdit_.id), static_cast<int>(taskEdit_.priority));
  std::string key = head;
  // Tasks' font: its widths wrap the descriptions (fonts.h).
  key += fontFamilyName(tasksFont());
  if (taskEditing_) key += taskEdit_.description + "\n" + (taskEdit_.note.empty() ? "" : "n");
  if (key == taskLayoutKey_) return taskLayout_;
  taskLayoutKey_ = key;
  TaskLayout& l = taskLayout_;
  l.rows = buildTaskList(tasks_.all(), pendingTask(), o);
  l.pageStarts.assign(1, 0);
  const int top = taskType().listTop, bottom = taskListBottom();
  int y = top, placed = 0;
  const int n = static_cast<int>(l.rows.size());
  for (int i = 0; i < n; ++i) {
    const TaskRow& r = l.rows[static_cast<size_t>(i)];
    const int h = taskRowHeight(r);
    // A heading goes with its first task.
    const int need = r.heading && i + 1 < n ? h + taskRowHeight(l.rows[static_cast<size_t>(i + 1)]) : h;
    if (placed > 0 && y + need > bottom) {
      l.pageStarts.push_back(i);
      y = top;
      placed = 0;
      // A page that starts inside a heading's tasks shows the heading again.
      if (!r.heading && r.group != TaskHeading::None) y += taskType().headingH;
    }
    y += h;
    ++placed;
  }
  return l;
}

int App::taskPages() const { return static_cast<int>(taskLayout().pageStarts.size()); }

void App::placeTaskPage(int page, std::vector<std::pair<int, int>>& out) const {
  out.clear();
  const TaskLayout& l = taskLayout();
  const int pages = static_cast<int>(l.pageStarts.size());
  page = std::max(0, std::min(page, pages - 1));
  const int start = l.pageStarts[static_cast<size_t>(page)];
  const int end = page + 1 < pages ? l.pageStarts[static_cast<size_t>(page + 1)] : static_cast<int>(l.rows.size());
  int y = taskType().listTop;
  if (start < end) {
    const TaskRow& first = l.rows[static_cast<size_t>(start)];
    if (!first.heading && first.group != TaskHeading::None) {
      out.push_back({-1 - static_cast<int>(first.group), y});
      y += taskType().headingH;
    }
  }
  for (int i = start; i < end; ++i) {
    out.push_back({i, y});
    y += taskRowHeight(l.rows[static_cast<size_t>(i)]);
  }
}

int App::taskPageOf(uint32_t id) const {
  const TaskLayout& l = taskLayout();
  for (size_t i = 0; i < l.rows.size(); ++i) {
    const TaskRow& r = l.rows[i];
    if (r.heading) continue;
    const uint32_t rid = r.task < 0 ? 0 : tasks_.all()[static_cast<size_t>(r.task)].id;
    if (rid != id || (id == 0 && r.task >= 0)) continue;
    int page = 0;
    for (size_t p = 0; p < l.pageStarts.size(); ++p)
      if (l.pageStarts[p] <= static_cast<int>(i)) page = static_cast<int>(p);
    return page;
  }
  return -1;
}

int App::tasksFirstRow() const {
  const TaskLayout& l = taskLayout();
  return l.pageStarts[static_cast<size_t>(std::max(0, std::min(tasksPage_, static_cast<int>(l.pageStarts.size()) - 1)))];
}

void App::showTasksRow(int row) {
  const TaskLayout& l = taskLayout();
  tasksPage_ = 0;
  for (size_t p = 0; p < l.pageStarts.size(); ++p)
    if (l.pageStarts[p] <= row) tasksPage_ = static_cast<int>(p);
}

// --- Drawing ---------------------------------------------------------------------

void App::drawTasks(Surface& s) const {
  const TaskType& tt = taskType();
  std::vector<std::pair<int, int>> placed;
  placeTaskPage(tasksPage_, placed);
  const TaskLayout& l = taskLayout();
  if (l.rows.empty()) {
    if (tasks_.count() == 0) {
      drawEmptyList(s, taskListBottom(), tasksStoreOk_ ? "No tasks" : "Can't read the tasks",
                    tasksStoreOk_ ? "Tap New to add one." : "They were left as they are.");
    } else if (tasksShowing_ != kAllTasks && tasks_.countIn(tasksShowing_) == 0) {
      drawEmptyList(s, taskListBottom(), noneShown("tasks"), "Tap New to add one.");
    } else {
      // There are some, which Preferences' Show or Completed leaves out.
      drawEmptyList(s, taskListBottom(),
                    noneShown(taskOptions().show == TaskShow::DueOnly ? "tasks due" : "tasks to do"));
    }
  }
  const int ruleW = area().w - 52;
  const int bottom = taskListBottom();
  // A task taller than the page is cut at its foot.
  const Rect clip = s.clip();
  const int listH = std::max(0, std::min(clip.bottom(), bottom) - clip.y);
  s.setClip({clip.x + s.shiftX(), clip.y + s.shiftY(), clip.w, listH});
  for (const auto& [row, top] : placed) {
    if (row < 0 || l.rows[static_cast<size_t>(row)].heading) {
      const TaskHeading h = row < 0 ? static_cast<TaskHeading>(-1 - row) : l.rows[static_cast<size_t>(row)].group;
      s.text(*tt.number, 16, top + tt.headingText, taskHeadingName(h), kBlack);
      s.fill({16, top + tt.headingRule, ruleW, 2}, kBlack);
      continue;
    }
    const TaskRow& r = l.rows[static_cast<size_t>(row)];
    const Task& t = rowTask(r);
    const TaskRowGeom g = taskRowGeom(r, top);
    const int lh = tt.text->lineHeight;
    chrome::checkBox(s, g.box, t.done);
    if (taskPref(kTasksPrefPriorities) == 0) s.text(*tt.number, tt.priorityX, g.lineTop, kPriorityNames[t.priority - 1], kBlack);
    std::vector<TextLine> lines;
    wrapTaskText(t.description, g.descW, lines);
    const bool editingThis = taskEditing_ && (r.task < 0 || t.id == taskEdit_.id);
    for (size_t i = 0; i < lines.size(); ++i) {
      const int y = g.lineTop + static_cast<int>(i) * tt.linePitch;
      const std::string text =
          t.description.substr(static_cast<size_t>(lines[i].start), static_cast<size_t>(lines[i].end - lines[i].start));
      s.text(*tt.text, g.descX, y, text.c_str(), kBlack);
      // Typed in: a dotted rule under each line, as a memo's lines have.
      if (editingThis) chrome::dottedRule(s, g.descX, y + lh + 1, g.descW);
    }
    if (editingThis) {
      const int line = lineOfOffset(lines, taskCursor_);
      const int x = g.descX + textSpanWidth(*tt.text, t.description, lines[static_cast<size_t>(line)].start, taskCursor_);
      s.fill({x, g.lineTop + line * tt.linePitch + 2, 2, lh - 4}, kBlack);
    }
    if (g.hasNote) {
      const Rect& n = g.note;
      s.strokeRoundRect(n.x, n.y, n.w, n.h, Corners::all(2), 2, kBlack);
      s.fill({n.x + 4, n.y + 6, 10, 2}, kBlack);
      s.fill({n.x + 4, n.y + 11, 10, 2}, kBlack);
      s.fill({n.x + 4, n.y + 16, 7, 2}, kBlack);
    }
    if (!g.dateText.empty())
      s.textRight(*tt.date, area().w - kListRightInset, g.lineTop + (lh - tt.date->lineHeight) / 2, g.dateText.c_str(),
                  kBlack);
    if (g.category.w > 0) {
      // The task's category, cut to the column, in gray where there is
      // gray (the design's), black in Mono.
      const std::string name = fitLine(*tt.date, cats_.list(kCatTasks).nameOf(t.category), g.category.w);
      s.text(*tt.date, g.category.x, g.lineTop + (lh - tt.date->lineHeight) / 2, name.c_str(), s.gray() ? kDark : kBlack);
    }
  }
  s.setClip({clip.x + s.shiftX(), clip.y + s.shiftY(), clip.w, clip.h});
  chrome::commandButton(s, newButton(), "New", false, layout());
  // Details… once there is a task to show.
  if (tasks_.count() > 0 || pendingTask()) chrome::commandButton(s, tasksDetailsButton(), "Details…", false, layout());
}

// --- Taps on the list ------------------------------------------------------------

Refresh App::tapTasks(int x, int y) {
  if (newButton().contains(x, y)) return newTask();
  if ((tasks_.count() > 0 || pendingTask()) && tasksDetailsButton().contains(x, y)) {
    if (!commitTaskEdit("details")) return notSaved();
    uint32_t id = taskSel_ && tasks_.indexOf(taskSel_) >= 0 ? taskSel_ : 0;
    if (!id) {
      // None tapped yet: the first task on the page.
      std::vector<std::pair<int, int>> placed;
      placeTaskPage(tasksPage_, placed);
      const TaskLayout& l = taskLayout();
      for (const auto& p : placed)
        if (p.first >= 0 && !l.rows[static_cast<size_t>(p.first)].heading && l.rows[static_cast<size_t>(p.first)].task >= 0) {
          id = tasks_.all()[static_cast<size_t>(l.rows[static_cast<size_t>(p.first)].task)].id;
          break;
        }
    }
    return id ? openTaskDetails(id) : Refresh::Fast;
  }
  if (x >= area().w - 28 || y < taskType().listTop || y >= taskListBottom()) return Refresh::None;
  std::vector<std::pair<int, int>> placed;
  placeTaskPage(tasksPage_, placed);
  const TaskLayout& l = taskLayout();
  for (const auto& [row, top] : placed) {
    if (row < 0) continue;
    const TaskRow& r = l.rows[static_cast<size_t>(row)];
    if (r.heading) continue;
    const TaskRowGeom g = taskRowGeom(r, top);
    if (y < top || y >= top + g.h) continue;
    const Task& t = rowTask(r);
    const bool editedRow = taskEditing_ && (r.task < 0 || t.id == taskEdit_.id);
    const bool onText = x >= g.descX - 4 && x < g.descX + g.descW + 6;
    // The text: the cursor where the tap was.
    const auto cursorAt = [&](const std::string& text) {
      std::vector<TextLine> lines;
      wrapTaskText(text, g.descW, lines);
      const int line = std::max(0, std::min(static_cast<int>(lines.size()) - 1, (y - g.lineTop) / taskType().linePitch));
      return offsetAtX(*taskType().text, text, lines[static_cast<size_t>(line)], x - g.descX);
    };
    if (editedRow && onText) {
      taskCursor_ = cursorAt(taskEdit_.description);
      log("ui: task cursor at=%d", taskCursor_);
      return Refresh::Fast;
    }
    // Anything else ends the typing first; the tap then acts on its task
    // as it is stored.
    uint32_t id = t.id;
    const int cursor = onText ? cursorAt(t.description) : 0;
    if (taskEditing_) {
      const bool ok = commitTaskEdit("tap");
      if (editedRow) id = taskEdit_.id;  // a new task once stored, or 0 when thrown away
      if (!ok) return openAlert("Task", "Not saved", "The task store is full or not available.");
    }
    if (!id) return Refresh::Fast;
    Task task;
    if (!tasks_.find(id, task)) return Refresh::Fast;
    taskSel_ = id;
    if (x < g.box.right() + 6) {
      task.done = !task.done;
      task.doneOn = task.done && taskPref(kTasksPrefDateDone) == 1 ? today() : kNoDate;
      log("ui: task tick id=%08lx done=%d", static_cast<unsigned long>(id), task.done ? 1 : 0);
      return saveTask(task, "tick");
    }
    if (g.priority.w > 0 && x < g.descX - 4) {
      taskPopupId_ = id;
      popupInDetails_ = false;
      return openPopup(PopupKind::TaskPriority, 0, {taskType().priorityX, g.lineTop, 0, 0});
    }
    if (g.hasNote && Rect{g.note.x - 8, top, g.note.w + 16, g.h}.contains(x, y)) return openTaskNote(id, false);
    if (g.date.w > 0 && x >= g.date.x) {
      taskPopupId_ = id;
      popupInDetails_ = false;
      // The list opens with the task's choice over its date, or over the
      // column's right edge where it shows none.
      const char* shown = g.dateText.empty() ? "30 Nov" : g.dateText.c_str();
      const int textX = area().w - kListRightInset - Surface::textWidth(*taskType().date, shown);
      return openPopup(PopupKind::TaskDue, 0, {textX, g.lineTop, 0, 0});
    }
    if (onText) return editTask(id, cursor);
    return Refresh::Fast;
  }
  return Refresh::None;
}

// --- Typing in place ---------------------------------------------------------------

Refresh App::newTask() {
  if (taskEditing_ && !commitTaskEdit("new")) return openAlert("Task", "Not saved", "The task store is full or not available.");
  screen_ = Screen::Tasks;
  overlay_ = Overlay::None;
  taskEdit_ = Task();
  // In the category showing; under All, Unfiled, as on Palm.
  taskEdit_.category = tasksShowing_ == kAllTasks ? store::kUnfiled : tasksShowing_;
  taskEditing_ = true;
  taskEditChanged_ = false;
  taskCursor_ = 0;
  if (!kbOpen_) {
    setKeyboardOpen(true);
    kbLayout_ = lettersLayout();
    kbShift_ = keyboard::Shift::Off;
  }
  const int page = taskPageOf(0);
  if (page >= 0) tasksPage_ = page;
  log("ui: task new page=%d/%d", tasksPage_ + 1, taskPages());
  return Refresh::Fast;
}

Refresh App::editTask(uint32_t id, int cursor) {
  Task t;
  if (!tasks_.find(id, t)) return Refresh::None;
  taskEdit_ = t;
  taskEditing_ = true;
  taskEditChanged_ = false;
  taskCursor_ = std::max(0, std::min(cursor, static_cast<int>(t.description.size())));
  taskSel_ = id;
  if (!kbOpen_) {
    setKeyboardOpen(true);
    kbLayout_ = lettersLayout();
    kbShift_ = keyboard::Shift::Off;
  }
  const int page = taskPageOf(id);
  if (page >= 0) tasksPage_ = page;
  log("ui: task edit id=%08lx cursor=%d", static_cast<unsigned long>(id), taskCursor_);
  return Refresh::Fast;
}

bool App::commitTaskEdit(const char* why) {
  taskResume_.valid = false;
  if (!taskEditing_) return true;
  taskEditing_ = false;
  // Where it was, for Tasks' state when the list is left now.
  const bool leaving = std::strcmp(why, "leave") == 0 || std::strcmp(why, "sleep") == 0;
  Task t = taskEdit_;
  if (t.description.empty() && t.note.empty()) {
    // An empty task is thrown away, new or emptied, as an empty memo is.
    bool ok = true;
    if (t.id) {
      ok = tasks_.remove(t.id);
      log("ui: task discarded id=%08lx reason=empty stored=%d why=%s", static_cast<unsigned long>(t.id), ok ? 1 : 0, why);
    } else {
      log("ui: task discarded id=new reason=empty why=%s", why);
    }
    if (taskSel_ == t.id) taskSel_ = 0;
    taskEdit_.id = 0;
    if (leaving) setAppStateTasks(0, 0, false);
    return ok || !tasksStoreOk_;
  }
  bool stored = true;
  if (!t.id || taskEditChanged_) {
    const uint32_t id = tasks_.save(t, stored);
    taskEdit_.id = id;
    log("ui: task saved id=%08lx bytes=%u ok=%d why=%s", static_cast<unsigned long>(id),
        static_cast<unsigned>(taskBody(t).size()), stored ? 1 : 0, why);
  }
  taskSel_ = taskEdit_.id;
  taskEditChanged_ = false;
  if (leaving) setAppStateTasks(taskEdit_.id, static_cast<uint32_t>(taskCursor_), true);
  return stored || !tasksStoreOk_;
}

Refresh App::saveTask(const Task& t, const char* what) {
  bool stored = true;
  const uint32_t id = tasks_.save(t, stored);
  log("ui: task saved id=%08lx bytes=%u ok=%d why=%s", static_cast<unsigned long>(id),
      static_cast<unsigned>(taskBody(t).size()), stored ? 1 : 0, what);
  if (!stored && tasksStoreOk_) return openAlert("Task", "Not saved", "The task store is full or not available.");
  return Refresh::Fast;
}

Refresh App::taskKey(const keyboard::Key& k) {
  using keyboard::KeyKind;
  using keyboard::Shift;
  const bool types = k.kind == KeyKind::Char || k.kind == KeyKind::Space || k.kind == KeyKind::Tab;
  if (!taskEditing_) {
    if (modeKey(k) != Refresh::None) return Refresh::Fast;
    if (!types) return Refresh::None;
    // A letter on the list starts a new task with it, as Palm's did.
    const keyboard::Layout layout = kbLayout_;
    const Shift shift = kbShift_;
    log("ui: tasks typed new task");
    newTask();
    kbLayout_ = layout;
    kbShift_ = shift;
  }
  std::string& d = taskEdit_.description;
  const size_t noteBytes = taskEdit_.note.empty() ? 0 : taskEdit_.note.size() + 2;
  switch (k.kind) {
    case KeyKind::Shift:
    case KeyKind::ToLetters:
    case KeyKind::ToNumbers:
    case KeyKind::ToSymbols:
    case KeyKind::Hide:  // WxOS's keyboard alone has it: modeKey() does nothing
      return modeKey(k);
    case KeyKind::Return: {
      // Ends the task, and starts the next one under it; an empty one ends
      // there.
      log("ui: kb key=return");
      const bool empty = d.empty();
      if (!commitTaskEdit("return")) return openAlert("Task", "Not saved", "The task store is full or not available.");
      if (empty) return Refresh::Fast;
      return newTask();
    }
    case KeyKind::Delete:
      log("ui: kb key=del");
      if (taskCursor_ == 0) return Refresh::None;
      {
        const int start = charStartBefore(d, taskCursor_);  // a whole UTF-8 character
        d.erase(static_cast<size_t>(start), static_cast<size_t>(taskCursor_ - start));
        taskCursor_ = start;
      }
      break;
    case KeyKind::Tab:
      log("ui: kb key=tab");
      if (d.size() + noteBytes + 4 > kTaskMaxBytes) return Refresh::None;
      d.insert(static_cast<size_t>(taskCursor_), keyboard::kTabSpaces);
      taskCursor_ += 4;
      break;
    case KeyKind::Char:
    case KeyKind::Space: {
      const char c = keyboard::keyChar(k, kbShift_);
      if (c == ' ') {
        log("ui: kb key=space");
      } else {
        log("ui: kb key=*");
      }
      if (d.size() + noteBytes >= kTaskMaxBytes) {
        log("ui: kb full bytes=%u", static_cast<unsigned>(d.size() + noteBytes));
        return Refresh::None;
      }
      d.insert(static_cast<size_t>(taskCursor_), 1, c);
      ++taskCursor_;
      if (kbShift_ == Shift::Once && k.kind == KeyKind::Char && c >= 'A' && c <= 'Z') kbShift_ = Shift::Off;
      break;
    }
  }
  taskEditChanged_ = true;
  const int page = taskPageOf(taskEdit_.id);
  if (page >= 0) tasksPage_ = page;
  return Refresh::Fast;
}

// --- Pick lists ----------------------------------------------------------------------

Refresh App::chooseDue(int choice) {
  const int32_t d = today();
  int32_t day = kNoDate;
  switch (choice) {
    case 0:
      day = d;
      break;
    case 1:
      day = d + 1;
      break;
    case 2:
      day = d + 7;
      break;
    case 3:
      day = kNoDate;
      break;
    default: {
      Task t;
      const int32_t now = popupInDetails_ ? detailsDraft_.due : tasks_.find(taskPopupId_, t) ? t.due : kNoDate;
      return openDueDate(now == kNoDate ? d : now);
    }
  }
  if (popupInDetails_) {
    detailsDraft_.due = day;
    overlay_ = Overlay::TaskDetails;
    return Refresh::Fast;
  }
  Task t;
  if (tasks_.find(taskPopupId_, t)) {
    t.due = day;
    log("ui: task due id=%08lx due=%s", static_cast<unsigned long>(t.id), day == kNoDate ? "none" : isoDay(day).c_str());
    const Refresh r = saveTask(t, "due");
    if (overlay_ == Overlay::Alert) return r;
  }
  return closeOverlay("chosen");
}

Refresh App::openDueDate(int32_t day) {
  const DateTime t = fromSeconds(static_cast<int64_t>(day) * 86400);
  editDay_ = t.day;
  editMonth_ = t.month;
  editYear_ = t.year;
  editField_ = 0;
  dueFor_ = popupInDetails_ ? DueFor::Details : DueFor::List;
  overlay_ = Overlay::SetDate;
  log("ui: dialog open name=due_date");
  return Refresh::Fast;
}

void App::setDueDate(int32_t day) {
  if (dueFor_ == DueFor::Details) {
    detailsDraft_.due = day;
    return;
  }
  Task t;
  if (!tasks_.find(taskPopupId_, t)) return;
  t.due = day;
  log("ui: task due id=%08lx due=%s", static_cast<unsigned long>(t.id), isoDay(day).c_str());
  saveTask(t, "due");
}

// --- Details ----------------------------------------------------------------------------

Refresh App::openTaskDetails(uint32_t id) {
  Task t;
  if (!tasks_.find(id, t)) return Refresh::None;
  detailsDraft_ = t;
  taskSel_ = id;
  overlay_ = Overlay::TaskDetails;
  log("ui: dialog open name=task_details id=%08lx", static_cast<unsigned long>(id));
  return Refresh::Fast;
}

// Laid out for Tasks' line (chrome::DialogBox): Classic's places scaled.
Rect App::taskDetailsRect() const {
  const LineLayout l = layout();
  const int w = l.px(kDetailsW), h = l.dialogH(kDetailsH);
  const int x = (area().w - w) / 2;
  if (turned(orientation())) return {x, std::max(4, (area().h - h) / 2), w, h};
  const int bottom = kbBelow() ? kbRuleY() - 8 : dialogFoot();
  return {x, std::max(4, bottom - h), w, h};
}

// Each priority's box: 52 px square at Classic's line, at least as tall as
// the touch floor, its middle where Classic's is.
Rect App::taskDetailsPriority(int p) const {
  const chrome::DialogBox d = {taskDetailsRect(), layout()};
  const LineLayout& l = d.type;
  return {d.x(kDetailsLabelRight + 16) + p * l.px(kDetailsBoxW), d.y(kDetailsPriorityTop - 12) - l.tapPad(52),
          l.px(kDetailsBoxW), l.tapH(52)};
}

Rect App::taskDetailsDue() const {
  const chrome::DialogBox d = {taskDetailsRect(), layout()};
  const char* value = detailsDraft_.due == kNoDate ? "No date" : "00 Mmm 00";
  return chrome::pickerRowRect(d.x(kDetailsLabelRight), d.y(kDetailsDueTop), value, d.type);
}

Rect App::taskDetailsCategory() const {
  const chrome::DialogBox d = {taskDetailsRect(), layout()};
  const std::string value = cats_.list(kCatTasks).nameOf(detailsDraft_.category);
  return chrome::pickerRowRect(d.x(kDetailsLabelRight), d.y(kDetailsCategoryTop), value.c_str(), d.type);
}

Rect App::taskDetailsNote() const {
  const chrome::DialogBox d = {taskDetailsRect(), layout()};
  const int x = d.x(kDetailsLabelRight + 12);
  return chrome::fieldRect(x, d.y(kDetailsNoteTop), d.r.right() - d.type.px(16) - x, d.type);
}

Rect App::taskDetailsButton(int i) const {
  static constexpr int kW[3] = {124, 140, 136};
  static constexpr const char* kLabels[3] = {"OK", "Cancel", "Delete…"};
  return chrome::DialogBox{taskDetailsRect(), layout()}.button(kW, kLabels, i);
}

Refresh App::tapTaskDetails(int x, int y) {
  for (int p = 0; p < kTaskPriorities; ++p)
    if (taskDetailsPriority(p).contains(x, y)) {
      if (detailsDraft_.priority == p + 1) return Refresh::None;
      detailsDraft_.priority = static_cast<uint8_t>(p + 1);
      return Refresh::Fast;
    }
  if (taskDetailsDue().contains(x, y)) {
    taskPopupId_ = detailsDraft_.id;
    popupInDetails_ = true;
    const chrome::DialogBox d = {taskDetailsRect(), layout()};
    return openPopup(PopupKind::TaskDue, 0, {d.x(kDetailsLabelRight) + 48, d.y(kDetailsDueTop), 0, 0});
  }
  if (taskDetailsCategory().contains(x, y)) {
    // The task's own choices: the categories, Unfiled, Edit Categories….
    popupInDetails_ = false;
    const chrome::DialogBox d = {taskDetailsRect(), layout()};
    return openPopup(PopupKind::DetailsCategory, 0, {d.x(kDetailsLabelRight) + 48, d.y(kDetailsCategoryTop), 0, 0});
  }
  Task stored;
  const bool exists = tasks_.find(detailsDraft_.id, stored);
  if (taskDetailsNote().contains(x, y)) {
    // The note: what the dialog changed is kept, as OK keeps it.
    if (!exists) return closeOverlay("gone");
    if (!(detailsDraft_ == stored)) saveTask(detailsDraft_, "details");
    overlay_ = Overlay::None;
    log("ui: close overlay=task_details why=note");
    return openTaskNote(detailsDraft_.id, true);
  }
  if (taskDetailsButton(0).contains(x, y)) {
    const bool changed = exists && !(detailsDraft_ == stored);
    log("ui: dialog ok name=task_details id=%08lx changed=%d", static_cast<unsigned long>(detailsDraft_.id),
        changed ? 1 : 0);
    if (changed) {
      const Refresh r = saveTask(detailsDraft_, "details");
      if (overlay_ == Overlay::Alert) return moreRefresh(r, closeRefresh());
    }
    return closeOverlay("ok");
  }
  if (taskDetailsButton(1).contains(x, y)) {
    log("ui: dialog cancel name=task_details");
    return closeOverlay("cancel");
  }
  if (taskDetailsButton(2).contains(x, y)) {
    deleting_ = Deleting::Task;
    deleteId_ = detailsDraft_.id;
    deleteReturn_ = Overlay::TaskDetails;
    overlay_ = Overlay::ConfirmDelete;
    log("ui: alert open title=\"Delete Task\"");
    return Refresh::Fast;
  }
  return Refresh::None;  // modal
}

void App::drawTaskDetails(Surface& s) const {
  const chrome::DialogBox d = {taskDetailsRect(), layout()};
  const LineLayout& l = d.type;
  chrome::dialogFrame(s, d.r, "Task Details", l);
  const int labelRight = d.x(kDetailsLabelRight);
  s.textRight(fonts::kBold, labelRight, d.y(kDetailsPriorityTop), "Priority:", kBlack);
  for (int p = 0; p < kTaskPriorities; ++p) {
    const Rect b = taskDetailsPriority(p);
    const bool sel = detailsDraft_.priority == p + 1;
    if (sel) {
      s.fill(b, kBlack);
    } else {
      s.strokeRoundRect(b.x, b.y, b.w + (p < kTaskPriorities - 1 ? 2 : 0), b.h, Corners::all(0), 2, kBlack);
    }
    s.textCentered(fonts::kStandard, b.x, b.w, b.y + (b.h - fonts::kStandard.lineHeight) / 2, kPriorityNames[p],
                   sel ? kWhite : kBlack);
  }
  char due[24] = "No date";
  if (detailsDraft_.due != kNoDate) formatDate(fromSeconds(static_cast<int64_t>(detailsDraft_.due) * 86400), due, sizeof(due));
  chrome::pickerRow(s, labelRight, d.y(kDetailsDueTop), "Due date:", due, l);
  chrome::pickerRow(s, labelRight, d.y(kDetailsCategoryTop), "Category:",
                    cats_.list(kCatTasks).nameOf(detailsDraft_.category).c_str(), l);
  const Rect note = taskDetailsNote();
  const std::string first = detailsDraft_.note.substr(0, detailsDraft_.note.find('\n'));
  chrome::fieldRow(s, labelRight, d.y(kDetailsNoteTop), "Note:", note,
                   fitLine(fonts::kStandard, first, note.w - 28).c_str());
  chrome::commandButton(s, taskDetailsButton(0), "OK", true, l);
  chrome::commandButton(s, taskDetailsButton(1), "Cancel", false, l);
  chrome::commandButton(s, taskDetailsButton(2), "Delete…", false, l);
}

// --- The note -------------------------------------------------------------------------

Refresh App::openTaskNote(uint32_t id, bool fromDetails) {
  Task t;
  if (!tasks_.find(id, t)) return Refresh::None;
  screen_ = Screen::TaskNote;
  overlay_ = Overlay::None;
  noteTask_ = id;
  noteFromDetails_ = fromDetails;
  taskSel_ = id;
  draft_ = t.note;
  draftId_ = id;
  draftChanged_ = false;
  cursor_ = static_cast<int>(draft_.size());
  viewPage_ = 0;
  editTop_ = 0;
  wrapValid_ = false;
  log("ui: note open id=%08lx bytes=%u from=%s", static_cast<unsigned long>(id), static_cast<unsigned>(draft_.size()),
      fromDetails ? "details" : "list");
  // An empty note opens to be typed in, as a new memo does.
  if (kbOpen_) {
    startEditing(cursor_);
  } else if (draft_.empty()) {
    return openKeyboard(0);
  }
  return Refresh::Fast;
}

Refresh App::closeTaskNote() {
  if (kbOpen_) log("ui: keyboard close why=done");
  setKeyboardOpen(false);
  const Commit c = commitDraft();
  screen_ = Screen::Tasks;
  const int page = taskPageOf(noteTask_);
  if (page >= 0) tasksPage_ = page;
  tasksPage_ = std::min(tasksPage_, taskPages() - 1);
  log("ui: note close");
  if (c == Commit::NotSaved) return openAlert("Note", "Not saved", "The task store is full or not available.");
  if (noteFromDetails_ && tasks_.indexOf(noteTask_) >= 0) return openTaskDetails(noteTask_);
  return Refresh::Fast;
}

// --- Purge ------------------------------------------------------------------------------

Refresh App::askPurge() {
  if (!commitTaskEdit("purge")) return notSaved();
  purgeCount_ = tasks_.doneCount();
  if (purgeCount_ == 0) return openAlert("Purge", "Nothing to purge", "No task is done.");
  overlay_ = Overlay::ConfirmPurge;
  log("ui: alert open title=\"Purge\" done=%d", purgeCount_);
  return Refresh::Fast;
}

Refresh App::purgeDone() {
  bool stored = true;
  const int n = tasks_.purgeDone(stored);
  if (taskSel_ && tasks_.indexOf(taskSel_) < 0) taskSel_ = 0;
  tasksPage_ = std::min(tasksPage_, taskPages() - 1);
  log("ui: tasks purged count=%d stored=%d", n, stored ? 1 : 0);
  return Refresh::Fast;
}

// --- Where Tasks was left -------------------------------------------------------------

void App::setAppStateTasks(uint32_t task, uint32_t offset, bool typing) {
  taskResume_ = {task, offset, typing, true};
}

Refresh App::openTasksWhereLeft() {
  screen_ = Screen::Tasks;
  // The category the list showed; one deleted since shows All.
  const uint32_t cat = appPrefs_.get(tasksState_, kTasksStateCategory);
  setShowing(kCatTasks, cat == 0 ? kAllCategories : cat - 1);
  const uint32_t id = appPrefs_.get(tasksState_, kTasksStateTask);
  const uint32_t offset = appPrefs_.get(tasksState_, kTasksStateOffset);
  const bool typing = appPrefs_.get(tasksState_, kTasksStateTyping) != 0;
  const bool note = appPrefs_.get(tasksState_, kTasksStateNote) != 0;
  tasksPage_ = static_cast<int>(
      std::min<uint32_t>(appPrefs_.get(tasksState_, kTasksStateListPage), static_cast<uint32_t>(taskPages() - 1)));
  Task t;
  const bool found = id && tasks_.find(id, t);
  const char* result = !id ? "list" : !found ? "missing" : note ? "note" : "task";
  log("ui: app state load app=tasks task=%08lx offset=%lu typing=%d note=%d list_page=%d result=%s",
      static_cast<unsigned long>(id), static_cast<unsigned long>(offset), typing ? 1 : 0, note ? 1 : 0,
      tasksPage_ + 1, result);
  if (!found) return Refresh::Fast;
  if (note) {
    openTaskNote(id, false);
    const int at = static_cast<int>(std::min<uint32_t>(offset, static_cast<uint32_t>(draft_.size())));
    if (kbOpen_) {
      startEditing(typing ? at : static_cast<int>(draft_.size()));
    } else if (typing) {
      wrapDraft();
      const int line = lineOfOffset(lines_, at);
      viewPage_ = line < readRows() ? 0 : (line - readRows() + readStep()) / readStep();
      viewPage_ = std::min(viewPage_, memoPages() - 1);
    } else {
      showFromOffset(at);
    }
    return Refresh::Fast;
  }
  if (typing && kbOpen_) return editTask(id, static_cast<int>(offset));
  const int page = taskPageOf(id);
  if (page >= 0) tasksPage_ = page;
  return Refresh::Fast;
}

}  // namespace ui
