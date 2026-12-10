#include "record_schema.h"

#if X4_UI_CARD_APPS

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

const char* const kTypeWords[] = {"text", "phone", "number", "date", "choice", "yes-no"};

// Before, the same or after, of two values of a field; text in any case.
int compareText(std::string_view a, std::string_view b) { return lowered(a).compare(lowered(b)); }
int compareValues(const SchemaField& f, std::string_view a, std::string_view b) {
  if (f.type == FieldType::Number) {
    // What is not a number comes after those that are.
    double x = 0, y = 0;
    const bool nx = fieldNumber(a, x), ny = fieldNumber(b, y);
    if (nx != ny) return nx ? -1 : 1;
    if (nx) return x < y ? -1 : x > y ? 1 : 0;
  }
  if (f.type == FieldType::Choice) {
    const auto at = [&f](std::string_view v) { return std::find(f.choices.begin(), f.choices.end(), v); };
    if (at(a) != at(b)) return at(a) < at(b) ? -1 : 1;
  }
  if (f.type == FieldType::YesNo) return static_cast<int>(isYes(a)) - static_cast<int>(isYes(b));
  return compareText(a, b);
}

store::Field stored(std::string_view key, std::string_view value) {
  return {store::Text(key), store::Text(value)};
}

}  // namespace

bool isYes(std::string_view v) { return lowered(v) == "yes"; }

bool fieldNumber(std::string_view value, double& out) {
  const std::string v(value);
  if (v.empty() || v.find_first_not_of("0123456789.-") != std::string::npos) return false;
  char* end = nullptr;
  out = std::strtod(v.c_str(), &end);
  return end && *end == '\0';
}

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
      }
      s.fields.push_back(std::move(f));
    } else {
      problem("\"" + std::string(k.substr(0, 24)) + "\" is not known");
    }
  }
  lineNo = 0;
  if (s.name.empty() || s.fields.empty()) {
    problem(s.name.empty() ? "no app name" : "no fields");
    return false;
  }
  if (s.one.empty()) s.one = "record";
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
    it.values.push_back(store::Text(f.type == FieldType::Choice                   ? f.choices[0]
                                    : f.type == FieldType::YesNo                  ? std::string("no")
                                    : f.type == FieldType::Date && f.startsToday ? isoDay(today)
                                                                                  : std::string()));
  return it;
}

RecordItem recordItemOf(const RecordSchema& s, const store::Record& r) {
  RecordItem it;
  it.id = r.id;
  it.values.resize(s.fields.size());
  uint32_t seen = 0;
  static_assert(kMaxSchemaFields <= 32);
  if (s.categories) it.category = store::categoryOf(r.fields);
  for (const store::Field& f : r.fields) {
    const std::string_view k(f.key);
    const int i = s.find(k);
    if (s.categories && k == store::kCategoryNumberKey) continue;
    if (i >= 0 && !(seen >> i & 1)) {
      it.values[static_cast<size_t>(i)] = f.value;
      seen |= 1u << i;
    } else {
      it.extra.push_back({f.key, f.value});
    }
  }
  it.body = r.body;
  return it;
}

store::Fields recordItemFields(const RecordSchema& s, const RecordItem& it) {
  store::Fields out;
  for (size_t i = 0; i < s.fields.size(); ++i) {
    const store::Text& v = it.values[i];
    if (!v.empty()) out.push_back(stored(s.fields[i].key, v));
    else if (s.fields[i].type == FieldType::YesNo) out.push_back(stored(s.fields[i].key, "no"));
  }
  if (s.categories && it.category != store::kUnfiled)
    out.push_back(stored(store::kCategoryNumberKey, std::to_string(it.category)));
  for (const auto& e : it.extra) out.push_back(stored(e.first, e.second));
  return out;
}

std::string recordItemTitle(const RecordSchema& s, const RecordItem& it) {
  for (int i : s.title) {
    const store::Text& v = it.values[static_cast<size_t>(i)];
    if (!v.empty()) return fieldShown(s.fields[static_cast<size_t>(i)], v);
  }
  return "";
}

