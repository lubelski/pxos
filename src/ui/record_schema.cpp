#include "record_schema.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../store/categories.h"
#include "clock.h"
#include "tasks.h"  // isoDay, parseIsoDay

namespace ui {

namespace {

std::string_view trimmed(std::string_view s) {
  while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r')) s.remove_prefix(1);
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
  return s;
}

// The next word of `s`, taken off it.
std::string_view word(std::string_view& s) {
  s = trimmed(s);
  const std::string_view w = s.substr(0, s.find_first_of(" \t"));
  s = trimmed(s.substr(w.size()));
  return w;
}

// `s` at each `at`, trimmed, none empty.
std::vector<std::string> split(std::string_view s, std::string_view at) {
  std::vector<std::string> out;
  while (!s.empty()) {
    const size_t n = s.find(at);
    const std::string_view part = trimmed(s.substr(0, n));
    if (!part.empty()) out.emplace_back(part);
    if (n == std::string_view::npos) break;
    s.remove_prefix(n + at.size());
  }
  return out;
}

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }
std::string lowered(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = lower(c);
  return out;
}

// "paid-to" as "Paid to".
std::string labelOf(std::string_view key) {
  std::string out(key);
  for (char& c : out)
    if (c == '-') c = ' ';
  if (!out.empty() && out[0] >= 'a' && out[0] <= 'z') out[0] = static_cast<char>(out[0] - 'a' + 'A');
  return out;
}

// A collection's name, and so its folder on the card and an NVS key.
// Those the organizer uses are taken.
bool validAppKey(std::string_view key) {
  for (const char* taken : {"memos", "tasks", "events", "categories", "launcher", "backups", "books"})
    if (key == taken) return false;
  return key.size() <= 12 && store::validFieldKey(key) && key[0] >= 'a' && key[0] <= 'z';
}

const char* const kTypeWords[] = {"text", "phone", "number", "date", "choice", "yes-no", "note"};

bool isYes(const std::string& v) { return lowered(v) == "yes"; }

bool numberOf(const std::string& v, double& out) {
  if (v.empty() || v.find_first_not_of("0123456789.-") != std::string::npos) return false;
  char* end = nullptr;
  out = std::strtod(v.c_str(), &end);
  return end && *end == '\0';
}

// Before, the same or after, of two values of a field; text in any case.
int compareText(const std::string& a, const std::string& b) { return lowered(a).compare(lowered(b)); }
int compareValues(const SchemaField& f, const std::string& a, const std::string& b) {
  if (f.type == FieldType::Number) {
    // What is not a number comes after those that are.
    double x = 0, y = 0;
    const bool nx = numberOf(a, x), ny = numberOf(b, y);
    if (nx != ny) return nx ? -1 : 1;
    if (nx) return x < y ? -1 : x > y ? 1 : 0;
  }
  if (f.type == FieldType::Choice) {
    const auto at = [&f](const std::string& v) { return std::find(f.choices.begin(), f.choices.end(), v); };
    if (at(a) != at(b)) return at(a) < at(b) ? -1 : 1;
  }
  if (f.type == FieldType::YesNo) return static_cast<int>(isYes(a)) - static_cast<int>(isYes(b));
  return compareText(a, b);
}

store::Field stored(const std::string& key, const std::string& value) {
  return {store::Text(key), store::Text(value)};
}

}  // namespace

int RecordSchema::find(std::string_view fieldKey) const {
  for (size_t i = 0; i < fields.size(); ++i)
    if (fields[i].key == fieldKey) return static_cast<int>(i);
  return -1;
}

