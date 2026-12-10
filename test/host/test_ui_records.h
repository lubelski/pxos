// Host tests for card apps that are lists of fields (src/ui/card_fields.h,
// app_records.cpp), a part of test_ui.cpp: what app.txt may say, how a
// record keeps what the app does not know of, and the two sample apps,
// Contacts and Expenses, used as a person would. How the store keeps the
// records is test_card_records.cpp's. Everyone and everything in them is
// made up.
#pragma once

namespace {

struct RecordsRig : CardRig {
  explicit RecordsRig(AppsCard& c, TestStore* st = nullptr, const Settings& s = testDefaults()) : CardRig(c, s, st) {
    showEach = false;
  }
  Refresh tapAt(const Rect& r) {
    CHECK(r.h > 0);
    const Point p = app.tapPoint(r);
    return tap(p.x, p.y);
  }
  // The list's row `i`, where its title is; the record's field `i`.
  Refresh row(int i) {
    const Rect r = app.recordListRowAt(i);
    return tapAt({r.x + r.w / 2 - 20, r.y, 40, r.h});
  }
  Refresh field(int i) {
    const Rect r = app.recordFieldAt(i);
    return tapAt({r.right() - 20, r.y, 10, r.h});
  }
  // The same, a page or more down.
  Refresh fieldFurther(int i) {
    for (int k = 0; k < 8 && app.recordFieldAt(i).h == 0; ++k) tapKeyDown();
    return field(i);
  }
  void tapKeyDown() { key(Key::RightButton); }  // Page down
  Refresh toggle(int i, int word) {
    for (int k = 0; k < 8 && app.recordToggleWordAt(i, word).h == 0; ++k) tapKeyDown();
    return tapAt(app.recordToggleWordAt(i, word));
  }
  Refresh item(int i) { return tapAt(app.popupItemRect(i)); }
  Refresh button(int i) { return tapLowerLeft(*this, i); }
  Refresh home() { return key(Key::BottomButton); }
  Refresh picker() {
    const chrome::TitleRow row = chrome::titleRow(lay(), nullptr);
    return tap(480 - 40, row.h / 2);
  }
  store::Collection* held(const char* key) { return records.get(store::cardRecordsName(key)); }
  int count(const char* key) { return held(key) ? held(key)->count() : -1; }
  // Record `i`, as its file on a computer reads: "first: Ada\n\nnote".
  std::string at(const char* key, int i) { return text(*held(key), i); }
  using MemoRig::at;
  static std::string text(const store::Collection& c, int i) {
    std::string out;
    for (const store::Field& f : c.cardFields(c.at(i))) out += std::string(f.key) + ": " + std::string(f.value) + "\n";
    return out + "\n" + std::string(c.at(i).body);
  }
  // Puts records straight in, each "first: Ada\nlast: Example".
  void put(const char* key, const std::vector<std::string>& recs) {
    store::Collection* c = records.open(store::cardRecordsName(key));
    for (const std::string& r : recs) {
      c->putBack({asFields(r)}, {});
    }
  }
  static store::Incoming asFields(std::string_view s) {
    store::Incoming in;
    while (!s.empty() && s.front() != '\n') {
      const size_t nl = std::min(s.find('\n'), s.size());
      const std::string_view line = s.substr(0, nl);
      const size_t colon = line.find(": ");
      in.fields.push_back({store::Text(line.substr(0, colon)), store::Text(line.substr(colon + 2))});
      s.remove_prefix(std::min(nl + 1, s.size()));
    }
    if (!s.empty()) in.body = store::Text(s.substr(1));
    return in;
  }
  // The titles on the list's page, as they are sorted.
  std::string titles(const char* key, const CardFields& f) {
    RecordBook book(f, records, store::cardRecordsName(key));
    std::string out;
    for (int i : book.list(true, 0)) out += (out.empty() ? "" : "; ") + recordItemTitle(f, book.all()[static_cast<size_t>(i)]);
    return out;
  }
};

const char* const kPeople[] = {
    "first: Ada\nlast: Example\ncompany: Example Analytics\nmobile: 555-0142\nwork: 555-0143\nemail: ada@example.com\n"
    "street: 12 Sample Street\ncity: Placeholder\n\nPrefers a letter to a call. Away in August, and slow to answer "
    "the week after.\nHer sister is Grace.",
    "first: Ben\nlast: Sample\nmobile: 555-0117",
    "first: Cleo\nlast: Placeholder\nwork: 555-0125\nemail: cleo@example.com",
    "company: Example Hardware\nwork: 555-0100",
    "first: Dee\nlast: Dummy\nhome: 555-0109",
    "first: Ezra\nlast: Template\nmobile: 555-0111",
    "first: Faye\nlast: Fixture\nmobile: 555-0177",
    "first: Gus\nlast: Mockup\nmobile: 555-0163\ncompany: Sample & Sons",
    "first: Hana\nlast: Testcase\nwork: 555-0188",
    "first: Ivo\nlast: Specimen",
    "first: June\nlast: Prototype\nmobile: 555-0134",
    "first: Kit\nlast: Dummy\nmobile: 555-0156",
};
const char* const kSpent[] = {
    "date: 2026-11-28\ntype: Meal\namount: 18.40\npaid-to: Corner Bakery\nreceipt: yes\nclaimed: no",
    "date: 2026-11-27\ntype: Travel\namount: 42\npaid-to: Example Rail\nreceipt: yes\nclaimed: yes",
    "date: 2026-11-27\ntype: Lodging\namount: 138.50\npaid-to: Sample Inn\nreceipt: yes\nclaimed: no",
    "date: 2026-11-29\ntype: Meal\namount: 7.25\npaid-to: Station Cafe\nreceipt: no\nclaimed: no",
    "date: 2026-11-20\ntype: Supplies\namount: 23.15\npaid-to: Paper Shop\nreceipt: yes\nclaimed: yes",
    "date: 2026-10-30\ntype: Other\namount: 3\nreceipt: no\nclaimed: yes\n\nParking, by the hall.",
};
std::vector<std::string> people() { return {std::begin(kPeople), std::end(kPeople)}; }
std::vector<std::string> spent() { return {std::begin(kSpent), std::end(kSpent)}; }

// The sample apps, from apps/.
struct SampleCard : AppsCard {
  SampleCard() {
    copy("apps/contacts");
    copy("apps/expenses");
  }
  CardFields fields(const char* key) {
    std::string t;
    CHECK(read(key, "app.txt", t) == CardRead::Read);
    const AppText a = parseAppText(t);
    CHECK(a.error.empty());
    return a.fields;
  }
};
// Fields of Contacts and Expenses, by their place.
enum : int { kFirst, kLast, kCompany, kMobile, kWork, kHome, kEmail, kStreet, kCity, kNote };
enum : int { kDate, kType, kAmount, kPaidTo, kReceipt, kClaimed, kExpenseNote };

std::string fieldsText(const std::string& lines) { return "pxos-app: 1\nname: X\n" + lines; }

}  // namespace

// --- app.txt ------------------------------------------------------------------------

