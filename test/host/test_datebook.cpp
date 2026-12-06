// Host tests for Datebook's events in the record store (src/ui/datebook.h):
// the event's fields and card file, what Import and Restore make of a file
// (normaliseEvent), which events touch a day and in what order, EventBook
// over memory files (a damaged entry counted, the rest loaded), and the
// events beside the memos in the card copy, a snapshot, Restore and Import
// over the model card (fake_card.h). Ends with the queries' times over a
// year of events, printed, not checked.
//
// Build and run: scripts/host_test.sh

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/storage/card.h"
#include "../../src/store/backups.h"
#include "../../src/store/card_copy.h"
#include "../../src/store/collection.h"
#include "../../src/store/files.h"
#include "../../src/store/import.h"
#include "../../src/store/record.h"
#include "../../src/store/snapshot.h"
#include "../../src/ui/clock.h"
#include "../../src/ui/datebook.h"
#include "fake_card.h"

using namespace ui;
using fake_card::FakeCard;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

std::vector<std::string> lines;
void collect(const char* line) { lines.push_back(line); }
bool logged(const char* needle) {
  for (const std::string& l : lines)
    if (l.find(needle) != std::string::npos) return true;
  return false;
}

uint32_t idCount = 0;
uint32_t nextId() { return ++idCount; }
int64_t clockNow = toSeconds({2026, 12, 5, 9, 0, 0});
bool readClock(int64_t& s) {
  s = clockNow;
  return true;
}
store::Env env() {
  store::Env e;
  e.random = nextId;
  e.clock = readClock;
  e.log = collect;
  return e;
}

constexpr uint32_t kStoreId = 0x5eed0001;
constexpr const char* kEvents = "/pxos/events";

int32_t dayOf(int y, int m, int d) { return static_cast<int32_t>(daysFromCivil(y, m, d)); }
int at(int h, int m) { return h * 60 + m; }

std::string text(const std::vector<uint8_t>& b) { return std::string(b.begin(), b.end()); }
std::vector<uint8_t> bytes(const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); }

std::string fieldsText(const store::Fields& fields) {
  std::string s;
  for (const store::Field& f : fields) s += std::string(f.key) + ": " + std::string(f.value) + "\n";
  return s;
}

store::Field field(const char* k, const char* v) {
  store::Field f;
  f.key = store::Text(k);
  f.value = store::Text(v);
  return f;
}

// An Import's record from a file's fields and body, put in the stored form.
store::Incoming incoming(std::vector<store::Field> fields, const char* body) {
  store::Incoming in;
  for (const store::Field& f : fields) in.fields.push_back(f);
  in.body = store::Text(body);
  normaliseEvent(in);
  return in;
}
std::string stored(const store::Incoming& in) { return fieldsText(in.fields) + "\n" + std::string(in.body); }

// --- Formats ------------------------------------------------------------------------

void test_formats() {
  const int32_t d = dayOf(2026, 12, 8);
  CHECK(eventDayText(d) == "2026-12-08");
  CHECK(eventTimeText(d, at(9, 30)) == "2026-12-08 09:30");
  CHECK(eventTimeText(d, 0) == "2026-12-08 00:00" && eventTimeText(d, 1439) == "2026-12-08 23:59");
  int32_t day = 0;
  int minute = 0;
  CHECK(parseEventDay("2026-12-08", day) && day == d);
  CHECK(parseEventDay("2028-02-29", day) && !parseEventDay("2027-02-29", day));
  CHECK(!parseEventDay("2026-12-8", day) && !parseEventDay("1999-12-31", day) && !parseEventDay("2100-01-01", day) &&
        !parseEventDay("2026-13-01", day) && !parseEventDay("2026-12-08 09:30", day));
  CHECK(parseEventTime("2026-12-08 09:30", day, minute) && day == d && minute == 570);
  CHECK(parseEventTime("2026-12-08T09:30", day, minute) && minute == 570);
  CHECK(!parseEventTime("2026-12-08 24:00", day, minute) && !parseEventTime("2026-12-08 9:30", day, minute) &&
        !parseEventTime("2026-12-08 09:60", day, minute) && !parseEventTime("2026-12-08 09:30:00", day, minute) &&
        !parseEventTime("2026-12-08", day, minute));
}

// --- The record and its card file -------------------------------------------------

