// Categories: Palm-style categories for an app's records. Pure C++.
// docs/storage.md, "Categories", says it for people.
//
// One model per app (Memos, Tasks, the launcher): All and Unfiled
// are built in, and are neither stored nor renamed nor deleted; besides
// them, up to kMaxCategories of a person's own, each a name of up to
// kMaxCategoryName characters and a number that never changes and is never
// given again in that app. Unfiled is number 0. All is not a category: it
// is the list showing every record.
//
// Where a record's category is kept:
//   - In flash, as the field "category-number: 3" (absent for Unfiled), so
//     a rename changes one place, the app's list, and adds no revision to
//     any record.
//   - On the card, as "category: Work" (absent for Unfiled), so the file
//     reads on a computer. A collection's card form (CategoryForm below,
//     Collection::setCardForm) turns one into the other: the card copy,
//     snapshots, Import and Restore all go through it. After a rename the
//     records named are marked for the card copy again, which rewrites
//     their files in the background.
//
// The lists themselves are kept in the collection "categories"
// (/store/categories.db), one record per app: its title the app's name,
// the field "next" (the number the next new category gets), and a body of
// "<number>: <name>" lines. The first load that finds no record for an app
// seeds it with its seeds (Memos and Tasks: Personal and Work; the
// launcher: Main, System and Utilities), as ordinary categories, once: a
// seed deleted or renamed is not seeded again.
//
// Members: an app whose categories file things that are not records (the
// launcher's apps) keeps which category each is in on its own record, as
// a field per member, "app-calc: 3" ("app-calc: 0" for Unfiled), under a
// prefix the app gives ("app-"). A member with no field is Unfiled. The
// first load seeds the members too. A member with a seed that a later load
// finds with no field (an app a later build adds, such as Fonts) is filed
// then, once: in the category its seed names, when the list holds one by
// that name (ignoring case), else Unfiled; its field is saved either way.
//
// On the card the names are in /pxos/categories.txt and in each
// snapshot (text()): every app's names, then each member's category by
// name:
//
//   pxos categories
//   memos: Personal
//   memos: Work
//   tasks: Personal
//   tasks: Work
//   launcher: Main
//   launcher: System
//   launcher: Utilities
//   app-calc: Utilities
//   app-clock: Utilities
//   ...
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

#include "collection.h"
#include "record.h"

namespace store {

constexpr int kMaxCategories = 15;
constexpr size_t kMaxCategoryName = 15;  // characters (UTF-8 code points)
constexpr uint32_t kUnfiled = 0;
// The record's field: the number in flash, the name on the card.
constexpr const char* kCategoryNumberKey = "category-number";
constexpr const char* kCategoryKey = "category";
constexpr const char* kCategoriesFile = "/pxos/categories.txt";
constexpr const char* kCategoriesName = "categories.txt";  // in a snapshot's folder
constexpr const char* kUnfiledName = "Unfiled";
constexpr const char* kAllName = "All";

// `name` without spaces at either end.
std::string trimName(std::string_view name);
// Equal ignoring ASCII case.
bool sameName(std::string_view a, std::string_view b);
// Characters in UTF-8 text.
size_t nameLength(std::string_view name);
// A name a person may give, once trimmed: not empty, at most
// kMaxCategoryName characters, no control characters, and not All or
// Unfiled (ignoring case), which are built in.
bool validCategoryName(std::string_view name);
// True for All and Unfiled, ignoring case.
bool builtInName(std::string_view name);

// A record's category from its stored fields: kUnfiled when it has none.
uint32_t categoryOf(const Fields& fields);
// `fields` with its category set to `number`: the "category-number" line
// changed in place, added at the end, or removed for kUnfiled.
void setCategory(Fields& fields, uint32_t number);

struct Category {
  uint32_t number = 0;
  std::string name;
};

// One app's categories, A to Z by name (ignoring case).
class CategoryList {
 public:
  int count() const { return static_cast<int>(list_.size()); }
  const Category& at(int i) const { return list_[static_cast<size_t>(i)]; }
  bool full() const { return count() >= kMaxCategories; }
  // Null when there is none.
  const Category* find(uint32_t number) const;
  const Category* findName(std::string_view name) const;
  // The category's name; "Unfiled" for 0 or a number not held.
  std::string nameOf(uint32_t number) const;
  bool holds(uint32_t number) const { return find(number) != nullptr; }
  uint32_t next() const { return next_; }

  // A new category: its number, or 0 when the list is full, the name is
  // not valid, or another holds it (ignoring case).
  uint32_t add(std::string_view name);
  // False when `number` is not held, the name is not valid, or another
  // category holds it (ignoring case). A change of case alone is a rename.
  bool rename(uint32_t number, std::string_view name);
  bool remove(uint32_t number);
  // Takes a list as given: `names` in order, each kept with the number it
  // has here (matched ignoring case, taking the given spelling), or a new
  // number; past kMaxCategories, or invalid, left out. Every other
  // category is removed. For Restore.
  void replaceNames(const std::vector<std::string>& names);

  // The stored record's body and "next" field, and back.
  std::string body() const;
  bool parse(std::string_view body, uint32_t next);
  void clear();

 private:
  void sort();
  std::vector<Category> list_;
  uint32_t next_ = 1;
};

class Categories;

// A collection's card form for categories (Collection::setCardForm): the
// number in flash, the name on the card.
class CategoryForm : public CardForm {
 public:
  CategoryForm(Categories& owner, int app) : owner_(owner), app_(app) {}
  void toCard(const Fields& stored, Fields& out) const override;
  void fromCard(Fields& fields) const override;
  void resolve(Fields& fields, CardResolve& r) override;

