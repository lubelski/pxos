#include "tasks.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "clock.h"
#include "fonts.h"
#include "memos.h"

namespace ui {

namespace {

constexpr const char* kSortNames[2] = {"Due date", "Priority"};
constexpr const char* kCompletedNames[3] = {"In place", "At the bottom", "Hidden"};
constexpr const char* kShowNames[2] = {"All tasks", "Due only"};
constexpr const char* kShownHidden[2] = {"Shown", "Hidden"};
constexpr const char* kDateDoneNames[2] = {"Not recorded", "Recorded"};
constexpr const char* kHiddenShown[2] = {"Hidden", "Shown"};
constexpr AppPref kTasksPrefList[kTasksPrefCount] = {
    {"font", "Font:", fonts::kAppFontChoices, fonts::kAppFontChoiceCount, fonts::kAppFontDefault, kOldFontWords,
     kOldFontWordCount},
    {"sort-by", "Sort by:", kSortNames, 2, 0},
    {"completed", "Completed:", kCompletedNames, 3, 0},
    {"show", "Show:", kShowNames, 2, 0},
    {"due-dates", "Due dates:", kShownHidden, 2, 0},
    {"priorities", "Priorities:", kShownHidden, 2, 0},
    {"date-done", "Date done:", kDateDoneNames, 2, 0},
    {"categories", "Categories:", kHiddenShown, 2, 0},
};

constexpr const char* kPriorityKey = "priority";
constexpr const char* kDueKey = "due";
constexpr const char* kDoneKey = "done";
constexpr const char* kDoneOnKey = "done-on";

store::Field field(const char* key, const std::string& value) {
  store::Field f;
  f.key = store::Text(key);
  f.value = store::Text(value);
  return f;
}

// Due dates, none last.
bool dueBefore(int32_t a, int32_t b) {
  if (a == kNoDate) return false;
  if (b == kNoDate) return true;
  return a < b;
}

}  // namespace

// Version 3: Font is a font of the collection or Default, as Memos'
// (memos.h); version 2's styles and version 1's sizes load as Default.
const AppPrefsSpec kTasksPrefs = {"tasks", "Tasks Preferences", 3, kTasksPrefList, kTasksPrefCount,
                                  AppPrefsKind::Saved, upgradeFontPref};

std::string isoDay(int32_t day) {
  const DateTime t = fromSeconds(static_cast<int64_t>(day) * 86400);
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t.year, t.month, t.day);
  return buf;
}

bool parseIsoDay(std::string_view s, int32_t& day) {
  if (s.size() != 10 || s[4] != '-' || s[7] != '-') return false;
  int v[3] = {0, 0, 0};
  const size_t start[3] = {0, 5, 8}, len[3] = {4, 2, 2};
  for (int k = 0; k < 3; ++k)
    for (size_t i = 0; i < len[k]; ++i) {
      const char c = s[start[k] + i];
      if (c < '0' || c > '9') return false;
      v[k] = v[k] * 10 + (c - '0');
    }
  if (v[0] < kMinYear || v[0] > kMaxYear || v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > daysInMonth(v[0], v[1]))
    return false;
  day = static_cast<int32_t>(daysFromCivil(v[0], v[1], v[2]));
  return true;
}

// 2000-01-01 was a Saturday.
int weekdayOf(int32_t day) { return static_cast<int>(((day % 7) + 13) % 7); }

store::Fields taskFields(const Task& t) {
  store::Fields f;
  f.push_back(field(kPriorityKey, std::to_string(std::max(1, std::min<int>(kTaskPriorities, t.priority)))));
  if (t.due != kNoDate) f.push_back(field(kDueKey, isoDay(t.due)));
  f.push_back(field(kDoneKey, t.done ? "yes" : "no"));
  if (t.done && t.doneOn != kNoDate) f.push_back(field(kDoneOnKey, isoDay(t.doneOn)));
  if (t.category != store::kUnfiled) f.push_back(field(store::kCategoryNumberKey, std::to_string(t.category)));
  for (const auto& e : t.extra) {
    store::Field x;
    x.key = store::Text(e.first);
    x.value = store::Text(e.second);
    f.push_back(x);
  }
  return f;
}

std::string taskBody(const Task& t) { return t.note.empty() ? t.description : t.description + "\n\n" + t.note; }

void parseTaskBody(std::string_view body, Task& t) {
  const size_t nl = body.find('\n');
  if (nl == std::string_view::npos) {
    t.description = std::string(body);
    t.note.clear();
    return;
  }
  t.description = std::string(body.substr(0, nl));
  std::string_view rest = body.substr(nl + 1);
  if (!rest.empty() && rest[0] == '\n') rest.remove_prefix(1);
  t.note = std::string(rest);
}

