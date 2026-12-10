// Record apps' host tests (src/ui/record_schema.h, src/ui/app_records.cpp),
// a part of test_ui.cpp: Contacts and Expenses, which are only files in
// apps/. Invented people, 555 numbers and example.com addresses.
#pragma once

#include <fstream>
#include <sstream>

namespace {

std::string appFile(const char* name) {
  std::ifstream f(std::string("apps/") + name);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}

RecordSchema schemaOf(const std::string& text) {
  RecordSchema s;
  CHECK(parseRecordSchema(text, s));
  return s;
}

// The record apps' collections beside the others'.
struct RecordAppStore : TestStore {
  store::Collection contacts, expenses;
  std::vector<RecordAppDef> defs;
  RecordAppStore() : contacts("contacts", &files, testEnv()), expenses("expenses", &files, testEnv()) {
    defs.push_back({schemaOf(appFile("contacts.txt")), &contacts});
    defs.push_back({schemaOf(appFile("expenses.txt")), &expenses});
  }
};

using Values = std::vector<std::pair<const char*, const char*>>;

uint32_t addRecord(const RecordSchema& s, store::Collection& c, const Values& values, uint32_t category = 0) {
  RecordBook b(s, &c);
  RecordItem it = newRecordItem(s, dayOf(2026, 11, 30), category);
  for (const auto& [k, v] : values) {
    const int i = s.find(k);
    CHECK(i >= 0);
    if (i >= 0) it.values[static_cast<size_t>(i)] = v;
  }
  CHECK(b.save(it));
  return it.id;
}

// Thirteen people, so the list is more than a page; the first category's
// number is 1 (Personal), the second's 2 (Work).
std::vector<uint32_t> seedContacts(RecordAppStore& st) {
  const struct {
    const char *name, *company, *mobile, *work;
    uint32_t category;
  } kPeople[] = {
      {"Ada Example", "Example Looms", "555-0142", "555-0100", 1}, {"Bo Placeholder", "", "555-0117", "", 1},
      {"Cy Sample", "Sample & Sons", "", "555-0163", 2},           {"", "Corner Bakery (example)", "", "555-0121", 0},
      {"Dee Specimen", "", "555-0188", "", 1},                      {"Eli Mockup", "Mockup Garage", "", "555-0134", 2},
      {"Fay Demo", "", "", "", 1},                                  {"Gus Testcase", "Testcase Plumbing", "555-0155", "", 2},
      {"Hana Fixture", "", "555-0199", "", 1},                      {"Ike Dummy", "", "555-0171", "", 0},
      {"Jo Stand-in", "Stand-in Dental", "", "555-0128", 2},       {"Kit Nobody", "", "555-0106", "", 1},
      {"Lu Anyone-Somewhere-Hyphenated", "", "555-0110", "", 0},
  };
  std::vector<uint32_t> ids;
  for (const auto& p : kPeople) {
    Values v = {{"name", p.name}, {"company", p.company}, {"mobile", p.mobile}, {"work", p.work}};
    if (ids.empty()) {
      v.push_back({"email", "ada@example.com"});
      v.push_back({"street", "1 Example Street"});
      v.push_back({"city", "Sampleton"});
      v.push_back({"note", "Met at the knitting circle. Prefers a text to a call.\nBirthday is in May."});
    }
    ids.push_back(addRecord(st.defs[0].schema, st.contacts, v, p.category));
  }
  return ids;
}

std::vector<uint32_t> seedExpenses(RecordAppStore& st) {
  const struct {
    const char *date, *type, *amount, *to, *receipt, *claimed;
    uint32_t category;
  } kSpent[] = {
      {"2026-11-30", "Meal", "12.5", "Corner Bakery (example)", "yes", "no", 1},
      {"2026-11-29", "Travel", "48", "Sample Railway", "yes", "no", 1},
      {"2026-11-29", "Lodging", "139", "Placeholder Inn", "yes", "no", 1},
      {"2026-11-27", "Supplies", "8.75", "Mockup Stationers", "no", "yes", 2},
      {"2026-11-24", "Phone", "30", "", "no", "yes", 2},
      {"2026-11-20", "Meal", "23.1", "Example Diner", "no", "yes", 2},
      {"2025-12-30", "Other", "1250", "Specimen Movers", "yes", "yes", 0},
  };
  std::vector<uint32_t> ids;
  for (const auto& e : kSpent)
    ids.push_back(addRecord(st.defs[1].schema, st.expenses,
                            {{"date", e.date}, {"type", e.type}, {"amount", e.amount}, {"paid-to", e.to},
                             {"receipt", e.receipt}, {"claimed", e.claimed}},
                            e.category));
  return ids;
}

struct RecordRig : MemoRig {
  explicit RecordRig(RecordAppStore& st, const Settings& s = onMonday(), Storage* storage = nullptr)
      : MemoRig(s, &st, storage, &st.defs) {}
  void open(const char* name) {
    bool found = false;
    app.devOpenApp(name, t += 1000, found);
    CHECK(found);
  }
  Refresh at(const Rect& r) {
    CHECK(r.h > 0);
    const Point p = app.tapPoint(r);
    return tap(p.x, p.y);
  }
  Refresh row(int i) { return at(app.recordListRowAt(i)); }
  Refresh field(int i) { return at(app.recordFieldAt(i)); }
  // The device bar's Keyboard.
  Refresh keys() {
    const Rect b = chrome::deviceBarSlot(1, app.barShape(), app.orientation());
    return tapSeen(*this, b.x + b.w / 2, b.y + b.h / 2);
  }
  bool is(const char* w) const { return where().find(w) != std::string::npos; }
  // Types `text`, changing the keys' layout and shift as a person would.
  void write(const std::string& text) {
    for (char c : text) {
      const bool letter = (c | 0x20) >= 'a' && (c | 0x20) <= 'z';
      if (letter && !is("kb=letters")) press(kLayoutKey);
      if (letter && c < 'a') press(kShift);
      if (!letter && c != ' ' && is("kb=letters")) press(kLayoutKey);
      press(c == ' ' ? kSpace : keyOf(letter ? static_cast<char>(c | 0x20) : c));
    }
  }
};

Settings turnedMonday() {
  Settings s = onMonday();
  s.orientation = s.lastTurned = Orientation::RightEdgeUp;
  return s;
}

}  // namespace