bool parseRecordSchema(std::string_view text, RecordSchema& out, std::vector<std::string>* problems) {
  out = RecordSchema();
  RecordSchema s;
  int lineNo = 0;
  const auto problem = [&](const std::string& what) {
    if (problems) problems->push_back("line " + std::to_string(lineNo) + ": " + what);
  };
  // Those that name fields, read once every field is known.
  std::string titleLine, listLine, sortLine;
  text = text.substr(0, kMaxSchemaBytes);
  while (!text.empty()) {
    ++lineNo;
    const size_t nl = text.find('\n');
    const std::string_view line = trimmed(text.substr(0, nl));
    text.remove_prefix(nl == std::string_view::npos ? text.size() : nl + 1);
    if (line.empty() || line[0] == '#') continue;
    const size_t colon = line.find(':');
    const std::string_view k = trimmed(line.substr(0, colon));
    std::string_view v = colon == std::string_view::npos ? std::string_view() : trimmed(line.substr(colon + 1));
    if (k == "app") {
      s.name = std::string(v.substr(0, 20));
    } else if (k == "key") {
      s.key = std::string(v);
    } else if (k == "one") {
      s.one = std::string(v.substr(0, 20));
    } else if (k == "categories") {
      s.categories = true;
      for (const std::string& n : split(v, ","))
        if (store::validCategoryName(n) && s.seeds.size() < static_cast<size_t>(store::kMaxCategories)) s.seeds.push_back(n);
    } else if (k == "title") {
      titleLine = std::string(v);
    } else if (k == "list") {
      listLine = std::string(v);
    } else if (k == "sort") {
      sortLine = std::string(v);
    } else if (k == "field") {
      SchemaField f;
      f.key = std::string(word(v));
      const std::string type(word(v));
      const bool ours = f.key == store::kCategoryKey || f.key == store::kCategoryNumberKey || f.key == "title";
      if (!store::validFieldKey(f.key) || ours || s.find(f.key) >= 0) {
        problem("\"" + f.key + "\" cannot be a field's key");
        continue;
      }
      if (s.fields.size() >= kMaxSchemaFields) {
        problem("too many fields");
        continue;
      }
      f.label = labelOf(f.key);
      if (!v.empty() && v[0] == '"') {
        const size_t end = v.find('"', 1);
        f.label = std::string(v.substr(1, end == std::string_view::npos ? end : end - 1)).substr(0, 24);
        v = end == std::string_view::npos ? std::string_view() : trimmed(v.substr(end + 1));
      }
      bool known = false;
      for (size_t t = 0; t < sizeof(kTypeWords) / sizeof(kTypeWords[0]); ++t)
        if (type == kTypeWords[t]) f.type = static_cast<FieldType>(t), known = true;
      if (!known) problem("\"" + type + "\" is not a type; text");
      if (f.type == FieldType::Choice) {
        for (const std::string& c : split(v, ","))
          if (f.choices.size() < kMaxSchemaChoices && store::validFieldValue(c)) f.choices.push_back(c);
        if (f.choices.empty()) problem("a choice with no choices; text"), f.type = FieldType::Text;
      } else if (f.type == FieldType::Number) {
        f.decimals = std::min(6, std::max(0, std::atoi(std::string(word(v)).c_str())));
      } else if (f.type == FieldType::Date) {
        f.startsToday = v == "today";
      } else if (f.type == FieldType::Note) {
        if (s.note >= 0) {
          problem("a second note; text");
          f.type = FieldType::Text;
        } else {
          s.note = static_cast<int>(s.fields.size());
        }
      }
      s.fields.push_back(std::move(f));
    } else {
      problem("\"" + std::string(k.substr(0, 24)) + "\" is not known");
    }
  }
  lineNo = 0;
  if (s.key.empty()) s.key = lowered(s.name);
  if (s.name.empty() || s.fields.empty() || !validAppKey(s.key)) {
    problem(s.name.empty() ? "no app name" : s.fields.empty() ? "no fields" : "\"" + s.key + "\" cannot be an app's key");
    return false;
  }
  s.many = s.key;
  if (s.one.empty()) s.one = s.key.size() > 1 && s.key.back() == 's' ? s.key.substr(0, s.key.size() - 1) : s.key;
  // "a or b", each a field's key.
  const auto fieldsOf = [&](const std::string& words) {
    std::vector<int> f;
    for (const std::string& w : split(words, " or ")) {
      const int i = s.find(w);
      if (i >= 0) {
        f.push_back(i);
      } else {
        problem("no field \"" + w.substr(0, 24) + "\"");
      }
    }
    return f;
  };
  s.title = fieldsOf(titleLine);
  if (s.title.empty()) s.title.push_back(0);
  for (const std::string& c : split(listLine, ",")) {
    const std::vector<int> f = c == "title" ? std::vector<int>{kSchemaTitle} : fieldsOf(c);
    const bool again = std::find(s.columns.begin(), s.columns.end(), f) != s.columns.end();
    if (!f.empty() && !again && s.columns.size() < 5) s.columns.push_back(f);
  }
  if (std::find(s.columns.begin(), s.columns.end(), std::vector<int>{kSchemaTitle}) == s.columns.end())
    s.columns.push_back({kSchemaTitle});
  for (const std::string& k : split(sortLine, ",")) {
    std::string_view rest = k;
    const std::string_view key = word(rest);
    const int i = s.find(key);
    if (i < 0 && key != "title") {
      problem("no field \"" + std::string(key.substr(0, 24)) + "\"");
    } else {
      s.sort.push_back({i < 0 ? kSchemaTitle : i, rest == "reverse"});
    }
  }
  out = std::move(s);
  return true;
}

