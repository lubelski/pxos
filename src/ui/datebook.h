// Datebook's events, kept in the record store's "events" collection
// (src/store/collection.h), as memos and tasks are. Pure C++: what an event
// is, how it is stored and read back, and which events touch a day. There
// are no screens yet. docs/datebook.md says it for people.
//
// An event is one record. Its own fields, after the store's lines:
//   start: 2026-12-08 09:30   the first day, and the time it starts; an
//                             all-day event is the day alone
//                             ("start: 2026-12-08")
//   end:   2026-12-08 10:15   when it ends (may be a later day); for an
//                             all-day event, its last day ("end:
//                             2026-12-10" for three days), the day itself
//                             for one
// Fields this build does not know are kept as they are, after these: v2's
// repeat rule and alarm will be new keys ("repeat:", "alarm:"), which this
// build keeps untouched through its own saves. The body is the title, one
// line, then, when there is a note, a blank line and the note:
//
//   Dentist
//
//   Bring the insurance card.
//
// Times are the organizer's local wall clock, with no time zone: what the
// clock chip says, as the store's created and modified lines are. 09:30 is
// 09:30 wherever the device is.
//
// A file read in by Import or Restore is put into this form
// (normaliseEvent). A start that does not read leaves the event undated:
// it is kept, with its start and end lines as they were, and touches no
// day, so a person can fix the file and Import it again. An end that does
// not read, or comes before the start, is the start's: the same day for an
// all-day event, no length for a timed one. An end of a time alone is on
// the start's day, or the next day when it is at or before the start. A
// file with no header whose
// first lines are fields with a start, then a blank line, takes those
// lines as its fields (an event typed on a computer); any other file with
// no header is an undated event, its first line the title and the rest
// the note.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../store/collection.h"
#include "../store/import.h"
#include "../store/outside.h"

namespace ui {

// A day is days since 2000-01-01 (clock.h's daysFromCivil), as Tasks'
// due dates are. kUndated: none.
constexpr int32_t kUndated = -1;
// A time is minutes into its day, 0 to 1439. kAllDay: none.
constexpr int16_t kAllDay = -1;
constexpr int kMinutesPerDay = 1440;

struct Event {
  uint32_t id = 0;            // 0: not stored yet
  int32_t day = kUndated;     // the first day
  int16_t start = kAllDay;    // the minute it starts on `day`, or all day
  int32_t endDay = kUndated;  // all day: the last day; timed: the day it ends
  int16_t end = kAllDay;      // timed: the minute it ends on `endDay`
  std::string title;
  std::string note;
  // Fields this build does not know, kept in their order (and an undated
  // event's start and end lines, as they were).
  std::vector<std::pair<std::string, std::string>> extra;
  // An event of the Mac's own calendars (store/outside.h): the calendar's
  // index there. Read-only: Datebook shows it and never changes it. -1:
  // Datebook's own.
  int16_t calendar = -1;