// The screens, upright, turned, and above the keyboard.
void test_record_screens() {
  for (const bool turnedHeld : {false, true}) {
    const std::string held = turnedHeld ? "turned-" : "";
    const auto shot = [&held](RecordRig& r, const char* name) {
      renderBoth(r.app, r.t, ("records-" + held + name).c_str());
    };
    RecordAppStore st;
    RecordRig r(st, turnedHeld ? turnedMonday() : onMonday());
    seedContacts(st);
    seedExpenses(st);
    shot(r, "launcher");
    r.open("Contacts");
    CHECK(r.is("screen=contacts page=1/"));
    shot(r, "contacts-list");
    r.row(0);
    CHECK(r.is("screen=contacts:view"));
    shot(r, "contacts-view");
    tapLowerLeft(r, 1);
    CHECK(r.is("screen=contacts:edit"));
    shot(r, "contacts-edit");
    r.field(0);
    CHECK(r.is(turnedHeld ? "kb=abc" : "kb=letters"));
    shot(r, "contacts-typing");
    r.app.setRecordStacked(true);
    shot(r, "contacts-typing-stacked");
    r.app.setRecordStacked(false);
    r.keys();
    CHECK(!r.is("kb="));
    tapLowerLeft(r, 0);
    tapLowerLeft(r, 0);
    CHECK(r.is("screen=contacts page=1/"));
    tapLowerLeft(r, 0);
    shot(r, "contacts-new");
    r.keys();
    r.key(Key::BottomButton);
    r.open("Expenses");
    shot(r, "expenses-list");
    r.row(0);
    shot(r, "expenses-view");
    tapLowerLeft(r, 1);
    shot(r, "expenses-edit");
    r.field(1);
    shot(r, "expenses-choice");
  }
}

