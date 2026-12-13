// Datebook's host tests (src/ui/app_datebook.cpp, the Day view's rows in
// src/ui/datebook.h), a part of test_ui.cpp kept in a file of its own:
// included there, after the helpers it uses (Rig, MemoRig, TestStore,
// keyOf, and dayOf from test_ui_tasks.h). Placeholder events only, from the
// design's illustration week (page "Datebook": 30 November to 6 December
// 2026, today Saturday the 5th).
#pragma once

namespace {

// Saturday 5 December 2026, 9:41, as the design is drawn.
Settings onSaturday() {
  Settings s = testDefaults();
  s.clockSeconds = toSeconds({2026, 12, 5, 9, 41, 0});
  return s;
}

Event timedAt(const char* title, int32_t day, int h, int m, int eh, int em, const char* note = "") {
  Event e = timedEvent(title, day, h * 60 + m, eh * 60 + em >= h * 60 + m ? day : day + 1, eh * 60 + em);
  e.note = note;
  return e;
}

// The design's week, and a few more for the week after and the month.
std::vector<Event> designEvents() {
  const int32_t mon = dayOf(2026, 11, 30), thu = dayOf(2026, 12, 3), fri = dayOf(2026, 12, 4),
                sat = dayOf(2026, 12, 5);
  return {
      timedAt("Team stand-up", mon, 9, 0, 9, 15),
      timedAt("Yoga", mon, 18, 30, 19, 30),
      timedAt("Lunch with Jo", mon + 1, 13, 0, 14, 0),
      allDayEvent("Office closed for training", thu, thu),
      allDayEvent("Jo's birthday", thu, thu),
      timedAt("Gym", thu, 7, 0, 8, 0),
      timedAt("Call the plumber", thu, 8, 30, 9, 0),
      timedAt("Dentist check-up", thu, 9, 0, 9, 45),
      timedAt("Write the report", thu, 10, 0, 12, 0),
      timedAt("Lunch with Sam", thu, 12, 0, 13, 0),
      timedAt("Pick up the dry cleaning on the way home", thu, 14, 0, 14, 30),
      timedAt("Book club call", thu, 14, 30, 15, 30),
      timedAt("Piano lesson", thu, 16, 0, 17, 0),
      timedAt("Cook for six", thu, 17, 30, 19, 0),
      timedAt("Dinner guests", thu, 19, 0, 22, 0),
      timedAt("Call home", thu, 22, 0, 22, 30),
      timedAt("Team planning", fri, 10, 0, 12, 0),
      timedAt("Call with the bank", fri, 11, 0, 12, 0),
      timedAt("Parents' evening at the primary school, hall B", fri, 14, 0, 16, 0),
      timedAt("Collect the parcel", fri, 14, 0, 14, 30),
      allDayEvent("Library books due", sat, sat),
      timedAt("Swim at the leisure centre", sat, 9, 0, 10, 0),
      timedAt("Lunch with Alex", sat, 12, 30, 13, 30, "Ask about the trip in March.\nBring the book back."),
      timedAt("Haircut", sat, 15, 0, 16, 0),
      timedAt("Film club", sat, 19, 0, 21, 30),
      timedAt("Team stand-up", sat + 2, 9, 0, 9, 15),
      timedAt("Choir practice", sat + 3, 18, 0, 19, 30),
      timedAt("Dentist follow-up", dayOf(2026, 12, 17), 9, 0, 9, 30),
      timedAt("Lunch with Jo", dayOf(2026, 12, 17), 13, 0, 14, 0),
      timedAt("Carol concert", dayOf(2026, 12, 17), 18, 0, 20, 0),
      allDayEvent("Holidays", dayOf(2026, 12, 24), dayOf(2026, 12, 26)),
      allDayEvent("Trip to the coast", dayOf(2026, 12, 28), dayOf(2026, 12, 30)),
  };
}

void seedEvents(TestStore& store, const std::vector<Event>& events) {
  EventBook b(&store.events);
  b.load();
  for (const Event& e : events) {
    bool stored = true;
    b.save(e, stored);
  }
}

// The Day view's rows, as App::dayGeom() lays them out.
int dayTop() { return lay().titleH() + lay().px(5); }
int dayRowH() { return lay().tapH(44); }
// Row `row` of the first page, after `allDay` all-day rows and their rule.
int dayRowY(int row, int allDay) { return dayTop() + row * dayRowH() + (allDay > 0 && row >= allDay ? 4 : 0) + dayRowH() / 2; }
// The row of the slot at `minute` (an empty hour, or an event's), on the
// first page.
int slotRow(const std::vector<DaySlot>& slots, int minute, int event = -3) {
  for (size_t i = 0; i < slots.size(); ++i)
    if (slots[i].minute == minute && (event == -3 || slots[i].event == event)) return static_cast<int>(i);
  return -1;
}
int allDayRows(const std::vector<DaySlot>& slots) {
  int n = 0;
  while (n < static_cast<int>(slots.size()) && slots[static_cast<size_t>(n)].allDay()) ++n;
  return n;
}
void openDatebookApp(Rig& r) {
  r.tap(kCell(2), kRow(0));
  r.after();
}
// The top of the lower-left buttons (New, the views), in the area.
int buttonTopY(Rig& r) { return r.app.lowerLeftButtonAt(0).y; }
// Previous (0) and next (1) at the title row's right end, upright.
Point arrowAt(int i) { return {480 - (2 - i) * 44 + 22, lay().titleBandH() / 2}; }
Refresh tapArrow(Rig& r, int i) { return r.tap(arrowAt(i).x, arrowAt(i).y); }
// The Week view's grid, as App::weekGeom() lays it out upright for the
// hours `first` to `last` under an all-day strip of `rows` rows (none: no
// strip): the middle of day `col`'s column at `minute`. The hours' labels
// down its left are as wide as the widest of the day's on the App's clock
// ("12p", "20:00"); the columns run to the area's right edge, the last
// taking what is left over; the grid's foot is 8 px of paper above the
// buttons.
int weekStripTop() { return lay().titleH() + 2 + std::max(kTouchMin, fonts::family(testFamily).bold->lineHeight + 8) + 2; }
int weekGridTop(int rows) { return weekStripTop() + (rows > 0 ? rows * 12 + 2 : 0) + 6; }
int weekGridBottom(Rig& r) { return buttonTopY(r) - 9; }
Point weekPoint(Rig& r, int col, int minute, int first, int last, int rows = 2) {
  const LineLayout l = lay();
  int labelsW = 0;
  for (int h = 0; h < 24; ++h) {
    char label[8];
    formatHour(h, r.app.timeFormat(), label, sizeof(label));
    labelsW = std::max(labelsW, Surface::textWidth(*fonts::family(FontFamily::Compact).standard, label));
  }
  const int timeRight = labelsW + l.px(4);
  const int x0 = timeRight + l.px(6), colW = (480 - x0) / 7;
  const int w = col == 6 ? 480 - x0 - 6 * colW : colW;
  const int gridTop = weekGridTop(rows), gridBottom = weekGridBottom(r);
  return {x0 + col * colW + w / 2, gridTop + (minute - first * 60) * (gridBottom - gridTop) / ((last - first) * 60)};
}
// A day's heading in the Week view.
Point weekHeading(Rig& r, int col) {
  return {weekPoint(r, col, 8 * 60, 8, 20).x, lay().titleH() + 2 + std::max(kTouchMin, fonts::family(testFamily).bold->lineHeight + 8) / 2};
}

// An event of the Mac's own calendars, as the Mac sends it (outside.rs):
// its card text. Placeholder data only.
store::Text outsideCard(uint32_t id, const std::string& start, const std::string& end, const std::string& title,
                        const std::string& place = "") {
  store::Fields fields;
  fields.push_back({store::Text("start"), store::Text(start)});
  fields.push_back({store::Text("end"), store::Text(end)});
  if (!place.empty()) fields.push_back({store::Text("location"), store::Text(place)});
  char head[80];
  std::snprintf(head, sizeof(head), "id: %08lx\nv: 1\nrev: 1\nhash: %016llx\n", static_cast<unsigned long>(id),
                static_cast<unsigned long long>(store::contentHash(fields, title)));
  store::Text t(head);
  for (const store::Field& f : fields) {
    t += f.key;
    t += ": ";
    t += f.value;
    t += "\n";
  }
  t += "\n";
  t += title;
  return t;
}

store::OutsideCalendar outsideCal(uint32_t id, const char* name, std::vector<store::Text> events) {
  store::OutsideCalendar c;
  c.id = id;
  c.name = name;
  c.events = std::move(events);
  c.state = store::outsideCalendarState(c);
  return c;
}

// Two of the Mac's calendars over the design's week, and one far ahead.
void seedOutside(store::OutsideStore& o) {
  o.replace({outsideCal(0x1a2b3c4d, "Work",
                        {outsideCard(0x101, "2026-12-04 07:30", "2026-12-04 09:00", "Flight to Lyon"),
                         outsideCard(0x102, "2026-12-05 11:00", "2026-12-05 11:30", "Design review", "Room 4"),
                         outsideCard(0x103, "2026-12-07", "2026-12-08", "Conference"),
                         outsideCard(0x104, "2027-05-20 10:00", "2027-05-20 11:00", "Quarterly review")}),
             outsideCal(0x2b3c4d5e, "Home", {outsideCard(0x201, "2026-12-05 17:00", "2026-12-05 18:30", "Football")})});
}

}  // namespace

