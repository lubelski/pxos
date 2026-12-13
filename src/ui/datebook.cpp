#include "datebook.h"

#include <algorithm>
#include <cstdio>

#include "clock.h"

namespace ui {

namespace {

constexpr const char* kStartKey = "start";
constexpr const char* kEndKey = "end";

store::Field field(const char* key, const std::string& value) {
  store::Field f;
  f.key = store::Text(key);
  f.value = store::Text(value);
  return f;
}

bool digits(std::string_view s, size_t at, size_t n, int& out) {
  out = 0;
  for (size_t i = 0; i < n; ++i) {
    const char c = s[at + i];
    if (c < '0' || c > '9') return false;
    out = out * 10 + (c - '0');
  }
  return true;
}

// "09:30": 570.
bool parseClock(std::string_view s, int& minute) {
  int h, m;
  if (s.size() != 5 || s[2] != ':' || !digits(s, 0, 2, h) || !digits(s, 3, 2, m) || h > 23 || m > 59) return false;
  minute = h * 60 + m;
  return true;
}

// Minutes since 2000-01-01 00:00.
int64_t instant(int32_t day, int minute) { return static_cast<int64_t>(day) * kMinutesPerDay + minute; }

// Puts a dated event's end into the stored form: never before its start,
// and of its kind.
void settleEnd(Event& e) {
  if (!e.dated()) return;
  if (e.allDay()) {
    e.end = kAllDay;
    if (e.endDay == kUndated || e.endDay < e.day) e.endDay = e.day;
    return;
  }
  if (e.endDay == kUndated || e.end < 0 || e.end >= kMinutesPerDay ||
      instant(e.endDay, e.end) < instant(e.day, e.start)) {
    e.endDay = e.day;
    e.end = e.start;
  }
}

}  // namespace

Event allDayEvent(const std::string& title, int32_t first, int32_t last) {
  Event e;
  e.title = title;
  e.day = first;
  e.endDay = last;
  settleEnd(e);
  return e;
}

Event timedEvent(const std::string& title, int32_t day, int minute, int32_t endDay, int endMinute) {
  Event e;
  e.title = title;
  e.day = day;
  e.start = static_cast<int16_t>(minute);
  e.endDay = endDay;
  e.end = static_cast<int16_t>(endMinute);
  settleEnd(e);
  return e;
}

std::string eventDayText(int32_t day) {
  const DateTime t = fromSeconds(static_cast<int64_t>(day) * 86400);
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", t.year, t.month, t.day);
  return buf;
}

std::string eventTimeText(int32_t day, int minute) {
  char buf[8];
  std::snprintf(buf, sizeof(buf), " %02d:%02d", minute / 60, minute % 60);
  return eventDayText(day) + buf;
}

bool parseEventDay(std::string_view s, int32_t& day) {
  int y, m, d;
  if (s.size() != 10 || s[4] != '-' || s[7] != '-' || !digits(s, 0, 4, y) || !digits(s, 5, 2, m) ||
      !digits(s, 8, 2, d))
    return false;
  if (y < kMinYear || y > kMaxYear || m < 1 || m > 12 || d < 1 || d > daysInMonth(y, m)) return false;
  day = static_cast<int32_t>(daysFromCivil(y, m, d));
  return true;
}

bool parseEventTime(std::string_view s, int32_t& day, int& minute) {
  if (s.size() != 16 || (s[10] != ' ' && s[10] != 'T')) return false;
  return parseEventDay(s.substr(0, 10), day) && parseClock(s.substr(11), minute);
}

store::Fields eventFields(const Event& e) {
  store::Fields f;
  if (e.dated()) {
    Event s = e;
    settleEnd(s);
    if (s.allDay()) {
      f.push_back(field(kStartKey, eventDayText(s.day)));
      f.push_back(field(kEndKey, eventDayText(s.endDay)));
    } else {
      f.push_back(field(kStartKey, eventTimeText(s.day, s.start)));
      f.push_back(field(kEndKey, eventTimeText(s.endDay, s.end)));
    }
  }
  for (const auto& x : e.extra) {
    // A dated event writes its own start and end: an old line of either
    // (kept while it was undated) would be a second one.
    if (e.dated() && (x.first == kStartKey || x.first == kEndKey)) continue;
    store::Field y;
    y.key = store::Text(x.first);
    y.value = store::Text(x.second);
    f.push_back(y);
  }
  return f;
}

std::string eventBody(const Event& e) { return e.note.empty() ? e.title : e.title + "\n\n" + e.note; }

void parseEventBody(std::string_view body, Event& e) {
  const size_t nl = body.find('\n');
  if (nl == std::string_view::npos) {
    e.title = std::string(body);
    e.note.clear();
    return;
  }
  e.title = std::string(body.substr(0, nl));
  std::string_view rest = body.substr(nl + 1);
  if (!rest.empty() && rest[0] == '\n') rest.remove_prefix(1);
  e.note = std::string(rest);
}

void parseEventFields(const store::Fields& fields, Event& e) {
  e.day = kUndated;
  e.start = kAllDay;
  e.endDay = kUndated;
  e.end = kAllDay;
  e.extra.clear();
  // The last start and end lines count, as the last of any field does.
  std::string_view start, end;
  bool hasStart = false, hasEnd = false;
  for (const store::Field& f : fields) {
    const std::string_view k(f.key);
    if (k == kStartKey) {
      start = std::string_view(f.value);
      hasStart = true;
    } else if (k == kEndKey) {
      end = std::string_view(f.value);
      hasEnd = true;
    }
  }
  int minute = 0;
  if (hasStart && parseEventDay(start, e.day)) {
    e.start = kAllDay;
  } else if (hasStart && parseEventTime(start, e.day, minute)) {
    e.start = static_cast<int16_t>(minute);
  } else {
    e.day = kUndated;
  }
  if (e.dated() && hasEnd) {
    int32_t d = kUndated;
    int m = 0;
    if (e.allDay()) {
      // A day, or a time whose day is taken.
      if (parseEventDay(end, d) || parseEventTime(end, d, m)) e.endDay = d;
    } else if (parseEventTime(end, d, m)) {
      e.endDay = d;
      e.end = static_cast<int16_t>(m);
    } else if (parseClock(end, m)) {
      // "end: 10:15": on the day it starts, or, at or before the start
      // ("22:00" to "01:00"), the next day.
      e.endDay = m <= e.start ? e.day + 1 : e.day;
      e.end = static_cast<int16_t>(m);
    }
  }
  settleEnd(e);
  for (const store::Field& f : fields) {
    const std::string_view k(f.key);
    if (e.dated() && (k == kStartKey || k == kEndKey)) continue;
    e.extra.push_back({std::string(k), std::string(std::string_view(f.value))});
  }
}

Event eventFromRecord(const store::Record& r) {
  Event e;
  e.id = r.id;
  parseEventFields(r.fields, e);
  parseEventBody(std::string_view(r.body), e);
  return e;
}

std::string eventTitle(std::string_view body) { return std::string(body.substr(0, body.find('\n'))); }

namespace {

// A file with no header whose first lines are "key: value" lines, one of
// them a start, then a blank line: those lines are its fields, so an
// event can be typed on a computer without our header. True when it
// moved them.
bool takeLeadingFields(store::Incoming& in) {
  const std::string_view body(in.body);
  store::Fields fields;
  bool start = false;
  size_t at = 0;
  while (at < body.size()) {
    const size_t nl = body.find('\n', at);
    const std::string_view line = body.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at);
    at = nl == std::string_view::npos ? body.size() : nl + 1;
    if (line.empty()) break;
    const size_t colon = line.find(": ");
    if (colon == std::string_view::npos) return false;
    const std::string_view k = line.substr(0, colon), v = line.substr(colon + 2);
    if (!store::validFieldKey(k) || !store::validFieldValue(v)) return false;
    start = start || k == kStartKey;
    store::Field f;
    f.key = store::Text(k);
    f.value = store::Text(v);
    fields.push_back(f);
  }
  if (!start) return false;
  in.fields = fields;
  in.body = store::Text(body.substr(at));
  return true;
}

}  // namespace