  bool dated() const { return day != kUndated; }
  bool outside() const { return calendar >= 0; }
  bool allDay() const { return start == kAllDay; }
  bool operator==(const Event& o) const {
    return id == o.id && day == o.day && start == o.start && endDay == o.endDay && end == o.end && title == o.title &&
           note == o.note && extra == o.extra && calendar == o.calendar;
  }
};

// The most bytes an event holds, its title and note together (and the
// blank line between): as a memo.
constexpr size_t kEventMaxBytes = 4000;
constexpr uint16_t kEventRecordVersion = 1;

// An all-day event over days `first` to `last`, or a timed one from
// `minute` of `first` to `endMinute` of `last`.
Event allDayEvent(const std::string& title, int32_t first, int32_t last);
Event timedEvent(const std::string& title, int32_t day, int minute, int32_t endDay, int endMinute);

// "2026-12-08" and "2026-12-08 09:30", and back. Reading takes "T" for
// the space too (ISO 8601's form). False for anything that is not a real
// day from 2000 to 2099, or a time from 00:00 to 23:59.
std::string eventDayText(int32_t day);
std::string eventTimeText(int32_t day, int minute);
bool parseEventDay(std::string_view s, int32_t& day);
bool parseEventTime(std::string_view s, int32_t& day, int& minute);

// An event's fields and body as the store keeps them, and back.
store::Fields eventFields(const Event& e);
std::string eventBody(const Event& e);
void parseEventFields(const store::Fields& fields, Event& e);
void parseEventBody(std::string_view body, Event& e);
Event eventFromRecord(const store::Record& r);
// The title: the body's first line.
std::string eventTitle(std::string_view body);
// An Import or a Restore's record in the stored form (above).
void normaliseEvent(store::Incoming& in);
// What snapshots, Import and Restore need to know of events.
store::AppRules eventRules();

// --- Which events touch a day -----------------------------------------------

// The days an event touches, first to last. A timed event touches the
// day it starts on and every day up to the one holding its last minute:
// one that ends at 00:00 does not touch that day, one of no length touches
// its own. False for an undated event.
bool eventDays(const Event& e, int32_t& first, int32_t& last);

// The order on one day: all-day events first (the one that began earliest
// first, then the order made), then timed ones by when they start (one
// that began on an earlier day first), then when they end, then the order
// made. The order made is the index in `events`, which is the
// collection's.
//
// The events touching `day`, as indexes in `events`.
std::vector<int> eventsOnDay(const std::vector<Event>& events, int32_t day);
// Every day from `first` to `last` an event touches, with the event: by
// day, then in the day's order. A day nothing touches has no entry.
struct EventOnDay {
  int32_t day;
  int event;  // index in `events`
  bool operator==(const EventOnDay& o) const { return day == o.day && event == o.event; }
};
std::vector<EventOnDay> eventsInDays(const std::vector<Event>& events, int32_t first, int32_t last);

// --- A day's rows: the Day view ------------------------------------------------

// The Day view's rows for one day (docs/datebook.md, "The Day view"):
// all-day events first, one row each in the day's order; then a row for
// every hour from the day's first to its last, and a row for each timed
// event at its own time, so an event not on the hour gets a row of its
// own and two at the same time get two rows (the longer first). An hour
// at which an event starts shows that event, not an empty slot, and so
// does an hour an event off the hour runs across: 12:30 to 13:30 takes
// 13:00's place.
//
// The first hour is `firstHour` (Datebook's Day starts), or earlier when an
// event starts earlier; the last is `lastHour` (Day ends), or later when
// an event runs later. A timed event that began on an earlier day takes
// its row at 00:00, one that ends on a later day runs to the day's end.
//
// `pending` is an event being typed that is not stored yet: it takes the
// rows an event would, with the index kPendingEvent.
constexpr int kPendingEvent = -2;
struct DaySlot {
  int minute = 0;      // the row's time on the day; -1 for an all-day row
  int event = -1;      // the event's index in `events`, kPendingEvent, or -1: an empty hour
  int lane = 0;        // a timed event's bar: 0 the first, then side by side
  int lastRow = 0;     // the last row the bar reaches (its own row at least)
  int endOf = -1;      // DateBk's rows: the event whose end this row shows (event is -1)
  bool allDay() const { return minute < 0; }
  bool operator==(const DaySlot& o) const {
    return minute == o.minute && event == o.event && lane == o.lane && lastRow == o.lastRow && endOf == o.endOf;
  }
};
std::vector<DaySlot> daySlots(const std::vector<Event>& events, int32_t day, int firstHour, int lastHour,
                              const Event* pending = nullptr);
// The Day view's rows as DateBk6 lays them out (a variant for the owner to
// choose from): an event takes a row at its start and one at its end,
// which shows only the end time (`endOf`, with `event` -1, so a tap there
// is a tap on an empty hour); the hours strictly inside any event are left
// out; other hours keep their rows. An end row stands in the place of the
// hour it falls on. At one time an end comes before a start. An event that
// ends on a later day has no end row: its `lastRow` is the day's last.
// `lane` places each event's bracket, side by side where events overlap.
std::vector<DaySlot> dateBkSlots(const std::vector<Event>& events, int32_t day, int firstHour, int lastHour,
                                 const Event* pending = nullptr);

// The Week view's bars where events overlap: each span (minutes into a
// day, `to` after `from`, and `top`, its bar's top on screen) gets its
// place in the order the bars are drawn, and where it stands. A group is
// the spans that overlap, one another or through others in it, in order of
// start (the longer first at the same start, then the earlier given).
// Within a group, a span whose top is less than `sideBySide` px below the
// one before it stands beside it: the two, and any more so chained, are a
// cluster, side by side in `lanes`. The group's first cluster lies under
// the rest (`under`); each later cluster is drawn over those before it
// (`over`). A group of one cluster, a span that overlaps none among them,
// is neither, and has the whole width. In any order.
struct OverlapSpan {
  int from = 0, to = 0;
  int top = 0;          // the bar's top, in px
  int order = 0;        // where it is drawn among the day's spans, 0 first
  bool under = false;   // its group's first cluster, under the others
  bool over = false;    // a later cluster, over those before it
  int lane = 0, lanes = 1;  // its place side by side in its cluster
};
void stackOverlaps(std::vector<OverlapSpan>& spans, int sideBySide = 0);
// An event's start and end as minutes into `day`: 0 when it began on an
// earlier day, 1440 when it ends on a later one. False for an all-day or
// undated event, or one that does not touch the day.
bool eventSpanOn(const Event& e, int32_t day, int& from, int& to);

// --- The events in the store ------------------------------------------------

class EventBook {
 public:
  // Without a collection, events live in memory only.
  explicit EventBook(store::Collection* events);