void parseTaskFields(const store::Fields& fields, Task& t) {
  t.priority = 1;
  t.due = kNoDate;
  t.done = false;
  t.doneOn = kNoDate;
  t.category = store::categoryOf(fields);
  t.extra.clear();
  for (const store::Field& f : fields) {
    const std::string_view k(f.key), v(f.value);
    if (k == kPriorityKey) {
      if (v.size() == 1 && v[0] >= '1' && v[0] <= '0' + kTaskPriorities) t.priority = static_cast<uint8_t>(v[0] - '0');
    } else if (k == kDueKey) {
      int32_t d;
      if (parseIsoDay(v, d)) t.due = d;
    } else if (k == kDoneKey) {
      t.done = v == "yes";
    } else if (k == kDoneOnKey) {
      int32_t d;
      if (parseIsoDay(v, d)) t.doneOn = d;
    } else if (k == store::kCategoryNumberKey) {
      // Read above.
    } else {
      t.extra.push_back({std::string(k), std::string(v)});
    }
  }
  if (!t.done) t.doneOn = kNoDate;
}

Task taskFromRecord(const store::Record& r) {
  Task t;
  t.id = r.id;
  parseTaskFields(r.fields, t);
  parseTaskBody(std::string_view(r.body), t);
  return t;
}

std::string taskTitle(std::string_view body) { return std::string(body.substr(0, body.find('\n'))); }

void normaliseTask(store::Incoming& in) {
  Task t;
  parseTaskFields(in.fields, t);
  parseTaskBody(std::string_view(in.body), t);
  in.fields = taskFields(t);
  in.body = store::Text(taskBody(t));
  in.title = store::Text(t.description);
}

store::AppRules taskRules() {
  store::AppRules r;
  r.label = "Tasks";
  r.one = "task";
  r.many = "tasks";
  r.v = kTaskRecordVersion;
  r.maxBody = kTaskMaxBytes;
  r.title = taskTitle;
  r.normalise = normaliseTask;
  return r;
}

const char* taskHeadingName(TaskHeading h) {
  switch (h) {
    case TaskHeading::PastDue:
      return "Past due";
    case TaskHeading::Today:
      return "Today";
    case TaskHeading::ThisWeek:
      return "This week";
    case TaskHeading::Later:
      return "Later";
    case TaskHeading::NoDate:
      return "No date";
    case TaskHeading::Done:
      return "Done";
    case TaskHeading::None:
      return "";
  }
  return "";
}

TaskHeading taskHeading(const Task& t, const TaskListOptions& o) {
  if (t.done && o.completed == TaskCompleted::AtBottom) return TaskHeading::Done;
  if (o.sort == TaskSort::Priority) return TaskHeading::None;
  if (t.due == kNoDate) return TaskHeading::NoDate;
  if (t.due < o.today) return TaskHeading::PastDue;
  if (t.due == o.today) return TaskHeading::Today;
  if (t.due <= o.today + 6) return TaskHeading::ThisWeek;
  return TaskHeading::Later;
}

std::vector<TaskRow> buildTaskList(const std::vector<Task>& tasks, const Task* pending, const TaskListOptions& o) {
  struct Item {
    const Task* t;
    int index;  // in `tasks`, or -1
    int made;   // the order made
    TaskHeading group;
  };
  std::vector<Item> items;
  const auto consider = [&](const Task& t, int index, int made) {
    if (index >= 0 && o.category != kAllTasks && t.category != o.category) return;
    if (t.done && o.completed == TaskCompleted::Hidden) return;
    // Due only: due today or before. A new task being typed stays shown.
    if (index >= 0 && o.show == TaskShow::DueOnly && (t.due == kNoDate || t.due > o.today)) return;
    items.push_back({&t, index, made, taskHeading(t, o)});
  };
  for (size_t i = 0; i < tasks.size(); ++i) consider(tasks[i], static_cast<int>(i), static_cast<int>(i));
  if (pending) consider(*pending, -1, static_cast<int>(tasks.size()));
  // The list with no headings (by priority) comes before Done.
  const auto rank = [](TaskHeading g) { return g == TaskHeading::None ? -1 : static_cast<int>(g); };
  std::stable_sort(items.begin(), items.end(), [&rank](const Item& a, const Item& b) {
    if (a.group != b.group) return rank(a.group) < rank(b.group);
    if (a.t->priority != b.t->priority) return a.t->priority < b.t->priority;
    if (a.t->due != b.t->due) return dueBefore(a.t->due, b.t->due);
    return a.made < b.made;
  });
  std::vector<TaskRow> rows;
  bool first = true;
  TaskHeading last = TaskHeading::None;
  for (const Item& it : items) {
    if (it.group != TaskHeading::None && (first || it.group != last)) rows.push_back({true, it.group, 0});
    first = false;
    last = it.group;
    rows.push_back({false, it.group, it.index});
  }
  return rows;
}