// --- The file that describes an app -------------------------------------------

namespace {

std::vector<std::string> problemsOf(const std::string& text, bool* ok = nullptr) {
  RecordSchema s;
  std::vector<std::string> p;
  const bool good = parseRecordSchema(text, s, &p);
  if (ok) *ok = good;
  return p;
}

}  // namespace

void test_record_schema() {
  // The two apps' files read whole, with nothing to report, and the
  // firmware's copy of them is current (scripts/embed_record_apps.sh).
  CHECK(problemsOf(appFile("contacts.txt")).empty() && problemsOf(appFile("expenses.txt")).empty());
  CHECK(kRecordAppFileCount == 2 && kRecordAppFiles[0] == appFile("contacts.txt") &&
        kRecordAppFiles[1] == appFile("expenses.txt"));
  const RecordSchema c = schemaOf(appFile("contacts.txt"));
  CHECK(c.name == "Contacts" && c.key == "contacts" && c.one == "contact" && c.fields.size() == 9);
  CHECK(c.categories && c.seeds == (std::vector<std::string>{"Personal", "Work"}));
  CHECK(c.note == 8 && c.fields[2].type == FieldType::Phone && c.fields[0].label == "Name");
  CHECK(c.title == (std::vector<int>{0, 1}));
  CHECK(c.columns.size() == 2 && c.columns[0][0] == kSchemaTitle && c.columns[1] == (std::vector<int>{2, 3, 4}));
  const RecordSchema e = schemaOf(appFile("expenses.txt"));
  CHECK(e.fields[0].startsToday && e.fields[1].choices.size() == 6 && e.fields[2].decimals == 2);
  CHECK(e.fields[3].label == "Paid to" && e.sort.size() == 1 && e.sort[0].field == 0 && e.sort[0].reverse);

  // Nothing here knows either app: their names are in neither source.
  for (const char* file : {"record_schema.cpp", "app_records.cpp", "app.cpp", "app_categories.cpp"}) {
    std::ifstream f(std::string("src/ui/") + file);
    std::stringstream text;
    text << f.rdbuf();
    CHECK(text.str().size() > 1000);
    for (const char* name : {"ontact", "xpense", "mobile", "claimed"})
      if (text.str().find(name) != std::string::npos && !(std::string(file) == "record_schema.cpp" && *name == 'm'))
        CHECK(std::string(file) == "app.cpp");  // the touch's contact
  }

  // Not an app: no name, no field, a key another app has or that is no
  // folder's name.
  bool ok = true;
  for (const char* bad : {"", "\n\n\n", "# only a comment", "app: Thing", "field: name text", "app: Memos\nfield: a text",
                          "app: Thing\nkey: categories\nfield: a text", "app: A Long Name\nfield: a text",
                          "app: Thing\nkey: ../up\nfield: a text", ":::", "field:", "app:\nfield: a text",
                          "app: Thing\nfield: id text"}) {
    CHECK(!problemsOf(bad, &ok).empty() && !ok);
  }
  // A line that cannot be read is left out and said; the rest works.
  const std::string messy =
      "app: Things\r\nfield: name text\nfield: name number\nfield: hash text\nfield: Caps text\nfield: category text\n"
      "field: shape hexagon\nfield: kind choice\nfield: a note\nfield: b note\nnonsense\ncolour: red\n"
      "title: nothing or name\nlist: nowhere, name, name\nsort: elsewhere\nfield: open \"no end";
  const std::vector<std::string> p = problemsOf(messy, &ok);
  CHECK(ok && p.size() == 13);
  const RecordSchema m = schemaOf(messy);
  CHECK(m.name == "Things" && m.fields.size() == 6 && m.note == 3);
  CHECK(m.fields[1].type == FieldType::Text && m.fields[2].type == FieldType::Text && m.fields[4].type == FieldType::Text);
  CHECK(m.title == std::vector<int>{0} && m.columns.size() == 2 && m.sort.empty());
  // Far too much of everything.
  std::string big = "app: Big\n";
  for (int i = 0; i < 400; ++i) big += "field: f" + std::to_string(i) + " choice a, b, c\n";
  CHECK(schemaOf(big).fields.size() == kMaxSchemaFields);
  CHECK(schemaOf("app: Big\nfield: a choice " + std::string(40000, ',') + "x").fields.size() == 1);
}

