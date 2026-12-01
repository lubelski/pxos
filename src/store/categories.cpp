#include "categories.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace store {

namespace {

constexpr const char* kNextKey = "next";
constexpr const char* kSeeds[] = {"Personal", "Work"};
constexpr const char* kTextFirstLine = "x4-pro-organizer categories";

char lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

// A before b, A to Z ignoring ASCII case; then as bytes, so the order is
// always the same.
bool nameBefore(const std::string& a, const std::string& b) {
  const size_t n = std::min(a.size(), b.size());
  for (size_t i = 0; i < n; ++i) {
    const char ca = lower(a[i]), cb = lower(b[i]);
    if (ca != cb) return static_cast<unsigned char>(ca) < static_cast<unsigned char>(cb);
  }
  if (a.size() != b.size()) return a.size() < b.size();
  return a < b;
}

// The first `n` characters of UTF-8 text.
std::string firstChars(std::string_view s, size_t n) {
  size_t chars = 0, i = 0;
  for (; i < s.size(); ++i) {
    if ((static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) continue;
    if (chars == n) break;
    ++chars;
  }
  return std::string(s.substr(0, i));
}

bool parseNumber(std::string_view s, uint32_t& out) {
  if (s.empty() || s.size() > 9) return false;
  uint32_t v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return false;
    v = v * 10 + static_cast<uint32_t>(c - '0');
  }
  out = v;
  return true;
}

Field field(const char* key, const std::string& value) {
  Field f;
  f.key = Text(key);
  f.value = Text(value);
  return f;
}

// Calls `f(line)` for each line of `text`, without its line feed.
template <typename F>
void eachLine(std::string_view text, F f) {
  size_t at = 0;
  while (at < text.size()) {
    size_t nl = text.find('\n', at);
    if (nl == std::string_view::npos) nl = text.size();
    f(text.substr(at, nl - at));
    at = nl + 1;
  }
}

}  // namespace

std::string trimName(std::string_view name) {
  size_t a = 0, b = name.size();
  while (a < b && (name[a] == ' ' || name[a] == '\t')) ++a;
  while (b > a && (name[b - 1] == ' ' || name[b - 1] == '\t' || name[b - 1] == '\r')) --b;
  return std::string(name.substr(a, b - a));
}

bool sameName(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i)
    if (lower(a[i]) != lower(b[i])) return false;
  return true;
}

size_t nameLength(std::string_view name) {
  size_t n = 0;
  for (char c : name) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80 ? 1 : 0;
  return n;
}

bool builtInName(std::string_view name) { return sameName(name, kAllName) || sameName(name, kUnfiledName); }

bool validCategoryName(std::string_view name) {
  if (name.empty() || name != trimName(name)) return false;
  if (nameLength(name) > kMaxCategoryName || builtInName(name)) return false;
  for (char c : name)
    if (static_cast<unsigned char>(c) < 0x20 || c == 0x7F) return false;
  return true;
}

uint32_t categoryOf(const Fields& fields) {
  for (const Field& f : fields) {
    if (std::string_view(f.key) != kCategoryNumberKey) continue;
    uint32_t n = 0;
    return parseNumber(std::string_view(f.value), n) ? n : kUnfiled;
  }
  return kUnfiled;
}

void setCategory(Fields& fields, uint32_t number) {
  for (size_t i = 0; i < fields.size(); ++i) {
    if (std::string_view(fields[i].key) != kCategoryNumberKey) continue;
    if (number == kUnfiled) {
      fields.erase(fields.begin() + static_cast<long>(i));
    } else {
      fields[i].value = Text(std::to_string(number));
    }
    return;
  }
  if (number != kUnfiled) fields.push_back(field(kCategoryNumberKey, std::to_string(number)));
}

// --- CategoryList ----------------------------------------------------------------

const Category* CategoryList::find(uint32_t number) const {
  if (number == kUnfiled) return nullptr;
  for (const Category& c : list_)
    if (c.number == number) return &c;
  return nullptr;
}

const Category* CategoryList::findName(std::string_view name) const {
  for (const Category& c : list_)
    if (sameName(c.name, name)) return &c;
  return nullptr;
}

std::string CategoryList::nameOf(uint32_t number) const {
  const Category* c = find(number);
  return c ? c->name : std::string(kUnfiledName);
}

void CategoryList::sort() {
  std::sort(list_.begin(), list_.end(), [](const Category& a, const Category& b) { return nameBefore(a.name, b.name); });
}

uint32_t CategoryList::add(std::string_view name) {
  const std::string n = trimName(name);
  if (full() || !validCategoryName(n) || findName(n)) return 0;
  const uint32_t number = next_++;
  list_.push_back({number, n});
  sort();
  return number;
}

bool CategoryList::rename(uint32_t number, std::string_view name) {
  const std::string n = trimName(name);
  if (!find(number) || !validCategoryName(n)) return false;
  const Category* other = findName(n);
  if (other && other->number != number) return false;
  for (Category& c : list_)
    if (c.number == number) c.name = n;
  sort();
  return true;
}