bool recordItemEmpty(const RecordSchema& s, const RecordItem& it) {
  if (!it.extra.empty() || !it.body.empty()) return false;
  for (size_t i = 0; i < s.fields.size(); ++i)
    if (s.fields[i].type != FieldType::YesNo && !it.values[i].empty()) return false;
  return true;
}

std::string fieldShown(const SchemaField& f, std::string_view value) {
  char buf[32];
  int32_t day;
  double n;
  if (f.type == FieldType::Date && parseIsoDay(value, day)) {
    formatDate(fromSeconds(static_cast<int64_t>(day) * 86400), buf, sizeof(buf));
    return buf;
  }
  if (f.type == FieldType::Number && fieldNumber(value, n) && n > -1e12 && n < 1e12) {
    std::snprintf(buf, sizeof(buf), "%.*f", f.decimals, n);
    // A value with more decimals than the field's is not rounded away.
    double back;
    return std::string(fieldNumber(buf, back) && back == n ? std::string_view(buf) : value);
  }
  if (f.type == FieldType::YesNo) return isYes(value) ? "Yes" : value.empty() || lowered(value) == "no" ? "No" : std::string(value);
  return std::string(value);
}

std::string fieldShownShort(const SchemaField& f, std::string_view value, int32_t today) {
  std::string out = fieldShown(f, value);
  int32_t day;
  if (f.type != FieldType::Date || !parseIsoDay(value, day)) return out;
  const auto year = [](int32_t d) { return fromSeconds(static_cast<int64_t>(d) * 86400).year; };
  return year(day) == year(today) ? out.substr(0, out.rfind(' ')) : out;
}

std::string columnShown(const RecordSchema& s, const RecordItem& it, const std::vector<int>& column, int32_t today) {
  for (int i : column) {
    if (i == kSchemaTitle) return recordItemTitle(s, it);
    const store::Text& v = it.values[static_cast<size_t>(i)];
    if (!v.empty()) return fieldShownShort(s.fields[static_cast<size_t>(i)], v, today);
  }
  return "";
}

bool recordItemBefore(const RecordSchema& s, const RecordItem& a, const RecordItem& b) {
  for (const RecordSchema::Sort& k : s.sort) {
    const bool title = k.field == kSchemaTitle;
    const std::string x(title ? recordItemTitle(s, a) : std::string(a.values[static_cast<size_t>(k.field)]));
    const std::string y(title ? recordItemTitle(s, b) : std::string(b.values[static_cast<size_t>(k.field)]));
    // Nothing comes last, whichever way.
    if (x.empty() != y.empty()) return y.empty();
    const int c = title ? compareText(x, y) : compareValues(s.fields[static_cast<size_t>(k.field)], x, y);
    if (c != 0) return (c < 0) != k.reverse;
  }
  return false;
}

// --- RecordBook ---------------------------------------------------------------

const store::List<RecordItem>& RecordBook::all() const {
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

const store::List<int>& RecordBook::list(bool everything, uint32_t category) const {
  const store::List<RecordItem>& items = all();
  if (listValid_ && listAll_ == everything && listCategory_ == category) return list_;
  list_.clear();
  for (size_t i = 0; i < items.size(); ++i)
    if (everything || items[i].category == category) list_.push_back(static_cast<int>(i));
  std::sort(list_.begin(), list_.end(), [&](int a, int b) {
    if (recordItemBefore(schema_, items[static_cast<size_t>(a)], items[static_cast<size_t>(b)])) return true;
    if (recordItemBefore(schema_, items[static_cast<size_t>(b)], items[static_cast<size_t>(a)])) return false;
    return a < b;
  });
  listValid_ = true;
  listAll_ = everything;
  listCategory_ = category;
  return list_;
}

bool RecordBook::save(RecordItem& it) {
  bool ok = true;
  const int i = c_->put(it.id, 1, recordItemTitle(schema_, it), recordItemFields(schema_, it), it.body, ok);
  if (i < 0) return false;
  it.id = c_->at(i).id;
  return ok;
}

}  // namespace ui

#endif  // X4_UI_CARD_APPS