// --- What a schema does not list is kept ---------------------------------------

void test_record_data_kept() {
  const RecordSchema s = schemaOf(appFile("expenses.txt"));
  store::Collection c("expenses", nullptr, testEnv());
  c.load();
  // As a later build, a computer, or a file with fewer fields left it: a
  // field not listed, one listed twice, a date that is not one, a word no
  // longer a choice, a number with more digits than shown.
  store::Fields f;
  const auto put = [&f](const char* k, const char* v) { f.push_back({store::Text(k), store::Text(v)}); };
  put("currency", "EUR");
  put("date", "next tuesday");
  put("type", "Balloon ride");
  put("amount", "12.345");
  put("amount", "99");
  put("receipt", "maybe");
  put("trip-id", "0x7f");
  bool stored = false;
  const int at = c.put(0, 1, "x", f, "Two lines\nof note", stored);
  const uint32_t id = c.at(at).id;
  RecordBook b(s, &c);
  RecordItem it;
  CHECK(b.find(id, it));
  // Shown as they are.
  CHECK(fieldShown(s.fields[0], it.values[0]) == "next tuesday" && recordItemTitle(s, it) == "Balloon ride");
  CHECK(fieldShown(s.fields[2], it.values[2]) == "12.345" && fieldShown(s.fields[4], it.values[4]) == "maybe");
  // Another field changed and saved: all of it is still there.
  it.values[static_cast<size_t>(s.find("paid-to"))] = "Sample Balloons";
  CHECK(b.save(it) && it.id == id && b.count() == 1);
  const std::string after = fieldsText(c.at(0).fields);
  CHECK(after ==
        "date: next tuesday\ntype: Balloon ride\namount: 12.345\npaid-to: Sample Balloons\nreceipt: maybe\nclaimed: no\n"
        "currency: EUR\namount: 99\ntrip-id: 0x7f\n");
  CHECK(std::string(c.at(0).body) == "Two lines\nof note");
  // The app's file loses most of its fields, and its note: the record
  // still holds them, through a save, and they show again when it has
  // them back.
  {
    const RecordSchema less = schemaOf("app: Expenses\nfield: amount number 2 decimals");
    RecordBook few(less, &c);
    CHECK(few.find(id, it) && it.values.size() == 1 && it.body == "Two lines\nof note");
    it.values[0] = "20";
    CHECK(few.save(it));
  }
  RecordItem again;
  CHECK(b.find(id, again));
  RecordBook fresh(s, &c);
  CHECK(fresh.find(id, again) && again.values[2] == "20" && again.values[1] == "Balloon ride");
  CHECK(again.values[static_cast<size_t>(s.note)] == "Two lines\nof note" && again.extra.size() == 3);

  // And through the screens: opened, another field typed into, and Done.
  RecordAppStore st;
  RecordRig r(st);
  st.expenses.put(0, 1, "x", f, "", stored);
  r.open("Expenses");
  r.row(0);
  renderBoth(r.app, r.t, "records-odd-view");
  tapLowerLeft(r, 1);
  renderBoth(r.app, r.t, "records-odd-edit");
  r.field(s.find("paid-to"));
  r.write("Ada");
  tapLowerLeft(r, 0);
  CHECK(r.is("screen=expenses:view"));
  CHECK(fieldsText(st.expenses.at(0).fields) ==
        "date: next tuesday\ntype: Balloon ride\namount: 12.345\npaid-to: Ada\nreceipt: maybe\nclaimed: no\n"
        "currency: EUR\namount: 99\ntrip-id: 0x7f\n");
}

// --- Using one ------------------------------------------------------------------