// The Day view's rows (datebook.h): hours from Day starts to Day ends,
// earlier and later when an event is; an event at its own time; the longer
// first at the same time; bars side by side where events overlap.
void test_datebook_day_slots() {
  const std::vector<Event> ev = designEvents();
  const int32_t thu = dayOf(2026, 12, 3), fri = dayOf(2026, 12, 4), sat = dayOf(2026, 12, 5),
                sun = dayOf(2026, 12, 6);
  // An empty day: 8:00 to 20:00, thirteen rows.
  std::vector<DaySlot> s = daySlots(ev, sun, 8, 20);
  CHECK(s.size() == 13 && s.front().minute == 8 * 60 && s.back().minute == 20 * 60 && s.front().event == -1);
  // Saturday: the all-day event first; 12:30 has a row of its own after
  // 12:00 and stands in 13:00's place, which it runs across; 9:00 shows
  // Swim, not an empty hour; Film club runs to 21:30, so the day ends at
  // 21:00.
  s = daySlots(ev, sat, 8, 20);
  CHECK(allDayRows(s) == 1 && s.front().minute == -1);
  CHECK(slotRow(s, 9 * 60, -1) < 0 && slotRow(s, 9 * 60) >= 0 && s[static_cast<size_t>(slotRow(s, 9 * 60))].event >= 0);
  const int lunch = slotRow(s, 12 * 60 + 30);
  CHECK(lunch == slotRow(s, 12 * 60) + 1 && slotRow(s, 13 * 60) < 0 && slotRow(s, 14 * 60) == lunch + 1);
  CHECK(s[static_cast<size_t>(lunch)].lastRow == lunch);
  CHECK(s.back().minute == 21 * 60);
  // Thursday: Gym at 7:00 starts the day early; Dinner guests to 22:00
  // and Call home at 22:00 end it at 22:00.
  s = daySlots(ev, thu, 8, 20);
  CHECK(allDayRows(s) == 2 && s[2].minute == 7 * 60 && s.back().minute == 22 * 60);
  // Friday: two at 14:00, the longer first, side by side.
  s = daySlots(ev, fri, 8, 20);
  const int two = slotRow(s, 14 * 60);
  CHECK(s[static_cast<size_t>(two)].minute == s[static_cast<size_t>(two + 1)].minute);
  CHECK(ev[static_cast<size_t>(s[static_cast<size_t>(two)].event)].title.rfind("Parents", 0) == 0);
  CHECK(s[static_cast<size_t>(two)].lane == 0 && s[static_cast<size_t>(two + 1)].lane == 1);
  // Team planning 10 to 12 and the bank 11 to 12 overlap: lanes 0 and 1;
  // the first reaches the 11:00 row.
  const int planning = slotRow(s, 10 * 60), bank = slotRow(s, 11 * 60);
  CHECK(s[static_cast<size_t>(planning)].lane == 0 && s[static_cast<size_t>(bank)].lane == 1);
  CHECK(s[static_cast<size_t>(planning)].lastRow == bank);
  // A night across midnight: on its second day from 0:00.
  std::vector<Event> night = {timedEvent("Night train", sun, 22 * 60, sun + 1, 6 * 60 + 45)};
  s = daySlots(night, sun + 1, 8, 20);
  CHECK(s.front().minute == 0 && s.front().event == 0 && s[static_cast<size_t>(s.front().lastRow)].minute == 6 * 60);
  // The event being typed takes a row as an event would.
  const Event pending = timedEvent("", sun, 10 * 60 + 15, sun, 11 * 60 + 15);
  s = daySlots(ev, sun, 8, 20, &pending);
  CHECK(slotRow(s, 10 * 60 + 15, kPendingEvent) == slotRow(s, 10 * 60) + 1);
}