void test_card_fields_text() {
  AppText t = parseAppText(fieldsText(
      "one: thing\ncategories: Home, Work\nfield: name text\nfield: paid-to was payee was who text \"Paid to whom\"\n"
      "field: n number 2 decimals \"How many\"\nfield: day \ttext \"Day\"\nfield: on date today\nfield: by date \"By\"\n"
      "field: kind choice \"What kind\" One, Two or three ,Four\nfield: ok yes-no\nfield: note note\nfield: tel phone\n"
      "title: name, paid-to or tel\nlist: ok, title, by or on, n\nsort: kind reverse, title\n"));
  const CardFields& f = t.fields;
  CHECK(t.error.empty() && f.fields.size() == 10 && f.one == "thing" && f.categories && f.seeds.size() == 2);
  CHECK(f.fields[0].label == "Name" && f.fields[1].label == "Paid to whom" && f.fields[2].label == "How many");
  CHECK(f.fields[1].was == (std::vector<std::string>{"payee", "who"}) && f.fields[2].decimals == 2);
  CHECK(f.fields[4].startsToday && !f.fields[5].startsToday && f.fields[5].label == "By");
  CHECK(f.fields[6].choices == (std::vector<std::string>{"One", "Two or three", "Four"}) && f.fields[6].label == "What kind");
  CHECK(f.note == 8 && f.fields[9].type == FieldType::Phone);
  CHECK(f.title == (std::vector<std::vector<int>>{{0, 1}, {9}}));
  CHECK(f.columns == (std::vector<std::vector<int>>{{7}, {kTitleField}, {5, 4}, {2}}));
  CHECK(f.sort.size() == 2 && f.sort[0].field == 6 && f.sort[0].reverse && f.sort[1].field == kTitleField);
  // One field is enough: it is the title and the list. No categories but
  // those a person makes.
  t = parseAppText(fieldsText("categories:\nfield: name text\n"));
  CHECK(t.error.empty() && t.fields.title == (std::vector<std::vector<int>>{{0}}) && t.fields.columns.size() == 1);
  CHECK(t.fields.categories && t.fields.seeds.empty() && t.fields.one == "record");
  CHECK(!parseAppText(fieldsText("")).fields.any());
  // What is wrong, and on which line.
  const struct {
    const char* lines;
    int line;
    const char* says;
  } kWrong[] = {
      {"field:\n", 3, "small letters"},
      {"field: name\n", 3, "a key and a type"},
      {"field: Name text\n", 3, "small letters"},
      {"field: id text\n", 3, "small letters"},
      {"field: category text\n", 3, "\"category\" can't be"},
      {"field: category-number text\n", 3, "can't be"},
      {"field: title text\n", 3, "\"title\" can't be"},
      {"field: a text\nfield: a number\n", 4, "Two fields have the key \"a\""},
      {"field: a text\nfield: b was a text\n", 4, "Two fields have the key \"a\""},
      {"field: a was b text\nfield: b text\n", 4, "Two fields have the key \"b\""},
      {"field: a was text\n", 3, "a key and a type"},
      {"field: a words\n", 3, "\"words\" is not a type of field."},
      {"field: a text \"A\n", 3, "second quote"},
      {"field: a text today\n", 3, "PxOS does not know \"today\" here."},
      {"field: a date tomorrow\n", 3, "PxOS does not know \"tomorrow\" here."},
      {"field: a choice\n", 3, "from 2 to 16"},
      {"field: a choice One\n", 3, "from 2 to 16"},
      {"field: a choice 1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17\n", 3, "from 2 to 16"},
      {"field: a number two decimals\n", 3, "2 decimals"},
      {"field: a number 9 decimals\n", 3, "2 decimals"},
      {"field: a note\nfield: b note\n", 4, "one note"},
      {"title: name\n", 3, "There is no field."},
      {"one: thing\n", 0, "There is no field."},
      {"title: name\nfield: a text\n", 3, "There is no field \"name\"."},
      {"field: a text\nlist: a, b\n", 4, "There is no field \"b\"."},
      {"field: a text\nsort: b reverse\n", 4, "There is no field \"b\"."},
      {"field: a text\nsort: a down\n", 4, "a field reverse"},
      {"field: a text\nfield: b text\nfield: c text\nfield: d text\nfield: e text\nlist: a,b,c,d,e\n", 8, "5 columns"},
      {"field: a text\ncategories: All\n", 4, "can't be a category's name"},
      {"field: a text\ncategories: A name that is too long\n", 4, "can't be a category's name"},
  };
  for (const auto& w : kWrong) {
    t = parseAppText(fieldsText(w.lines));
    const bool ok = t.errorLine == w.line && t.error.find(w.says) != std::string::npos;
    if (!ok) std::fprintf(stderr, "  %s-> line %d: %s\n", w.lines, t.errorLine, t.error.c_str());
    CHECK(ok);
  }
  std::string many;
  for (int i = 0; i < 25; ++i) many += "field: f" + std::to_string(i) + " text\n";
  CHECK(parseAppText(fieldsText("field: a choice x, " + std::string(300, 'y') + "\n")).error == "A choice is too long.");
  CHECK(parseAppText(fieldsText(many)).error == "An app has 24 fields at most.");
  // The samples.
  SampleCard card;
  CHECK(card.fields("contacts").fields.size() == 10 && card.fields("expenses").fields.size() == 7);
}

// --- Records --------------------------------------------------------------------------

void test_card_record_items() {
  const auto fieldsOf = [](const char* lines) {
    const AppText t = parseAppText(fieldsText(lines));
    CHECK(t.error.empty());
    return t.fields;
  };
  const CardFields f = fieldsOf("field: name text\nfield: n number 1 decimals\nfield: on date\nfield: k choice A, B\nfield: ok yes-no\nfield: note note\n");
  const auto through = [](const CardFields& f, const char* text) {
    // As read, and written again with nothing changed.
    const store::Incoming in = RecordsRig::asFields(text);
    store::Record r;
    r.id = 5;
    r.fields = in.fields;
    r.body = in.body;
    const RecordItem it = recordItemOf(f, r);
    std::string out;
    for (const store::Field& x : recordItemFields(f, it)) out += std::string(x.key) + ": " + std::string(x.value) + "\n";
    return out + (it.body.empty() ? "" : "\n" + std::string(it.body));
  };
  // All it has, what it has no field for, a field twice, and what cannot
  // be read: every bit of it kept.
  CHECK(through(f, "name: Ada\nn: 5\non: 2026-11-29\nk: B\nok: yes\n\nA note\nof two lines") ==
        "name: Ada\nn: 5\non: 2026-11-29\nk: B\nok: yes\n\nA note\nof two lines");
  CHECK(through(f, "old: x\nname: Ada\nname: Bo\nnote: odd\nok: yes\nolder: y") ==
        "name: Ada\nok: yes\nold: x\nname: Bo\nnote: odd\nolder: y\n");
  CHECK(through(f, "n: lots\non: some day\nk: C\nok: perhaps") == "n: lots\non: some day\nk: C\nok: perhaps\n");
  // Its category, in an app without any, and where it has.
  CHECK(through(f, "name: Ada\ncategory-number: 3\nok: no") == "name: Ada\nok: no\ncategory-number: 3\n");
  CHECK(through(fieldsOf("categories:\nfield: name text\n"), "category-number: 3\nname: Ada") == "name: Ada\ncategory-number: 3\n");
  // A note in an app that has none.
  CHECK(through(fieldsOf("field: name text\n"), "name: Ada\n\nKept") == "name: Ada\n\nKept");
  // A field renamed takes what is under its old key, and writes it under
  // the new; with both, the new one's counts and the old is kept.
  const CardFields renamed = fieldsOf("field: mobile was cell was tel phone\nfield: name text\n");
  CHECK(through(renamed, "name: Ada\ncell: 555-0142") == "mobile: 555-0142\nname: Ada\n");
  CHECK(through(renamed, "tel: 555-0100\ncell: 555-0142") == "mobile: 555-0100\ncell: 555-0142\n");
  CHECK(through(renamed, "cell: 555-0142\nmobile: 555-0199") == "mobile: 555-0199\ncell: 555-0142\n");
  {
    // Cleared, the old one does not come back.
    store::Record r;
    r.fields = RecordsRig::asFields("cell: 555-0142\nmobile: 555-0199").fields;
    RecordItem it = recordItemOf(renamed, r);
    it.values[0].clear();
    r.fields = recordItemFields(renamed, it);
    CHECK(recordItemOf(renamed, r).values[0].empty() && recordItemOf(renamed, r) == it);
  }
  // As a person reads them.
  CHECK(fieldShown(f.fields[1], "5") == "5.0" && fieldShown(f.fields[1], "5.25") == "5.25" && fieldShown(f.fields[1], "lots") == "lots");
  CHECK(fieldShown(f.fields[1], "-") == "-" && fieldShown(f.fields[1], "1.2.3") == "1.2.3" && fieldShown(f.fields[1], "") == "");
  CHECK(fieldShown(f.fields[2], "2026-11-29") == "29 Nov 26" && fieldShown(f.fields[2], "some day") == "some day");
  const int32_t day = static_cast<int32_t>(daysFromCivil(2026, 12, 1));
  CHECK(fieldShown(f.fields[2], "2026-11-29", day) == "29 Nov" && fieldShown(f.fields[2], "2025-11-29", day) == "29 Nov 25");
  CHECK(fieldShown(f.fields[4], "YES") == "Yes" && fieldShown(f.fields[4], "") == "No" && fieldShown(f.fields[4], "perhaps") == "perhaps");
  // A new record starts with its choices' first, today, and no.
  const CardFields e = SampleCard().fields("expenses");
  const RecordItem fresh = newRecordItem(e, day, 2);
  CHECK(fresh.values[kDate] == "2026-12-01" && fresh.values[kType] == "Meal" && fresh.values[kAmount].empty() &&
        fresh.values[kClaimed] == "no" && fresh.category == 2 && fresh.id == 0);

  // Titles and order.
  SampleCard card;
  RecordsRig r(card);
  r.put("contacts", people());
  r.put("contacts", {"mobile: 555-0190", "first: ada\nlast: example"});
  CHECK(r.titles("contacts", card.fields("contacts")) ==
        "Dummy, Dee; Dummy, Kit; Example Hardware; Example, Ada; example, ada; Fixture, Faye; Mockup, Gus; "
        "Placeholder, Cleo; Prototype, June; Sample, Ben; Specimen, Ivo; Template, Ezra; Testcase, Hana; ");
  r.put("expenses", spent());
  r.put("expenses", {"type: Other", "date: some day\ntype: Phone"});
  CHECK(r.titles("expenses", e) ==
        "Phone; Station Cafe; Corner Bakery; Example Rail; Sample Inn; Paper Shop; Other; Other");
  const CardFields byType = fieldsOf("field: type choice Meal, Travel, Lodging, Supplies\nfield: amount number\nsort: type, amount reverse\n");
  RecordBook book(byType, r.records, "card-expenses");
  std::string out;
  for (int i : book.list(true, 0)) out += std::string(book.all()[static_cast<size_t>(i)].values[1]) + " ";
  CHECK(out == "18.40 7.25 42 138.50 23.15 3   ");
}

