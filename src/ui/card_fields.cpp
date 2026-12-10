#include "card_fields.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "../store/categories.h"
#include "clock.h"
#include "tasks.h"  // isoDay, parseIsoDay

namespace ui {

namespace {

constexpr const char* kTypes[] = {"text", "phone", "number", "date", "choice", "yes-no", "note"};

std::string_view trimmed(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.remove_suffix(1);
  return s;
}

// The next word of `s`, taken off it.
std::string takeWord(std::string_view& s) {
  s = trimmed(s);
  const std::string_view w = s.substr(0, s.find_first_of(" \t"));
  s = trimmed(s.substr(w.size()));
  return std::string(w);
}

// `s` at each `at`, trimmed, none empty.
std::vector<std::string> split(std::string_view s, std::string_view at) {
  std::vector<std::string> out;
  while (!s.empty()) {
    const size_t n = s.find(at);
    if (const std::string_view part = trimmed(s.substr(0, n)); !part.empty()) out.emplace_back(part);
    s.remove_prefix(n == s.npos ? s.size() : n + at.size());
  }
  return out;
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// "paid-to" as "Paid to".
std::string labelOf(std::string_view key) {
  std::string out(key);
  for (char& c : out)
    if (c == '-') c = ' ';
  if (!out.empty() && out[0] >= 'a' && out[0] <= 'z') out[0] = static_cast<char>(out[0] - 'a' + 'A');
  return out;
}

// Before (under 0), the same or after, capitals and small letters alike.
int compareText(std::string_view a, std::string_view b) {
  for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    const int d = static_cast<unsigned char>(lower(a[i])) - static_cast<unsigned char>(lower(b[i]));
    if (d) return d;
  }
  return static_cast<int>(a.size()) - static_cast<int>(b.size());
}

// The same, of a field's values.
int compareValues(const CardField& f, std::string_view a, std::string_view b) {
  if (f.type == FieldType::Number) {
    // What is not a number comes after those that are.
    double x = 0, y = 0;
    const bool nx = fieldNumber(a, x), ny = fieldNumber(b, y);
    if (nx != ny) return nx ? -1 : 1;
    if (nx) return x < y ? -1 : x > y ? 1 : 0;
  }
  if (f.type == FieldType::Choice) {
    const auto at = [&f](std::string_view v) { return std::find(f.choices.begin(), f.choices.end(), v) - f.choices.begin(); };
    if (at(a) != at(b)) return at(a) < at(b) ? -1 : 1;
  }
  if (f.type == FieldType::YesNo) return static_cast<int>(isYes(a)) - static_cast<int>(isYes(b));
  return compareText(a, b);
}

// Field `i`'s value, the note's being its first line.
std::string_view valueOf(const CardFields& f, const RecordItem& it, int i) {
  if (i != f.note) return it.values[static_cast<size_t>(i)];
  const std::string_view body(it.body);
  return body.substr(0, body.find('\n'));
}

bool was(const CardField& f, std::string_view key) { return std::find(f.was.begin(), f.was.end(), key) != f.was.end(); }

store::Field stored(std::string_view key, std::string_view value) { return {store::Text(key), store::Text(value)}; }

}  // namespace

// --- app.txt --------------------------------------------------------------------

int CardFields::find(std::string_view key) const {
  for (size_t i = 0; i < fields.size(); ++i)
    if (fields[i].key == key) return static_cast<int>(i);
  return -1;
}

// "mobile was cell phone "Mobile"". Empty, or what is wrong.
std::string CardFieldsReader::field(std::string_view v) {
  CardField f;
  f.key = takeWord(v);
  std::vector<std::string> keys = {f.key};
  std::string type = takeWord(v);
  while (type == "was") {
    keys.push_back(takeWord(v));
    f.was.push_back(keys.back());
    type = takeWord(v);
  }
  for (const std::string& k : keys) {
    if (!store::validFieldKey(k)) return "A field's key is small letters, figures and -.";
    if (k == store::kCategoryKey || k == store::kCategoryNumberKey || k == "title")
      return "\"" + k + "\" can't be a field's key.";
    for (const CardField& b : out_.fields)
      if (b.key == k || was(b, k)) return "Two fields have the key \"" + k + "\".";
  }
  if (out_.fields.size() == kMaxCardFields) return "An app has " + std::to_string(kMaxCardFields) + " fields at most.";
  const auto t = std::find(std::begin(kTypes), std::end(kTypes), type);
  if (t == std::end(kTypes)) return type.empty() ? "A field has a key and a type." : "\"" + type + "\" is not a type of field.";
  f.type = static_cast<FieldType>(t - std::begin(kTypes));
  f.label = labelOf(f.key);
  // The label, before or after what its type takes.
  if (const size_t open = v.find('"'); open != v.npos) {
    const size_t close = v.find('"', open + 1);
    if (close == v.npos) return "The label's second quote is missing.";
    f.label = std::string(trimmed(v.substr(open + 1, close - open - 1)));
    const std::string_view after = trimmed(v.substr(close + 1));
    v = open == 0 ? after : trimmed(v.substr(0, open));
    if (open != 0 && !after.empty()) v = after;
  }
  if (f.type == FieldType::Choice) {
    f.choices = split(v, ",");
    if (f.choices.size() < 2 || f.choices.size() > kMaxFieldChoices)
      return "A choice has from 2 to " + std::to_string(kMaxFieldChoices) + " choices.";
    for (const std::string& c : f.choices)
      if (c.size() > kMaxTypedBytes || !store::validFieldValue(c)) return "A choice is too long.";
    v = {};
  } else if (f.type == FieldType::Number && !v.empty()) {
    const std::string n = takeWord(v), word = takeWord(v);
    if (n.size() != 1 || n[0] < '0' || n[0] > '6' || word.rfind("decimal", 0) != 0) return "Say how many as \"2 decimals\".";
    f.decimals = n[0] - '0';
  } else if (f.type == FieldType::Date && v == "today") {
    f.startsToday = true;
    v = {};
  } else if (f.type == FieldType::Note) {
    if (out_.note >= 0) return "An app has one note at most.";
    out_.note = static_cast<int>(out_.fields.size());
  }
  if (!v.empty()) return "PxOS does not know \"" + std::string(v.substr(0, 24)) + "\" here.";
  out_.fields.push_back(std::move(f));
  return "";
}

bool CardFieldsReader::take(std::string_view key, std::string_view value, int line, std::string& wrong) {
  if (key == "field") {
    wrong = field(value);
  } else if (key == "one") {
    out_.one = std::string(value.substr(0, 20));
  } else if (key == "categories") {
    out_.categories = true;
    out_.seeds = split(value, ",");
    for (const std::string& n : out_.seeds)
      if (!store::validCategoryName(n)) wrong = "\"" + n.substr(0, 24) + "\" can't be a category's name.";
  } else if (key == "title") {
    title_ = {std::string(value), line};
  } else if (key == "list") {
    list_ = {std::string(value), line};
  } else if (key == "sort") {
    sort_ = {std::string(value), line};
  } else {
    return false;
  }
  return true;
}

int CardFieldsReader::finish(std::string& wrong) {
  if (!out_.any()) {
    wrong = "There is no field.";
    return title_.line ? title_.line : list_.line ? list_.line : sort_.line;
  }
  const auto place = [&](const std::string& key) {
    const int i = out_.find(key);
    if (i < 0 && wrong.empty()) wrong = "There is no field \"" + key.substr(0, 24) + "\".";
    return i;
  };
  for (const std::string& group : split(title_.value, " or ")) {
    std::vector<int> g;
    for (const std::string& k : split(group, ",")) g.push_back(place(k));
    out_.title.push_back(std::move(g));
  }
  if (!wrong.empty()) return title_.line;
  if (out_.title.empty()) out_.title = {{0}};
  for (const std::string& c : split(list_.value, ",")) {
    std::vector<int> column;
    if (c == "title") {
      column = {kTitleField};
    } else {
      for (const std::string& k : split(c, " or ")) column.push_back(place(k));
    }
    if (std::find(out_.columns.begin(), out_.columns.end(), column) == out_.columns.end())
      out_.columns.push_back(std::move(column));
  }
  // The title is always one of them.
  const std::vector<int> titled = {kTitleField};
  if (std::find(out_.columns.begin(), out_.columns.end(), titled) == out_.columns.end()) out_.columns.push_back(titled);
  if (wrong.empty() && out_.columns.size() > kMaxColumns)
    wrong = "A list has " + std::to_string(kMaxColumns) + " columns at most.";
  if (!wrong.empty()) return list_.line;
  for (const std::string& k : split(sort_.value, ",")) {
    std::string_view rest = k;
    const std::string key = takeWord(rest);
    out_.sort.push_back({key == "title" ? kTitleField : place(key), rest == "reverse"});
    if (!rest.empty() && rest != "reverse" && wrong.empty()) wrong = "A list is sorted by a field, or a field reverse.";
  }
  return wrong.empty() ? 0 : sort_.line;
}

// --- Values -----------------------------------------------------------------------

bool isYes(std::string_view v) { return compareText(v, "yes") == 0; }

bool fieldNumber(std::string_view value, double& out) {
  const std::string v(value);
  if (v.empty() || v.find_first_not_of("0123456789.-") != std::string::npos) return false;
  char* end = nullptr;
  out = std::strtod(v.c_str(), &end);
  return *end == '\0';
}

std::string fieldShown(const CardField& f, std::string_view value, int32_t today) {
  char buf[32];
  int32_t day;
  double n, back;
  if (f.type == FieldType::Date && parseIsoDay(value, day)) {
    const auto at = [](int32_t d) { return fromSeconds(static_cast<int64_t>(d) * 86400); };
    formatDate(at(day), buf, sizeof(buf));
    const std::string out = buf;
    return today && at(day).year == at(today).year ? out.substr(0, out.rfind(' ')) : out;
  }
  if (f.type == FieldType::Number && fieldNumber(value, n) && n > -1e12 && n < 1e12) {
    // One with more decimals than the field's is not rounded.
    std::snprintf(buf, sizeof(buf), "%.*f", f.decimals, n);
    if (fieldNumber(buf, back) && back == n) return buf;
  }
  if (f.type == FieldType::YesNo) return isYes(value) ? "Yes" : value.empty() || compareText(value, "no") == 0 ? "No" : std::string(value);
  return std::string(value);
}

// --- Records ----------------------------------------------------------------------

RecordItem newRecordItem(const CardFields& f, int32_t today, uint32_t category) {
  RecordItem it;
  it.category = category;
  for (const CardField& x : f.fields)
    it.values.push_back(store::Text(x.type == FieldType::Choice                   ? x.choices[0]
                                    : x.type == FieldType::YesNo                  ? std::string("no")
                                    : x.type == FieldType::Date && x.startsToday ? isoDay(today)
                                                                                  : std::string()));
  return it;
}

RecordItem recordItemOf(const CardFields& f, const store::Record& r) {
  RecordItem it;
  it.id = r.id;
  it.body = r.body;
  it.values.resize(f.fields.size());
  if (f.categories) it.category = store::categoryOf(r.fields);
  uint32_t seen = 0;
  static_assert(kMaxCardFields <= 32);
  for (const store::Field& x : r.fields) {
    if (f.categories && std::string_view(x.key) == store::kCategoryNumberKey) continue;
    const int i = f.find(x.key);
    if (i >= 0 && i != f.note && !(seen >> i & 1)) {
      it.values[static_cast<size_t>(i)] = x.value;
      seen |= 1u << i;
    } else {
      it.extra.push_back({x.key, x.value});
    }
  }
  // A field with nothing under its key has what is under one it once had.
  for (size_t k = 0; k < it.extra.size();) {
    size_t i = 0;
    while (i < f.fields.size() && (!was(f.fields[i], it.extra[k].first) || seen >> i & 1)) ++i;
    if (i < f.fields.size() && static_cast<int>(i) != f.note) {
      it.values[i] = std::move(it.extra[k].second);
      seen |= 1u << i;
      it.extra.erase(it.extra.begin() + static_cast<long>(k));
    } else {
      ++k;
    }
  }
  return it;
}

store::Fields recordItemFields(const CardFields& f, const RecordItem& it) {
  store::Fields out;
  for (size_t i = 0; i < f.fields.size(); ++i) {
    const CardField& x = f.fields[i];
    if (x.type == FieldType::Note) continue;
    // One emptied is written as that only where an old key's value would
    // be taken for it.
    const bool old = std::any_of(it.extra.begin(), it.extra.end(), [&x](const auto& e) { return was(x, e.first); });
    if (!it.values[i].empty()) {
      out.push_back(stored(x.key, it.values[i]));
    } else if (x.type == FieldType::YesNo || old) {
      out.push_back(stored(x.key, x.type == FieldType::YesNo ? "no" : ""));
    }
  }
  if (f.categories) store::setCategory(out, it.category);
  for (const auto& e : it.extra) out.push_back({e.first, e.second});
  return out;
}

std::string recordItemTitle(const CardFields& f, const RecordItem& it, std::vector<int>* used) {
  if (used) used->clear();
  for (const std::vector<int>& group : f.title) {
    std::string out;
    for (int i : group) {
      const std::string_view v = valueOf(f, it, i);
      if (v.empty()) continue;
      out += (out.empty() ? "" : ", ") + fieldShown(f.fields[static_cast<size_t>(i)], v);
      if (used) used->push_back(i);
    }
    if (!out.empty()) return out;
  }
  return "";
}

std::string columnShown(const CardFields& f, const RecordItem& it, const std::vector<int>& column, int32_t today) {
  for (int i : column) {
    if (i == kTitleField) return recordItemTitle(f, it);
    if (const std::string_view v = valueOf(f, it, i); !v.empty()) return fieldShown(f.fields[static_cast<size_t>(i)], v, today);
  }
  return "";
}

// --- RecordBook -------------------------------------------------------------------

uint32_t RecordBook::changes() const {
  const store::Collection* c = collection();
  return c ? c->changes() + 1 : 0;  // one made, with nothing in it, is a change
}

const store::List<RecordItem>& RecordBook::all() const {
  const uint32_t now = changes();
  if (allValid_ && allChanges_ == now) return all_;
  all_.clear();
  listValid_ = false;
  if (const store::Collection* c = collection())
    for (int i = 0; i < c->count(); ++i) all_.push_back(recordItemOf(f_, c->at(i)));
  allValid_ = true;
  allChanges_ = now;
  return all_;
}

bool RecordBook::find(uint32_t id, RecordItem& out) const {
  for (const RecordItem& it : all())
    if (id && it.id == id) {
      out = it;
      return true;
    }
  return false;
}

const store::List<int>& RecordBook::list(bool every, uint32_t category) const {
  const store::List<RecordItem>& items = all();
  if (listValid_ && listEvery_ == every && listCategory_ == category) return list_;
  list_.clear();
  for (size_t i = 0; i < items.size(); ++i)
    if (every || items[i].category == category) list_.push_back(static_cast<int>(i));
  // Each title made once, not at every comparison.
  store::List<store::Text> titles;
  for (const RecordItem& it : items) titles.push_back(store::Text(recordItemTitle(f_, it)));
  std::sort(list_.begin(), list_.end(), [&](int a, int b) {
    for (const CardFields::Sort& k : f_.sort) {
      const bool title = k.field == kTitleField;
      const auto key = [&](int i) {
        const size_t n = static_cast<size_t>(i);
        return title ? std::string_view(titles[n]) : valueOf(f_, items[n], k.field);
      };
      const std::string_view x = key(a), y = key(b);
      // One with nothing there comes last, either way round.
      if (x.empty() != y.empty()) return y.empty();
      const int c = title ? compareText(x, y) : compareValues(f_.fields[static_cast<size_t>(k.field)], x, y);
      if (c != 0) return (c < 0) != k.reverse;
    }
    return a < b;  // in the order they were made
  });
  listValid_ = true;
  listEvery_ = every;
  listCategory_ = category;
  return list_;
}

bool RecordBook::save(RecordItem& it) {
  store::Collection* c = records_.open(name_);
  bool ok = false;
  const int i = c ? c->put(it.id, 1, "", recordItemFields(f_, it), it.body, ok) : -1;
  if (i < 0) return false;
  it.id = c->at(i).id;
  return ok;
}

bool RecordBook::remove(uint32_t id) {
  store::Collection* c = collection();
  return !c || c->remove(id);
}

int RecordBook::countIn(uint32_t category) const {
  return static_cast<int>(std::count_if(all().begin(), all().end(), [&](const RecordItem& it) { return it.category == category; }));
}

int RecordBook::moveCategory(uint32_t from, uint32_t to, bool& stored) {
  stored = true;
  std::vector<store::Incoming> in;
  for (const RecordItem& it : all()) {
    if (it.category != from) continue;
    RecordItem moved = it;
    moved.category = to;
    store::Incoming x;
    x.id = it.id;
    x.fields = recordItemFields(f_, moved);
    x.body = it.body;
    in.push_back(std::move(x));
  }
  if (in.empty()) return 0;
  const store::Collection::PutBack r = collection()->putBack(in, {});
  stored = r.stored;
  return r.changed;
}

void RecordBook::recopyCategory(uint32_t n) {
  std::vector<uint32_t> ids;
  for (const RecordItem& it : all())
    if (it.category == n) ids.push_back(it.id);
  if (!ids.empty()) collection()->recopy(ids);
}

}  // namespace ui
