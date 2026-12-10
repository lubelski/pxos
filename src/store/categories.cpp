#include "categories.h"

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "card_records.h"

namespace store {

namespace {

constexpr const char* kNextKey = "next";
constexpr const char* kSeeds[] = {"Personal", "Work"};
constexpr const char* kTextFirstLine = "pxos categories";
// As builds before the rename to PxOS wrote it (until 2026-12-01): read,
// never written.
constexpr const char* kOldTextFirstLine = "x4-pro-organizer categories";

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

Categories::Categories(Collection* store, LogFn log) : own_("categories", nullptr), store_(store ? store : &own_), log_(log) {}

void Categories::log(const char* fmt, ...) const {
  if (!log_) return;
  char buf[200];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  log_(buf);
}

int Categories::add(const char* app) { return add(app, std::vector<std::string>(std::begin(kSeeds), std::end(kSeeds))); }

int Categories::add(const char* app, std::vector<std::string> seeds) { return add(app, std::move(seeds), "", {}); }

int Categories::add(const char* app, std::vector<std::string> seeds, const char* prefix,
                    std::vector<std::pair<std::string, std::string>> memberSeeds) {
  App a{app, CategoryList(), CategoryForm(*this, static_cast<int>(apps_.size())), 0, {}, {}, {}, {}};
  a.seeds = std::move(seeds);
  a.prefix = prefix ? prefix : "";
  a.memberSeeds = std::move(memberSeeds);
  apps_.push_back(std::move(a));
  return static_cast<int>(apps_.size()) - 1;
}

namespace {

// Sets `key` to `number` in a key-ordered list: true when it changed.
bool putMember(std::vector<std::pair<std::string, uint32_t>>& m, const std::string& key, uint32_t number) {
  auto it = std::lower_bound(m.begin(), m.end(), key,
                             [](const std::pair<std::string, uint32_t>& e, const std::string& k) { return e.first < k; });
  if (it != m.end() && it->first == key) {
    if (it->second == number) return false;
    it->second = number;
    return true;
  }
  m.insert(it, {key, number});
  return true;
}

}  // namespace

uint32_t Categories::memberOf(int app, std::string_view key) const {
  const App& a = apps_[static_cast<size_t>(app)];
  for (const auto& [k, n] : a.members)
    if (k == key) return a.list.holds(n) ? n : kUnfiled;
  return kUnfiled;
}

bool Categories::setMembers(int app, const std::vector<std::pair<std::string, uint32_t>>& members, bool& stored) {
  App& a = apps_[static_cast<size_t>(app)];
  stored = true;
  for (const auto& [k, n] : members)
    if (k.empty() || (n != kUnfiled && !a.list.holds(n))) return false;
  int changed = 0;
  for (const auto& [k, n] : members) {
    // A member with no field reads as Unfiled already.
    const bool had = std::any_of(a.members.begin(), a.members.end(), [&](const auto& e) { return e.first == k; });
    if (!had && n == kUnfiled) continue;
    if (putMember(a.members, k, n)) {
      ++changed;
      log("ui: category member app=%s member=%s number=%u", a.name.c_str(), k.c_str(), static_cast<unsigned>(n));
    }
  }
  if (changed) stored = save(app);
  return true;
}

int Categories::moveMembers(int app, uint32_t from, uint32_t to, bool& stored) {
  App& a = apps_[static_cast<size_t>(app)];
  int moved = 0;
  for (auto& m : a.members)
    if (m.second == from && from != to) {
      m.second = to;
      ++moved;
    }
  stored = moved ? save(app) : true;
  return moved;
}

void Categories::fileMember(int app, const std::string& key, const std::string& seed) {
  App& a = apps_[static_cast<size_t>(app)];
  const auto is = [&key](const auto& e) { return e.first == key; };
  if (const auto s = std::find_if(a.memberSeeds.begin(), a.memberSeeds.end(), is); s != a.memberSeeds.end()) {
    s->second = seed;
  } else {
    a.memberSeeds.push_back({key, seed});
  }
  if (std::any_of(a.members.begin(), a.members.end(), is)) return;
  const Category* c = a.list.findName(seed);
  putMember(a.members, key, c ? c->number : kUnfiled);
  log("ui: category member new app=%s member=%s number=%u", a.name.c_str(), key.c_str(),
      static_cast<unsigned>(c ? c->number : kUnfiled));
  save(app);
}

int Categories::find(std::string_view app) const {
  for (size_t i = 0; i < apps_.size(); ++i)
    if (app == apps_[i].name) return static_cast<int>(i);
  return -1;
}

bool Categories::read(App& app) {
  app.list.clear();
  app.members.clear();
  app.id = 0;
  for (int i = 0; i < store_->count(); ++i) {
    const Record& rec = store_->at(i);
    if (std::string_view(rec.title) != app.name) continue;
    uint32_t next = 1;
    for (const Field& f : rec.fields) {
      const std::string_view k(f.key);
      if (k == kNextKey) parseNumber(std::string_view(f.value), next);
      uint32_t n = 0;
      // A member's field: its number, kept as read; one no longer held
      // reads as Unfiled (memberOf).
      if (!app.prefix.empty() && k.size() > app.prefix.size() && k.substr(0, app.prefix.size()) == app.prefix &&
          parseNumber(std::string_view(f.value), n))
        putMember(app.members, std::string(k.substr(app.prefix.size())), n);
    }
    if (!app.list.parse(std::string_view(rec.body), next))
      log("ui: categories damaged app=%s", app.name.c_str());  // what read is kept
    app.id = rec.id;
    break;
  }
  return app.id != 0;
}

int Categories::join(const std::string& app) {
  if (const int i = find(app); i >= 0) return i;
  const int i = add(app.c_str(), {});
  App& a = apps_.back();
  read(a);
  ++revision_;
  log("ui: categories load app=%s count=%d next=%u seeded=0 usable=%d", app.c_str(), a.list.count(),
      static_cast<unsigned>(a.list.next()), usable_ ? 1 : 0);
  return i;
}

void Categories::seed(int app, const std::vector<std::string>& names) {
  App& a = apps_[static_cast<size_t>(app)];
  if (a.id || !usable_) return;
  for (const std::string& n : names) a.list.add(n);
  save(app);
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
    read(app);
    bool seeded = false;
    if (app.id) {
      ++r.loaded;
      // A member with a seed and no field is new since the list was
      // seeded (an app a later build adds): it is filed once, now, in the
      // category its seed names when the list holds one by that name, else
      // Unfiled, and kept, so it is never filed again.
      int filed = 0;
      for (const auto& [key, name] : app.memberSeeds) {
        if (std::any_of(app.members.begin(), app.members.end(), [&](const auto& e) { return e.first == key; }))
          continue;
        const Category* c = app.list.findName(name);
        putMember(app.members, key, c ? c->number : kUnfiled);
        ++filed;
        log("ui: category member new app=%s member=%s number=%u", app.name.c_str(), key.c_str(),
            static_cast<unsigned>(c ? c->number : kUnfiled));
      }
      if (filed && !unreadable) save(static_cast<int>(a));
    } else if (!unreadable) {
      // Seeded once: an app whose record is there is never seeded again,
      // whatever its list holds.
      for (const std::string& s : app.seeds) app.list.add(s);
      for (const auto& [key, name] : app.memberSeeds)
        if (const Category* c = app.list.findName(name)) putMember(app.members, key, c->number);
      save(static_cast<int>(a));
      seeded = true;
      ++r.seeded;
    }
    log("ui: categories load app=%s count=%d next=%u seeded=%d usable=%d", app.name.c_str(), app.list.count(),
        static_cast<unsigned>(app.list.next()), seeded ? 1 : 0, usable_ ? 1 : 0);
  }
  // Every card app's, whether the app is there or not.
  for (int i = 0; i < store_->count(); ++i)
    if (isCardRecords(store_->at(i).title)) join(std::string(store_->at(i).title));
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
  for (const auto& [k, n] : a.members) fields.push_back(field((a.prefix + k).c_str(), std::to_string(n)));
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
  // Card apps' after the rest and by name, so that the text does not tell
  // which of them was opened first.
  std::vector<const App*> order;
  for (const App& a : apps_) order.push_back(&a);
  const auto rest = std::stable_partition(order.begin(), order.end(), [](const App* a) { return !isCardRecords(a->name); });
  std::sort(rest, order.end(), [](const App* a, const App* b) { return a->name < b->name; });
  for (const App* a : order)
    for (int i = 0; i < a->list.count(); ++i) out += a->name + ": " + a->list.at(i).name + "\n";
  // Then each member's category, by name: Unfiled too, so a text from an
  // app with members always names them.
  for (const App& a : apps_)
    for (const auto& [k, n] : a.members) out += a.prefix + k + ": " + a.list.nameOf(n) + "\n";
  return out;
}

bool parseCategoriesText(std::string_view text, std::vector<std::pair<std::string, std::string>>& out) {
  out.clear();
  const size_t nl = text.find('\n');
  std::string first(text.substr(0, nl));
  if (!first.empty() && first.back() == '\r') first.pop_back();
  if (first != kTextFirstLine && first != kOldTextFirstLine) return false;
  eachLine(nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1), [&](std::string_view line) {
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    const size_t sep = line.find(':');
    if (sep == std::string_view::npos || sep == 0) return;
    out.push_back({trimName(line.substr(0, sep)), trimName(line.substr(sep + 1))});
  });
  return true;
}