// --- Contacts ---------------------------------------------------------------------------

void test_records_contacts() {
  SampleCard card;
  TestStore st;
  {
    RecordsRig r(card, &st);
    // Opened and left, it has nothing in flash but its categories.
    CHECK(r.open("Contacts") && r.at("screen=card:contacts page=1/1 overlay=none"));
    renderBoth(r.app, r.t, "records-contacts-empty");
    CHECK(r.count("contacts") == -1 && st.files.files.count("card-contacts.db") == 0);
    // New, and Done at once: nothing to keep.
    CHECK(r.button(0) == Refresh::Fast && r.at("screen=card:contacts:edit") && r.is("kb=letters"));
    renderBoth(r.app, r.t, "records-contacts-new");
    CHECK(r.button(0) == Refresh::Fast && r.at("screen=card:contacts page") && !r.is("kb=") && r.count("contacts") == -1);
    // New, and typed: Return goes to the next field, the numbers come up
    // for a phone, and Done keeps it.
    r.button(0);
    r.press(kShift);
    r.type("ada");
    CHECK(r.press(kReturn) == Refresh::Fast);
    r.press(kShift);
    r.type("examplx");
    r.press(kDel);
    r.type("e");
    r.press(kReturn);
    r.press(kReturn);
    CHECK(r.is("kb=numbers"));
    r.type("555-0142");
    renderBoth(r.app, r.t, "records-contacts-typing");
    CHECK(r.button(0) == Refresh::Fast && r.at("screen=card:contacts page=1/1 overlay=none"));
    CHECK(r.count("contacts") == 1 && r.at("contacts", 0) == "first: Ada\nlast: Example\nmobile: 555-0142\n\n");
  }
  // At the next boot, with more.
  RecordsRig r(card, &st);
  CHECK(r.count("contacts") == 1);
  std::vector<std::string> rest = people();
  rest.erase(rest.begin());
  r.put("contacts", rest);
  bool ok;
  store::Categories& cats = r.app.categories();
  const uint32_t personal = cats.list(cats.find("card-contacts")).findName("Personal")->number;
  {
    store::Fields f = RecordsRig::asFields(kPeople[0]).fields;
    store::setCategory(f, personal);
    store::Collection& c = *r.held("contacts");
    c.put(c.at(0).id, 1, "", f, RecordsRig::asFields(kPeople[0]).body, ok);
  }
  r.open("Contacts");
  renderBoth(r.app, r.t, "records-contacts-list");
  // Ada's page: the fourth, after the Dummies and Example Hardware.
  CHECK(r.row(3) == Refresh::Fast && r.at("screen=card:contacts:page"));
  renderBoth(r.app, r.t, "records-contacts-page");
  // Read, not changed: nothing is written.
  const uint32_t changes = r.held("contacts")->changes();
  CHECK(r.button(0) == Refresh::Fast && r.at("screen=card:contacts page=1/") && r.held("contacts")->changes() == changes);
  // A field tapped on it is changed on the form, the cursor at its end.
  r.row(3);
  CHECK(r.field(kMobile) == Refresh::Fast && r.at("screen=card:contacts:edit") && r.is("kb=numbers"));
  r.press(kDel);
  r.type("9");
  CHECK(r.button(0) == Refresh::Fast && r.at("contacts", 0).find("mobile: 555-0149\n") != std::string::npos);
  // Edit: the form, with no keyboard, and what is empty too.
  r.row(3);
  CHECK(r.button(1) == Refresh::Fast && r.at("screen=card:contacts:edit page=1/") && !r.is("kb="));
  renderBoth(r.app, r.t, "records-contacts-form");
  CHECK(r.fieldFurther(kHome) == Refresh::Fast && r.is("kb=numbers"));
  // Up and Down turn its pages with the keyboard open; a key comes back.
  r.tapKeyDown();
  r.type("555");
  CHECK(r.app.recordFieldAt(kHome).h > 0);
  // The category picker there is the record's own.
  CHECK(r.picker() == Refresh::Fast && r.is("overlay=popup"));
  CHECK(r.item(1) != Refresh::None);  // Work
  CHECK(r.at("contacts", 0).find("category: Work\n") != std::string::npos);
  CHECK(r.at("contacts", 0).find("home: 555\n") != std::string::npos);
  r.button(0);
  // The note: from the page when there is one, in the memo editor.
  r.row(3);
  for (int k = 0; k < 4 && r.app.recordFieldAt(kNote).h == 0; ++k) r.tapKeyDown();
  CHECK(r.field(kNote) == Refresh::Fast && r.at("screen=card:contacts:note"));
  renderBoth(r.app, r.t, "records-contacts-note");
  r.tap(200, memoLineY(0));
  r.type("x");
  CHECK(r.button(0) == Refresh::Fast && r.at("screen=card:contacts:page"));
  CHECK(r.at("contacts", 0).find("x") != std::string::npos);
  // Deleted there, its record stays; and the record, when it is asked for.
  r.field(kNote);
  CHECK(r.button(1) == Refresh::Fast && r.is("overlay=confirm_delete"));
  renderBoth(r.app, r.t, "records-contacts-delete-note");
  tapButton(r, 0);
  CHECK(r.at("screen=card:contacts:page page=1/1 overlay=none") && r.held("contacts")->at(0).body.empty());
  r.button(1);
  CHECK(r.button(1) == Refresh::Fast && r.is("overlay=confirm_delete"));
  renderBoth(r.app, r.t, "records-contacts-delete");
  tapButton(r, 1);  // Cancel
  CHECK(r.at("screen=card:contacts:edit") && r.count("contacts") == 12);
  r.button(1);
  tapButton(r, 0);
  CHECK(r.at("screen=card:contacts page") && r.count("contacts") == 11 && !r.is("overlay=confirm"));
  // By the menus.
  r.tap(kBarMenu, kBarY);
  renderBoth(r.app, r.t, "records-contacts-menu");
  tapMenu(r, 0);
  CHECK(r.at("screen=card:contacts:edit"));
  r.home();
  CHECK(r.at("screen=launcher") && r.count("contacts") == 11);

  // Held each way, with and without the keyboard.
  TestStore fresh;
  for (const Orientation o : {Orientation::RightEdgeUp, Orientation::RightEdgeDown}) {
    RecordsRig w(card, &fresh, heldAs(o));
    if (w.count("contacts") < 0) w.put("contacts", people());
    const std::string name = o == Orientation::RightEdgeUp ? "records-turned-contacts" : "records-turned-down-contacts";
    w.open("Contacts");
    renderBoth(w.app, w.t, (name + "-list").c_str());
    w.row(3);
    renderBoth(w.app, w.t, (name + "-page").c_str());
    w.button(1);
    renderBoth(w.app, w.t, (name + "-form").c_str());
    w.field(kLast);
    renderBoth(w.app, w.t, (name + "-typing").c_str());
    CHECK(w.button(0) == Refresh::Fast && w.at("screen=card:contacts page"));
  }
  // Turned while it is open, everywhere in it.
  Settings turning = testDefaults();
  turning.buttons[static_cast<int>(Control::LeftButton)] = ButtonAction::Rotation;
  for (int where = 0; where < 4; ++where) {
    RecordsRig w(card, &fresh, turning);
    w.open("Contacts");
    w.tapKeyDown();
    if (where > 0) w.row(0);
    if (where > 1) w.button(1);
    if (where > 2) w.field(kLast);
    const std::string was = w.where().substr(0, w.where().find(" page"));
    for (int k = 0; k < 2; ++k) {
      // The side buttons trade when it is held right edge up.
      CHECK(w.key(k == 0 ? Key::LeftButton : Key::RightButton) == Refresh::Full && w.at(was.c_str()));
      Screen sc;
      Surface s = sc.surface(RenderMode::Mono);
      w.app.draw(s, w.t);
    }
    w.home();
    CHECK(w.at("screen=launcher") && w.count("contacts") == 12);
  }
  // With the keyboard open on the list a letter goes to its first.
  RecordsRig k(card, &fresh);
  k.put("contacts", people());  // 24, so more than a page
  k.open("Contacts");
  k.tap(kBarKeyboard, kBarY);
  CHECK(k.at("screen=card:contacts page=1/") && k.type("t") == Refresh::Fast && !k.at("screen=card:contacts page=1/"));
  CHECK(k.type("d") == Refresh::Fast && k.at("screen=card:contacts page=1/") && k.type("z") == Refresh::None);
  // A record opened from it is to be read.
  k.row(0);
  CHECK(k.at("screen=card:contacts:page") && !k.is("kb="));
  // The 5-way navigator goes down the list, over its pages, and opens one.
  RecordsRig n(card, &fresh, navigatorAs());
  n.open("Contacts");
  nav(n, NavMove::Down);
  CHECK(n.is("focus=1"));
  renderBoth(n.app, n.t, "records-contacts-focus");
  for (int i = 0; i < 16; ++i) nav(n, NavMove::Down);
  CHECK(n.is("focus=17") && n.at("screen=card:contacts page=2/"));
  nav(n, NavMove::Up);
  CHECK(nav(n, NavMove::Go) == Refresh::Fast && n.at("screen=card:contacts:page"));
}