// --- Records ------------------------------------------------------------------

RecordItem newRecordItem(const RecordSchema& s, int32_t today, uint32_t category) {
  RecordItem it;
  it.category = category;
  for (const SchemaField& f : s.fields)
    it.values.push_back(f.type == FieldType::Choice                   ? f.choices[0]
                        : f.type == FieldType::YesNo                  ? "no"
                        : f.type == FieldType::Date && f.startsToday ? isoDay(today)
                                                                      : "");
  return it;
}

namespace {

RecordItem itemOf(const RecordSchema& s, const store::Fields& fields, std::string_view body) {
  RecordItem it;
  it.values.resize(s.fields.size());
  std::vector<bool> seen(s.fields.size());
  if (s.categories) it.category = store::categoryOf(fields);
  for (const store::Field& f : fields) {
    const std::string_view k(f.key), v(f.value);
    const int i = s.find(k);
    if (s.categories && k == store::kCategoryNumberKey) continue;
    if (i >= 0 && i != s.note && !seen[static_cast<size_t>(i)]) {
      it.values[static_cast<size_t>(i)] = std::string(v);
      seen[static_cast<size_t>(i)] = true;
    } else {
      it.extra.push_back({std::string(k), std::string(v)});
    }
  }
  (s.note >= 0 ? it.values[static_cast<size_t>(s.note)] : it.body) = std::string(body);
  return it;
}

// A file read in by Import or Restore, in the stored form. One with no
// header of ours: its first lines may be the schema's own, "mobile:
// 555-0142"; else its first line is the title and the rest the note.
void normaliseRecord(const RecordSchema& s, store::Incoming& in) {
  if (in.id == 0 && in.fields.empty()) {
    std::string_view body(in.body);
    bool any = false;
    while (!body.empty()) {
      const std::string_view line = body.substr(0, body.find('\n'));
      const size_t colon = line.find(": ");
      const std::string_view k = line.substr(0, colon);
      const int i = colon == std::string_view::npos ? -1 : s.find(k);
      const bool category = s.categories && colon != std::string_view::npos && k == store::kCategoryKey;
      if ((i < 0 && !category) || i == s.note || !store::validFieldValue(line)) break;
      in.fields.push_back(stored(std::string(k), std::string(trimmed(line.substr(colon + 2)))));
      body.remove_prefix(std::min(body.size(), line.size() + 1));
      any = true;
    }
    if (any && !body.empty() && body[0] == '\n') body.remove_prefix(1);
    const SchemaField& name = s.fields[static_cast<size_t>(s.title[0])];
    if (!any && name.type == FieldType::Text) {
      const std::string_view line = body.substr(0, body.find('\n'));
      if (store::validFieldValue(line)) {
        in.fields.push_back(stored(name.key, std::string(line)));
        body.remove_prefix(std::min(body.size(), line.size() + 1));
        if (!body.empty() && body[0] == '\n') body.remove_prefix(1);
      }
    }
    in.body = store::Text(std::string(body));
  }
  const RecordItem it = itemOf(s, in.fields, std::string_view(in.body));
  in.fields = recordItemFields(s, it);
  in.body = store::Text(recordItemBody(s, it));
  in.title = store::Text(recordItemTitle(s, it));
}

}  // namespace