void test_record() {
  // A timed event: its fields, its body, and the card file.
  Event e = timedEvent("Dentist", dayOf(2026, 12, 8), at(9, 30), dayOf(2026, 12, 8), at(10, 15));
  e.note = "Bring the insurance card.";
  CHECK(fieldsText(eventFields(e)) == "start: 2026-12-08 09:30\nend: 2026-12-08 10:15\n");
  CHECK(eventBody(e) == "Dentist\n\nBring the insurance card.");

  idCount = 0x7c3e9a0f;
  store::Collection c("events", nullptr, env());
  EventBook book(&c);
  bool ok = false;
  const uint32_t id = book.save(e, ok);
  CHECK(id == 0x7c3e9a10 && ok);
  const std::string card(c.cardTextOf(c.at(0)));
  const std::string head = "id: 7c3e9a10\nv: 1\nrev: 1\nhash: ";
  CHECK(card.compare(0, head.size(), head) == 0);
  const std::string tail =
      "created: 2026-12-05T09:00:00\nmodified: 2026-12-05T09:00:00\n"
      "start: 2026-12-08 09:30\nend: 2026-12-08 10:15\n\nDentist\n\nBring the insurance card.";
  CHECK(card.size() > tail.size() && card.compare(card.size() - tail.size(), tail.size(), tail) == 0);
  std::printf("An event's card file:\n%s\n---\n", card.c_str());
  // Read back as it was.
  Event back;
  CHECK(book.find(id, back));
  e.id = id;
  CHECK(back == e);
  CHECK(std::string(c.at(0).title) == "Dentist");

  // All day, one day and three.
  CHECK(fieldsText(eventFields(allDayEvent("Holiday", dayOf(2026, 12, 25), dayOf(2026, 12, 25)))) ==
        "start: 2026-12-25\nend: 2026-12-25\n");
  CHECK(fieldsText(eventFields(allDayEvent("Trip", dayOf(2026, 12, 28), dayOf(2026, 12, 30)))) ==
        "start: 2026-12-28\nend: 2026-12-30\n");
  // Over midnight.
  CHECK(fieldsText(eventFields(timedEvent("Night train", dayOf(2026, 12, 31), at(22, 0), dayOf(2027, 1, 1),
                                          at(6, 45)))) == "start: 2026-12-31 22:00\nend: 2027-01-01 06:45\n");
  // An end before its start is the start's.
  const Event bad = timedEvent("Backwards", dayOf(2026, 12, 8), at(10, 0), dayOf(2026, 12, 8), at(9, 0));
  CHECK(bad.endDay == bad.day && bad.end == bad.start);
  CHECK(allDayEvent("Backwards", dayOf(2026, 12, 8), dayOf(2026, 12, 1)).endDay == dayOf(2026, 12, 8));

  // v2's lines, and any other this build does not know, are kept as they
  // are, after its own, through a save.
  store::Fields f;
  f.push_back(field("repeat", "weekly mon"));
  f.push_back(field("start", "2026-12-07 18:00"));
  f.push_back(field("end", "2026-12-07 19:00"));
  f.push_back(field("alarm", "10m"));
  Event v2;
  parseEventFields(f, v2);
  CHECK(v2.dated() && !v2.allDay() && v2.start == at(18, 0) && v2.extra.size() == 2);
  v2.title = "Choir";
  v2.start = static_cast<int16_t>(at(18, 30));
  v2.end = static_cast<int16_t>(at(19, 30));
  CHECK(fieldsText(eventFields(v2)) ==
        "start: 2026-12-07 18:30\nend: 2026-12-07 19:30\nrepeat: weekly mon\nalarm: 10m\n");
}