// --- Expenses -----------------------------------------------------------------------------

void test_records_expenses() {
  SampleCard card;
  TestStore st;
  RecordsRig r(card, &st);
  r.put("expenses", spent());
  r.open("Expenses");
  renderBoth(r.app, r.t, "records-expenses-list");
  // A box in the list is ticked in place, and the foot follows.
  CHECK(r.tapAt(r.app.recordColumnAt(0, 0)) == Refresh::Fast && r.at("screen=card:expenses page=1/1 overlay=none"));
  CHECK(r.at("expenses", 3).find("claimed: yes") != std::string::npos);
  r.tapAt(r.app.recordColumnAt(0, 0));
  CHECK(r.at("expenses", 3).find("claimed: no") != std::string::npos);
  // The page, the form, and everything on it.
  r.row(2);
  CHECK(r.at("screen=card:expenses:page page=1/1"));
  renderBoth(r.app, r.t, "records-expenses-page");
  // A choice tapped on the page opens on the form, and is kept by Done.
  r.button(1);
  renderBoth(r.app, r.t, "records-expenses-form");
  CHECK(r.field(kType) == Refresh::Fast && r.is("overlay=popup"));
  renderBoth(r.app, r.t, "records-expenses-choice");
  CHECK(r.item(5) != Refresh::None && r.is("overlay=none"));
  CHECK(r.field(kDate) == Refresh::Fast && r.item(1) == Refresh::Fast && r.is("overlay=set_date"));
  renderBoth(r.app, r.t, "records-expenses-date");
  r.tap(kSpinUpAt.x, kSpinUpAt.y);
  tapButton(r, 0);
  CHECK(r.is("overlay=none") && r.toggle(kReceipt, 0) == Refresh::Fast && r.toggle(kReceipt, 0) == Refresh::None);
  CHECK(r.toggle(kClaimed, 0) == Refresh::Fast);
  CHECK(r.at("expenses", 1).find("Travel") != std::string::npos);  // not until Done
  r.button(0);
  CHECK(r.at("expenses", 1) == "date: 2026-11-28\ntype: Other\namount: 42\npaid-to: Example Rail\nreceipt: no\nclaimed: no\n\n");
  // No date, and Today.
  r.row(1);
  CHECK(r.at("screen=card:expenses:page"));
  CHECK(r.field(kDate) == Refresh::Fast && r.at("screen=card:expenses:edit page=1/") && r.is("overlay=popup"));
  r.item(2);
  r.button(0);
  // Without one it is the last, in either order.
  const CardFields f = card.fields("expenses");
  CHECK(r.titles("expenses", f).find("Station Cafe; ") == 0);
  // A new one starts with today, and the list's total has it.
  r.button(0);
  CHECK(r.is("kb=numbers"));
  r.type("100");
  renderBoth(r.app, r.t, "records-expenses-new");
  r.button(0);
  CHECK(r.at("expenses", 6).rfind("date: 2026-11-29\ntype: Meal\namount: 100\n", 0) == 0);
  renderBoth(r.app, r.t, "records-expenses-total");
  // Its preference, and the foot by it.
  r.tap(kBarMenu, kBarY);
  r.tap(200, 26);  // Options
  tapMenu(r, 0);
  CHECK(r.is("overlay=app_prefs"));
  tapRow(r, 0);
  r.item(1);
  tapButton(r, 0);
  CHECK(r.at("screen=card:expenses page=1/1 overlay=none") && logged("ui: card state saved app=expenses"));
  renderBoth(r.app, r.t, "records-expenses-not-claimed");
  // A choice that is no longer one stays until another is chosen.
  card.put("expenses", "app.txt", "pxos-app: 1\nname: Expenses\nfield: type choice Tea, Coffee\nfield: amount number\nlist: title, amount\n");
  r.home();
  r.open("Expenses");
  r.row(0);
  r.field(0);
  renderBoth(r.app, r.t, "records-choice-gone");
  CHECK(r.is("overlay=popup"));
  r.item(2);
  CHECK(r.at("expenses", 0).find("type: Meal\n") != std::string::npos);
  r.field(0);
  r.item(1);
  r.button(0);
  CHECK(r.at("expenses", 0).find("type: Coffee\n") != std::string::npos);
  // What the app no longer lists is all there.
  CHECK(r.at("expenses", 0).find("paid-to: Corner Bakery\n") != std::string::npos);

  RecordsRig w(card, &st, heldAs(Orientation::RightEdgeUp));
  card.copy("apps/expenses");
  w.open("Expenses");
  renderBoth(w.app, w.t, "records-turned-expenses-list");
  w.row(0);
  renderBoth(w.app, w.t, "records-turned-expenses-page");
  w.button(1);
  renderBoth(w.app, w.t, "records-turned-expenses-form");
}

// --- Leaving in the middle -------------------------------------------------------------