void normaliseEvent(store::Incoming& in) {
  if (in.fields.empty()) takeLeadingFields(in);
  Event e;
  parseEventFields(in.fields, e);
  parseEventBody(std::string_view(in.body), e);
  in.fields = eventFields(e);
  in.body = store::Text(eventBody(e));
  in.title = store::Text(e.title);
}

store::AppRules eventRules() {
  store::AppRules r;
  r.label = "Events";
  r.one = "event";
  r.many = "events";
  r.v = kEventRecordVersion;
  r.maxBody = kEventMaxBytes;
  r.title = eventTitle;
  r.normalise = normaliseEvent;
  return r;
}

// --- Which events touch a day -------------------------------------------------

bool eventDays(const Event& e, int32_t& first, int32_t& last) {
  if (!e.dated()) return false;
  Event s = e;
  settleEnd(s);
  first = s.day;
  if (s.allDay()) {
    last = s.endDay;
  } else {
    const int64_t from = instant(s.day, s.start), to = instant(s.endDay, s.end);
    last = to > from ? static_cast<int32_t>((to - 1) / kMinutesPerDay) : s.day;
  }
  return true;
}

namespace {

// Where an event sorts on a day it touches (see eventsOnDay).
struct DayKey {
  bool allDay;
  int64_t from, to;  // all day: first and last day; timed: minutes
  int made;
};

DayKey dayKey(const Event& e, int index) {
  Event s = e;
  settleEnd(s);
  if (s.allDay()) return {true, s.day, s.endDay, index};
  return {false, instant(s.day, s.start), instant(s.endDay, s.end), index};
}

bool before(const DayKey& a, const DayKey& b) {
  if (a.allDay != b.allDay) return a.allDay;
  if (a.from != b.from) return a.from < b.from;
  if (!a.allDay && a.to != b.to) return a.to < b.to;
  return a.made < b.made;
}

}  // namespace