bool Categories::applyText(std::string_view text, int& changed, const std::vector<std::string>* held) {
  changed = 0;
  std::vector<std::pair<std::string, std::string>> lines;
  if (!parseCategoriesText(text, lines)) return false;
  for (size_t a = 0; a < apps_.size(); ++a) {
    App& app = apps_[a];
    if (held && app.prefix.empty() && std::find(held->begin(), held->end(), app.name) == held->end()) continue;
    // An app the text names no category of had none.
    std::vector<std::string> names;
    std::vector<std::pair<std::string, std::string>> members;
    for (const auto& [key, name] : lines) {
      if (key == app.name) names.push_back(name);
      if (!app.prefix.empty() && key.size() > app.prefix.size() && key.compare(0, app.prefix.size(), app.prefix) == 0)
        members.push_back({key.substr(app.prefix.size()), name});
    }
    // An app with members that the text does not mention at all: the
    // text is from before it had categories.
    if (!app.prefix.empty() && names.empty() && members.empty()) continue;
    const std::string before = app.list.body();
    const auto membersBefore = app.members;
    app.list.replaceNames(names);
    if (!app.prefix.empty()) {
      // By name; a member that names a category it does not hold is
      // Unfiled. A member the text does not name at all is newer than the
      // text (a text names every member it knew): it is filed as a later
      // load files it, by its seed's name, else Unfiled.
      for (auto& m : app.members) {
        m.second = kUnfiled;
        for (const auto& [key, name] : app.memberSeeds)
          if (key == m.first)
            if (const Category* c = app.list.findName(name)) m.second = c->number;
      }
      for (const auto& [key, name] : members) {
        const Category* c = app.list.findName(name);
        putMember(app.members, key, c ? c->number : kUnfiled);
      }
    }
    if (app.list.body() == before && app.members == membersBefore) continue;
    save(static_cast<int>(a));
    ++changed;
  }
  return true;
}

}  // namespace store
