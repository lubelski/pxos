// Tasks: a to-do list in the spirit of Palm OS's To Do List, kept in the
// record store's "tasks" collection (src/store/collection.h). Pure C++:
// what a task is, how it is stored, and the list's order and headings. The
// screens are in app_tasks.cpp. docs/tasks.md says it for people.
//
// A task is one record. Its own fields, after the store's lines, in this
// order:
//   priority: 1 to 5, 1 the most important (as on Palm)
//   due: YYYY-MM-DD, left out when there is no due date
//   done: yes or no
//   done-on: YYYY-MM-DD, the day it was ticked, only when Tasks >
//            Preferences > Date done is Recorded
//   category-number: its category (store/categories.h), left out when it
//            is Unfiled; on the card, "category: <name>"
// Fields this build does not know are kept as they are, after these. The body is the description, one line, then,
// when there is a note, a blank line and the note:
//
//   Write thank-you cards
//
//   Two for the neighbours, one for the school fair helpers.
//
// The record's title is the description. A file read in by Import or
// Restore is put into this form (normaliseTask): a missing or bad priority
// is 1, a bad date is none, a missing done is no; a file with no header at
// all is a description on its first line and a note in the rest.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../store/categories.h"
#include "../store/collection.h"
#include "../store/import.h"
#include "app_prefs.h"

namespace ui {

// A day, as days since 2000-01-01 (clock.h's daysFromCivil); kNoDate for
// none.
constexpr int32_t kNoDate = -1;

struct Task {
  uint32_t id = 0;  // 0: not stored yet
  uint8_t priority = 1;
  int32_t due = kNoDate;
  bool done = false;
  int32_t doneOn = kNoDate;
  uint32_t category = 0;  // store::kUnfiled, or a number in Tasks' categories
  std::string description;
  std::string note;
  // Fields this build does not know, kept in their order.
  std::vector<std::pair<std::string, std::string>> extra;
  bool operator==(const Task& o) const {
    return id == o.id && priority == o.priority && due == o.due && done == o.done && doneOn == o.doneOn &&
           category == o.category && description == o.description && note == o.note && extra == o.extra;
  }
};

// The most bytes a task holds, its description and note together (and the
// blank line between): as a memo.
constexpr size_t kTaskMaxBytes = 4000;
constexpr uint16_t kTaskRecordVersion = 1;
constexpr int kTaskPriorities = 5;

// "2026-12-05", and back. False for anything that is not a real day from
// 2000 to 2099.
std::string isoDay(int32_t day);
bool parseIsoDay(std::string_view s, int32_t& day);
// 0 Sunday to 6 Saturday.
int weekdayOf(int32_t day);

// A task's fields and body as the store keeps them, and back.
store::Fields taskFields(const Task& t);
std::string taskBody(const Task& t);
// The description and note of a body: the first line, then the rest after
// it, less one blank line between.
void parseTaskBody(std::string_view body, Task& t);
// Reads the fields into `t`. Bad values are the defaults (above).
void parseTaskFields(const store::Fields& fields, Task& t);
Task taskFromRecord(const store::Record& r);
// The description: the body's first line.
std::string taskTitle(std::string_view body);
// An Import or a Restore's record in the stored form (above).
void normaliseTask(store::Incoming& in);
// What snapshots, Import and Restore need to know of Tasks.
store::AppRules taskRules();

// Tasks' own preferences (app_prefs.h), Tasks > Options > Preferences…
enum class TaskSort : uint8_t { DueDate, Priority };
enum class TaskCompleted : uint8_t { InPlace, AtBottom, Hidden };
enum class TaskShow : uint8_t { All, DueOnly };
enum TasksPref : int {
  kTasksPrefFont = 0,       // Default or a font of the collection: the list's and the note's text (as Memos')
  kTasksPrefSortBy = 1,     // Due date (headings), Priority (one list)
  kTasksPrefCompleted = 2,  // In place, At the bottom, Hidden
  kTasksPrefShow = 3,       // All tasks, Due only (due today or past due)
  kTasksPrefDueDates = 4,   // Shown, Hidden: the date column
  kTasksPrefPriorities = 5, // Shown, Hidden: the priority column
  kTasksPrefDateDone = 6,   // Not recorded, Recorded: the day a task was ticked
  kTasksPrefCategories = 7, // Hidden, Shown: each task's category, in a column (Palm's Show Categories)
};
constexpr int kTasksPrefCount = 8;
extern const AppPrefsSpec kTasksPrefs;

// --- The list ------------------------------------------------------------

// A heading in the list, in the order they are shown. None: the list
// sorted by priority has no headings but Done.
enum class TaskHeading : uint8_t { PastDue, Today, ThisWeek, Later, NoDate, Done, None };
const char* taskHeadingName(TaskHeading h);  // "Past due", ...

struct TaskListOptions {
  TaskSort sort = TaskSort::DueDate;
  TaskCompleted completed = TaskCompleted::InPlace;
  TaskShow show = TaskShow::All;
  int32_t today = 0;
  // The category the list shows, or 0xFFFFFFFF for All (kAllTasks).
  uint32_t category = 0xFFFFFFFFu;
};
constexpr uint32_t kAllTasks = 0xFFFFFFFFu;

// The heading a task falls under: by its due date against today (Past due,
// Today, This week for the six days after today, Later, No date), or Done
// when ticked and Completed is At the bottom. Sorted by priority, None
// (and Done at the bottom).
TaskHeading taskHeading(const Task& t, const TaskListOptions& o);

// One line of the list: a heading, or a task (its index in `tasks`, or -1
// for the new task not stored yet).
struct TaskRow {
  bool heading = false;
  TaskHeading group = TaskHeading::None;
  int task = 0;
};

// The list: `tasks` in the order they were made, `pending` (or null) a new
// task not stored yet, made after all of them; only those of the category
// showing (the new task always). Headings with no tasks are left out. Within a heading, and in the list sorted by priority: by
// priority, then due date (none last), then the order made.
std::vector<TaskRow> buildTaskList(const std::vector<Task>& tasks, const Task* pending, const TaskListOptions& o);

// What the date column shows for a task, or "" for nothing.
//   Due date order: under Today, nothing; This week, the weekday ("Tue");
//   otherwise the day ("28 Nov", "7 Jan 27" in another year). Priority
//   order: the day, with "!" when past and not done, "–" for none.
//   A done task with a recorded day shows that day instead.
std::string taskDateText(const Task& t, TaskHeading group, const TaskListOptions& o, bool recordDone);

// --- The tasks in the store ----------------------------------------------

class TaskBook {
 public:
  // Without a collection, tasks live in memory only.
  explicit TaskBook(store::Collection* tasks);