std::vector<int> eventsOnDay(const std::vector<Event>& events, int32_t day) {
  std::vector<DayKey> hits;
  for (size_t i = 0; i < events.size(); ++i) {
    int32_t first, last;
    if (eventDays(events[i], first, last) && first <= day && day <= last)
      hits.push_back(dayKey(events[i], static_cast<int>(i)));
  }
  std::sort(hits.begin(), hits.end(), before);
  std::vector<int> out;
  out.reserve(hits.size());
  for (const DayKey& k : hits) out.push_back(k.made);
  return out;
}

std::vector<EventOnDay> eventsInDays(const std::vector<Event>& events, int32_t first, int32_t last) {
  struct Hit {
    int32_t day;
    DayKey key;
  };
  std::vector<Hit> hits;
  for (size_t i = 0; i < events.size(); ++i) {
    int32_t a, b;
    if (!eventDays(events[i], a, b) || b < first || a > last) continue;
    const DayKey k = dayKey(events[i], static_cast<int>(i));
    for (int32_t d = std::max(a, first); d <= std::min(b, last); ++d) hits.push_back({d, k});
  }
  std::sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) {
    if (x.day != y.day) return x.day < y.day;
    return before(x.key, y.key);
  });
  std::vector<EventOnDay> out;
  out.reserve(hits.size());
  for (const Hit& h : hits) out.push_back({h.day, h.key.made});
  return out;
}

// --- A day's rows -----------------------------------------------------------------

bool eventSpanOn(const Event& e, int32_t day, int& from, int& to) {
  if (!e.dated() || e.allDay()) return false;
  int32_t first, last;
  if (!eventDays(e, first, last) || day < first || day > last) return false;
  Event s = e;
  settleEnd(s);
  from = s.day == day ? s.start : 0;
  to = s.endDay == day ? s.end : s.endDay < day ? from : kMinutesPerDay;
  if (to < from) to = from;
  return true;
}