bool CategoryList::remove(uint32_t number) {
  for (size_t i = 0; i < list_.size(); ++i) {
    if (list_[i].number != number) continue;
    list_.erase(list_.begin() + static_cast<long>(i));
    return true;
  }
  return false;
}

void CategoryList::replaceNames(const std::vector<std::string>& names) {
  std::vector<Category> next;
  for (const std::string& raw : names) {
    const std::string n = trimName(raw);
    if (static_cast<int>(next.size()) >= kMaxCategories || !validCategoryName(n)) continue;
    if (std::any_of(next.begin(), next.end(), [&](const Category& c) { return sameName(c.name, n); })) continue;
    const Category* had = findName(n);
    next.push_back({had ? had->number : next_++, n});
  }
  list_ = std::move(next);
  sort();
}

std::string CategoryList::body() const {
  std::string out;
  for (const Category& c : list_) out += std::to_string(c.number) + ": " + c.name + "\n";
  return out;
}

bool CategoryList::parse(std::string_view body, uint32_t next) {
  list_.clear();
  next_ = std::max<uint32_t>(1, next);
  bool ok = true;
  eachLine(body, [&](std::string_view line) {
    if (line.empty()) return;
    const size_t sep = line.find(": ");
    uint32_t number = 0;
    const std::string name = sep == std::string_view::npos ? std::string() : trimName(line.substr(sep + 2));
    if (sep == std::string_view::npos || !parseNumber(line.substr(0, sep), number) || number == kUnfiled ||
        !validCategoryName(name) || find(number) || findName(name) || full()) {
      ok = false;
      return;
    }
    list_.push_back({number, name});
    next_ = std::max(next_, number + 1);
  });
  sort();
  return ok;
}

void CategoryList::clear() {
  list_.clear();
  next_ = 1;
}

// --- The card form -------------------------------------------------------------------

void CategoryForm::toCard(const Fields& stored, Fields& out) const {
  out.clear();
  const CategoryList& l = owner_.list(app_);
  for (const Field& f : stored) {
    if (std::string_view(f.key) != kCategoryNumberKey) {
      out.push_back(f);
      continue;
    }
    uint32_t n = 0;
    const Category* c = parseNumber(std::string_view(f.value), n) ? l.find(n) : nullptr;
    if (c) out.push_back(field(kCategoryKey, c->name));  // Unfiled, or a number gone: no line
  }
}

void CategoryForm::fromCard(Fields& fields) const {
  const CategoryList& l = owner_.list(app_);
  Fields out;
  bool seen = false;
  for (const Field& f : fields) {
    const std::string_view k(f.key);
    if (k == kCategoryNumberKey) continue;  // never on a card of ours: a person's line
    if (k != kCategoryKey) {
      out.push_back(f);
      continue;
    }
    if (seen) continue;  // the first category line counts
    seen = true;
    const std::string name = trimName(std::string_view(f.value));
    if (name.empty() || builtInName(name)) continue;  // Unfiled
    if (const Category* c = l.findName(name)) {
      out.push_back(field(kCategoryNumberKey, std::to_string(c->number)));
    } else {
      out.push_back(field(kCategoryKey, name));  // for resolve()
    }
  }
  fields = std::move(out);
}

void CategoryForm::resolve(Fields& fields, CardResolve& r) {
  for (size_t i = 0; i < fields.size(); ++i) {
    if (std::string_view(fields[i].key) != kCategoryKey) continue;
    const std::string name = firstChars(trimName(std::string_view(fields[i].value)), kMaxCategoryName);
    const CategoryList& l = owner_.list(app_);
    uint32_t number = 0;
    if (const Category* c = l.findName(trimName(name))) {
      number = c->number;
    } else if (!l.full() && validCategoryName(trimName(name))) {
      bool stored = true;
      number = owner_.add(app_, trimName(name), stored);
      if (number) r.made.push_back(trimName(name));
    }
    if (number) {
      fields[i].key = Text(kCategoryNumberKey);
      fields[i].value = Text(std::to_string(number));
    } else {
      fields.erase(fields.begin() + static_cast<long>(i));
      ++r.unfiled;
      owner_.log("ui: categories unfiled app=%s name=\"%s\" reason=%s", owner_.appName(app_), name.c_str(),
                 l.full() ? "full" : "invalid");
    }
    return;
  }
}

// --- Categories ---------------------------------------------------------------------

Categories::Categories(Collection* store, LogFn log) : own_("categories", nullptr), store_(store ? store : &own_), log_(log) {
  apps_.reserve(8);  // forms point into it by index; registering is done before load
}