std::string taskDateText(const Task& t, TaskHeading group, const TaskListOptions& o, bool recordDone) {
  const auto dayText = [&o](int32_t day) {
    const DateTime d = fromSeconds(static_cast<int64_t>(day) * 86400);
    const DateTime now = fromSeconds(static_cast<int64_t>(o.today) * 86400);
    char buf[16];
    if (d.year == now.year) {
      std::snprintf(buf, sizeof(buf), "%d %s", d.day, monthAbbrev(d.month));
    } else {
      std::snprintf(buf, sizeof(buf), "%d %s %02d", d.day, monthAbbrev(d.month), d.year % 100);
    }
    return std::string(buf);
  };
  if (t.done && recordDone && t.doneOn != kNoDate) return dayText(t.doneOn);
  if (o.sort == TaskSort::Priority) {
    if (t.due == kNoDate) return "\xE2\x80\x93";  // an en dash, as Palm drew it
    return dayText(t.due) + (!t.done && t.due < o.today ? "!" : "");
  }
  if (t.due == kNoDate) return "";
  if (group == TaskHeading::Today) return "";
  if (group == TaskHeading::ThisWeek) {
    static const char* const kShort[7] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    return kShort[weekdayOf(t.due)];
  }
  return dayText(t.due);
}

// --- TaskBook ------------------------------------------------------------------

TaskBook::TaskBook(store::Collection* tasks) : own_("tasks", nullptr), tasks_(tasks ? tasks : &own_) {}

TaskBook::LoadReport TaskBook::load() {
  LoadReport r;
  const store::LoadReport lr = tasks_->load();
  r.storeOk = lr.usable;
  r.damaged = lr.damaged;
  r.loaded = tasks_->count();
  allValid_ = false;
  return r;
}

const std::vector<Task>& TaskBook::all() const {
  if (allValid_ && allChanges_ == tasks_->changes() && allCount_ == tasks_->count()) return all_;
  all_.clear();
  for (int i = 0; i < tasks_->count(); ++i) all_.push_back(taskFromRecord(tasks_->at(i)));
  allValid_ = true;
  allChanges_ = tasks_->changes();
  allCount_ = tasks_->count();
  return all_;
}

bool TaskBook::find(uint32_t id, Task& out) const {
  const int i = id ? tasks_->indexOf(id) : -1;
  if (i < 0) return false;
  out = all()[static_cast<size_t>(i)];
  return true;
}

uint32_t TaskBook::save(const Task& t, bool& stored) {
  const std::string body = taskBody(t);
  const int ci = tasks_->put(t.id, kTaskRecordVersion, t.description, taskFields(t), body, stored);
  return ci < 0 ? 0 : tasks_->at(ci).id;
}

bool TaskBook::remove(uint32_t id) { return tasks_->remove(id); }

int TaskBook::doneCount() const {
  int n = 0;
  for (const Task& t : all()) n += t.done ? 1 : 0;
  return n;
}

int TaskBook::purgeDone(bool& stored) {
  std::vector<uint32_t> drop;
  for (const Task& t : all())
    if (t.done) drop.push_back(t.id);
  stored = true;
  if (drop.empty()) return 0;
  const store::Collection::PutBack r = tasks_->putBack({}, drop);
  stored = r.stored;
  return r.removed;
}

void TaskBook::recopyCategory(uint32_t n) {
  std::vector<uint32_t> ids;
  for (const Task& t : all())
    if (t.category == n) ids.push_back(t.id);
  tasks_->recopy(ids);
}

int TaskBook::countIn(uint32_t category) const {
  int n = 0;
  for (const Task& t : all()) n += t.category == category ? 1 : 0;
  return n;
}

int TaskBook::moveCategory(uint32_t from, uint32_t to, bool& stored) {
  std::vector<store::Incoming> in;
  for (const Task& t : all()) {
    if (t.category != from) continue;
    Task moved = t;
    moved.category = to;
    store::Incoming x;
    x.id = t.id;
    x.v = kTaskRecordVersion;
    x.title = store::Text(t.description);
    x.fields = taskFields(moved);
    x.body = store::Text(taskBody(moved));
    in.push_back(std::move(x));
  }
  stored = true;
  if (in.empty()) return 0;
  const store::Collection::PutBack r = tasks_->putBack(in, {});
  stored = r.stored;
  return r.changed;
}

}  // namespace ui