// Day, Week and Month (design page "Datebook", rows 1a, 1b, 2a, 2c, 3a and
// 3c): the views, the strip, Up and Down across pages, days, weeks and
// months, and a day opened from the week and the month.
void test_datebook_views() {
  test_datebook_day_slots();
  // With no events, on the tests' Sunday 29 November: the simulator's
  // first screen of ui-datebook, byte for byte (sim_test.sh).
  {
    Rig e;
    openDatebookApp(e);
    CHECK(e.at("screen=datebook:day:2026-11-29 page=1/1 overlay=none"));
    renderBoth(e.app, e.t, "datebook-empty");
  }
  TestStore store;
  seedEvents(store, designEvents());
  Rig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  CHECK(logged("ui: open app=Datebook"));
  // Two pages: an all-day event and 8:00 to 21:00 are more rows than a page.
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=none"));
  renderBoth(r.app, r.t, "datebook-day");
  // Next, at the title row's right: Sunday, nothing planned, its empty
  // hours.
  CHECK(tapArrow(r, 1) == Refresh::Fast);
  CHECK(logged("ui: datebook page view=day day=2026-12-06 page=1/1 from=arrow"));
  CHECK(r.at("screen=datebook:day:2026-12-06 page=1/1"));
  renderBoth(r.app, r.t, "datebook-day-empty");
  // Previous twice: Friday, overlaps.
  tapArrow(r, 0);
  tapArrow(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-04 page=1/2"));
  renderBoth(r.app, r.t, "datebook-day-overlaps");
  // Thursday is taller than a page: Down turns to its second page, then
  // to Friday; Up from Friday goes back to Thursday's last page. The
  // arrows move a day whatever the page: from Thursday's first page,
  // Next is Friday's first.
  tapArrow(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-03 page=1/2"));
  CHECK(tapArrow(r, 1) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-04 page=1/2"));
  tapArrow(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-03 page=1/2"));
  renderBoth(r.app, r.t, "datebook-day-busy-1");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-03 page=2/2"));
  CHECK(logged("ui: datebook page view=day day=2026-12-03 page=2/2 from=key"));
  renderBoth(r.app, r.t, "datebook-day-busy-2");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-04 page=1/2"));
  CHECK(r.tap(kBarUp, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-03 page=2/2"));
  // The scroll bar's arrow does what Down does. The bar ends above the
  // rule over Datebook's buttons, so its arrow is the strip's last 28 px.
  const Rect strip = r.app.scrollStrip();
  CHECK(strip.bottom() < buttonTopY(r) - 9);
  CHECK(r.tap(strip.right() - 14, strip.bottom() - 14) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-04"));

  // The week, from the view buttons.
  CHECK(tapLowerLeft(r, 2) == Refresh::Fast);
  CHECK(logged("ui: datebook view=week"));
  CHECK(r.at("screen=datebook:week:2026-12-04 page=1/1"));  // the day last shown
  renderBoth(r.app, r.t, "datebook-week");
  CHECK(r.tap(kBarDown, kBarY) == Refresh::Fast);
  CHECK(r.at("screen=datebook:week:2026-12-11"));
  renderBoth(r.app, r.t, "datebook-week-next");
  CHECK(tapArrow(r, 0) == Refresh::Fast);  // previous: a week back
  CHECK(r.at("screen=datebook:week:2026-12-04"));
  // The week runs 7:00 (Thursday's Gym) to 22:00 (Dinner guests). A bar
  // tapped shows its day, time and title over the headings: Swim, Saturday
  // 9:00; a second tap opens its day, on the page that holds it.
  const Point swim = weekPoint(r, 5, 9 * 60 + 30, 7, 22);
  CHECK(r.tap(swim.x, swim.y) == Refresh::Fast);
  CHECK(logged("ui: datebook week shows id=") && logged(" day=2026-12-05"));
  CHECK(r.at("screen=datebook:week:2026-12-04"));
  renderBoth(r.app, r.t, "datebook-week-shown");
  // Another tap elsewhere puts it away; the first tap again shows it.
  CHECK(r.tap(swim.x, weekPoint(r, 5, 17 * 60, 7, 22).y) == Refresh::Fast);
  CHECK(r.at("screen=datebook:week:2026-12-04"));
  r.tap(swim.x, swim.y);
  CHECK(r.tap(swim.x, swim.y) == Refresh::Fast);
  CHECK(logged("ui: datebook show view=day day=2026-12-05 why=week_bar"));
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2"));
  // A day's heading opens that day.
  tapLowerLeft(r, 2);
  CHECK(r.tap(weekHeading(r, 1).x, weekHeading(r, 1).y) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-01"));

  // The month: six weeks, marks, today and the day last shown.
  CHECK(tapLowerLeft(r, 3) == Refresh::Fast);
  CHECK(r.at("screen=datebook:month:2026-12-01"));
  r.tap(kBarDown, kBarY);
  CHECK(r.at("screen=datebook:month:2027-01-01"));
  CHECK(tapArrow(r, 0) == Refresh::Fast);
  CHECK(r.at("screen=datebook:month:2026-12-01"));
  renderBoth(r.app, r.t, "datebook-month");
  // The 17th, a Thursday, in the grid's third week: its Day view.
  const int cellW = (480 - 4) / 7, gridTop = lay().titleH() + lay().px(34);
  const int cellH = (buttonTopY(r) - lay().px(8) - gridTop) / 6;
  CHECK(r.tap(2 + 3 * cellW + cellW / 2, gridTop + 2 * cellH + cellH / 2) == Refresh::Fast);
  CHECK(logged("ui: datebook show view=day day=2026-12-17 why=month"));
  renderBoth(r.app, r.t, "datebook-day-from-month");
  // Another month's day is blank and takes no tap: 30 November.
  tapLowerLeft(r, 3);
  CHECK(r.tap(2 + cellW / 2, gridTop + cellH / 2) == Refresh::None);
}

// Typing a title in place (row 4): an empty hour tapped starts an event
// there, an hour long, with the keyboard; Return saves it; an empty title
// throws it away; New starts one at the next free hour.
void test_datebook_typing() {
  TestStore store;
  seedEvents(store, designEvents());
  MemoRig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  const int32_t sat = dayOf(2026, 12, 5);
  EventBook book(&store.events);
  book.load();
  const std::vector<DaySlot> slots = daySlots(book.all(), sat, 8, 20);
  const int row = slotRow(slots, 10 * 60);
  CHECK(r.tap(300, dayRowY(row, allDayRows(slots))) == Refresh::Fast);
  CHECK(logged("ui: event new day=2026-12-05 time=10:00"));
  CHECK(r.at("screen=datebook:day:2026-12-05") && r.where().find("kb=") != std::string::npos);
  r.type("coffee with pat");
  renderBoth(r.app, r.t, "datebook-typing");
  CHECK(r.press(kReturn) == Refresh::Fast);
  CHECK(logged("ui: event saved") && logged("why=return"));
  book.load();
  bool found = false;
  for (const Event& e : book.all())
    if (e.title == "coffee with pat") {
      found = true;
      CHECK(e.day == sat && e.start == 10 * 60 && e.endDay == sat && e.end == 11 * 60);
    }
  CHECK(found);
  // A new one left empty is thrown away.
  const int count = book.count();
  r.tap(300, dayRowY(slotRow(daySlots(book.all(), sat, 8, 20), 11 * 60), 1));
  CHECK(logged("ui: event new day=2026-12-05 time=11:00"));
  r.tap(kBarKeyboard, kBarY);
  CHECK(logged("ui: event discarded id=new reason=empty why=keyboard"));
  book.load();
  CHECK(book.count() == count);
  // New: the next free hour after the clock (9:41) on today: 11:00.
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);
  CHECK(logged("ui: event new day=2026-12-05 time=11:00 page=") && logged(" why=new"));
  r.type("call mum");
  r.tap(kBarKeyboard, kBarY);
  CHECK(logged("ui: event saved id=") && logged("why=keyboard"));
  // Typing into an event's title: the tap puts the cursor in it.
  book.load();
  const std::vector<DaySlot> again = daySlots(book.all(), sat, 8, 20);
  const int haircut = slotRow(again, 15 * 60);
  CHECK(r.tap(480 - 40, dayRowY(haircut, 1)) == Refresh::Fast);
  CHECK(logged("ui: event edit id="));
  r.type("s");
  r.press(kReturn);
  book.load();
  bool edited = false;
  for (const Event& e : book.all()) edited |= e.title == "Haircuts";
  CHECK(edited);
}

// Event Details, Event Time, the note and Delete (row 4).
void test_datebook_details() {
  TestStore store;
  seedEvents(store, designEvents());
  MemoRig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  const int32_t sat = dayOf(2026, 12, 5);
  EventBook book(&store.events);
  book.load();
  std::vector<DaySlot> slots = daySlots(book.all(), sat, 8, 20);
  // The 9:00 time tapped: Details for Swim.
  CHECK(r.tap(40, dayRowY(slotRow(slots, 9 * 60), 1)) == Refresh::Fast);
  CHECK(logged("ui: dialog open name=event_details"));
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=event_details"));
  renderBoth(r.app, r.t, "datebook-details");
  // Time: Event Time, Start chosen. End, then its hour up twice: 9:00 to
  // 12:00. Start's hour up: the length is kept, 10:00 to 13:00.
  CHECK(tapRow(r, 1) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=event_time"));
  renderBoth(r.app, r.t, "datebook-event-time");
  tapRow(r, 1);  // End
  tapRow(r, 5);  // Up
  tapRow(r, 5);
  tapRow(r, 0);  // Start
  tapRow(r, 5);
  renderBoth(r.app, r.t, "datebook-event-time-moved");
  // End before Start ends the next day: End's hour down to 9:00.
  tapRow(r, 1);
  for (int i = 0; i < 4; ++i) tapRow(r, 6);
  renderBoth(r.app, r.t, "datebook-event-time-next-day");
  CHECK(tapButton(r, 0) == Refresh::Fast);
  CHECK(logged("ui: event time 10:00 – 9:00 Sun"));
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=event_details"));
  // All day: the fields hold days. Ends three days on: Saturday to Tuesday.
  tapRow(r, 1);
  tapRow(r, 7);
  CHECK(logged("ui: event time all_day=1"));
  tapRow(r, 1);
  for (int i = 0; i < 3; ++i) tapRow(r, 5);
  renderBoth(r.app, r.t, "datebook-event-time-all-day");
  tapButton(r, 0);
  CHECK(tapButton(r, 0) == Refresh::Fast);  // Details' OK
  CHECK(logged("ui: dialog ok name=event_details") && logged("changed=1"));
  book.load();
  bool swim = false;
  for (const Event& e : book.all())
    if (e.title == "Swim at the leisure centre") swim = e.allDay() && e.day == sat && e.endDay == sat + 3;
  CHECK(swim);
  renderBoth(r.app, r.t, "datebook-day-after-details");
  // The date: Set Date as Event Date; the event moves, days and all.
  slots = daySlots(book.all(), sat, 8, 20);
  r.tap(40, dayRowY(1, 2));  // Swim, now the second all-day row
  CHECK(over(r, "event_details"));
  tapRow(r, 0);
  CHECK(logged("ui: dialog open name=event_date"));
  renderBoth(r.app, r.t, "datebook-event-date");
  tapButton(r, 1);  // Cancel: back to Details
  CHECK(over(r, "event_details"));
  // The note: the memo editor, its event's title in the title row.
  CHECK(tapRow(r, 2) == Refresh::Fast);
  CHECK(r.at("screen=event_note"));
  r.type("towel");
  renderBoth(r.app, r.t, "datebook-note-typing");
  CHECK(tapLowerLeft(r, 0) == Refresh::Fast);  // Done: back to Details
  CHECK(over(r, "event_details"));
  tapButton(r, 1);
  book.load();
  bool noted = false;
  for (const Event& e : book.all()) noted |= e.note == "Towel" || e.note == "towel";
  CHECK(noted);
  // Lunch with Alex's note mark opens its note.
  slots = daySlots(book.all(), sat, 8, 20);
  r.tap(480 - 40, dayRowY(slotRow(slots, 12 * 60 + 30), allDayRows(slots)));
  CHECK(r.at("screen=event_note page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "datebook-note");
  tapLowerLeft(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-05"));
  // Delete…: asked, and gone.
  r.tap(40, dayRowY(slotRow(slots, 15 * 60), allDayRows(slots)));
  CHECK(tapButton(r, 2) == Refresh::Fast);
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=confirm_delete"));
  renderBoth(r.app, r.t, "datebook-delete");
  const int before = book.count();
  CHECK(tapButton(r, 0) != Refresh::None);
  CHECK(logged("ui: event deleted"));
  book.load();
  CHECK(book.count() == before - 1);
  // The Record menu names Delete Event… once one is chosen.
  r.tap(30, 20);
  CHECK(over(r, "menu"));
  renderBoth(r.app, r.t, "datebook-menu");
  CHECK(tapMenu(r, 0) != Refresh::None);  // New Event
  CHECK(logged("ui: menu item=\"New Event\""));
}

// Go to Date with Today (row 3c), Go to Today, and Datebook Preferences'
// Day starts.
void test_datebook_go_to_and_prefs() {
  TestStore store;
  seedEvents(store, designEvents());
  Rig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  r.tap(30, 20);
  r.tap(200, 30);  // Options
  CHECK(logged("ui: menu open title=Options") || over(r, "menu"));
  CHECK(tapMenu(r, 1) != Refresh::None);  // Go to Date…
  CHECK(logged("ui: dialog open name=go_to_date"));
  renderBoth(r.app, r.t, "datebook-go-to-date");
  tapButton(r, 0);  // OK on the day shown: nothing moves
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=none"));
  // Up on the month, then OK: 5 January, the year as it was, as Set
  // Date steps each field on its own.
  r.tap(30, 20);
  r.tap(200, 30);
  tapMenu(r, 1);
  r.tap(128 + 52, 452);  // the month
  r.tap(420, 415);       // Up
  CHECK(tapButton(r, 0) != Refresh::None);
  CHECK(r.at("screen=datebook:day:2026-01-05"));
  // Today goes straight there.
  r.tap(30, 20);
  r.tap(200, 30);
  tapMenu(r, 1);
  CHECK(tapButton(r, 2) != Refresh::None);
  CHECK(logged("ui: go_to_date 2026-12-05 why=today"));
  CHECK(r.at("screen=datebook:day:2026-12-05"));
  // Go to Today from another day.
  tapArrow(r, 0);
  r.tap(30, 20);
  r.tap(200, 30);
  CHECK(tapMenu(r, 0) != Refresh::None);
  CHECK(r.at("screen=datebook:day:2026-12-05"));
  // Preferences: Font, Day starts, Day ends.
  r.tap(30, 20);
  r.tap(200, 30);
  CHECK(tapMenu(r, 2) != Refresh::None);
  CHECK(over(r, "app_prefs"));
  renderBoth(r.app, r.t, "datebook-prefs");
  tapButton(r, 1);
  AppPrefs p = r.app.appPrefs();
  p.set(p.find("datebook"), kDatebookPrefDayStarts, 2);  // 6:00
  r.app.setAppPrefs(p);
  tapArrow(r, 1);  // Sunday: 6:00 to 20:00, two pages
  CHECK(r.at("screen=datebook:day:2026-12-06 page=1/2"));
  CHECK(appPrefsText(r.app.appPrefs()).find("datebook-day-starts: 6:00") != std::string::npos);
}

// Turned: the Week view's grid wider and shorter; Day and Month turned; and
// where Datebook was left, through a deep sleep.
void test_datebook_turned_and_state() {
  TestStore store;
  seedEvents(store, designEvents());
  {
    Settings turnedSat = onSaturday();
    turnedSat.orientation = Orientation::RightEdgeUp;
    Rig t(turnedSat, &store, nullptr);
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 2 * 115 + 57, 56 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=datebook:day:2026-12-05"));
    renderBoth(t.app, t.t, "turned-datebook-day");
    tapLowerLeft(t, 2);
    CHECK(t.at("screen=datebook:week:2026-12-05"));
    renderBoth(t.app, t.t, "turned-datebook-week");
    tapLowerLeft(t, 3);
    renderBoth(t.app, t.t, "turned-datebook-month");
  }
  Rig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  tapLowerLeft(r, 2);
  r.tap(kBarDown, kBarY);
  CHECK(r.at("screen=datebook:week:2026-12-12"));
  r.app.sleep(r.t, 80);
  CHECK(logged("ui: app state save app=datebook view=week day=2026-12-12 note=00000000"));
  const ResumeState rs = r.app.resumeState(r.t);
  CHECK(rs.screen == 14);
  Rig b(onSaturday(), &store, nullptr);
  b.app.setAppPrefs(r.app.appPrefs());
  b.app.restore(rs, b.t, rs.clockMs);
  CHECK(b.at("screen=datebook:week:2026-12-12"));
  // From the launcher it opens on today, in the view it was left in.
  b.key(Key::BottomButton);
  openDatebookApp(b);
  CHECK(b.at("screen=datebook:week:2026-12-05"));
}

// The events are the App's from boot, whether Datebook is opened or not:
// the whole-device backup a sync sends (Backups::snapshotFiles, as
// main.cpp's syncBackupFiles makes it) holds them when Datebook has not
// been opened since the boot.
void test_datebook_backup_without_opening() {
  TestStore store;
  seedEvents(store, designEvents());
  // A fresh collection over the same flash, as a restart reads it.
  TestStore booted;
  booted.files.files = store.files.files;
  TestStorage st(fake_card::Mode::Fat32, &booted);
  Rig r(onSaturday(), &booted, &st);
  st.boot();
  CHECK(r.at("screen=launcher"));
  CHECK(booted.events.count() == 32);
  const store::SnapshotFiles f = st.snapshots.snapshotFiles(0x5eed0001, 0, true);
  bool found = false;
  for (const auto& [name, text] : f.files)
    if (name == "events.txt") found = text.find("Swim at the leisure centre") != store::Text::npos;
  CHECK(found);
  bool counted = false;
  for (const auto& a : f.apps)
    if (a.name == "events") counted = a.records == 32;
  CHECK(counted);
}

// A busy week in the grid: three at once (each later one over the one
// before), an early start and a late end that stretch the scale, a night
// across midnight, a multi-day all-day event marked across its days, and
// three all-day events on a day (three rows). Upright and turned.
void test_datebook_week_busy() {
  const int32_t mon = dayOf(2026, 12, 14);
  std::vector<Event> ev = {
      timedAt("Early train", mon, 5, 30, 7, 0),
      timedAt("Review", mon, 9, 0, 11, 0),
      timedAt("Call", mon, 9, 30, 10, 0),
      timedAt("Standup", mon, 9, 45, 10, 15),
      timedEvent("Night shift", mon + 2, 22 * 60, mon + 3, 6 * 60),
      allDayEvent("Conference", mon + 1, mon + 3),
      allDayEvent("Bins out", mon + 4, mon + 4),
      allDayEvent("Market", mon + 4, mon + 4),
      allDayEvent("Jo away", mon + 4, mon + 4),
      timedAt("Dinner", mon + 4, 19, 0, 23, 30),
      timedAt("Swim", mon + 5, 8, 0, 9, 0),
      timedAt("Gym", mon + 6, 12, 0, 13, 0),
  };
  TestStore store;
  seedEvents(store, ev);
  Settings s = onSaturday();
  Rig r(s, &store, nullptr);
  openDatebookApp(r);
  tapLowerLeft(r, 2);
  tapArrow(r, 1);
  tapArrow(r, 1);
  CHECK(r.at("screen=datebook:week:2026-12-19"));
  renderBoth(r.app, r.t, "datebook-week-busy");
  // A tap on the strip, here on the conference's mark, opens it.
  const Point mark = {weekPoint(r, 2, 0, 0, 24, 3).x, weekStripTop() + 4};
  CHECK(r.tap(mark.x, mark.y) == Refresh::Fast);
  CHECK(logged("ui: datebook week strip=open rows=3"));
  renderBoth(r.app, r.t, "datebook-week-busy-strip");
  s.orientation = Orientation::RightEdgeUp;
  Rig t(s, &store, nullptr);
  const Point icon = screenToPortrait(Orientation::RightEdgeUp, 2 * 115 + 57, 56 + 60);
  t.tap(icon.x, icon.y);
  t.after();
  tapLowerLeft(t, 2);
  for (int i = 0; i < 2; ++i) {
    const Point p = screenToPortrait(Orientation::RightEdgeUp, 720 - 22, 26);
    t.tap(p.x, p.y);
  }
  CHECK(t.at("screen=datebook:week:2026-12-19"));
  renderBoth(t.app, t.t, "turned-datebook-week-busy");
}

// The week's bars: where events overlap, the first under the rest, each
// later one over it, and those that start less than a title's line apart
// side by side; and a bar holds its title in Glance, by words, white on
// Datebook's own and black inside the Mac's outline, none in a bar under
// 18 px. Upright and turned. Invented events only.
void test_datebook_week_titles_and_lanes() {
  // The spans' tops on screen, a minute a pixel, for the rule of a title's
  // line (18 px) between starts.
  const auto spans = [](std::vector<std::pair<int, int>> v) {
    std::vector<OverlapSpan> out;
    for (const auto& [from, to] : v) {
      OverlapSpan sp;
      sp.from = from;
      sp.to = to;
      sp.top = from;
      out.push_back(sp);
    }
    return out;
  };
  const auto whole = [](const OverlapSpan& sp) { return !sp.under && !sp.over && sp.lanes == 1; };
  // A group: three that overlap, their starts 30 and 15 minutes apart,
  // drawn in order of start; one later is alone. With no side by side,
  // the first is under the others.
  std::vector<OverlapSpan> s = spans({{540, 660}, {570, 600}, {585, 615}, {720, 780}});
  stackOverlaps(s);
  CHECK(s[0].under && s[1].over && s[2].over && whole(s[3]));
  CHECK(s[0].lanes == 1 && s[1].lanes == 1 && s[2].lanes == 1);
  CHECK(s[0].order == 0 && s[1].order == 1 && s[2].order == 2 && s[3].order == 3);
  // Side by side under 18 px: the second and third start 15 apart, so they
  // stand side by side over the first, which starts 30 before.
  s = spans({{540, 660}, {570, 600}, {585, 615}, {720, 780}});
  stackOverlaps(s, 18);
  CHECK(s[0].under && s[0].lanes == 1);
  CHECK(s[1].over && s[2].over && s[1].lanes == 2 && s[2].lanes == 2 && s[1].lane == 0 && s[2].lane == 1);
  CHECK(whole(s[3]));
  // Two at the same start: side by side, the longer first, neither over
  // the other, the whole width shared.
  std::vector<OverlapSpan> same = spans({{840, 870}, {840, 960}});
  stackOverlaps(same, 18);
  CHECK(!same[0].under && !same[0].over && !same[1].under && !same[1].over);
  CHECK(same[1].lane == 0 && same[0].lane == 1 && same[0].lanes == 2 && same[1].order == 0);
  // With no side by side, the longer is first, under the shorter.
  same = spans({{840, 870}, {840, 960}});
  stackOverlaps(same);
  CHECK(same[1].under && same[1].order == 0 && same[0].over && same[0].order == 1);
  // Pair by pair in order of start: 0, 15 and 30 px chain into one row of
  // three, though the first and last are 30 apart, so the third hides no
  // title; one 18 px after the one before it goes over them.
  std::vector<OverlapSpan> row = spans({{600, 700}, {615, 700}, {630, 700}, {648, 700}});
  stackOverlaps(row, 18);
  CHECK(row[0].lanes == 3 && row[1].lanes == 3 && row[2].lanes == 3 && row[2].lane == 2);
  CHECK(row[0].under && row[1].under && row[2].under && row[3].over && row[3].lanes == 1);
  // A chain is one group, in any order: the middle overlaps both ends,
  // which do not overlap each other.
  std::vector<OverlapSpan> chain = spans({{615, 660}, {540, 600}, {570, 630}});
  stackOverlaps(chain, 18);
  CHECK(chain[1].under && chain[2].over && chain[0].over);
  CHECK(chain[1].order == 0 && chain[2].order == 1 && chain[0].order == 2);
  // One ending as the next starts do not overlap, however close.
  std::vector<OverlapSpan> touching = spans({{540, 545}, {545, 600}});
  stackOverlaps(touching, 18);
  CHECK(whole(touching[0]) && whole(touching[1]));

  // The titles' lines: by words; lines past the bar's are not shown, with
  // no mark; a word wider than the line shows the letters that fit.
  const Font& g = fonts::kGlance;
  const int w = Surface::textWidth(g, "Flight to");
  std::vector<std::string> l = wrapWordsUnmarked(g, "Flight to Denver", w, 3);
  CHECK(l.size() == 2 && l[0] == "Flight to" && l[1] == "Denver");
  l = wrapWordsUnmarked(g, "Flight to Denver", w, 1);
  CHECK(l.size() == 1 && l[0] == "Flight to");
  l = wrapWordsUnmarked(g, "Quarterly planning", Surface::textWidth(g, "Quart"), 2);
  CHECK(l.size() == 2 && l[0] == "Quart" && std::string("planning").rfind(l[1], 0) == 0 && !l[1].empty());
  CHECK(Surface::textWidth(g, l[1].c_str()) <= Surface::textWidth(g, "Quart"));
  // A title cut short does not end on a joining mark.
  l = wrapWordsUnmarked(g, "Book club & wine", Surface::textWidth(g, "Book club &"), 1);
  CHECK(l.size() == 1 && l[0] == "Book club");
  CHECK(wrapWordsUnmarked(g, "Book club & wine", 400, 2) == std::vector<std::string>{"Book club & wine"});
  CHECK(wrapWordsUnmarked(g, "", 400, 2).empty());

  // In the week: Monday 30 November, an hour (a title), a quarter hour
  // (too short for one) and an hour of the Mac's; Tuesday, two that
  // overlap and one alone later.
  const int32_t mon = dayOf(2026, 11, 30);
  TestStore store;
  seedEvents(store, {timedAt("Gym", mon, 9, 0, 10, 0), timedAt("Standup", mon, 11, 0, 11, 15),
                     timedAt("Review", mon + 1, 9, 0, 11, 0), timedAt("Call", mon + 1, 9, 30, 10, 0),
                     timedAt("Lunch w Sam", mon + 1, 12, 0, 13, 0)});
  store::OutsideStore outside(nullptr);
  outside.replace({outsideCal(0x5e6f7081, "Work",
                              {outsideCard(0x501, "2026-11-30 13:00", "2026-11-30 14:00", "Team sync")})});
  Rig r(onSaturday(), &store, nullptr);
  r.app.setOutsideCalendars(&outside);
  openDatebookApp(r);
  tapLowerLeft(r, 2);
  CHECK(r.at("screen=datebook:week:2026-12-05"));
  CHECK(!logged("Gym") && !logged("Team sync"));  // titles are never logged
  renderBoth(r.app, r.t, "datebook-week-titles");
  Screen sc;
  Surface px = sc.surface(RenderMode::Mono);
  r.app.draw(px, r.t);
  const int colW = weekPoint(r, 1, 9 * 60, 8, 20, 0).x - weekPoint(r, 0, 9 * 60, 8, 20, 0).x;
  // A bar's ink in the column: from 2 px in on each side.
  auto barLeft = [&](int col) { return weekPoint(r, col, 9 * 60, 8, 20, 0).x - colW / 2 + 2; };
  const int barW = colW - 4;
  auto y = [&](int minute) { return weekPoint(r, 0, minute, 8, 20, 0).y; };
  auto count = [&](int x0, int y0, int x1, int y1, uint8_t tone) {
    int n = 0;
    for (int yy = y0; yy < y1; ++yy)
      for (int xx = x0; xx < x1; ++xx) n += px.at(xx, yy) == tone;
    return n;
  };
  // Gym: white letters on its black bar, in the bar's first line, 3 px in
  // (the bar's first row is 1 px under the hour's line).
  const int gx = barLeft(0);
  CHECK(count(gx + 3, y(9 * 60) + 4, gx + barW - 3, y(9 * 60) + 4 + g.caps, kWhite) > 10);
  CHECK(count(gx, y(9 * 60) + 1, gx + 3, y(10 * 60) - 1, kWhite) == 0);
  CHECK(px.at(gx - 1, y(9 * 60 + 30)) == kWhite && px.at(gx, y(9 * 60 + 30)) == kBlack);
  // Standup's quarter hour is under 18 px: solid black, no title.
  CHECK(y(11 * 60 + 15) - y(11 * 60) - 2 < 18);
  CHECK(count(gx, y(11 * 60) + 1, gx + barW, y(11 * 60 + 15) - 1, kWhite) == 0);
  // Team sync, the Mac's: black letters inside its white outline.
  CHECK(count(gx + 3, y(13 * 60) + 4, gx + barW - 3, y(13 * 60) + 4 + g.caps, kBlack) > 10);
  // Tuesday: Review (9 to 11) and Call (9:30 to 10) overlap. Review, the
  // first, is 90% of the bar's width at the left; Call 90% at the right,
  // over it, with a column of paper at its left where it sits on Review.
  // Lunch, alone, has the whole width, as wide as Gym's.
  const int tx = barLeft(1), narrow = (barW * 9 + 5) / 10;
  CHECK(px.at(tx + barW - 1, y(12 * 60 + 50)) == kBlack);
  CHECK(px.at(tx + narrow - 1, y(10 * 60 + 30)) == kBlack && px.at(tx + narrow, y(10 * 60 + 30)) == kWhite);
  CHECK(px.at(tx, y(10 * 60 + 30)) == kBlack);
  const int callX = tx + barW - narrow, mid = y(9 * 60 + 50);
  CHECK(px.at(tx + barW - 1, mid) == kBlack && px.at(callX, mid) == kBlack);
  CHECK(px.at(callX - 1, mid) == kWhite && px.at(callX - 2, mid) == kBlack);
  // A row of paper over Call's top, inside Review.
  CHECK(px.at(callX + 4, y(9 * 60 + 30)) == kWhite && px.at(callX - 2, y(9 * 60 + 30)) == kBlack);
  // Turned: the bars are wider and the hours closer, so a half hour is
  // under 16 px and shows no title, and an hour holds one line.
  Settings st = onSaturday();
  st.orientation = Orientation::RightEdgeUp;
  Rig t(st, &store, nullptr);
  t.app.setOutsideCalendars(&outside);
  const Point icon = screenToPortrait(Orientation::RightEdgeUp, 2 * 115 + 57, 56 + 60);
  t.tap(icon.x, icon.y);
  t.after();
  tapLowerLeft(t, 2);
  CHECK(t.at("screen=datebook:week:2026-12-05"));
  renderBoth(t.app, t.t, "turned-datebook-week-titles");
}

// The week's layout (owner, 2026-12-12): the grid to the area's right
// edge; the even hours labelled, their lines one dot in four and the odd
// hours' one in eight; Monday's left edge dotted; the grid's foot a solid
// rule 8 px of paper above the buttons, which sit 8 px above the device
// bar; the all-day strip as many rows as the busiest day needs, up to
// three, an ellipsis past them; and the strip opened over the grid by a
// tap and closed by the next, which does nothing else. Invented events,
// some as the Mac's own, outlined, as the design's mockups drew them.
void test_datebook_week_layout() {
  Settings onTwelfth = testDefaults();
  onTwelfth.clockSeconds = toSeconds({2026, 12, 12, 9, 41, 0});
  const int32_t mon = dayOf(2026, 12, 7);
  // The Mac's week: a stand-up and studio hours each weekday, a few more,
  // and all-day events as given.
  const auto macWeek = [&](std::vector<std::array<std::string, 3>> allDay) {
    std::vector<store::Text> cards;
    uint32_t id = 0x700;
    char a[24], b[24];
    const auto timed = [&](int d, int h, int m, int eh, int em, const char* title) {
      std::snprintf(a, sizeof(a), "2026-12-%02d %02d:%02d", 7 + d, h, m);
      std::snprintf(b, sizeof(b), "2026-12-%02d %02d:%02d", 7 + d, eh, em);
      cards.push_back(outsideCard(++id, a, b, title));
    };
    for (int d = 0; d < 5; ++d) {
      timed(d, 8, 0, 8, 30, "Standup");
      timed(d, 9, 0, 17, 0, "Studio hours");
    }
    timed(2, 15, 0, 15, 45, "Dentist");
    timed(3, 12, 0, 13, 0, "Lunch with Sam");
    timed(5, 18, 0, 19, 0, "Bicycle maintenance");
    timed(6, 13, 0, 13, 30, "Piano");
    timed(6, 14, 0, 14, 30, "Groceries");
    timed(6, 15, 0, 15, 30, "Call");
    for (const auto& e : allDay) cards.push_back(outsideCard(++id, e[0], e[1], e[2]));
    return std::vector<store::OutsideCalendar>{outsideCal(0x6a7b8c9d, "Work", cards)};
  };
  auto count = [](const Surface& px, int x0, int y0, int x1, int y1, uint8_t tone) {
    int n = 0;
    for (int yy = y0; yy < y1; ++yy)
      for (int xx = x0; xx < x1; ++xx) n += px.at(xx, yy) == tone;
    return n;
  };

  // No all-day events: no strip, the rule under the headings. Datebook's
  // own events, three at once on Monday and two on Tuesday; nothing at
  // the weekend.
  {
    TestStore store;
    seedEvents(store, {timedAt("Review", mon + 7, 9, 0, 11, 0), timedAt("Call", mon + 7, 9, 30, 10, 0),
                       timedAt("Standup", mon + 7, 9, 45, 10, 15), timedAt("Planning", mon + 8, 10, 0, 12, 0),
                       timedAt("Sync", mon + 8, 11, 0, 12, 0), timedAt("Lunch with Jo", mon + 9, 12, 0, 13, 0)});
    Rig r(onTwelfth, &store, nullptr);
    openDatebookApp(r);
    tapLowerLeft(r, 2);
    tapArrow(r, 1);
    CHECK(r.at("screen=datebook:week:2026-12-19"));
    renderBoth(r.app, r.t, "datebook-week-overlaps");
    Screen sc;
    Surface px = sc.surface(RenderMode::Mono);
    r.app.draw(px, r.t);
    const int ruleY = weekStripTop(), top = weekGridTop(0), foot = weekGridBottom(r);
    CHECK(count(px, 0, ruleY, 480, ruleY + 2, kBlack) == 2 * 480 && px.at(479, ruleY + 2) == kWhite);
    // The buttons 8 px above the device bar; the grid's foot a solid rule
    // with 8 px of paper under it.
    CHECK(buttonTopY(r) + r.app.lowerLeftButtonAt(0).h == 720 - 8);
    CHECK(count(px, 0, foot, 480, foot + 1, kBlack) == 480);
    CHECK(count(px, 0, foot + 1, 480, foot + 9, kBlack) == 0);
    const Point p0 = weekPoint(r, 0, 8 * 60, 8, 20, 0), p1 = weekPoint(r, 1, 8 * 60, 8, 20, 0);
    const int colW = p1.x - p0.x, x0 = p0.x - colW / 2;
    // Monday's left edge is dotted, as the other days' are.
    CHECK(count(px, x0, top, x0 + 1, foot, kBlack) > (foot - top) / 3);
    // The even hours are labelled, the odd ones and the last not, nor the
    // first (8:00, on the grid's top line), whose label would run into the
    // rule over the grid as the last one's would into its foot.
    auto y = [&](int h) { return weekPoint(r, 0, h * 60, 8, 20, 0).y; };
    for (int h = 8; h < 20; ++h)
      CHECK((count(px, 0, std::max(y(h) - 8, ruleY + 2), x0 - 2, y(h) + 9, kBlack) > 0) == (h % 2 == 0 && h > 8));
    CHECK(count(px, 0, foot - 14, x0 - 2, foot, kBlack) == 0);
    // An even hour's line is one dot in four, an odd one's one in eight,
    // across the empty weekend to the area's edge (Sunday's divider left
    // out).
    const int sat = x0 + 5 * colW + 1, sunLine = x0 + 6 * colW;
    auto dots = [&](int h) {
      return count(px, sat, y(h), 480, y(h) + 1, kBlack) - (px.at(sunLine, y(h)) == kBlack ? 1 : 0);
    };
    CHECK(dots(11) > 0 && dots(10) >= 2 * dots(11) - 1 && dots(10) <= 2 * dots(11) + 1);
    CHECK(count(px, 472, y(10), 480, y(10) + 1, kBlack) == 2);
    // Three at once: Review at 9:00 under the others at the left; Call at
    // 9:30 and Standup at 9:45, less than a title's line apart, side by
    // side over it at the right, 2 px apart, with paper round them where
    // they sit on Review.
    const int inner = colW - 4, narrow = (inner * 9 + 5) / 10;
    const int roomX = x0 + 2 + inner - narrow, laneW = (narrow - 2) / 2, right = roomX + narrow - 1;
    const int standupTop = weekPoint(r, 0, 9 * 60 + 45, 8, 20, 0).y + 1, both = weekPoint(r, 0, 9 * 60 + 55, 8, 20, 0).y;
    CHECK(px.at(right, standupTop) == kBlack && px.at(right, standupTop - 1) == kWhite);
    CHECK(px.at(right, standupTop - 2) == kWhite);  // nothing over Standup: Call is beside it
    CHECK(px.at(roomX, both) == kBlack && px.at(roomX + laneW - 1, both) == kBlack);   // Call
    CHECK(px.at(roomX + laneW, both) == kWhite && px.at(roomX + laneW + 1, both) == kWhite);  // the gap
    CHECK(px.at(roomX + laneW + 2, both) == kBlack && px.at(right, both) == kBlack);  // Standup
    CHECK(px.at(roomX - 1, both) == kWhite && px.at(roomX - 2, both) == kBlack);  // paper, then Review
    CHECK(px.at(right + 1, standupTop) == kWhite && px.at(x0 + 2, y(10) + 10) == kBlack);  // Review, at the left
    // Turned too.
    Settings st = onTwelfth;
    st.orientation = Orientation::RightEdgeUp;
    Rig t(st, &store, nullptr);
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 2 * 115 + 57, 56 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    tapLowerLeft(t, 2);
    const Point next = screenToPortrait(Orientation::RightEdgeUp, 720 - 22, 26);
    t.tap(next.x, next.y);
    CHECK(t.at("screen=datebook:week:2026-12-19"));
    renderBoth(t.app, t.t, "turned-datebook-week-overlaps");
  }

  // One all-day event, on Friday: one row, its mark a 1 px outline 9 px
  // tall.
  {
    TestStore store;
    store::OutsideStore outside(nullptr);
    outside.replace(macWeek({{"2026-12-11", "2026-12-11", "Holiday"}}));
    Rig r(onTwelfth, &store, nullptr);
    r.app.setOutsideCalendars(&outside);
    openDatebookApp(r);
    tapLowerLeft(r, 2);
    CHECK(r.at("screen=datebook:week:2026-12-12"));
    renderBoth(r.app, r.t, "datebook-week-one-all-day");
    Screen sc;
    Surface px = sc.surface(RenderMode::Mono);
    r.app.draw(px, r.t);
    const int stripY = weekStripTop(), fri = weekPoint(r, 4, 8 * 60, 8, 20, 1).x;
    CHECK(px.at(fri, stripY) == kBlack && px.at(fri, stripY + 1) == kWhite);
    CHECK(px.at(fri, stripY + 8) == kBlack && px.at(fri, stripY + 9) == kWhite);
    CHECK(count(px, 0, stripY + 14, 480, stripY + 16, kBlack) == 2 * 480);  // the strip's rule
  }

  // More than three on Friday: three rows, two marks and an ellipsis; a
  // conference across Wednesday and Thursday. A tap opens the strip over
  // the grid; the next closes it and does nothing else.
  {
    TestStore store;
    store::OutsideStore outside(nullptr);
    outside.replace(macWeek({{"2026-12-09", "2026-12-10", "Conference"},
                             {"2026-12-10", "2026-12-10", "Payday"},
                             {"2026-12-11", "2026-12-11", "Holiday"},
                             {"2026-12-11", "2026-12-11", "Payday"},
                             {"2026-12-11", "2026-12-11", "Birthday: Jo"},
                             {"2026-12-11", "2026-12-11", "Recycling"},
                             {"2026-12-11", "2026-12-11", "Library"}}));
    Rig r(onTwelfth, &store, nullptr);
    r.app.setOutsideCalendars(&outside);
    openDatebookApp(r);
    tapLowerLeft(r, 2);
    CHECK(r.at("screen=datebook:week:2026-12-12"));
    renderBoth(r.app, r.t, "datebook-week-many-all-day");
    Screen sc;
    Surface px = sc.surface(RenderMode::Mono);
    r.app.draw(px, r.t);
    const int stripY = weekStripTop();
    const Point pw = weekPoint(r, 2, 8 * 60, 8, 20, 3), pt = weekPoint(r, 3, 8 * 60, 8, 20, 3),
                pf = weekPoint(r, 4, 8 * 60, 8, 20, 3);
    const int colW = pt.x - pw.x;
    const int wedX = pw.x - colW / 2, thuX = pt.x - colW / 2, friX = pf.x - colW / 2;
    // Friday: marks in the first two rows; Compact's ellipsis, three 2 px
    // dots, in the third, and nothing else there.
    CHECK(px.at(pf.x, stripY) == kBlack && px.at(pf.x, stripY + 12) == kBlack);
    CHECK(count(px, friX, stripY + 24, friX + colW, stripY + 33, kBlack) == 12);
    CHECK(count(px, friX, stripY + 33, friX + colW, stripY + 38, kBlack) == 0);
    // The conference: 4 px in at its start, to the column's edge where it
    // continues.
    CHECK(px.at(wedX + 3, stripY + 4) == kWhite && px.at(wedX + 4, stripY + 4) == kBlack);
    CHECK(px.at(wedX + 5, stripY + 4) == kWhite && px.at(thuX - 1, stripY) == kBlack);
    CHECK(px.at(thuX - 1, stripY + 4) == kWhite);
    // A tap on the strip, in its empty third row: opened, a 20 px row for
    // each of Friday's five, each event one mark.
    logLines.clear();
    CHECK(r.tap(weekPoint(r, 0, 8 * 60, 8, 20, 3).x, stripY + 28) == Refresh::Fast);
    CHECK(logged("ui: datebook week strip=open rows=5 marks=7"));
    CHECK(!logged("Conference") && !logged("Holiday"));
    renderBoth(r.app, r.t, "datebook-week-strip-open");
    r.app.draw(px, r.t);
    const int stripFoot = stripY + 5 * 20 + 2;
    CHECK(count(px, 0, stripFoot, 480, stripFoot + 2, kBlack) == 2 * 480);
    CHECK(count(px, 0, stripFoot + 2, 480, stripFoot + 5, kBlack) > 480);  // the checkered shadow
    CHECK(count(px, 0, stripY - 2, 480, stripFoot, kBlack) > 0);
    CHECK(count(px, 0, stripY - 2, wedX, stripFoot, kBlack) == 0);  // the hours under it covered
    // The conference is one mark across both days, 2 px in, its title in it.
    CHECK(count(px, wedX + 2, stripY, thuX + colW - 2, stripY + 1, kBlack) == thuX + colW - 4 - wedX);
    CHECK(px.at(wedX + 1, stripY) == kWhite && px.at(wedX + 2, stripY + 17) == kBlack);
    CHECK(count(px, wedX + 4, stripY + 3, thuX, stripY + 15, kBlack) > 10);
    // A tap on a bar closes it, and does not show the bar.
    const Point studio = weekPoint(r, 0, 12 * 60, 8, 20, 3);
    CHECK(r.tap(studio.x, studio.y) == Refresh::Fast);
    CHECK(logged("ui: datebook week strip=closed") && !logged("ui: datebook week shows"));
    CHECK(r.at("screen=datebook:week:2026-12-12"));
    // Opened again, next week's arrow only closes it.
    r.tap(pf.x, stripY + 4);
    logLines.clear();
    CHECK(tapArrow(r, 1) == Refresh::Fast);
    CHECK(logged("ui: datebook week strip=closed") && r.at("screen=datebook:week:2026-12-12"));
    // And a tap on the strip again closes it.
    r.tap(pf.x, stripY + 4);
    logLines.clear();
    CHECK(r.tap(pf.x, stripY + 4) == Refresh::Fast);
    CHECK(logged("ui: datebook week strip=closed") && !logged("strip=open"));
    // Turned: the strip open over the grid.
    Settings st = onTwelfth;
    st.orientation = Orientation::RightEdgeUp;
    Rig t(st, &store, nullptr);
    t.app.setOutsideCalendars(&outside);
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 2 * 115 + 57, 56 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    tapLowerLeft(t, 2);
    CHECK(t.at("screen=datebook:week:2026-12-12"));
    renderBoth(t.app, t.t, "turned-datebook-week-many-all-day");
    const Point s = screenToPortrait(Orientation::RightEdgeUp, 400, weekStripTop() + 4);
    CHECK(t.tap(s.x, s.y) == Refresh::Fast);
    renderBoth(t.app, t.t, "turned-datebook-week-strip-open");
  }
}

namespace {
int countTone(const Surface& px, int x0, int y0, int x1, int y1, uint8_t tone) {
  int n = 0;
  for (int yy = y0; yy < y1; ++yy)
    for (int xx = x0; xx < x1; ++xx) n += px.at(xx, yy) == tone;
  return n;
}
}  // namespace

// The Day view's 12-hour times, short as the Week view's hours (owner,
// 2026-12-12): "9a", "12:30p", "–10a", the "a" or "p" in the small font in
// a column of its own. The time column is the widest digits and one of
// those wide, and the titles start 26 px after it (the bar 5 px after the
// times, the title 21 px after the bar).
void test_datebook_day_short_times() {
  TestStore store;
  seedEvents(store, designEvents());
  Rig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  tapArrow(r, 0);
  tapArrow(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-03 page=1/2"));
  Screen sc;
  Surface px = sc.surface(RenderMode::Mono);
  r.app.draw(px, r.t);
  const Font& f = *fonts::family(testFamily).standard;
  const Font& small = *fonts::family(FontFamily::Compact).standard;
  const int ap = std::max(Surface::textWidth(small, "a"), Surface::textWidth(small, "p"));
  int timeW = std::max(Surface::textWidth(f, "00:00") + ap, Surface::textWidth(small, "All day"));
  if (lay().tapH(44) >= 2 * lay().line) timeW = std::max(timeW, Surface::textWidth(f, "–00:00") + ap);
  // Gym, at 7:00, after the two all-day rows: its title's first ink.
  const int titleX = lay().px(8) + timeW + 5 + 21, gym = dayRowY(2, 2);
  int left = -1;
  for (int x = titleX - 6; x < titleX + 30 && left < 0; ++x)
    if (countTone(px, x, gym - 10, x + 1, gym + 10, kBlack) > 0) left = x;
  CHECK(left >= titleX && left < titleX + 4);
  // The "a" ends the time column: ink up to its right edge, none after it
  // before the bar.
  const int timeRight = lay().px(8) + timeW;
  CHECK(countTone(px, timeRight - ap, gym - 16, timeRight, gym + 16, kBlack) > 0);
  CHECK(countTone(px, timeRight, gym - 16, timeRight + 5, gym + 16, kBlack) == 0);
}

// The Day and Month views' feet (owner, 2026-12-12): under each view the
// Week view's 1 px rule, 8 px of paper above the buttons; the Day view's
// rows and scroll bar end above it, and the Month view's last row on it.
void test_datebook_day_month_foot() {
  TestStore store;
  seedEvents(store, designEvents());
  Rig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  const int ruleY = buttonTopY(r) - 9;
  Screen sc;
  Surface px = sc.surface(RenderMode::Mono);
  // The Day view, Thursday's busy first page.
  tapArrow(r, 0);
  tapArrow(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-03 page=1/2"));
  r.app.draw(px, r.t);
  CHECK(countTone(px, 0, ruleY, 480, ruleY + 1, kBlack) == 480);
  CHECK(countTone(px, 0, ruleY + 1, 480, ruleY + 9, kBlack) == 0);
  CHECK(countTone(px, 0, ruleY - 3, 480, ruleY, kBlack) == 0);
  CHECK(r.app.scrollStrip().bottom() == ruleY - lay().px(4));
  // The Month view: the rule is its last row's foot.
  tapLowerLeft(r, 3);
  CHECK(r.at("screen=datebook:month:2026-12-03"));
  r.app.draw(px, r.t);
  CHECK(countTone(px, 0, ruleY, 480, ruleY + 1, kBlack) == 480);
  CHECK(countTone(px, 0, ruleY + 1, 480, ruleY + 9, kBlack) == 0);
  // To the edges: no line down the area's left or right edge, only the
  // rows' lines across it and the rule; just above the rule, in the last
  // row's empty cells, the six lines between the days.
  const int top = lay().titleH() + lay().px(34);
  CHECK(countTone(px, 0, top, 1, ruleY + 1, kBlack) == 7);
  CHECK(countTone(px, 479, top, 480, ruleY + 1, kBlack) == 7);
  int lines = 0;
  for (int x = 0; x < 480; ++x) lines += countTone(px, x, ruleY - 3, x + 1, ruleY, kBlack) == 3;
  CHECK(lines == 6);
}

// The Day view's spacing and bracket variants, rendered for the owner to
// choose from (a round of renders; the switches go once one is chosen):
// the view as it is ("current"), and DateBk6's rows (an event's end on a
// row of its own, the hours inside it left out, a "[" in the margin) with
// spacing A (fixed) and B (sized to the day). Invented events only.
void test_datebook_day_variants() {
  struct Variant {
    const char* name;
    int spacing, bracket, dateBk;
  };
  const Variant variants[] = {{"current", 0, 0, 0}, {"datebk-a", 1, 0, 1}, {"datebk-b", 2, 0, 1}};
  const auto renderAll = [&](Rig& r, const char* scene) {
    for (const Variant& v : variants) {
      gDayVariantSpacing = v.spacing;
      gDayVariantBracket = v.bracket;
      gDayVariantDateBk = v.dateBk;
      char name[80];
      std::snprintf(name, sizeof(name), "datebook-day-variant-%s-%s", scene, v.name);
      renderBoth(r.app, r.t, name);
    }
    gDayVariantSpacing = gDayVariantBracket = gDayVariantDateBk = 0;
  };
  // DateBk6's rows: an event's start, its end on a row of its own, the
  // hours between left out; an end on the hour takes that hour's place.
  {
    const int32_t mon = dayOf(2026, 12, 7);
    const std::vector<Event> ev = {timedAt("Work", mon, 9, 0, 17, 0), timedAt("Call", mon, 9, 30, 9, 45)};
    const std::vector<DaySlot> d = dateBkSlots(ev, mon, 8, 20);
    std::vector<int> minutes, ends;
    for (const DaySlot& sl : d) {
      minutes.push_back(sl.minute);
      ends.push_back(sl.endOf);
    }
    // 8:00, Work at 9:00, Call at 9:30, Call's end at 9:45, Work's end at
    // 17:00 in 17:00's place, then 18:00 to 20:00.
    CHECK(minutes == (std::vector<int>{480, 540, 570, 585, 1020, 1080, 1140, 1200}));
    CHECK(d[1].event == 0 && d[2].event == 1 && d[3].endOf == 1 && d[3].event == -1 && d[4].endOf == 0);
    CHECK(d[1].lastRow == 4 && d[2].lastRow == 3 && d[1].lane == 0 && d[2].lane == 1);
  }
  // A long event, as in DateBk6's own picture: Work, 9:00 to 17:00.
  {
    TestStore store;
    seedEvents(store, {timedAt("Work", dayOf(2026, 12, 7), 9, 0, 17, 0)});
    Rig r(onSaturday(), &store, nullptr);
    openDatebookApp(r);
    tapArrow(r, 1);
    tapArrow(r, 1);
    CHECK(r.at("screen=datebook:day:2026-12-07"));
    renderAll(r, "long");
  }
  // A busy day with overlaps: the design week's Friday (planning and the
  // bank, the parents' evening and the parcel).
  {
    TestStore store;
    seedEvents(store, designEvents());
    Rig r(onSaturday(), &store, nullptr);
    openDatebookApp(r);
    tapArrow(r, 0);
    CHECK(r.at("screen=datebook:day:2026-12-04"));
    renderAll(r, "busy");
  }
  // A day of whole hours: one event, 6 pm to 7 pm, Day starts 6:00.
  {
    TestStore store;
    const int32_t sun = dayOf(2026, 12, 6);
    seedEvents(store, {timedAt("Bike club", sun, 18, 0, 19, 0)});
    Rig r(onSaturday(), &store, nullptr);
    openDatebookApp(r);
    AppPrefs p = r.app.appPrefs();
    p.set(p.find("datebook"), kDatebookPrefDayStarts, 2);  // 6:00
    r.app.setAppPrefs(p);
    tapArrow(r, 1);
    CHECK(r.at("screen=datebook:day:2026-12-06"));
    renderAll(r, "whole-hours");
  }
  // A day with a 12:30 event, an all-day one and the Mac's: the design
  // week's Saturday, with two events of the Mac's calendars; upright and
  // turned.
  {
    TestStore store;
    seedEvents(store, designEvents());
    store::OutsideStore outside(nullptr);
    seedOutside(outside);
    Rig r(onSaturday(), &store, nullptr);
    r.app.setOutsideCalendars(&outside);
    openDatebookApp(r);
    CHECK(r.at("screen=datebook:day:2026-12-05"));
    renderAll(r, "half-hour-all-day-mac");
    Settings st = onSaturday();
    st.orientation = Orientation::RightEdgeUp;
    Rig t(st, &store, nullptr);
    t.app.setOutsideCalendars(&outside);
    const Point icon = screenToPortrait(Orientation::RightEdgeUp, 2 * 115 + 57, 56 + 60);
    t.tap(icon.x, icon.y);
    t.after();
    CHECK(t.at("screen=datebook:day:2026-12-05"));
    renderAll(t, "turned-half-hour-all-day-mac");
  }
}

// The views' pictures, alone at 4x, each as it is and pressed; and the
// title row of each view, with previous and next at its right.
void test_datebook_pictures_and_title_rows() {
  TestStore store;
  seedEvents(store, designEvents());
  Rig r(onSaturday(), &store, nullptr);
  openDatebookApp(r);
  // Six fit after New at Classic's line upright: room for three views more.
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    constexpr int kZ = 4, kGap = 16;
    const Rect b0 = r.app.lowerLeftButtonAt(1), b2 = r.app.lowerLeftButtonAt(3);
    const int w = b2.right() - b0.x, h = b0.h;
    Sheet zoom(w * kZ + 2 * kGap, 3 * (h * kZ + kGap) + kGap);
    Sheet rows(480, 3 * (lay().titleH() + 8));
    for (int v = 0; v < 3; ++v) {
      tapLowerLeft(r, v + 1);
      Screen sc;
      Surface sf = sc.surface(mode);
      r.app.draw(sf, r.t);
      zoom.blitZoom(sf, b0.x, b0.y, w, h, kGap, kGap + v * (h * kZ + kGap), kZ);
      rows.blit(sf, 0, 0, 480, lay().titleH(), 0, v * (lay().titleH() + 8));
    }
    CHECK(zoom.writeTo("datebook-view-pictures-4x", mode));
    CHECK(rows.writeTo("datebook-title-rows", mode));
  }
  // Turned, the title rows too: wider, the arrows by the bar.
  Settings s = onSaturday();
  s.orientation = Orientation::RightEdgeUp;
  Rig t(s, &store, nullptr);
  const Point icon = screenToPortrait(Orientation::RightEdgeUp, 2 * 115 + 57, 56 + 60);
  t.tap(icon.x, icon.y);
  t.after();
  for (RenderMode mode : {RenderMode::Mono, RenderMode::Gray4}) {
    Sheet rows(720, 3 * (lay().titleH() + 8));
    for (int v = 0; v < 3; ++v) {
      tapLowerLeft(t, v + 1);
      Screen sc;
      Surface sf = sc.surface(mode);
      t.app.draw(sf, t.t);
      rows.blit(sf, 0, 0, 720, lay().titleH(), 0, v * (lay().titleH() + 8));
    }
    CHECK(rows.writeTo("turned-datebook-title-rows", mode));
  }
}

// The Mac's own calendars (store/outside.h) in Datebook: after its own
// events, gray (a checkerboard in black and white), the calendar's name at
// the row's right; a tap shows the event and that it is changed on the Mac;
// nothing here edits it.
void test_datebook_outside() {
  // EventBook: only the days around the one in focus are read; find,
  // count and remove never reach the Mac's.
  {
    store::OutsideStore o(nullptr);
    seedOutside(o);
    EventBook b(nullptr);
    b.setOutside(&o);
    const int32_t sat = dayOf(2026, 12, 5);
    b.focus(sat);
    CHECK(b.count() == 0 && b.all().size() == 4);
    CHECK(b.onDay(sat).size() == 2 && b.all()[b.onDay(sat)[0]].outside());
    Event e;
    CHECK(!b.find(0x102, e) && b.indexOf(0x102) < 0);
    const Event& review = b.all()[b.onDay(sat)[0]];
    CHECK(review.title == "Design review" && b.calendarName(review) == "Work" && EventBook::location(review) == "Room 4");
    const uint32_t v = b.outsideVersion();
    b.focus(sat + 20);  // still inside the span: nothing read again
    CHECK(b.outsideVersion() == v);
    b.focus(dayOf(2027, 5, 20));
    CHECK(b.outsideVersion() != v && b.all().size() == 1 && b.all()[0].title == "Quarterly review");
    // A new set from the next sync is read again.
    o.replace({});
    CHECK(b.all().empty());
  }
  TestStore store;
  seedEvents(store, designEvents());
  store::OutsideStore outside(nullptr);
  seedOutside(outside);
  MemoRig r(onSaturday(), &store, nullptr);
  r.app.setOutsideCalendars(&outside);
  openDatebookApp(r);
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=none"));
  renderBoth(r.app, r.t, "datebook-outside-day");
  const int32_t sat = dayOf(2026, 12, 5);
  EventBook book(&store.events);
  book.load();
  book.setOutside(&outside);
  book.focus(sat);
  const std::vector<Event>& all = book.all();
  std::vector<DaySlot> slots = daySlots(all, sat, 8, 20);
  const int row = slotRow(slots, 11 * 60);
  CHECK(row >= 0 && all[static_cast<size_t>(slots[static_cast<size_t>(row)].event)].outside());
  // Its title tapped: no typing, the event shown in an alert instead.
  CHECK(r.tap(300, dayRowY(row, 1)) == Refresh::Fast);
  CHECK(logged("ui: datebook outside event id=00000102 calendar=0"));
  CHECK(!logged("ui: event edit"));
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=alert"));
  renderBoth(r.app, r.t, "datebook-outside-event");
  // Its time tapped: the same, not Event Details.
  tapButton(r, 0);
  CHECK(r.at("screen=datebook:day:2026-12-05 page=1/2 overlay=none"));
  logLines.clear();
  CHECK(r.tap(40, dayRowY(row, 1)) == Refresh::Fast);
  CHECK(!logged("ui: dialog open name=event_details") && logged("ui: datebook outside event"));
  tapButton(r, 0);
  // The week and the month: gray bars and marks beside the black ones.
  CHECK(tapLowerLeft(r, 2) == Refresh::Fast);
  renderBoth(r.app, r.t, "datebook-outside-week");
  r.tap(kBarDown, kBarY);
  CHECK(r.at("screen=datebook:week:2026-12-12"));
  renderBoth(r.app, r.t, "datebook-outside-week-next");
  CHECK(tapLowerLeft(r, 3) == Refresh::Fast);
  renderBoth(r.app, r.t, "datebook-outside-month");
  // Months on, the span moves: May's review is there.
  for (int i = 0; i < 5; ++i) r.tap(kBarDown, kBarY);
  CHECK(r.at("screen=datebook:month:2027-05-12"));
  // Nothing of the Mac's was stored as Datebook's own.
  CHECK(store.events.count() == static_cast<int>(designEvents().size()));
}