void stackOverlaps(std::vector<OverlapSpan>& spans, int sideBySide) {
  // By start, the longer first at the same start, then the earlier given.
  // A day holds a few spans, so an insertion sort: std::stable_sort cost
  // 1.6 KB of flash.
  const auto before = [&](size_t a, size_t b) {
    const OverlapSpan &x = spans[a], &y = spans[b];
    if (x.from != y.from) return x.from < y.from;
    if (x.to != y.to) return x.to > y.to;
    return a < b;
  };
  std::vector<size_t> order(spans.size());
  for (size_t i = 0; i < order.size(); ++i) {
    size_t k = i;
    while (k > 0 && before(i, order[k - 1])) {
      order[k] = order[k - 1];
      --k;
    }
    order[k] = i;
  }
  // A group runs until a span starts at or after every end so far; within
  // it, a cluster until a span's top is `sideBySide` or more below the one
  // before it.
  const auto closeCluster = [&](size_t start, size_t end) {
    for (size_t m = start; m < end; ++m) {
      spans[order[m]].lane = static_cast<int>(m - start);
      spans[order[m]].lanes = static_cast<int>(end - start);
    }
  };
  size_t groupStart = 0, clusterStart = 0;
  int groupEnd = 0, clusters = 0;
  for (size_t k = 0; k <= order.size(); ++k) {
    const bool newGroup = k == order.size() || (k > groupStart && spans[order[k]].from >= groupEnd);
    if (k > clusterStart &&
        (newGroup || spans[order[k]].top - spans[order[k - 1]].top >= sideBySide)) {
      closeCluster(clusterStart, k);
      clusterStart = k;
      ++clusters;
    }
    if (newGroup) {
      for (size_t m = groupStart; m < k; ++m) {
        OverlapSpan& sp = spans[order[m]];
        sp.under = clusters > 1 && sp.under;
        sp.over = clusters > 1 && !sp.under;
      }
      groupStart = k;
      clusters = 0;
      if (k == order.size()) break;
    }
    OverlapSpan& sp = spans[order[k]];
    sp.order = static_cast<int>(k);
    sp.under = clusters == 0;  // in the group's first cluster, so far
    groupEnd = k == groupStart ? sp.to : std::max(groupEnd, sp.to);
  }
}

std::vector<DaySlot> daySlots(const std::vector<Event>& events, int32_t day, int firstHour, int lastHour,
                              const Event* pending) {
  std::vector<DaySlot> out;
  struct Timed {
    int event, from, to;
  };
  std::vector<Timed> timed;
  const auto take = [&](const Event& e, int index) {
    int from, to;
    if (e.allDay()) {
      out.push_back({-1, index, 0, 0});
    } else if (eventSpanOn(e, day, from, to)) {
      timed.push_back({index, from, to});
    }
  };
  for (int i : eventsOnDay(events, day)) take(events[static_cast<size_t>(i)], i);
  if (pending) {
    int32_t a, b;
    if (eventDays(*pending, a, b) && a <= day && day <= b) take(*pending, kPendingEvent);
  }
  // Rows by time; at the same time the longer first, then the day's order.
  std::stable_sort(timed.begin(), timed.end(), [](const Timed& x, const Timed& y) {
    if (x.from != y.from) return x.from < y.from;
    return x.to > y.to;
  });
  firstHour = std::max(0, std::min(firstHour, 23));
  lastHour = std::max(firstHour, std::min(lastHour, 23));
  for (const Timed& t : timed) {
    firstHour = std::min(firstHour, t.from / 60);
    lastHour = std::max(lastHour, std::min(23, (std::max(t.to, t.from + 1) - 1) / 60));
  }
  const size_t allDay = out.size();
  size_t next = 0;
  for (int h = firstHour; h <= lastHour; ++h) {
    // The events before this hour or on it, then the hour itself unless an
    // event starts on it.
    bool startsHere = false;
    for (; next < timed.size() && timed[next].from <= h * 60; ++next) {
      if (timed[next].from == h * 60) startsHere = true;
      out.push_back({timed[next].from, timed[next].event, 0, 0});
    }
    // An hour an event off the hour runs across is not an empty slot: the
    // event's row stands in its place (12:30 to 13:30 hides 13:00).
    bool covered = false;
    for (const Timed& t : timed)
      if (t.from > (h - 1) * 60 && t.from < h * 60 && t.from % 60 != 0 && t.to > h * 60) covered = true;
    if (!startsHere && !covered) out.push_back({h * 60, -1, 0, 0});
  }
  for (; next < timed.size(); ++next) out.push_back({timed[next].from, timed[next].event, 0, 0});
  // Each row's place: lanes for the bars, side by side where events
  // overlap, and the last row each bar reaches.
  std::vector<int> laneEnds;
  for (size_t r = allDay; r < out.size(); ++r) {
    DaySlot& s = out[r];
    s.lastRow = static_cast<int>(r);
    if (s.event == -1) continue;
    int to = s.minute;
    for (const Timed& t : timed)
      if (t.event == s.event) to = t.to;
    size_t lane = 0;
    while (lane < laneEnds.size() && laneEnds[lane] > s.minute) ++lane;
    if (lane == laneEnds.size()) laneEnds.push_back(0);
    laneEnds[lane] = std::max(to, s.minute + 1);
    s.lane = static_cast<int>(lane);
    for (size_t k = r + 1; k < out.size() && out[k].minute < to; ++k) s.lastRow = static_cast<int>(k);
  }
  for (size_t r = 0; r < allDay; ++r) out[r].lastRow = static_cast<int>(r);
  return out;
}