void Categories::log(const char* fmt, ...) const {
  if (!log_) return;
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

int Categories::add(const char* app) {
  apps_.push_back({app, CategoryList(), CategoryForm(*this, static_cast<int>(apps_.size())), 0});
  return static_cast<int>(apps_.size()) - 1;
}

int Categories::find(std::string_view app) const {
  for (size_t i = 0; i < apps_.size(); ++i)
    if (app == apps_[i].name) return static_cast<int>(i);
  return -1;
}

Categories::LoadReport Categories::load() {
  LoadReport r;
  const store::LoadReport lr = store_->load();
  // A file that is there and cannot be read is left as it is: nothing is
  // seeded over it, and no edit is saved.
  const bool unreadable = lr.existed && !lr.usable;
  usable_ = !unreadable;
  for (size_t a = 0; a < apps_.size(); ++a) {
    App& app = apps_[a];
    app.list.clear();
    app.id = 0;
    for (int i = 0; i < store_->count(); ++i) {
      const Record& rec = store_->at(i);
      if (std::string_view(rec.title) != app.name) continue;
      uint32_t next = 1;
      for (const Field& f : rec.fields)
        if (std::string_view(f.key) == kNextKey) parseNumber(std::string_view(f.value), next);
      if (!app.list.parse(std::string_view(rec.body), next))
        log("ui: categories damaged app=%s", app.name);  // what read is kept
      app.id = rec.id;
      break;
    }
    bool seeded = false;
    if (app.id) {
      ++r.loaded;
    } else if (!unreadable) {
      // Seeded once: an app whose record is there is never seeded again,
      // whatever its list holds.
      for (const char* s : kSeeds) app.list.add(s);
      save(static_cast<int>(a));
      seeded = true;
      ++r.seeded;
    }
    log("ui: categories load app=%s count=%d next=%u seeded=%d usable=%d", app.name, app.list.count(),
        static_cast<unsigned>(app.list.next()), seeded ? 1 : 0, usable_ ? 1 : 0);
  }
  r.usable = usable_;
  ++revision_;
  return r;
}

bool Categories::save(int app) {
  App& a = apps_[static_cast<size_t>(app)];
  ++revision_;
  if (!usable_) return false;
  Fields fields;
  fields.push_back(field(kNextKey, std::to_string(a.list.next())));
  bool stored = false;
  const int i = store_->put(a.id, 1, a.name, fields, a.list.body(), stored);
  if (i >= 0) a.id = store_->at(i).id;
  return stored;
}

uint32_t Categories::add(int app, std::string_view name, bool& stored) {
  const uint32_t n = apps_[static_cast<size_t>(app)].list.add(name);
  stored = n ? save(app) : true;
  if (n) log("ui: category new app=%s number=%u name=\"%s\" stored=%d", appName(app), static_cast<unsigned>(n),
             trimName(name).c_str(), stored ? 1 : 0);
  return n;
}

bool Categories::rename(int app, uint32_t number, std::string_view name, bool& stored) {
  const bool ok = apps_[static_cast<size_t>(app)].list.rename(number, name);
  stored = ok ? save(app) : true;
  if (ok) log("ui: category renamed app=%s number=%u name=\"%s\" stored=%d", appName(app),
              static_cast<unsigned>(number), trimName(name).c_str(), stored ? 1 : 0);
  return ok;
}

bool Categories::remove(int app, uint32_t number, bool& stored) {
  const bool ok = apps_[static_cast<size_t>(app)].list.remove(number);
  stored = ok ? save(app) : true;
  if (ok) log("ui: category deleted app=%s number=%u stored=%d", appName(app), static_cast<unsigned>(number),
              stored ? 1 : 0);
  return ok;
}

std::string Categories::text() const {
  std::string out = std::string(kTextFirstLine) + "\n";
  for (const App& a : apps_)
    for (int i = 0; i < a.list.count(); ++i) out += std::string(a.name) + ": " + a.list.at(i).name + "\n";
  return out;
}

bool parseCategoriesText(std::string_view text, std::vector<std::pair<std::string, std::string>>& out) {
  out.clear();
  const size_t nl = text.find('\n');
  std::string first(text.substr(0, nl));
  if (!first.empty() && first.back() == '\r') first.pop_back();
  if (first != kTextFirstLine) return false;
  eachLine(nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1), [&](std::string_view line) {
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    const size_t sep = line.find(':');
    if (sep == std::string_view::npos || sep == 0) return;
    out.push_back({trimName(line.substr(0, sep)), trimName(line.substr(sep + 1))});
  });
  return true;
}

bool Categories::applyText(std::string_view text, int& changed) {
  changed = 0;
  std::vector<std::pair<std::string, std::string>> lines;
  if (!parseCategoriesText(text, lines)) return false;
  for (size_t a = 0; a < apps_.size(); ++a) {
    // An app the text names no category of had none.
    std::vector<std::string> names;
    for (const auto& [app, name] : lines)
      if (app == apps_[a].name) names.push_back(name);
    const std::string before = apps_[a].list.body();
    apps_[a].list.replaceNames(names);
    if (apps_[a].list.body() == before) continue;
    save(static_cast<int>(a));
    ++changed;
  }
  return true;
}

}  // namespace store