void test_record_app() {
  RecordAppStore st;
  RecordRig r(st);
  // Contacts is on the launcher, A to Z, and opens empty.
  r.open("Contacts");
  CHECK(r.is("screen=contacts page=1/1"));
  renderBoth(r.app, r.t, "records-contacts-empty");
  // New: the form, the cursor in the first field. Return goes on to the
  // next field; a phone's opens the numbers.
  tapLowerLeft(r, 0);
  CHECK(r.is("screen=contacts:edit") && r.is("kb=letters"));
  r.write("Ada Example");
  r.press(kReturn);
  r.write("Example Looms");
  r.press(kReturn);
  CHECK(r.is("kb=numbers"));
  r.write("555-0142");
  r.press(kDel);
  r.write("2");
  renderBoth(r.app, r.t, "records-contacts-new-typed");
  tapLowerLeft(r, 0);
  CHECK(r.is("screen=contacts page=1/1 overlay=none") && !r.is("kb="));
  CHECK(st.contacts.count() == 1 && std::string(st.contacts.at(0).title) == "Ada Example");
  CHECK(fieldsText(st.contacts.at(0).fields) == "name: Ada Example\ncompany: Example Looms\nmobile: 555-0142\n");
  // One more, only a company, begun with the keyboard from the bar: it is
  // named by its company. Left by Home, it is saved.
  tapLowerLeft(r, 0);
  r.press(kReturn);
  r.write("A Bakery");
  r.key(Key::BottomButton);
  CHECK(st.contacts.count() == 2 && std::string(st.contacts.at(1).title) == "A Bakery");
  r.open("Contacts");
  r.keys();
  // Sorted by name: the bakery first.
  r.row(0);
  CHECK(r.is("screen=contacts:view"));
  // A field tapped opens the form there; the cursor where the form is
  // tapped.
  r.field(1);
  CHECK(r.is("screen=contacts:edit") && r.is("kb=letters"));
  r.write("x");
  tapLowerLeft(r, 0);
  CHECK(r.is("screen=contacts:view") && std::string(st.contacts.at(1).title) == "A Bakeryx");
  // Its note, in the memo editor, and back.
  tapLowerLeft(r, 1);
  r.field(8);
  CHECK(r.is("screen=contacts:note") && r.is("kb=letters"));
  r.write("Rye on Fridays");
  renderBoth(r.app, r.t, "records-contacts-note");
  tapLowerLeft(r, 0);
  CHECK(r.is("screen=contacts:edit"));
  tapLowerLeft(r, 0);
  CHECK(std::string(st.contacts.at(1).body) == "Rye on Fridays");
  // Its category, from the view's picker; the list showing one category.
  const auto titlePicker = [&r] { return r.at({r.app.screenAreaRect().w - 60, 4, 40, 30}); };
  titlePicker();
  CHECK(r.is("overlay=popup"));
  r.at(r.app.popupItemRect(1));
  CHECK(fieldsText(st.contacts.at(1).fields) == "company: A Bakeryx\ncategory-number: 2\n");
  tapLowerLeft(r, 0);
  titlePicker();
  r.at(r.app.popupItemRect(1));
  CHECK(r.is("category=\"Personal\"") && r.app.recordListRowAt(0).h > 0);
  r.row(0);
  CHECK(r.is("screen=contacts page=1/1"));  // none in Personal
  titlePicker();
  r.at(r.app.popupItemRect(0));
  // Delete asks first; Cancel keeps it.
  r.row(1);
  tapLowerLeft(r, 1);
  tapLowerLeft(r, 1);
  CHECK(r.is("overlay=confirm_delete"));
  renderBoth(r.app, r.t, "records-contacts-delete");
  tapButton(r, 1);
  CHECK(r.is("screen=contacts:edit") && st.contacts.count() == 2);
  tapLowerLeft(r, 1);
  tapButton(r, 0);
  CHECK(r.is("screen=contacts page=1/1 overlay=none") && st.contacts.count() == 1);
  // From the Record menu too, then nothing is left.
  r.row(0);
  r.tap(30, 20);
  CHECK(r.is("overlay=menu"));
  renderBoth(r.app, r.t, "records-contacts-menu");
  tapMenu(r, 1);
  tapButton(r, 0);
  CHECK(st.contacts.count() == 0);
  // An empty new one is thrown away, and one emptied is.
  tapLowerLeft(r, 0);
  tapLowerLeft(r, 0);
  CHECK(st.contacts.count() == 0);
  tapLowerLeft(r, 0);
  r.write("q");
  tapLowerLeft(r, 0);
  CHECK(st.contacts.count() == 1);
  r.row(0);
  r.field(0);
  r.press(kDel);
  tapLowerLeft(r, 0);
  CHECK(r.is("screen=contacts page=1/1") && st.contacts.count() == 0);
}