// However a record being typed is left, what was typed is kept, once.
void test_records_editing() {
  SampleCard card;
  card.copy("apps/counter");
  const char* const kHow[] = {"home", "sleep", "deep sleep", "another app", "the same app", "preferences", "restart",
                              "keyboard", "menu new", "note"};
  for (const char* how : kHow) {
    for (const bool fresh : {true, false}) {
      TestStore st;
      RecordsRig r(card, &st);
      if (!fresh) r.put("contacts", {"first: Ada\nold: kept\n\nA note"});
      r.open("Contacts");
      if (fresh) {
        r.button(0);
      } else {
        r.row(0);
        r.button(1);
        r.field(kFirst);
      }
      CHECK(r.at("screen=card:contacts:edit") && r.is("kb=letters"));
      r.type("x");
      const std::string h = how;
      if (h == "home") r.home();
      if (h == "sleep" || h == "deep sleep") r.app.sleep(r.t += 1000, 80);
      if (h == "another app") r.open("Counter");
      if (h == "the same app") r.open("Contacts");
      if (h == "preferences" || h == "restart") r.home();
      if (h == "keyboard") {
        r.tap(kBarKeyboard, kBarY);
        CHECK(r.at("screen=card:contacts:edit") && !r.is("kb="));
        r.button(0);
      }
      if (h == "menu new") {
        r.tap(kBarMenu, kBarY);
        tapMenu(r, 0);
        CHECK(r.at("screen=card:contacts:edit"));
        r.home();
      }
      if (h == "note") {
        for (int k = 0; k < 8 && r.app.recordFieldAt(kNote).h == 0; ++k) r.tapKeyDown();
        r.field(kNote);
        CHECK(r.at("screen=card:contacts:note"));
        r.home();
      }
      if (h == "sleep") {
        CHECK(r.app.wake(r.t += 1000, r.app.clockMs(r.t)) == Refresh::Full && r.at("screen=card:contacts:edit"));
        r.button(0);
      }
      CHECK(r.count("contacts") == 1);
      CHECK(r.at("contacts", 0) == (fresh ? "first: x\n\n" : "first: Adax\nold: kept\n\nA note"));
      // And it is in flash.
      store::Collection c("card-contacts", &st.files);
      c.load();
      CHECK(c.count() == 1 && RecordsRig::text(c, 0).rfind(fresh ? "first: x\n" : "first: Adax\n", 0) == 0);
    }
  }
  // A record emptied is kept until it is deleted.
  TestStore st;
  RecordsRig r(card, &st);
  r.put("contacts", {"first: A"});
  r.open("Contacts");
  r.row(0);
  r.button(1);
  r.field(kFirst);
  r.press(kDel);
  r.button(0);
  CHECK(r.count("contacts") == 1 && r.at("contacts", 0) == "\n");
  renderBoth(r.app, r.t, "records-blank");
  r.row(0);
  CHECK(r.at("screen=card:contacts:page"));
  renderBoth(r.app, r.t, "records-blank-page");
  r.button(0);
  // A field holds so much, and an amount only figures.
  r.button(0);
  r.showEach = false;
  for (int i = 0; i < 210; ++i) r.press(keyOf('a'));
  renderBoth(r.app, r.t, "records-long-field");
  r.button(0);
  CHECK(r.at("contacts", 1) == "first: " + std::string(kMaxTypedBytes, 'a') + "\n\n");
  r.open("Expenses");
  r.button(0);
  r.type("1");
  r.press(keyOf('$'));
  r.press(kSpace);
  r.type("2");
  r.button(0);
  CHECK(r.at("expenses", 0).find("amount: 12\n") != std::string::npos);
  // The restore a sync makes while one is on show: the list, as it is now.
  r.open("Contacts");
  r.row(0);
  r.app.beforeSync();
  store::Collection& c = *r.held("contacts");
  for (int i = c.count(); i > 0; --i) c.remove(c.at(0).id);
  CHECK(r.app.afterSync() == Refresh::Fast && r.at("screen=card:contacts page=1/1"));
}

// --- Categories -------------------------------------------------------------------------

void test_records_categories() {
  SampleCard card;
  TestStore st;
  RecordsRig r(card, &st);
  r.put("contacts", people());
  r.open("Contacts");
  store::Categories& cats = r.app.categories();
  const int cat = cats.find("card-contacts");
  CHECK(cats.list(cat).count() == 2);
  r.picker();
  renderBoth(r.app, r.t, "records-contacts-categories");
  r.item(2);  // Work
  CHECK(r.is("category=\"Work\"") && r.at("screen=card:contacts page=1/1"));
  // A new one is in the category showing.
  r.button(0);
  r.type("z");
  r.button(0);
  CHECK(r.at("contacts", 12) == "first: z\ncategory: Work\n\n");
  // One given a category and nothing else is not kept, as a memo is not.
  r.button(0);
  r.picker();
  r.item(0);
  CHECK(r.at("screen=card:contacts:edit") && r.button(0) == Refresh::Fast && r.count("contacts") == 13);
  // Edit Categories: a rename rewrites its card files, and a delete moves
  // its records to Unfiled.
  r.picker();
  r.item(4);
  CHECK(r.is("overlay=edit_categories"));
  renderBoth(r.app, r.t, "records-contacts-edit-categories");
  tapButton(r, 2);
  for (int i = 0; i < 4; ++i) r.press(kDel);
  r.type("jobs");
  tapButton(r, 0);
  CHECK(cats.list(cat).findName("jobs") && r.at("contacts", 12) == "first: z\ncategory: jobs\n\n");
  CHECK(r.held("contacts")->at(12).cardPending);
  tapButton(r, 3);
  CHECK(r.is("overlay=category_question"));
  renderBoth(r.app, r.t, "records-contacts-delete-category");
  tapButton(r, 0);
  CHECK(!cats.list(cat).findName("jobs") && r.at("contacts", 12) == "first: z\n\n");
  tapButton(r, 0);
  CHECK(r.at("screen=card:contacts page=1/") && r.is("overlay=none category=\"Unfiled\""));
  // Nobody else's names are touched, and the next boot has these.
  CHECK(cats.list(kCatMemos).findName("Work") && cats.list(kCatTasks).findName("Work"));
  RecordsRig again(card, &st);
  CHECK(again.app.categories().list(again.app.categories().find("card-contacts")).count() == 1);
  // An app with none has no picker.
  card.app("plain", "Plain", "", "field: name text\n");
  card.card.files.erase("/pxos/apps/plain/main.lua");
  again.relist();
  again.open("Plain");
  renderBoth(again.app, again.t, "records-no-categories");
  CHECK(again.picker() == Refresh::None && again.at("screen=card:plain"));
}

// --- The app gone, changed or broken ------------------------------------------------------

void test_records_outlive_the_app() {
  SampleCard card;
  TestStore st;
  const std::string ada = std::string(kPeople[0]).substr(0, std::string(kPeople[0]).find("\n\n"));
  {
    RecordsRig r(card, &st);
    r.put("contacts", people());
    // Its folder deleted while it is open.
    r.open("Contacts");
    card.remove("contacts");
    r.relist();
    r.row(3);
    r.field(kMobile);
    r.type("7");
    r.button(0);
    CHECK(r.at("contacts", 0).find("mobile: 555-01427\n") != std::string::npos);
    r.home();
    CHECK(!r.open("Contacts"));
  }
  {
    // A boot without it, and with the card out: they are there.
    RecordsRig r(card, &st);
    CHECK(r.count("contacts") == 12 && !r.open("Contacts"));
    card.where = CardAt::Out;
  }
  {
    RecordsRig r(card, &st);
    CHECK(r.count("contacts") == 12);
    card.where = CardAt::In;
  }
  // Its app.txt broken in every way there is: it does not open, says why,
  // and its records are as they were.
  std::string good;
  for (const char* bad : {"", "junk", "pxos-app: 2\n", "pxos-app: 1\nname: Contacts\nfield: x\n", "pxos-app: 1\nname: Contacts\n"}) {
    card.put("contacts", "app.txt", bad);
    RecordsRig r(card, &st);
    const auto flash = st.files.files;
    r.open("contacts");
    CHECK(r.onAlert() && r.count("contacts") == 12 && st.files.files == flash);
  }
  // Put back with a field gone, one renamed, and a new one: the records
  // say so, and keep what it no longer lists. Put back whole, it is there.
  card.put("contacts", "app.txt", "pxos-app: 1\nname: Contacts\nfield: cell was mobile phone\nfield: last text\nfield: nick text\ntitle: last\n");
  {
    RecordsRig r(card, &st);
    r.open("Contacts");
    for (int i = 0; i < 12; ++i)
      if (r.at("contacts", i).find("last: Sample\n") != std::string::npos) {
        // By its title, B for Ben's: the list is by the order made.
        r.row(i);
      }
    CHECK(r.at("screen=card:contacts:page"));
    r.button(1);
    r.field(2);
    r.type("bee");
    r.button(0);
    CHECK(r.at("contacts", 1) == "cell: 555-0117\nlast: Sample\nnick: bee\nfirst: Ben\n\n");
    CHECK(r.at("contacts", 2).find("email: cleo@example.com\n") != std::string::npos);
  }
  card.copy("apps/contacts");
  RecordsRig r(card, &st);
  r.open("Contacts");
  CHECK(r.count("contacts") == 12 && r.at("contacts", 1) == "cell: 555-0117\nlast: Sample\nnick: bee\nfirst: Ben\n\n");
  // A file of them that does not read: said so, and left as it is.
  st.files.files["card-contacts.db"][0] = 'x';
  const auto flash = st.files.files;
  RecordsRig u(card, &st);
  u.open("Contacts");
  CHECK(u.onAlert() && logged("Its records can't be read."));
  renderBoth(u.app, u.t, "records-unreadable");
  CHECK(st.files.files == flash);
}