 private:
  Categories& owner_;
  int app_;
};

// Every app's categories, kept in one collection.
class Categories {
 public:
  // `store`: the collection "categories". Null: in memory only.
  explicit Categories(Collection* store, LogFn log = nullptr);
  Categories(const Categories&) = delete;
  Categories& operator=(const Categories&) = delete;

  // Registers an app ("memos", "tasks") before load(). Returns its index.
  // `seeds`: the names it starts with, Personal and Work by default.
  int add(const char* app);
  int add(const char* app, std::vector<std::string> seeds);
  // An app with members (above), each field and text line named
  // `prefix` + key ("app-calc"); `memberSeeds` are each member's key and
  // the seed's name it starts in.
  int add(const char* app, std::vector<std::string> seeds, const char* prefix,
          std::vector<std::pair<std::string, std::string>> memberSeeds);
  int apps() const { return static_cast<int>(apps_.size()); }
  const char* appName(int app) const { return apps_[static_cast<size_t>(app)].name.c_str(); }
  int find(std::string_view app) const;  // -1 when not registered

  struct LoadReport {
    bool usable = true;  // edits can be saved
    int seeded = 0;      // apps seeded now
    int loaded = 0;      // apps read from the store
  };
  // Reads every app's list. An app with no record is seeded (its seeds,
  // and its members' seeds) and saved, once. A store whose file is there but cannot be read
  // seeds nothing and refuses every edit.
  LoadReport load();
  bool usable() const { return usable_; }
  // An app that comes after load(): a card app's (card_records.h), found at
  // boot or opened. Its index, the same each time; its list is read from
  // the store, and is empty when the store holds none.
  int join(const std::string& app);
  // Its first names, saved, when the store has never held a list for it.
  void seed(int app, const std::vector<std::string>& names);

  const CategoryList& list(int app) const { return apps_[static_cast<size_t>(app)].list; }
  // The card form for app `app`'s collection.
  CategoryForm* form(int app) { return &apps_[static_cast<size_t>(app)].form; }

  // Edits, each saved at once. `stored` false: the list changed in memory
  // only (the store refused the write). They return what the list does.
  uint32_t add(int app, std::string_view name, bool& stored);
  bool rename(int app, uint32_t number, std::string_view name, bool& stored);
  bool remove(int app, uint32_t number, bool& stored);

  // Members (above). The category member `key` is in: kUnfiled for one
  // with no field, or one whose number is no longer held.
  uint32_t memberOf(int app, std::string_view key) const;
  // Sets members' categories, saved at once in one write. False when a
  // number is neither kUnfiled nor held; nothing changes then. `stored`
  // as for the edits; true when nothing changed.
  bool setMembers(int app, const std::vector<std::pair<std::string, uint32_t>>& members, bool& stored);
  // Every member in `from` to `to`: Delete (to Unfiled) and Merge. The
  // number of members moved.
  int moveMembers(int app, uint32_t from, uint32_t to, bool& stored);
  // Files member `key`, new since the list was seeded, as load() files one
  // that has a seed: once, in the category named `seed`, else Unfiled.
  // Restore then takes `seed` for its seed too.
  void fileMember(int app, const std::string& key, const std::string& seed);
  bool hasMembers(int app) const { return !apps_[static_cast<size_t>(app)].prefix.empty(); }

  // Bumped by every change to any list: Restore and Import too.
  uint32_t revision() const { return revision_; }

  // categories.txt (above): every app's names.
  std::string text() const;
  // Restore: each app gets its list as the text gives it
  // (CategoryList::replaceNames), none when it names none of the app's.
  // An app with members gets them too, by name, Unfiled for a name it does
  // not hold; a member the text does not name is newer than the text, and
  // is filed by its seed's name as load() files it; but a text that has
  // no line for it at all (neither its names nor a member: one written
  // before it had categories) leaves it as it is. False, changing nothing,
  // when the text is not ours. `changed`: apps whose lists or members
  // changed. `held`, when given, is the apps whose records come back with
  // it: one with none of them there keeps the names its records have.
  bool applyText(std::string_view text, int& changed, const std::vector<std::string>* held = nullptr);

 private:
  friend class CategoryForm;
  struct App {
    std::string name;
    CategoryList list;
    CategoryForm form;
    uint32_t id = 0;  // its record in the store, 0 before the first save
    std::vector<std::string> seeds;
    std::string prefix;  // members' prefix, or empty for an app without
    std::vector<std::pair<std::string, std::string>> memberSeeds;
    // Each member's key and category number, in key order.
    std::vector<std::pair<std::string, uint32_t>> members;
  };
  bool save(int app);
  bool read(App& app);  // from the store: false when it holds none
  void log(const char* fmt, ...) const __attribute__((format(printf, 2, 3)));

  Collection own_;
  Collection* store_;
  LogFn log_;
  std::deque<App> apps_;  // whose forms are pointed to: they stay where they are
  bool usable_ = true;
  uint32_t revision_ = 0;
};

// `text` (categories.txt) as each app's names, in order; empty when the
// text is not ours.
bool parseCategoriesText(std::string_view text, std::vector<std::pair<std::string, std::string>>& out);

}  // namespace store