// The other app, whose fields are typed, chosen and ticked.
void test_record_types() {
  RecordAppStore st;
  RecordRig r(st);
  seedExpenses(st);
  r.open("Expenses");
  const RecordSchema& s = st.defs[1].schema;
  // Newest first; a tick in the list is saved where it is.
  const auto first = [&st, &s](const char* key) {
    RecordBook b(s, &st.expenses);
    return b.all()[static_cast<size_t>(b.list(true, 0)[0])].values[static_cast<size_t>(s.find(key))];
  };
  CHECK(first("claimed") == "no");
  r.at(r.app.recordColumnAt(0, 0));
  CHECK(r.is("screen=expenses page=1/1") && first("claimed") == "yes");
  r.at(r.app.recordColumnAt(0, 0));
  CHECK(first("claimed") == "no");
  // Anywhere else on the row opens it.
  r.at(r.app.recordColumnAt(0, 3));
  CHECK(r.is("screen=expenses:view"));
  tapLowerLeft(r, 1);
  // A choice, from its list.
  r.field(1);
  CHECK(r.is("overlay=popup"));
  r.at(r.app.popupItemRect(2));
  // A date: Choose date…, up a day.
  r.field(0);
  renderBoth(r.app, r.t, "records-expenses-date-list");
  r.at(r.app.popupItemRect(1));
  CHECK(r.is("overlay=set_date"));
  r.tap(420, 415);
  renderBoth(r.app, r.t, "records-expenses-date");
  r.tap(110, 660);
  CHECK(r.is("screen=expenses:edit page=1/1 overlay=none"));
  // A number takes only a number's characters.
  r.field(2);
  CHECK(r.is("kb=numbers"));
  r.write("5-:/9");
  // Yes, No, and the label, which flips it.
  const int receipt = s.find("receipt");
  r.keys();
  CHECK(r.at(r.app.recordToggleWordAt(receipt, 1)) == Refresh::None);  // it is Yes
  CHECK(r.at(r.app.recordToggleWordAt(receipt, 0)) == Refresh::Fast);
  tapLowerLeft(r, 0);
  CHECK(r.is("screen=expenses:view"));
  RecordBook b(s, &st.expenses);
  RecordItem it;
  CHECK(b.find(st.expenses.at(0).id, it));
  CHECK(it.values[0] == "2026-11-01" && it.values[1] == "Lodging" && it.values[2] == "12.55-9" && it.values[4] == "no");
  // Asleep in the form: what was typed is saved.
  tapLowerLeft(r, 1);
  r.field(3);
  r.write("x");
  r.app.sleep(r.t, 50);
  CHECK(st.expenses.at(0).fields[3].value.size() == 24);
  r.app.wake(r.t, r.app.clockMs(r.t));
  // Turned with the form open.
  CHECK(r.is("screen=expenses:edit"));
}

// Edit Categories from an app's own picker.
void test_record_categories() {
  RecordAppStore st;
  RecordRig r(st);
  seedContacts(st);
  r.open("Contacts");
  r.at({r.app.screenAreaRect().w - 60, 4, 40, 30});
  r.at(r.app.popupItemRect(4));  // Edit Categories…
  CHECK(r.is("overlay=edit_categories"));
  tapRow(r, 0);
  tapButton(r, 3);
  CHECK(r.is("overlay=category_question"));
  renderBoth(r.app, r.t, "records-contacts-category-delete");
  tapButton(r, 0);
  RecordBook b(st.defs[0].schema, &st.contacts);
  CHECK(b.countIn(1) == 0 && b.countIn(0) == 9);
  CHECK(r.app.categories().list(3).count() == 1 && r.app.categories().list(kCatMemos).count() == 2);
}