void test_records_not_saved() {
  SampleCard card;
  TestStore st;
  RecordsRig r(card, &st);
  r.open("Contacts");
  // The flash full at the first record: said so, however it is left.
  for (const bool home : {false, true}) {
    r.open("Contacts");
    st.files.failAll = true;
    r.button(0);
    r.type("ada");
    if (home) {
      r.home();
    } else {
      r.button(0);
    }
    CHECK(r.is("overlay=alert") && logged("ok=0"));
    renderBoth(r.app, r.t, home ? "records-not-saved-home" : "records-not-saved");
    tapButton(r, 0);
    st.files.failAll = false;
  }
  // It is in memory, and the next save that works writes it too.
  CHECK(r.count("contacts") == 2);
  r.open("Contacts");
  r.row(0);
  r.button(1);
  r.field(kLast);
  r.type("z");
  r.button(0);
  store::Collection c("card-contacts", &st.files);
  c.load();
  CHECK(c.count() == 2);
  // A tick, a category, a note and a delete.
  r.put("expenses", spent());
  r.open("Expenses");
  st.files.failAll = true;
  r.tapAt(r.app.recordColumnAt(0, 0));
  CHECK(r.is("overlay=alert"));
  tapButton(r, 0);
  r.row(0);
  r.picker();
  r.item(0);
  CHECK(r.is("overlay=alert"));
  tapButton(r, 0);
  r.home();
  CHECK(r.at("screen=launcher"));
}

// --- Scripts with records -------------------------------------------------------------------

void test_records_scripts() {
  SampleCard card;
  const auto withScript = [&](const std::string& script) {
    std::string text;
    card.read("expenses", "app.txt", text);
    card.put("expenses", "app.txt", text);
    card.put("expenses", "main.lua", script);
  };
  // What records() gives: each on the list, in its order, with its fields.
  withScript(R"(
function footer()
  local out = ""
  for r in records() do
    assert(type(r.claimed) == "boolean" and math.type(r.amount) ~= "integer" and type(r.date) == "string")
    out = out .. r.type:sub(1, 1) .. (r.claimed and "!" or "") .. (r.note ~= "" and "*" or "")
  end
  state.n = (state.n or 0) + 1
  return out .. " " .. state.n .. pref.total
end
)");
  TestStore st;
  RecordsRig r(card, &st);
  r.put("expenses", spent());
  r.open("Expenses");
  CHECK(r.at("screen=card:expenses page=1/1 overlay=none"));
  renderBoth(r.app, r.t, "records-script-foot");
  // Its state is kept, and it is asked again only when the list changes.
  r.row(0);
  r.button(0);
  r.home();
  CHECK(saved(st, "expenses") == "n = 1");
  r.open("Expenses");
  r.tapAt(r.app.recordColumnAt(0, 0));
  r.picker();
  r.item(3);  // Unfiled: the same records, another list
  r.home();
  CHECK(saved(st, "expenses") == "n = 4");
  // None at all.
  withScript("function footer() local n = 0 for r in records() do n = n + 1 end return n .. ' of them' end");
  {
    TestStore none;
    RecordsRig e(card, &none);
    e.open("Expenses");
    CHECK(e.at("screen=card:expenses page=1/1 overlay=none"));
  }
  // However one goes wrong, the app says so, and is there.
  const struct {
    const char *script, *what;
  } kWrong[] = {
      {"function footer(", "near <eof>"},
      {"error('at once')", "at once"},
      {"function footer() return nothing.x end", "attempt to index a nil value"},
      {"function footer() return {} end", "footer() did not return text"},
      {"function footer() end", "footer() did not return text"},
      {"footer = 5", "attempt to call"},
      {"function footer() while true do end end", "It ran for too long"},
      {"function footer() for i = 1, 1e9 do records() end end", "It ran for too long"},
      {"function footer() local t = {} for r in records() do t[#t + 1] = string.rep('x', 1e6) end return #t end", "memory"},
      {"function footer() state.x = {} return 'x' end", "state.x is not"},
      {"function footer() return string.rep('x', 201) end", "text of 201 bytes"},
  };
  for (const auto& w : kWrong) {
    withScript(w.script);
    RecordsRig e(card, &st);
    e.open("Expenses");
    const bool said = e.at("screen=card:expenses page=1/1 overlay=alert") && logged(w.what);
    if (!said) std::fprintf(stderr, "  %s: %s\n", w.script, e.where().c_str());
    CHECK(said);
    if (std::strcmp(w.what, "at once") == 0) renderBoth(e.app, e.t, "records-script-wrong");
    tapButton(e, 0);
    // Once, and the records go on.
    CHECK(e.at("screen=card:expenses page=1/1 overlay=none"));
    const std::string was = e.at("expenses", 0);
    e.row(0);
    e.button(1);
    e.toggle(kClaimed, 1);
    e.button(0);
    CHECK(e.at("screen=card:expenses page=1/1 overlay=none") && e.count("expenses") == 6);
  }
  // Goes wrong later, for a record there was not before.
  withScript("function footer() for r in records() do if r.amount == 99 then error('ninety-nine') end end return 'ok' end");
  RecordsRig e(card, &st);
  e.open("Expenses");
  e.button(0);
  e.type("99");
  e.button(0);
  CHECK(e.at("screen=card:expenses page=1/1 overlay=alert") && logged("ninety-nine") && e.count("expenses") == 7);
  // records() in an app that has no fields.
  CHECK(endsInAlert("function view() for r in records() do end end", "broken/main.lua:1", "this app has no fields"));
  // An app with fields and no script, and with an empty one.
  for (const char* script : {"", "-- nothing here\n"}) {
    withScript(script);
    RecordsRig n(card, &st);
    n.open("Expenses");
    CHECK(n.at("screen=card:expenses page=1/1 overlay=none"));
    n.home();
  }
}

// --- Through a deep sleep ---------------------------------------------------------------