void test_normalise() {
  // As written: unchanged.
  CHECK(stored(incoming({field("start", "2026-12-08 09:30"), field("end", "2026-12-08 10:15")}, "Dentist")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-08 10:15\n\nDentist");
  // ISO's T, and an end of a time alone, on the start's day.
  CHECK(stored(incoming({field("start", "2026-12-08T09:30"), field("end", "10:15")}, "Dentist")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-08 10:15\n\nDentist");
  // A time alone at or before the start is the next day.
  CHECK(stored(incoming({field("start", "2026-12-31 22:00"), field("end", "01:00")}, "Party")) ==
        "start: 2026-12-31 22:00\nend: 2027-01-01 01:00\n\nParty");
  CHECK(stored(incoming({field("start", "2026-12-08 09:30"), field("end", "09:30")}, "Shift")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-09 09:30\n\nShift");
  CHECK(stored(incoming({field("start", "2026-12-08 09:30"), field("end", "09:31")}, "Shift")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-08 09:31\n\nShift");
  // No end: the start's. A bad one, or one before the start, the same.
  CHECK(stored(incoming({field("start", "2026-12-08 09:30")}, "Call")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-08 09:30\n\nCall");
  CHECK(stored(incoming({field("start", "2026-12-08 09:30"), field("end", "soon")}, "Call")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-08 09:30\n\nCall");
  CHECK(stored(incoming({field("start", "2026-12-08 09:30"), field("end", "2026-12-08 09:00")}, "Call")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-08 09:30\n\nCall");
  // A timed start with an end of a day alone: not an end it can read.
  CHECK(stored(incoming({field("start", "2026-12-08 09:30"), field("end", "2026-12-09")}, "Call")) ==
        "start: 2026-12-08 09:30\nend: 2026-12-08 09:30\n\nCall");
  // All day: no end is one day; an end with a time is its day.
  CHECK(stored(incoming({field("start", "2026-12-25")}, "Holiday")) == "start: 2026-12-25\nend: 2026-12-25\n\nHoliday");
  CHECK(stored(incoming({field("start", "2026-12-28"), field("end", "2026-12-30 12:00")}, "Trip")) ==
        "start: 2026-12-28\nend: 2026-12-30\n\nTrip");
  // A start that does not read: undated, its lines kept as they were, in
  // their place among the others.
  const store::Incoming undated =
      incoming({field("where", "Clinic"), field("start", "next tuesday"), field("end", "10:15")}, "Dentist\n\nCall first");
  CHECK(stored(undated) == "where: Clinic\nstart: next tuesday\nend: 10:15\n\nDentist\n\nCall first");
  CHECK(std::string(undated.title) == "Dentist");
  Event u;
  parseEventFields(undated.fields, u);
  CHECK(!u.dated() && u.extra.size() == 3);
  // Given a date later, its own lines take their place.
  u.day = dayOf(2026, 12, 8);
  u.start = static_cast<int16_t>(at(9, 30));
  CHECK(fieldsText(eventFields(u)) == "start: 2026-12-08 09:30\nend: 2026-12-08 09:30\nwhere: Clinic\n");
  // No header at all: an undated event, the first line its title.
  const store::Incoming plain = incoming({}, "Dentist\nBring the card");
  CHECK(stored(plain) == "\nDentist\n\nBring the card" && std::string(plain.title) == "Dentist");
  // No header, but lines of fields with a start, then a blank line: those
  // are its fields, so an event can be typed on a computer.
  CHECK(stored(incoming({}, "start: 2027-01-15 19:30\nend: 22:00\n\nConcert\n\nRow F")) ==
        "start: 2027-01-15 19:30\nend: 2027-01-15 22:00\n\nConcert\n\nRow F");
  // Without a start among them, or with a line that is not a field, it is
  // all body.
  CHECK(stored(incoming({}, "where: Hall\n\nConcert")) == "\nwhere: Hall\n\nConcert");
  CHECK(stored(incoming({}, "start: 2027-01-15\nRow F, seat 12\n\nConcert")) ==
        "\nstart: 2027-01-15\n\nRow F, seat 12\n\nConcert");
  const store::AppRules rules = eventRules();
  CHECK(rules.maxBody == 4000 && std::string(rules.many) == "events" && std::string(rules.label) == "Events" &&
        rules.normalise == normaliseEvent && rules.v == 1);
  CHECK(rules.title("Dentist\n\nBring the card") == "Dentist");
}

// --- Which events touch a day -----------------------------------------------------

std::string titles(const std::vector<Event>& events, const std::vector<int>& idx) {
  std::string s;
  for (int i : idx) s += events[static_cast<size_t>(i)].title + "|";
  return s;
}

void test_days() {
  const int32_t mon = dayOf(2026, 12, 7), tue = mon + 1, wed = mon + 2;
  std::vector<Event> ev;
  ev.push_back(timedEvent("Lunch", tue, at(12, 0), tue, at(13, 0)));         // 0
  ev.push_back(allDayEvent("Trip", mon, wed));                               // 1
  ev.push_back(timedEvent("Standup", tue, at(9, 0), tue, at(9, 15)));        // 2
  ev.push_back(timedEvent("Late show", mon, at(22, 0), tue, at(0, 0)));      // 3: ends at midnight
  ev.push_back(timedEvent("Night shift", mon, at(23, 0), tue, at(7, 0)));    // 4: over midnight
  ev.push_back(allDayEvent("Birthday", tue, tue));                           // 5
  ev.push_back(timedEvent("Reminder", tue, at(9, 0), tue, at(9, 0)));        // 6: no length
  ev.push_back(timedEvent("Standup 2", tue, at(9, 0), tue, at(9, 15)));      // 7: same as 2, made later
  Event undated;
  undated.title = "Someday";
  ev.push_back(undated);                                                     // 8
  ev.push_back(timedEvent("Midnight", wed, at(0, 0), wed, at(0, 0)));        // 9: no length, at 00:00

  int32_t first = 0, last = 0;
  CHECK(eventDays(ev[3], first, last) && first == mon && last == mon);
  CHECK(eventDays(ev[4], first, last) && first == mon && last == tue);
  CHECK(eventDays(ev[6], first, last) && first == tue && last == tue);
  CHECK(eventDays(ev[9], first, last) && first == wed && last == wed);
  CHECK(eventDays(ev[1], first, last) && first == mon && last == wed);
  CHECK(!eventDays(ev[8], first, last));

  CHECK(titles(ev, eventsOnDay(ev, mon)) == "Trip|Late show|Night shift|");
  // All day first (the one begun earliest first), then by start (the one
  // from the night before first), then end, then the order made.
  CHECK(titles(ev, eventsOnDay(ev, tue)) == "Trip|Birthday|Night shift|Reminder|Standup|Standup 2|Lunch|");
  CHECK(titles(ev, eventsOnDay(ev, wed)) == "Trip|Midnight|");
  CHECK(eventsOnDay(ev, wed + 1).empty() && eventsOnDay(ev, mon - 1).empty());

  // A range: by day, then the day's order; days nothing touches have none.
  const std::vector<EventOnDay> week = eventsInDays(ev, mon - 1, wed + 3);
  std::vector<EventOnDay> want;
  for (int i : eventsOnDay(ev, mon)) want.push_back({mon, i});
  for (int i : eventsOnDay(ev, tue)) want.push_back({tue, i});
  for (int i : eventsOnDay(ev, wed)) want.push_back({wed, i});
  CHECK(week == want);
  // Clipped to the range.
  const std::vector<EventOnDay> one = eventsInDays(ev, wed, wed);
  CHECK(one.size() == 2 && one[0].event == 1 && one[1].event == 9);
  CHECK(eventsInDays(ev, wed + 1, wed + 30).empty());

  // Across a year's end.
  const std::vector<Event> ny = {timedEvent("Party", dayOf(2026, 12, 31), at(20, 0), dayOf(2027, 1, 1), at(2, 0))};
  CHECK(eventsOnDay(ny, dayOf(2027, 1, 1)).size() == 1 && eventsOnDay(ny, dayOf(2027, 1, 2)).empty());
}

// --- EventBook over flash -----------------------------------------------------------

void test_book() {
  idCount = 0;
  store::MemoryFiles files;
  store::Collection c("events", &files, env());
  EventBook book(&c);
  CHECK(book.load().storeOk);
  bool ok = false;
  const uint32_t a = book.save(timedEvent("Dentist", dayOf(2026, 12, 8), at(9, 30), dayOf(2026, 12, 8), at(10, 15)), ok);
  const uint32_t b = book.save(allDayEvent("Trip", dayOf(2026, 12, 28), dayOf(2026, 12, 30)), ok);
  Event undated;
  undated.title = "Someday";
  const uint32_t u = book.save(undated, ok);
  CHECK(a && b && u && ok && book.count() == 3 && book.undatedCount() == 1);
  CHECK(book.onDay(dayOf(2026, 12, 29)) == std::vector<int>{1});
  // An edit is a new revision; deleting one leaves the rest.
  Event e;
  CHECK(book.find(a, e));
  e.note = "Bring the insurance card.";
  CHECK(book.save(e, ok) == a && ok);
  CHECK(book.remove(u) && book.count() == 2 && book.undatedCount() == 0);

  // The next boot reads them back.
  {
    store::Collection again("events", &files, env());
    EventBook back(&again);
    const EventBook::LoadReport r = back.load();
    CHECK(r.storeOk && r.loaded == 2 && r.damaged == 0 && r.undated == 0);
    Event x;
    CHECK(back.find(a, x) && x.note == "Bring the insurance card." && x.start == at(9, 30));
    CHECK(again.at(again.indexOf(a)).rev == 2);
  }

  // A damaged entry is counted and skipped; the rest load. Spoil a byte
  // of the Trip's entry (the second record's; the edit appended later).
  {
    std::vector<uint8_t>& f = files.files[c.fileName()];
    const std::string all = text(f);
    const size_t trip = all.find("start: 2026-12-28");
    CHECK(trip != std::string::npos);
    f[trip] = 'S';
    lines.clear();
    store::Collection again("events", &files, env());
    EventBook back(&again);
    const EventBook::LoadReport r = back.load();
    CHECK(r.storeOk && r.damaged == 1 && r.loaded == 1);
    Event x;
    CHECK(back.find(a, x) && !back.find(b, x));
    CHECK(logged("ui: store load app=events records=1 ") && logged("damaged=1 "));
  }
}

// --- Beside the memos: card copy, snapshot, Restore, Import -----------------------

store::AppRules memoRules() {
  store::AppRules r;
  r.label = "Memos";
  r.one = "memo";
  r.many = "memos";
  r.title = [](std::string_view body) { return std::string(body.substr(0, body.find('\n'))); };
  return r;
}

struct Rig {
  store::MemoryFiles& files;
  FakeCard& fake;
  storage::Card card;
  store::Collection memos, events;
  store::CardCopy copy;
  store::Backups backups;
  EventBook book;
  Rig(store::MemoryFiles& f, FakeCard& c)
      : files(f),
        fake(c),
        card(c, collect),
        memos("memos", &f, env()),
        events("events", &f, env()),
        copy(card, collect),
        backups(copy, env()),
        book(&events) {
    memos.load();
    book.load();
    copy.setStoreId(kStoreId);
  }
  void boot() {
    card.check();
    copy.add(&memos, "Memos");
    copy.add(&events, "Events");
    copy.booted();
    backups.add(&memos, memoRules());
    backups.add(&events, eventRules());
    backups.booted();
    settle();
  }
  void settle() {
    for (int i = 0; i < 40; ++i) {
      copy.service();
      backups.service();
      while (copy.work()) {
      }
    }
  }
  uint32_t save(const Event& e) {
    bool ok;
    const uint32_t id = book.save(e, ok);
    settle();
    return id;
  }
  std::string path(uint32_t id) const { return std::string(kEvents) + "/" + store::cardName(id); }
  std::string cardFile(const std::string& p) const {
    const auto it = fake.files.find(p);
    return it == fake.files.end() ? std::string() : text(it->second);
  }
  void cardWrite(const std::string& name, const std::string& t) { fake.files[std::string(kEvents) + "/" + name] = bytes(t); }
  std::string snapshotFile(uint32_t number, const char* name) const {
    const std::string prefix = std::string(store::kBackupsFolder) + "/";
    for (const std::string& f : fake.folders) {
      uint32_t n = 0;
      if (f.compare(0, prefix.size(), prefix) == 0 && store::parseSnapshotFolderName(f.substr(prefix.size()), n) &&
          n == number)
        return cardFile(f + "/" + name);
    }
    return std::string();
  }
};

void test_card_and_backups() {
  idCount = 0;
  lines.clear();
  store::MemoryFiles files;
  FakeCard fake;
  uint32_t dentist, trip;
  {
    Rig r(files, fake);
    r.boot();
    bool ok;
    r.memos.put(0, 1, "Groceries", {}, "Groceries", ok);
    dentist = r.save(timedEvent("Dentist", dayOf(2026, 12, 8), at(9, 30), dayOf(2026, 12, 8), at(10, 15)));
    trip = r.save(allDayEvent("Trip", dayOf(2026, 12, 28), dayOf(2026, 12, 30)));
    // Each event's file on the card, as its card text.
    CHECK(r.cardFile(r.path(dentist)) == std::string(r.events.cardTextOf(r.events.at(r.events.indexOf(dentist)))));
    CHECK(r.cardFile(r.path(trip)).find("\nstart: 2026-12-28\nend: 2026-12-30\n\nTrip") != std::string::npos);
    CHECK(r.events.pendingCount() == 0 && r.copy.waiting() == 0);
  }
  // The next boot: a snapshot holds the events beside the memos.
  {
    lines.clear();
    Rig r(files, fake);
    r.boot();
    CHECK(r.backups.newest().number == 2);
    const std::string manifest = r.snapshotFile(2, "snapshot.txt");
    CHECK(manifest.find("memos: 1 record\n") != std::string::npos);
    CHECK(manifest.find("events: 2 records\n") != std::string::npos);
    const std::string ev = r.snapshotFile(2, "events.txt");
    CHECK(ev.find("pxos snapshot: events, 2 records\n") == 0);
    CHECK(ev.find("Dentist") != std::string::npos && ev.find("--- end ---") != std::string::npos);

    // Changed and deleted since; Restore brings the snapshot's back.
    Event d;
    CHECK(r.book.find(dentist, d));
    d.start = static_cast<int16_t>(at(11, 0));
    d.end = static_cast<int16_t>(at(11, 30));
    r.save(d);
    CHECK(r.book.remove(trip));
    const uint32_t party = r.save(timedEvent("Party", dayOf(2026, 12, 31), at(20, 0), dayOf(2027, 1, 1), at(1, 0)));
    r.settle();
    r.backups.listSnapshots();
    r.settle();
    CHECK(r.backups.op() == store::Backups::Op::Listed && r.backups.snapshots()[0].records("events") == 2);
    lines.clear();
    r.backups.restore(2, false);
    r.settle();
    const store::Backups::Outcome& o = r.backups.outcome();
    CHECK(r.backups.op() == store::Backups::Op::Done && o.ok);
    CHECK(logged("ui: restore number=2 app=events changed=1 added=1 removed=1 unchanged=0 refused=0 stored=1"));
    CHECK(r.book.find(dentist, d) && d.start == at(9, 30) && d.end == at(10, 15));
    CHECK(r.book.indexOf(trip) == 1 && r.book.indexOf(party) < 0);
    r.backups.dismiss();
    r.settle();
    CHECK(r.events.pendingCount() == 0);
    CHECK(r.cardFile(r.path(party)).empty() && !r.cardFile(r.path(trip)).empty());

    // A snapshot whose events.txt is damaged: Restore changes nothing.
    const std::string folder = std::string(store::kBackupsFolder) + "/";
    for (const std::string& f : fake.folders) {
      uint32_t n = 0;
      if (f.compare(0, folder.size(), folder) == 0 && store::parseSnapshotFolderName(f.substr(folder.size()), n) &&
          n == 2) {
        std::string t = text(fake.files[f + "/events.txt"]);
        const size_t at2 = t.find("start: 2026-12-28");
        t.replace(at2, 6, "start ");  // no longer a field line
        fake.files[f + "/events.txt"] = bytes(t);
      }
    }
    r.backups.listSnapshots();
    r.settle();
    lines.clear();
    r.backups.restore(2, false);
    r.settle();
    CHECK(!r.backups.outcome().ok && std::strcmp(r.backups.outcome().failed, "read") == 0);
    CHECK(logged("ui: restore number=2 failed=read app=events damaged=1"));
    CHECK(r.book.count() == 2);
    r.backups.dismiss();
  }
  // Import: an event edited on a computer, a new file in our form, a file
  // with no header, and one whose start does not read.
  {
    Rig r(files, fake);
    r.boot();
    std::string dent = r.cardFile(r.path(dentist));
    const std::string was = "start: 2026-12-08 09:30\nend: 2026-12-08 10:15";
    const size_t s = dent.find(was);
    CHECK(s != std::string::npos);
    dent.replace(s, was.size(), "start: 2026-12-09 14:00\nend: 15:00");
    r.cardWrite(store::cardName(dentist), dent + "\r\n");
    r.cardWrite("concert.txt", "start: 2027-01-15 19:30\nend: 2027-01-15 22:00\n\nConcert\n\nRow F");
    r.cardWrite("ideas.txt", "Plan the garden\nSeeds in March");
    r.cardWrite("vague.txt", "start: next tuesday\n\nCoffee with Sam");
    r.backups.scanImport();
    r.settle();
    CHECK(r.backups.op() == store::Backups::Op::Scanned);
    CHECK(r.backups.importChanged() == 1 && r.backups.importAdded() == 3);
    lines.clear();
    r.backups.runImport();
    r.settle();
    CHECK(r.backups.outcome().ok && r.backups.outcome().changed == 1 && r.backups.outcome().added == 3);
    Event d;
    CHECK(r.book.find(dentist, d) && d.day == dayOf(2026, 12, 9) && d.start == at(14, 0) && d.end == at(15, 0));
    // In the stored form, written back to the card.
    CHECK(r.cardFile(r.path(dentist)).find("start: 2026-12-09 14:00\nend: 2026-12-09 15:00\n") != std::string::npos);
    int concert = -1, ideas = -1, vague = -1;
    for (size_t i = 0; i < r.book.all().size(); ++i) {
      const Event& e = r.book.all()[i];
      if (e.title == "Concert") concert = static_cast<int>(i);
      if (e.title == "Plan the garden") ideas = static_cast<int>(i);
      if (e.title == "Coffee with Sam") vague = static_cast<int>(i);
    }
    CHECK(concert >= 0 && ideas >= 0 && vague >= 0);
    CHECK(r.book.onDay(dayOf(2027, 1, 15)) == std::vector<int>{concert});
    CHECK(!r.book.all()[static_cast<size_t>(ideas)].dated() && r.book.all()[static_cast<size_t>(ideas)].note == "Seeds in March");
    // The undated one keeps its line, on the card too, for a person to fix.
    const Event& v = r.book.all()[static_cast<size_t>(vague)];
    CHECK(!v.dated() && r.book.undatedCount() == 2);
    CHECK(r.cardFile(r.path(v.id)).find("\nstart: next tuesday\n\nCoffee with Sam") != std::string::npos);
    r.backups.dismiss();
  }
  CHECK(fake.outsideCalls == 0);
}

// --- What a year of events costs ------------------------------------------------------

void time_a_year() {
  // Four events a weekday, an all-day one a week: about 1,100.
  std::vector<Event> ev;
  const int32_t jan1 = dayOf(2026, 1, 1);
  for (int32_t d = jan1; d < jan1 + 365; ++d) {
    if (weekdayOf(fromSeconds(static_cast<int64_t>(d) * 86400)) % 6 == 0) continue;  // Sunday, Saturday
    for (int k = 0; k < 4; ++k) ev.push_back(timedEvent("Meeting", d, at(9 + 2 * k, 0), d, at(10 + 2 * k, 0)));
    if ((d - jan1) % 7 == 0) ev.push_back(allDayEvent("Week", d, d + 2));
  }
  using clk = std::chrono::steady_clock;
  const auto t0 = clk::now();
  size_t n = 0;
  for (int32_t d = jan1; d < jan1 + 365; ++d) n += eventsOnDay(ev, d).size();
  const auto t1 = clk::now();
  size_t w = 0;
  for (int32_t d = jan1; d < jan1 + 364; d += 7) w += eventsInDays(ev, d, d + 6).size();
  const auto t2 = clk::now();
  // Parsing every event from the store, as EventBook::all() does after a change.
  store::Collection c("events", nullptr, env());
  bool ok;
  for (const Event& e : ev) c.put(0, 1, e.title, eventFields(e), eventBody(e), ok);
  const auto t3 = clk::now();
  EventBook book(&c);
  const size_t parsed = book.all().size();
  const auto t4 = clk::now();
  const auto us = [](clk::duration d) { return static_cast<long>(std::chrono::duration_cast<std::chrono::microseconds>(d).count()); };
  std::printf("A year of %zu events (host, sanitizers on): a day %ld us, a week %ld us, all() %ld us; hits %zu, %zu, %zu\n",
              ev.size(), us(t1 - t0) / 365, us(t2 - t1) / 52, us(t4 - t3), n, w, parsed);
  CHECK(parsed == ev.size() && w <= n && n > ev.size());
}

}  // namespace

int main() {
  test_formats();
  test_record();
  test_normalise();
  test_days();
  test_book();
  test_card_and_backups();
  time_a_year();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