RecordItem recordItemOf(const RecordSchema& s, const store::Record& r) {
  RecordItem it = itemOf(s, r.fields, std::string_view(r.body));
  it.id = r.id;
  return it;
}

store::Fields recordItemFields(const RecordSchema& s, const RecordItem& it) {
  store::Fields out;
  for (size_t i = 0; i < s.fields.size(); ++i) {
    const std::string& v = it.values[i];
    if (static_cast<int>(i) == s.note) continue;
    if (!v.empty()) out.push_back(stored(s.fields[i].key, v));
    else if (s.fields[i].type == FieldType::YesNo) out.push_back(stored(s.fields[i].key, "no"));
  }
  if (s.categories && it.category != store::kUnfiled)
    out.push_back(stored(store::kCategoryNumberKey, std::to_string(it.category)));
  for (const auto& e : it.extra) out.push_back(stored(e.first, e.second));
  return out;
}

std::string recordItemBody(const RecordSchema& s, const RecordItem& it) {
  return s.note >= 0 ? it.values[static_cast<size_t>(s.note)] : it.body;
}

std::string recordItemTitle(const RecordSchema& s, const RecordItem& it) {
  for (int i : s.title) {
    const std::string& v = it.values[static_cast<size_t>(i)];
    if (!v.empty()) return fieldShown(s.fields[static_cast<size_t>(i)], v.substr(0, v.find('\n')));
  }
  return "";
}

bool recordItemEmpty(const RecordSchema& s, const RecordItem& it) {
  if (!it.extra.empty() || !it.body.empty()) return false;
  for (size_t i = 0; i < s.fields.size(); ++i)
    if (s.fields[i].type != FieldType::YesNo && !it.values[i].empty()) return false;
  return true;
}

std::string fieldShown(const SchemaField& f, const std::string& value) {
  char buf[32];
  int32_t day;
  double n;
  if (f.type == FieldType::Date && parseIsoDay(value, day)) {
    formatDate(fromSeconds(static_cast<int64_t>(day) * 86400), buf, sizeof(buf));
    return buf;
  }
  if (f.type == FieldType::Number && numberOf(value, n) && n > -1e12 && n < 1e12) {
    std::snprintf(buf, sizeof(buf), "%.*f", f.decimals, n);
    // A value with more decimals than the field's is not rounded away.
    double back;
    return numberOf(buf, back) && back == n ? std::string(buf) : value;
  }
  if (f.type == FieldType::YesNo) return isYes(value) ? "Yes" : value.empty() || lowered(value) == "no" ? "No" : value;
  return value;
}

std::string fieldShownShort(const SchemaField& f, const std::string& value, int32_t today) {
  std::string out = fieldShown(f, value);
  int32_t day;
  if (f.type != FieldType::Date || !parseIsoDay(value, day)) return out;
  const auto year = [](int32_t d) { return fromSeconds(static_cast<int64_t>(d) * 86400).year; };
  return year(day) == year(today) ? out.substr(0, out.rfind(' ')) : out;
}

std::string columnShown(const RecordSchema& s, const RecordItem& it, const std::vector<int>& column, int32_t today) {
  for (int i : column) {
    if (i == kSchemaTitle) return recordItemTitle(s, it);
    const std::string& v = it.values[static_cast<size_t>(i)];
    if (!v.empty()) return fieldShownShort(s.fields[static_cast<size_t>(i)], v.substr(0, v.find('\n')), today);
  }
  return "";
}