// Wherever one is when the device goes to sleep, a deep sleep's wake is back
// there, and looks as a light sleep's does.
void test_records_deep_sleep() {
  SampleCard card;
  card.copy("apps/counter");
  Screen a, b;
  // Asleep where `r` is; then awake from a light sleep, and from a deep
  // one, in another App, which is given back.
  const auto through = [&](RecordsRig& r, TestStore& st, const char* where, const Settings& s = testDefaults()) {
    r.app.sleep(r.t += 1000, 80);
    auto deep = CardRig::woken(r, &st, true, s);
    r.app.wake(r.t += 1000, r.app.clockMs(r.t));
    Surface sa = a.surface(RenderMode::Mono), sb = b.surface(RenderMode::Mono);
    sa.setOrientation(s.orientation);
    sb.setOrientation(s.orientation);
    r.app.draw(sa, r.t);
    deep->app.draw(sb, deep->t);
    const bool same = r.where() == deep->where() && deep->at(where) && a.px == b.px;
    if (!same) std::fprintf(stderr, "  light: %s\n  deep:  %s\n  want:  %s\n", r.where().c_str(), deep->where().c_str(), where);
    CHECK(same);
    CHECK(deep->settle() == Refresh::None);
    return deep;
  };
  for (const Orientation o : {Orientation::Upright, Orientation::RightEdgeUp}) {
    const Settings s = heldAs(o);
    TestStore st;
    RecordsRig r(card, &st, s);
    std::vector<std::string> many;
    for (int k = 0; k < 5; ++k)
      for (const std::string& p : people()) many.push_back(p);
    r.put("contacts", many);
    r.put("expenses", spent());
    // The list, from the first and from another page, with its foot. The
    // side buttons trade when it is held right edge up.
    const Key down = turned(o) ? Key::LeftButton : Key::RightButton;
    r.open("Contacts");
    through(r, st, "screen=card:contacts page=1/", s);
    r.key(down);
    r.key(down);
    auto deep = through(r, st, "screen=card:contacts page=3/", s);
    // Up and Down go on from there.
    deep->key(down);
    CHECK(deep->at("screen=card:contacts page=4/"));
    // A record's page and form, each from its page; Done is to the list's.
    r.row(1);
    deep = through(r, st, "screen=card:contacts:page page=1/", s);
    tapLowerLeft(*deep, 0);
    CHECK(deep->at("screen=card:contacts page=3/"));
    r.button(1);
    through(r, st, "screen=card:contacts:edit page=1/", s);
    const bool more = r.key(down) != Refresh::None;  // Compact's is one page
    through(r, st, more ? "screen=card:contacts:edit page=2/" : "screen=card:contacts:edit page=1/1", s);
    r.home();
    r.open("Expenses");
    deep = through(r, st, "screen=card:expenses page=1/", s);
    renderBoth(deep->app, deep->t, o == Orientation::Upright ? "records-woken-list" : "records-turned-woken-list");
    // What was sent to Home stays there: the launcher wakes to itself.
    r.home();
    r.app.sleep(r.t += 1000, 80);
    CHECK(CardRig::woken(r, &st, true, s)->at("screen=launcher"));
  }

  // A category, kept; and one with no records in it.
  TestStore st;
  RecordsRig r(card, &st);
  r.put("contacts", people());
  r.open("Contacts");
  store::Categories& cats = r.app.categories();
  const uint32_t work = catNumber(r.app, cats.find("card-contacts"), "Work");
  bool stored;
  r.picker();
  r.item(2);
  CHECK(r.is("category=\"Work\""));
  auto deep = through(r, st, "screen=card:contacts page=1/1");
  CHECK(deep->is("category=\"Work\""));
  // A new record under it is of it.
  tapLowerLeft(*deep, 0);
  deep->type("q");
  deep->app.sleep(deep->t += 1000, 80);
  CHECK(RecordsRig::text(*deep->records.get("card-contacts"), 12) == "first: q\ncategory: Work\n\n");
  // Deleted on the way: All.
  r.app.sleep(r.t += 1000, 80);
  cats.remove(r.app.categories().find("card-contacts"), work, stored);
  CHECK(!CardRig::woken(r, &st)->is("category="));
}

// Nothing half done is lost to one.
void test_records_deep_sleep_typing() {
  SampleCard card;
  const auto text = [](RecordsRig& r, CardRig& deep, const char* key) {
    (void)r;
    return RecordsRig::text(*deep.records.get(store::cardRecordsName(key)), 0);
  };
  // A new record, being typed: kept, and its form there to go on with.
  {
    TestStore st;
    RecordsRig r(card, &st);
    r.open("Contacts");
    r.button(0);
    r.type("aj");
    r.app.sleep(r.t += 1000, 80);
    const auto deep = CardRig::woken(r, &st);
    CHECK(deep->at("screen=card:contacts:edit page=1/") && !deep->is("kb="));
    renderBoth(deep->app, deep->t, "records-woken-form");
    CHECK(text(r, *deep, "contacts") == "first: aj\n\n");
    // It goes on as the same record.
    const Rect f = deep->app.recordFieldAt(kLast);
    const Point p = deep->app.tapPoint({f.right() - 20, f.y, 10, f.h});
    deep->tap(p.x, p.y);
    deep->type("x");
    tapLowerLeft(*deep, 0);
    CHECK(deep->records.get("card-contacts")->count() == 1 && text(r, *deep, "contacts") == "first: aj\nlast: x\n\n");
  }
  // One with nothing in it yet: still nothing, and its form.
  {
    TestStore st;
    RecordsRig r(card, &st);
    r.open("Expenses");
    r.button(0);
    r.app.sleep(r.t += 1000, 80);
    const auto deep = CardRig::woken(r, &st);
    CHECK(deep->at("screen=card:expenses:edit") && !deep->records.get("card-expenses"));
    tapLowerLeft(*deep, 0);
    CHECK(deep->at("screen=card:expenses page=1/1") && !deep->records.get("card-expenses"));
  }
  // A choice just made, over its dialog; a note being typed, of a record
  // there is and of a new one; and one to read, at its page.
  {
    TestStore st;
    RecordsRig r(card, &st);
    r.put("contacts", {"first: Ada"});
    r.open("Contacts");
    r.row(0);
    r.button(1);
    r.fieldFurther(kNote);
    CHECK(r.at("screen=card:contacts:note") && r.is("kb=letters"));
    r.type("call");
    r.app.sleep(r.t += 1000, 80);
    const auto deep = CardRig::woken(r, &st);
    CHECK(deep->at("screen=card:contacts:note page=1/1 overlay=none kb=off"));
    renderBoth(deep->app, deep->t, "records-woken-note");
    CHECK(text(r, *deep, "contacts") == "first: Ada\n\ncall");
    // Done in it is the form it was opened from.
    tapLowerLeft(*deep, 0);
    CHECK(deep->at("screen=card:contacts:edit"));
  }
  {
    TestStore st;
    RecordsRig r(card, &st);
    r.open("Contacts");
    r.button(0);
    r.type("bo");
    r.fieldFurther(kNote);
    r.type("hi");
    r.app.sleep(r.t += 1000, 80);
    const auto deep = CardRig::woken(r, &st);
    CHECK(deep->at("screen=card:contacts:note page=1/1 overlay=none kb=off"));
    CHECK(text(r, *deep, "contacts") == "first: bo\n\nhi" && deep->records.get("card-contacts")->count() == 1);
  }
  {
    TestStore st;
    RecordsRig r(card, &st);
    std::string note;
    for (int i = 0; i < 300; ++i) note += "line " + std::to_string(i) + "\n";
    r.put("contacts", {"first: Ada\n\n" + note});
    r.open("Contacts");
    r.row(0);
    r.fieldFurther(kNote);
    CHECK(r.at("screen=card:contacts:note page=1/"));
    for (int i = 0; i < 4; ++i) r.tapKeyDown();
    r.app.sleep(r.t += 1000, 80);
    const auto deep = CardRig::woken(r, &st);
    CHECK(deep->at("screen=card:contacts:note page=5/"));
    tapLowerLeft(*deep, 0);
    CHECK(deep->at("screen=card:contacts:page"));
  }
  {
    TestStore st;
    RecordsRig r(card, &st);
    r.put("expenses", spent());
    r.open("Expenses");
    r.row(0);
    r.button(1);
    r.field(kType);
    r.item(1);
    r.toggle(kReceipt, 1);
    r.field(kDate);
    r.item(1);
    CHECK(r.is("overlay=set_date"));
    r.app.sleep(r.t += 1000, 80);
    const auto deep = CardRig::woken(r, &st);
    CHECK(deep->at("screen=card:expenses:edit page=1/") && deep->is("overlay=none"));
    CHECK(deep->records.get("card-expenses")->count() == 6 &&
          RecordsRig::text(*deep->records.get("card-expenses"), 3).find("type: Travel") != std::string::npos);
  }
}

