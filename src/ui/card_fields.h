// A card app that is a list of fields (docs/card-apps.md): what its app.txt
// says of them, and its records as it shows and edits them. Nothing here
// knows what any one app is. The store keeps the records
// (store/card_records.h); app_records.cpp draws the screens. Pure C++.
//
//   one: contact                  the word for one record
//   categories: Personal, Work    it has categories, these to start with
//   field: KEY TYPE "Label"       a field. Its type is text, phone, number,
//                                 date, choice, yes-no or note, with what
//                                 that takes: number 2 decimals; date
//                                 today, what a new record starts with;
//                                 choice Meal, Travel
//   field: KEY was OLD TYPE       the same, its key OLD in records from
//                                 before it was renamed
//   title: last, first or company   what a record is called: the first of
//                                 these with anything in it, its fields
//                                 joined by commas
//   list: claimed, date, title    the list's columns: each a field, or the
//                                 first with anything in it (mobile or work)
//   sort: date reverse, title     the list's order
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "../store/card_records.h"
#include "../store/memory.h"

namespace ui {

enum class FieldType : uint8_t { Text, Phone, Number, Date, Choice, YesNo, Note };

struct CardField {
  std::string key, label;
  FieldType type = FieldType::Text;
  std::vector<std::string> choices;
  std::vector<std::string> was;  // keys it once had
  int decimals = 0;
  bool startsToday = false;
  // Typed on the keyboard, in a line of its own.
  bool typed() const { return type == FieldType::Text || type == FieldType::Phone || type == FieldType::Number; }
};

constexpr int kTitleField = -1;  // a column or a sort key that is the title
constexpr size_t kMaxCardFields = 24, kMaxFieldChoices = 16, kMaxColumns = 5;
constexpr size_t kMaxTypedBytes = 200;  // in a field typed in

struct CardFields {
  struct Sort {
    int field;
    bool reverse;
  };
  std::string one = "record";
  bool categories = false;
  std::vector<std::string> seeds;
  std::vector<CardField> fields;
  int note = -1;  // the note's place among them
  // Fields by their place in `fields`: for the title, each of its choices;
  // for a column, the fields it is the first of.
  std::vector<std::vector<int>> title, columns;
  std::vector<Sort> sort;

  bool any() const { return !fields.empty(); }
  int find(std::string_view key) const;  // -1 when there is none
};

// Reads the lines of app.txt that are about fields.
class CardFieldsReader {
 public:
  explicit CardFieldsReader(CardFields& out) : out_(out) {}
  // Takes one, "field: name text" as "field" and "name text". False when it
  // is not one of them. `wrong` gets what is wrong with it, if anything is.
  bool take(std::string_view key, std::string_view value, int line, std::string& wrong);
  // After the last, what could not be read before all the fields were. The
  // line `wrong` is about, or 0.
  int finish(std::string& wrong);

 private:
  std::string field(std::string_view v);
  struct Later {
    std::string value;
    int line = 0;
  };
  CardFields& out_;
  Later title_, list_, sort_;
};

// --- Records ------------------------------------------------------------------

// A record as its app shows and edits it. Its values are the text stored, a
// field's each: a date "2026-12-05", yes or no, a choice's word. One that
// cannot be read (a date that is none, a word no longer a choice) stays as
// it is until it is changed, and what the app has no field for always does.
struct RecordItem {
  uint32_t id = 0;        // 0: not stored yet
  uint32_t category = 0;  // its number, or store::kUnfiled
  // In the store's memory (PSRAM on the device): the app open has one of
  // these for each record.
  store::List<store::Text> values;
  store::Text body;  // the note
  store::List<std::pair<store::Text, store::Text>> extra;
  bool operator==(const RecordItem&) const = default;
};

RecordItem newRecordItem(const CardFields& f, int32_t today, uint32_t category);
RecordItem recordItemOf(const CardFields& f, const store::Record& r);
store::Fields recordItemFields(const CardFields& f, const RecordItem& it);
// What it is called; "" for one with nothing in its title's fields. `used`,
// when given, gets those fields.
std::string recordItemTitle(const CardFields& f, const RecordItem& it, std::vector<int>* used = nullptr);

// A value as a person reads it: "29 Nov 26", "12.50", "Yes". `today` not
// given 0: a date without this year, as a list has it.
std::string fieldShown(const CardField& f, std::string_view value, int32_t today = 0);
// A column's text for a record.
std::string columnShown(const CardFields& f, const RecordItem& it, const std::vector<int>& column, int32_t today);
bool isYes(std::string_view value);
// A number field's value, when it is a number.
bool fieldNumber(std::string_view value, double& out);

// The records of the app open, from the store.
class RecordBook {
 public:
  // `records` is the store's card apps', `name` this app's collection there.
  RecordBook(const CardFields& f, store::CardRecords& records, std::string name)
      : f_(f), records_(records), name_(std::move(name)) {}

  const std::string& name() const { return name_; }
  // Null until the app has had a record.
  store::Collection* collection() const { return records_.get(name_); }
  // Goes up with every change.
  uint32_t changes() const;
  const store::List<RecordItem>& all() const;
  bool find(uint32_t id, RecordItem& out) const;
  // Those in `category`, or every one, in the list's order: places in all().
  const store::List<int>& list(bool every, uint32_t category) const;
  // Stores `it` and gives it its id. False when it did not reach flash.
  bool save(RecordItem& it);
  bool remove(uint32_t id);

  // As Memos' and Tasks' books do (memos.h).
  int countIn(uint32_t category) const;
  int moveCategory(uint32_t from, uint32_t to, bool& stored);
  void recopyCategory(uint32_t n);

 private:
  const CardFields& f_;
  store::CardRecords& records_;
  std::string name_;
  mutable store::List<RecordItem> all_;
  mutable store::List<int> list_;
  mutable bool allValid_ = false, listValid_ = false, listEvery_ = false;
  mutable uint32_t allChanges_ = 0, listCategory_ = 0;
};

}  // namespace ui
