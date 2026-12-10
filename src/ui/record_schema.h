// A record app described by a text file: its fields, and how its list
// shows and sorts them. Pure C++. The store keeps its records
// (src/store/collection.h); app_records.cpp draws the screens. Nothing here
// knows what any one app is.
//
//   # Contacts: a comment
//   app: Contacts                  the name on the launcher and the list
//   key: contacts                  its collection (default: the name in lower case)
//   one: contact                   the word for one record (default: the key less its s)
//   categories: Personal, Work     has categories, starting with these
//   field: name text               a field: its key and type, then, each as needed,
//   field: street text "Address"     a label in quotes (default: the key, "Paid to")
//   field: type choice Meal, Other   a choice's words, the first the default
//   field: amount number 2 decimals
//   field: date date today           a new record's starts as today
//   title: name or company         what names a record: the first that is not empty
//   list: title, mobile or work    the list's columns; the title takes the room left
//   sort: date reverse, title
//
// Types: text, phone (text typed on the numbers layout), number, date,
// choice, yes-no, and note (several lines: the record's body; one at most).
//
// A line that cannot be read is left out and reported, and the rest of the
// file still works: a field's data then shows as nothing and is kept as it
// is. A file with no name or no field is not an app.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../store/collection.h"
#include "../store/import.h"

namespace ui {

enum class FieldType : uint8_t { Text, Phone, Number, Date, Choice, YesNo, Note };

struct SchemaField {
  std::string key, label;
  FieldType type = FieldType::Text;
  std::vector<std::string> choices;
  int decimals = 0;
  bool startsToday = false;
  // Typed on the keyboard in a line of its own.
  bool typed() const { return type == FieldType::Text || type == FieldType::Phone || type == FieldType::Number; }
};

constexpr int kSchemaTitle = -1;  // a list column or a sort key that is the title
constexpr size_t kMaxSchemaFields = 24, kMaxSchemaChoices = 16, kMaxSchemaBytes = 8192;
constexpr size_t kMaxTypedBytes = 200;     // in one typed field
constexpr size_t kMaxRecordBody = 4000;    // a note, as a memo

struct RecordSchema {
  struct Sort {
    int field = kSchemaTitle;
    bool reverse = false;
  };
  std::string name, key, one, many;
  bool categories = false;
  std::vector<std::string> seeds;  // its categories to start with
  std::vector<SchemaField> fields;
  int note = -1;  // the note's field, or -1
  // Fields by their place in `fields`: the first that is not empty.
  std::vector<int> title;
  // A column is its fields, the first that is not empty; {kSchemaTitle} is
  // the title.
  std::vector<std::vector<int>> columns;
  std::vector<Sort> sort;

  int find(std::string_view fieldKey) const;  // -1 when there is none
};

// False when the text does not describe an app. `problems` gets a sentence
// for each line left out ("line 4: ...").
bool parseRecordSchema(std::string_view text, RecordSchema& out, std::vector<std::string>* problems = nullptr);

// --- Records ----------------------------------------------------------------

// One record as the app shows and edits it. Values are the stored text, by
// field: a date "2026-12-05", yes or no, a choice's word. One this build
// cannot read (a date that is not one, a word no longer a choice) stays as
// it is until it is changed.
struct RecordItem {
  uint32_t id = 0;        // 0: not stored yet
  uint32_t category = 0;  // store::kUnfiled, or a number
  std::vector<std::string> values;  // the note's is the body
  std::string body;                 // the body of an app with no note
  // Fields the schema does not list, in their order.
  std::vector<std::pair<std::string, std::string>> extra;
  bool operator==(const RecordItem& o) const {
    return id == o.id && category == o.category && values == o.values && body == o.body && extra == o.extra;
  }
};

RecordItem newRecordItem(const RecordSchema& s, int32_t today, uint32_t category);
RecordItem recordItemOf(const RecordSchema& s, const store::Record& r);
store::Fields recordItemFields(const RecordSchema& s, const RecordItem& it);
std::string recordItemBody(const RecordSchema& s, const RecordItem& it);
std::string recordItemTitle(const RecordSchema& s, const RecordItem& it);
// Nothing in it at all: no title, no value but a toggle's, no note.
bool recordItemEmpty(const RecordSchema& s, const RecordItem& it);

// A value as a person reads it: "29 Nov 26", "12.50", "Yes".
std::string fieldShown(const SchemaField& f, const std::string& value);
// The same for a list's column, a date without this year: "29 Nov".
std::string fieldShownShort(const SchemaField& f, const std::string& value, int32_t today);
// A column's text for a record, and the field it comes from (kSchemaTitle
// for the title, or when every one is empty).
std::string columnShown(const RecordSchema& s, const RecordItem& it, const std::vector<int>& column, int32_t today);
// True when `a` comes before `b` in the list.
bool recordItemBefore(const RecordSchema& s, const RecordItem& a, const RecordItem& b);

// What snapshots, Import and Restore need. `s` must outlive them.
store::AppRules recordRules(const RecordSchema& s);

// A record app the organizer holds: its schema, and its collection (null:
// in memory only).
struct RecordAppDef {
  RecordSchema schema;
  store::Collection* records = nullptr;
};
// The files in apps/, as text (scripts/embed_record_apps.sh).
extern const char* const kRecordAppFiles[];
extern const int kRecordAppFileCount;

// --- The records in the store -----------------------------------------------

class RecordBook {
 public:
  // Without a collection, records live in memory only.
  RecordBook(const RecordSchema& s, store::Collection* c) : schema_(s), own_("records", nullptr), c_(c ? c : &own_) {}

  // True when edits can be saved.
  bool load() { return c_->load().usable; }
  int count() const { return c_->count(); }
  const std::vector<RecordItem>& all() const;
  bool find(uint32_t id, RecordItem& out) const;
  // The records in `category` (or all of them), in the list's order, as
  // indexes into all().
  const std::vector<int>& list(bool everything, uint32_t category) const;
  // Stores `it` and gives it its id. False when it did not reach flash.
  bool save(RecordItem& it);
  bool remove(uint32_t id) { return c_->remove(id); }
  int countIn(uint32_t category) const;
  // Every record in `from` to `to`, in one write.
  int moveCategory(uint32_t from, uint32_t to, bool& stored);
  // Category `n` was renamed: its records' card files are written again.
  void recopyCategory(uint32_t n);
  store::Collection& collection() { return *c_; }

 private:
  const RecordSchema& schema_;
  store::Collection own_;
  store::Collection* c_;
  mutable std::vector<RecordItem> all_;
  mutable bool allValid_ = false;
  mutable uint32_t allChanges_ = 0;
  mutable std::vector<int> list_;
  mutable bool listValid_ = false, listAll_ = false;
  mutable uint32_t listCategory_ = 0;
};

}  // namespace ui