std::vector<DaySlot> dateBkSlots(const std::vector<Event>& events, int32_t day, int firstHour, int lastHour,
                                 const Event* pending) {
  std::vector<DaySlot> out;
  struct Timed {
    int event, from, to;
  };
  std::vector<Timed> timed;
  const auto take = [&](const Event& e, int index) {
    int from, to;
    if (e.allDay()) {
      out.push_back({-1, index, 0, 0});
    } else if (eventSpanOn(e, day, from, to)) {
      timed.push_back({index, from, to});
    }
  };
  for (int i : eventsOnDay(events, day)) take(events[static_cast<size_t>(i)], i);
  if (pending) {
    int32_t a, b;
    if (eventDays(*pending, a, b) && a <= day && day <= b) take(*pending, kPendingEvent);
  }
  std::stable_sort(timed.begin(), timed.end(), [](const Timed& x, const Timed& y) {
    if (x.from != y.from) return x.from < y.from;
    return x.to > y.to;
  });
  firstHour = std::max(0, std::min(firstHour, 23));
  lastHour = std::max(firstHour, std::min(lastHour, 23));
  for (const Timed& t : timed) firstHour = std::min(firstHour, t.from / 60);
  const size_t allDay = out.size();
  // The rows: each event's start, its end where it ends today and after
  // its start, and each hour not inside an event nor taken by a start or
  // an end; by time, at one time ends, then starts, then the hour.
  struct Row {
    int minute, kind, order;  // kind 0 an end, 1 a start, 2 an hour
    DaySlot slot;
  };
  std::vector<Row> rows;
  for (size_t k = 0; k < timed.size(); ++k) {
    const Timed& t = timed[k];
    DaySlot st{t.from, t.event, 0, 0};
    rows.push_back({t.from, 1, static_cast<int>(k), st});
    if (t.to < kMinutesPerDay && t.to > t.from) {
      DaySlot en{t.to, -1, 0, 0};
      en.endOf = t.event;
      rows.push_back({t.to, 0, static_cast<int>(k), en});
    }
  }
  for (int h = firstHour; h <= lastHour; ++h) {
    const int m = h * 60;
    bool hidden = false;
    for (const Row& r : rows)
      if (r.minute == m) hidden = true;
    for (const Timed& t : timed)
      if (t.from < m && m < t.to) hidden = true;
    if (!hidden) rows.push_back({m, 2, 0, DaySlot{m, -1, 0, 0}});
  }
  std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
    if (a.minute != b.minute) return a.minute < b.minute;
    if (a.kind != b.kind) return a.kind < b.kind;
    return a.order < b.order;
  });
  for (const Row& r : rows) out.push_back(r.slot);
  // Each start's bracket: a lane, side by side where events overlap, and
  // the row it reaches, its end row (or the day's last).
  std::vector<int> laneEnds;
  for (size_t r = allDay; r < out.size(); ++r) {
    DaySlot& s = out[r];
    s.lastRow = static_cast<int>(r);
    if (s.event == -1) continue;
    int to = s.minute;
    for (const Timed& t : timed)
      if (t.event == s.event) to = t.to;
    size_t lane = 0;
    while (lane < laneEnds.size() && laneEnds[lane] > s.minute) ++lane;
    if (lane == laneEnds.size()) laneEnds.push_back(0);
    laneEnds[lane] = std::max(to, s.minute + 1);
    s.lane = static_cast<int>(lane);
    s.lastRow = static_cast<int>(out.size()) - 1;
    for (size_t k = r + 1; k < out.size(); ++k)
      if (out[k].endOf == s.event) {
        s.lastRow = static_cast<int>(k);
        break;
      }
  }
  for (size_t r = 0; r < allDay; ++r) out[r].lastRow = static_cast<int>(r);
  return out;
}

// --- EventBook ------------------------------------------------------------------

EventBook::EventBook(store::Collection* events) : own_("events", nullptr), events_(events ? events : &own_) {}