bool recordItemBefore(const RecordSchema& s, const RecordItem& a, const RecordItem& b) {
  for (const RecordSchema::Sort& k : s.sort) {
    const bool title = k.field == kSchemaTitle;
    const std::string x = title ? recordItemTitle(s, a) : a.values[static_cast<size_t>(k.field)];
    const std::string y = title ? recordItemTitle(s, b) : b.values[static_cast<size_t>(k.field)];
    // Nothing comes last, whichever way.
    if (x.empty() != y.empty()) return y.empty();
    const int c = title ? compareText(x, y) : compareValues(s.fields[static_cast<size_t>(k.field)], x, y);
    if (c != 0) return (c < 0) != k.reverse;
  }
  return false;
}

store::AppRules recordRules(const RecordSchema& s) {
  store::AppRules r;
  r.label = s.name.c_str();
  r.one = s.one.c_str();
  r.many = s.many.c_str();
  r.maxBody = kMaxRecordBody;
  r.normalise = [&s](store::Incoming& in) { normaliseRecord(s, in); };
  return r;
}

// --- RecordBook ---------------------------------------------------------------

const std::vector<RecordItem>& RecordBook::all() const {
  if (allValid_ && allChanges_ == c_->changes() && all_.size() == static_cast<size_t>(c_->count())) return all_;
  all_.clear();
  for (int i = 0; i < c_->count(); ++i) all_.push_back(recordItemOf(schema_, c_->at(i)));
  allValid_ = true;
  allChanges_ = c_->changes();
  listValid_ = false;
  return all_;
}

bool RecordBook::find(uint32_t id, RecordItem& out) const {
  const int i = id ? c_->indexOf(id) : -1;
  if (i < 0) return false;
  out = all()[static_cast<size_t>(i)];
  return true;
}

const std::vector<int>& RecordBook::list(bool everything, uint32_t category) const {
  const std::vector<RecordItem>& items = all();
  if (listValid_ && listAll_ == everything && listCategory_ == category) return list_;
  list_.clear();
  for (size_t i = 0; i < items.size(); ++i)
    if (everything || items[i].category == category) list_.push_back(static_cast<int>(i));
  std::stable_sort(list_.begin(), list_.end(), [&](int a, int b) {
    return recordItemBefore(schema_, items[static_cast<size_t>(a)], items[static_cast<size_t>(b)]);
  });
  listValid_ = true;
  listAll_ = everything;
  listCategory_ = category;
  return list_;
}

bool RecordBook::save(RecordItem& it) {
  bool ok = true;
  const int i = c_->put(it.id, 1, recordItemTitle(schema_, it), recordItemFields(schema_, it), recordItemBody(schema_, it), ok);
  if (i < 0) return false;
  it.id = c_->at(i).id;
  return ok;
}

int RecordBook::countIn(uint32_t category) const {
  int n = 0;
  for (const RecordItem& it : all()) n += it.category == category ? 1 : 0;
  return n;
}

int RecordBook::moveCategory(uint32_t from, uint32_t to, bool& ok) {
  std::vector<store::Incoming> in;
  for (const RecordItem& it : all()) {
    if (it.category != from) continue;
    RecordItem moved = it;
    moved.category = to;
    store::Incoming x;
    x.id = it.id;
    x.title = store::Text(recordItemTitle(schema_, moved));
    x.fields = recordItemFields(schema_, moved);
    x.body = store::Text(recordItemBody(schema_, moved));
    in.push_back(std::move(x));
  }
  ok = true;
  if (in.empty()) return 0;
  const store::Collection::PutBack r = c_->putBack(in, {});
  ok = r.stored;
  return r.changed;
}

void RecordBook::recopyCategory(uint32_t n) {
  std::vector<uint32_t> ids;
  for (const RecordItem& it : all())
    if (it.category == n) ids.push_back(it.id);
  c_->recopy(ids);
}

}  // namespace ui