  struct LoadReport {
    bool storeOk = false;
    int loaded = 0;
    int damaged = 0;
  };
  LoadReport load();

  int count() const { return tasks_->count(); }
  // The tasks in the order they were made (the collection's), parsed once
  // per change of the collection.
  const std::vector<Task>& all() const;
  int indexOf(uint32_t id) const { return tasks_->indexOf(id); }
  // The task with `id`, or false.
  bool find(uint32_t id, Task& out) const;
  // Stores `t` (a new task when its id is 0) and returns its id, 0 when
  // the store refused its fields. `stored` is false when the write did not
  // reach flash: the task is kept in memory.
  uint32_t save(const Task& t, bool& stored);
  bool remove(uint32_t id);
  // Removes every done task, in one write. Returns how many.
  int purgeDone(bool& stored);
  // Every task in category `from` to `to`, in one write (a category
  // deleted or merged). Returns how many.
  int moveCategory(uint32_t from, uint32_t to, bool& stored);
  int countIn(uint32_t category) const;
  // Category `n` was renamed: its tasks' card files are written again.
  void recopyCategory(uint32_t n);
  int doneCount() const;

  const store::Collection& collection() const { return *tasks_; }

 private:
  store::Collection own_;
  store::Collection* tasks_;
  mutable std::vector<Task> all_;
  mutable bool allValid_ = false;
  mutable uint32_t allChanges_ = 0;
  mutable int allCount_ = -1;
};

}  // namespace ui