EventBook::LoadReport EventBook::load() {
  LoadReport r;
  const store::LoadReport lr = events_->load();
  r.storeOk = lr.usable;
  r.damaged = lr.damaged;
  r.loaded = events_->count();
  allValid_ = false;
  r.undated = undatedCount();
  return r;
}

const std::vector<Event>& EventBook::all() const {
  if (outside_ && outside_->generation() != outsideGeneration_) indexOutside();
  if (allValid_ && allChanges_ == events_->changes() && allCount_ == events_->count() &&
      allOutsideVersion_ == outsideVersion_)
    return all_;
  all_.clear();
  all_.reserve(static_cast<size_t>(events_->count()));
  for (int i = 0; i < events_->count(); ++i) all_.push_back(eventFromRecord(events_->at(i)));
  // The Mac's, after Datebook's own: those touching the days in focus.
  if (outside_) {
    for (const OutsideEntry& x : outsideIndex_) {
      if (x.endDay < focusFirst_ || x.day > focusLast_) continue;
      const store::Text& card = outside_->calendars()[x.calendar].events[x.event];
      store::CardRecord r;
      if (!store::parseCardRecord(reinterpret_cast<const uint8_t*>(card.data()), card.size(), r)) continue;
      Event e;
      e.id = r.id;
      parseEventFields(r.fields, e);
      e.title = eventTitle(std::string_view(r.body));
      e.calendar = static_cast<int16_t>(x.calendar);
      all_.push_back(std::move(e));
    }
  }
  allValid_ = true;
  allChanges_ = events_->changes();
  allCount_ = events_->count();
  allOutsideVersion_ = outsideVersion_;
  return all_;
}

void EventBook::setOutside(const store::OutsideStore* outside) {
  outside_ = outside;
  outsideGeneration_ = outside ? outside->generation() - 1 : 0;
  ++outsideVersion_;
}

void EventBook::indexOutside() const {
  outsideIndex_.clear();
  outsideGeneration_ = outside_->generation();
  ++outsideVersion_;
  const std::vector<store::OutsideCalendar>& cals = outside_->calendars();
  for (size_t c = 0; c < cals.size(); ++c) {
    for (size_t k = 0; k < cals[c].events.size(); ++k) {
      const store::Text& card = cals[c].events[k];
      store::CardRecord r;
      if (!store::parseCardRecord(reinterpret_cast<const uint8_t*>(card.data()), card.size(), r)) continue;
      Event e;
      parseEventFields(r.fields, e);
      int32_t first, last;
      if (!eventDays(e, first, last)) continue;
      outsideIndex_.push_back({first, last, static_cast<uint16_t>(c), static_cast<uint16_t>(k)});
    }
  }
}

void EventBook::focus(int32_t day) const {
  if (!outside_ || day == kUndated) return;
  // The views read up to six weeks either side of the day shown (the
  // month's grid); the span is nine, and moves once the day is within
  // three of its ends.
  if (day - 42 >= focusFirst_ && day + 42 <= focusLast_) return;
  focusFirst_ = day - 63;
  focusLast_ = day + 63;
  ++outsideVersion_;
}

std::string EventBook::calendarName(const Event& e) const {
  if (!outside_ || e.calendar < 0 || static_cast<size_t>(e.calendar) >= outside_->calendars().size()) return "";
  return outside_->calendars()[static_cast<size_t>(e.calendar)].name;
}

std::string EventBook::location(const Event& e) {
  for (const auto& [k, v] : e.extra)
    if (k == store::kOutsideLocationKey) return v;
  return "";
}

bool EventBook::find(uint32_t id, Event& out) const {
  const int i = id ? events_->indexOf(id) : -1;
  if (i < 0) return false;
  out = all()[static_cast<size_t>(i)];
  return true;
}

uint32_t EventBook::save(const Event& e, bool& stored) {
  const int ci = events_->put(e.id, kEventRecordVersion, e.title, eventFields(e), eventBody(e), stored);
  return ci < 0 ? 0 : events_->at(ci).id;
}

bool EventBook::remove(uint32_t id) { return events_->remove(id); }

int EventBook::undatedCount() const {
  int n = 0;
  for (const Event& e : all()) n += e.dated() ? 0 : 1;
  return n;
}

}  // namespace ui