// What was open is not there at the wake: the launcher, or the list, and not
// a word about it.
void test_records_deep_sleep_gone() {
  const auto wakes = [](const char* where, const std::function<void(AppsCard&, RecordsRig&)>& change, bool state = true) {
    SampleCard card;
    TestStore st;
    RecordsRig r(card, &st);
    r.put("expenses", spent());
    r.open("Expenses");
    r.row(0);
    r.app.sleep(r.t += 1000, 80);
    change(card, r);
    const auto deep = CardRig::woken(r, &st, state);
    const bool ok = deep->at(where) && deep->is("overlay=none");
    if (!ok) std::fprintf(stderr, "  %s, not %s\n", deep->where().c_str(), where);
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    deep->app.draw(s, deep->t);
    deep->settle();
    deep->app.draw(s, deep->t);
    // And it all works.
    deep->key(Key::BottomButton);
    deep->open("Contacts");
    return ok && (card.where != CardAt::In || !card.card.mounted || deep->at("screen=card:contacts page=1/1 overlay=none"));
  };
  const char* const kLauncher = "screen=launcher page=1/1";
  CHECK(wakes("screen=card:expenses:page", [](AppsCard&, RecordsRig&) {}));
  // The card out, or taken out as it is read.
  CHECK(wakes(kLauncher, [](AppsCard& c, RecordsRig&) { c.where = CardAt::Out; }));
  CHECK(wakes(kLauncher, [](AppsCard& c, RecordsRig&) { c.card.mounted = false; }));
  // The app gone, broken, or another kind; its script broken, or gone.
  CHECK(wakes(kLauncher, [](AppsCard& c, RecordsRig&) { c.remove("expenses"); }));
  CHECK(wakes(kLauncher, [](AppsCard& c, RecordsRig&) { c.put("expenses", "app.txt", "pxos-app: 1\nfeild: x\n"); }));
  CHECK(wakes(kLauncher, [](AppsCard& c, RecordsRig&) { c.put("expenses", "app.txt", "pxos-app: 1\n"); }));
  CHECK(wakes("screen=card:expenses page=1/1", [](AppsCard& c, RecordsRig&) {
    c.put("expenses", "app.txt", "pxos-app: 1\n");
    c.put("expenses", "main.lua", "function view() return screen {} end");
  }));
  CHECK(wakes("screen=card:expenses:page", [](AppsCard& c, RecordsRig&) { c.put("expenses", "main.lua", "oops("); }));
  CHECK(wakes("screen=card:expenses:page", [](AppsCard& c, RecordsRig&) {
    c.put("expenses", "main.lua", "function footer() error('no') end");
  }));
  CHECK(wakes("screen=card:expenses:page", [](AppsCard& c, RecordsRig&) {
    c.card.files.erase("/pxos/apps/expenses/main.lua");
  }));
  // Fewer fields than there were, and an icon that is wrong.
  CHECK(wakes("screen=card:expenses:page", [](AppsCard& c, RecordsRig&) {
    c.put("expenses", "app.txt", "pxos-app: 1\nname: Expenses\nfield: amount number\n");
    c.put("expenses", "icon.txt", "x");
  }));
  // The record deleted: the list.
  CHECK(wakes("screen=card:expenses page=1/1", [](AppsCard&, RecordsRig& r) {
    store::Collection& c = *r.held("expenses");
    for (int i = c.count(); i > 0; --i) c.remove(c.at(0).id);
  }));
  // Where it was not kept (the NVS full, say): the app, at its start.
  CHECK(wakes("screen=card:expenses page=1/1", [](AppsCard&, RecordsRig&) {}, false));

  // A script that fails at the wake, as it starts and as it is shown.
  for (const char* script : {"oops(", "error('no')", "function view() error('no') end", "while true do end"}) {
    AppsCard card;
    card.copy("apps/counter");
    TestStore st;
    CardRig r(card, testDefaults(), &st);
    r.open("Counter");
    tapLowerLeft(r, 1);
    r.app.sleep(r.t += 1000, 80);
    card.put("counter", "main.lua", script);
    CHECK(CardRig::woken(r, &st)->at("screen=launcher page=1/1 overlay=none") && saved(st, "counter") == "n = 1");
  }

  // The sleep record of a build that always woke to the launcher from a
  // card app, read by this one; and what this one writes, as that one read
  // it: a screen it knew, and no more asked of it.
  SampleCard card;
  TestStore st;
  for (int screen = kResumeCardFirst; screen <= kResumeCardLast; ++screen) {
    RecordsRig r(card, &st);
    r.open("Contacts");
    r.button(0);
    r.app.sleep(r.t += 1000, 80);
    ResumeState rs = r.app.resumeState(r.t);
    CHECK(rs.screen <= 21 && rs.memoId != 0 && rs.placeholder == 0 && resumesCardApp(rs));
    rs.screen = static_cast<uint8_t>(screen);
    rs.memoId = 0;
    CHECK(!resumesCardApp(rs));
    RecordsRig n(card, &st);
    n.app.setAppPrefs(r.app.appPrefs());
    n.app.restore(rs, n.t, rs.clockMs);
    CHECK(n.at("screen=launcher page=1/1 overlay=none"));
  }
}

// --- Many -------------------------------------------------------------------------------------

void test_records_many() {
  SampleCard card;
  TestStore st;
  RecordsRig r(card, &st);
  std::vector<store::Record> recs, more;
  for (int i = 0; i < 500; ++i) {
    char name[64];
    std::snprintf(name, sizeof(name), "first: Person\nlast: Example %03d\nmobile: 555-0%03d", (i * 271) % 500, i % 200);
    store::Record x;
    x.fields = RecordsRig::asFields(name).fields;
    recs.push_back(std::move(x));
    std::snprintf(name, sizeof(name), "date: 2026-%02d-%02d\ntype: Meal\namount: %d.10\nclaimed: no", i % 12 + 1, i % 28 + 1, i);
    store::Record y;
    y.fields = RecordsRig::asFields(name).fields;
    more.push_back(std::move(y));
  }
  r.records.open("card-contacts")->insert(std::move(recs));
  r.records.open("card-expenses")->insert(std::move(more));
  const auto start = std::chrono::steady_clock::now();
  r.open("Contacts");
  Screen sc;
  Surface s = sc.surface(RenderMode::Mono);
  r.app.draw(s, r.t);
  const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
  std::printf("  500 records opened and drawn in %.1f ms\n", ms);
  int turned = 0;
  while (r.key(Key::RightButton) == Refresh::Fast) ++turned;
  CHECK(turned > 30);
  renderBoth(r.app, r.t, "records-many-last");
  r.row(0);
  CHECK(r.at("screen=card:contacts:page"));
  // Saved, the list comes back to its page.
  r.field(kMobile);
  r.type("1");
  r.button(0);
  CHECK(r.is(("page=" + std::to_string(turned + 1) + "/").c_str()));
  r.open("Expenses");
  CHECK(r.at("screen=card:expenses page=1/") && r.is("overlay=none"));  // the total of 500, in time
  renderBoth(r.app, r.t, "records-many-expenses");
}

// app.txt, and a record's file, with bytes changed at random: nothing comes
// down, and no record is lost.
void test_records_gone_wrong() {
  std::mt19937 rnd(11);
  SampleCard good;
  std::string contacts, expenses;
  good.read("contacts", "app.txt", contacts);
  good.read("expenses", "app.txt", expenses);
  for (int k = 0; k < 300; ++k) {
    AppsCard card;
    const bool which = k % 2 == 0;
    std::string t = which ? contacts : expenses;
    for (int n = 1 + static_cast<int>(rnd() % 6); n > 0; --n) {
      const size_t at = rnd() % t.size();
      switch (rnd() % 3) {
        case 0:
          t[at] = static_cast<char>(rnd());
          break;
        case 1:
          t.erase(at, 1 + rnd() % 20);
          break;
        default:
          t.insert(at, t.substr(rnd() % t.size(), rnd() % 30));
      }
      if (t.empty()) t = "pxos-app: 1";
    }
    const char* key = which ? "contacts" : "expenses";
    card.put(key, "app.txt", t);
    TestStore st;
    RecordsRig r(card, &st);
    r.put(key, which ? people() : spent());
    // Odd ones, as a computer might have made them.
    r.put(key, {"first: \xFF\xFE\ndate: 99999999999-12-31\namount: 1e999\nclaimed: \x80", "amount: ---\ndate: 0000-00-00", "\n"});
    const int n = r.count(key);
    Screen sc;
    Surface s = sc.surface(RenderMode::Mono);
    r.open(key);
    for (int tap = 0; tap < 12; ++tap) {
      r.app.draw(s, r.t);
      r.tap(static_cast<int>(rnd() % 480), static_cast<int>(rnd() % 720));
      r.after();
    }
    r.app.draw(s, r.t);
    r.home();
    CHECK(r.count(key) >= n - 1);  // one may have been deleted by a tap on Delete
  }
}

void test_records() {
  test_card_fields_text();
  test_card_record_items();
  test_records_contacts();
  test_records_expenses();
  test_records_editing();
  test_records_categories();
  test_records_outlive_the_app();
  test_records_not_saved();
  test_records_scripts();
  test_records_deep_sleep();
  test_records_deep_sleep_typing();
  test_records_deep_sleep_gone();
  test_records_many();
  test_records_gone_wrong();
}