// --- The card, with no app code --------------------------------------------------

void test_record_card() {
  RecordAppStore st;
  TestStorage storage(fake_card::Mode::Fat32, &st);
  RecordRig r(st, onMonday(), &storage);
  const std::vector<uint32_t> ids = seedContacts(st);
  // What main.cpp does for every app, from its schema alone.
  storage.copy.add(&st.contacts, st.defs[0].schema.name.c_str());
  storage.snapshots.add(&st.contacts, recordRules(st.defs[0].schema));
  storage.categories = &r.app.categories();
  storage.boot();
  const std::string folder = "/pxos/contacts/", path = folder + store::cardName(ids[0]);
  const auto file = [&storage](const std::string& p) {
    const auto it = storage.fake.files.find(p);
    return it == storage.fake.files.end() ? std::string() : std::string(it->second.begin(), it->second.end());
  };
  const std::string card = file(path);
  const std::string tail =
      "name: Ada Example\ncompany: Example Looms\nmobile: 555-0142\nwork: 555-0100\nemail: ada@example.com\n"
      "street: 1 Example Street\ncity: Sampleton\ncategory: Personal\n\n"
      "Met at the knitting circle. Prefers a text to a call.\nBirthday is in May.";
  CHECK(card.size() > tail.size() && card.compare(card.size() - tail.size(), tail.size(), tail) == 0);
  if (!outDir.empty()) std::printf("  a contact's card file:\n%s\n", card.c_str());
  // On a computer: a number changed and a field added that the app does
  // not list; a new person as fields; one as a line and a note; and a
  // file that is not text.
  std::string edited = card;
  edited.replace(edited.find("555-0142"), 8, "555-0177");
  edited.replace(edited.find("category: Personal"), 18, "category: Garden\nbirthday: 4 May");
  const auto write = [&storage, &folder](const std::string& name, const std::string& t) {
    storage.fake.files[folder + name].assign(t.begin(), t.end());
  };
  write(store::cardName(ids[0]), edited);
  write("mo.txt", "name: Mo Newcomer\r\nmobile: 555-0180\r\ncategory: Work\r\n\r\nFrom the library\r\n");
  write("nan.txt", "Nan Oneline\nWrites her number on a card\n");
  write("junk.txt", std::string("\x00\x01\x02", 3));
  storage.snapshots.scanImport();
  storage.settle();
  CHECK(storage.snapshots.importChanged() == 1 && storage.snapshots.importAdded() == 2 &&
        storage.snapshots.importSkipped() == 1);
  storage.snapshots.runImport();
  storage.settle();
  CHECK(storage.snapshots.outcome().ok);
  RecordBook b(st.defs[0].schema, &st.contacts);
  RecordItem ada;
  CHECK(b.find(ids[0], ada) && ada.values[2] == "555-0177");
  CHECK(ada.extra.size() == 1 && ada.extra[0].first == "birthday" && ada.extra[0].second == "4 May");
  CHECK(r.app.categories().list(3).findName("Garden") && ada.category == r.app.categories().list(3).findName("Garden")->number);
  int found = 0;
  for (const RecordItem& it : b.all()) {
    const bool mo = it.values[0] == "Mo Newcomer", nan = it.values[0] == "Nan Oneline";
    found += mo || nan ? 1 : 0;
    if (mo) CHECK(it.values[2] == "555-0180" && it.values[8] == "From the library" && it.category == 2);
    if (nan) CHECK(it.values[8] == "Writes her number on a card");
  }
  CHECK(found == 2 && b.count() == 15);
  // Written back to the card, whole, the added line with it.
  storage.settle();
  CHECK(file(path).find("category: Garden\nbirthday: 4 May\n\nMet at") != std::string::npos);
  storage.snapshots.dismiss();
  // A snapshot holds them, and Restore brings one deleted back.
  storage.snapshots.listSnapshots();
  storage.settle();
  CHECK(storage.snapshots.snapshots()[0].records("contacts") == 13);
  const uint32_t number = storage.snapshots.snapshots()[0].number;
  CHECK(b.remove(ids[0]));
  storage.snapshots.restore(number, false);
  storage.settle();
  CHECK(storage.snapshots.outcome().ok && b.find(ids[0], ada) && ada.values[2] == "555-0142" && b.count() == 13);
  CHECK(storage.fake.outsideCalls == 0);
}