  struct LoadReport {
    bool storeOk = false;
    int loaded = 0;
    int damaged = 0;  // the store's entries skipped (collection.h)
    int undated = 0;  // events whose start does not read
  };
  LoadReport load();

  int count() const { return events_->count(); }
  // The events in the order they were made (the collection's), parsed
  // once per change of the collection.
  const std::vector<Event>& all() const;
  int indexOf(uint32_t id) const { return events_->indexOf(id); }
  bool find(uint32_t id, Event& out) const;
  // Stores `e` (a new event when its id is 0) and returns its id, 0 when
  // the store refused its fields. `stored` is false when the write did not
  // reach flash: the event is kept in memory.
  uint32_t save(const Event& e, bool& stored);
  bool remove(uint32_t id);
  int undatedCount() const;

  // The Mac's own calendars, shown after Datebook's own events in all(),
  // read-only: find, save and remove never reach them. Only those touching
  // the days around the one `focus` names are in all(), so a calendar of
  // thousands of events costs memory for a few months of them; the views
  // call focus(the day shown) before they read all(). Null: none.
  void setOutside(const store::OutsideStore* outside);
  void focus(int32_t day) const;
  // Moves whenever all()'s outside events may have changed.
  uint32_t outsideVersion() const { return outsideVersion_; }
  // An outside event's calendar's name, and its place ("" for none).
  std::string calendarName(const Event& e) const;
  static std::string location(const Event& e);

  std::vector<int> onDay(int32_t day) const { return eventsOnDay(all(), day); }
  std::vector<EventOnDay> inDays(int32_t first, int32_t last) const { return eventsInDays(all(), first, last); }

  const store::Collection& collection() const { return *events_; }

 private:
  store::Collection own_;
  store::Collection* events_;
  mutable std::vector<Event> all_;
  mutable bool allValid_ = false;
  mutable uint32_t allChanges_ = 0;
  mutable int allCount_ = -1;

  // Every outside event's days and place in the store, made once per change
  // of the store; all() takes those touching [focusFirst_, focusLast_].
  struct OutsideEntry {
    int32_t day, endDay;
    uint16_t calendar, event;
  };
  const store::OutsideStore* outside_ = nullptr;
  mutable std::vector<OutsideEntry> outsideIndex_;
  mutable uint32_t outsideGeneration_ = 0;
  mutable int32_t focusFirst_ = 0, focusLast_ = -1;
  mutable uint32_t outsideVersion_ = 0;
  mutable uint32_t allOutsideVersion_ = ~0u;
  void indexOutside() const;
};

}  // namespace ui