// --- Files changed at random -------------------------------------------------------

// Whatever the file says, the app opens or is not there, and nothing
// breaks (the sanitizers watch).
void test_record_random_files() {
  uint32_t seed = 12345;
  const auto next = [&seed](uint32_t n) {
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % n;
  };
  int apps = 0;
  for (int round = 0; round < 300; ++round) {
    std::string text = appFile(round % 2 ? "contacts.txt" : "expenses.txt");
    const std::string pool = "abc:,\"\n\t #-0é\x01\xff";
    for (uint32_t k = 0, n = 1 + next(40); k < n; ++k) {
      const size_t at = next(static_cast<uint32_t>(text.size()));
      switch (next(4)) {
        case 0: text[at] = pool[next(static_cast<uint32_t>(pool.size()))]; break;
        case 1: text.erase(at, 1 + next(6)); break;
        case 2: text.insert(at, 1, pool[next(static_cast<uint32_t>(pool.size()))]); break;
        default: text.insert(at, text.substr(next(static_cast<uint32_t>(text.size())), 30)); break;
      }
    }
    RecordSchema s;
    if (!parseRecordSchema(text, s)) continue;
    ++apps;
    if (apps > 60) continue;
    TestStore st;
    store::Collection c(s.key.c_str(), &st.files, testEnv());
    const std::vector<RecordAppDef> defs = {{s, &c}};
    MemoRig r(round % 3 ? onMonday() : turnedMonday(), &st, nullptr, &defs);
    bool stored;
    store::Fields f;
    f.push_back({store::Text("name"), store::Text("Ada Example")});
    f.push_back({store::Text("date"), store::Text("soon")});
    c.put(0, 1, "x", f, "note", stored);
    bool found = false;
    r.app.devOpenApp(s.name, r.t, found);
    CHECK(found);
    for (int k = 0; k < 60; ++k) {
      r.tap(static_cast<int>(next(480)), static_cast<int>(next(800)));
      Surface d = r.kept.surface(RenderMode::Mono);
      r.app.draw(d, r.t);
    }
  }
  CHECK(apps > 60);
}

// How near Tasks' list a file of fields comes with nothing added: Tasks'
// own twelve tasks (test_ui_tasks.h), to set beside Tasks' render.
void test_record_like_tasks() {
  const RecordSchema s = schemaOf(
      "app: To Do\nkey: todo\none: task\ncategories: Personal, Work\nfield: task text\nfield: priority choice 1, 2, 3, 4, 5\n"
      "field: due date\nfield: done yes-no\nfield: note note\ntitle: task\nlist: done, priority, title, due\n"
      "sort: due, priority\n");
  TestStore st;
  store::Collection c("todo", &st.files, testEnv());
  const std::vector<RecordAppDef> defs = {{s, &c}};
  MemoRig r(onMonday(), &st, nullptr, &defs);
  for (const Task& t : designTasks()) {
    const std::string priority = std::to_string(t.priority), due = t.due == kNoDate ? "" : isoDay(t.due);
    addRecord(s, c, {{"task", t.description.c_str()}, {"priority", priority.c_str()}, {"due", due.c_str()},
                     {"done", t.done ? "yes" : "no"}, {"note", t.note.c_str()}});
  }
  bool found = false;
  r.app.devOpenApp("To Do", r.t, found);
  CHECK(found);
  renderBoth(r.app, r.t, "records-like-tasks");
}

void test_records() {
  test_record_schema();
  test_record_data_kept();
  test_record_screens();
  test_record_app();
  test_record_types();
  test_record_categories();
  test_record_card();
  test_record_random_files();
  test_record_like_tasks();
}
