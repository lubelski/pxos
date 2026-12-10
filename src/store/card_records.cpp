#include "card_records.h"

#include <algorithm>

#include "backups.h"
#include "card_copy.h"
#include "categories.h"
#include "compaction.h"

namespace store {

namespace {

constexpr std::string_view kPrefix = "card-";

// The text of a file a person made, with no header of ours: lines like a
// card file's fields ("name: Ada Example") at its start, ended by a blank
// line or the file's end, are its fields, and the rest its body. Anything
// else is all body. Only of such a file, which has no id yet: what the
// store wrote is as it wrote it.
void normalise(Incoming& in) {
  if (in.id != 0 || !in.fields.empty()) return;
  const std::string_view body(in.body);
  Fields fields;
  size_t at = 0;
  while (at < body.size()) {
    const size_t nl = std::min(body.find('\n', at), body.size());
    const std::string_view line = body.substr(at, nl - at);
    at = std::min(nl + 1, body.size());
    if (line.empty()) break;
    const size_t colon = line.find(':');
    if (colon == std::string_view::npos) return;
    const std::string_view key = line.substr(0, colon);
    std::string_view value = line.substr(colon + 1);
    while (!value.empty() && value.front() == ' ') value.remove_prefix(1);
    if (!validFieldKey(key) || !validFieldValue(value)) return;
    if (!value.empty() && key != kCategoryNumberKey) fields.push_back({Text(key), Text(value)});
  }
  if (fields.empty()) return;
  in.fields = std::move(fields);
  in.body = Text(body.substr(at));
}

AppRules rules() {
  AppRules r;
  r.label = "Card app";
  r.one = "record";
  r.many = "records";
  // No title: what names a record is for app.txt to say, and it may be gone.
  r.normalise = normalise;
  return r;
}

}  // namespace

bool validCardAppKey(std::string_view key) {
  return !key.empty() && key.size() <= 16 && key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") == key.npos;
}

std::string cardRecordsName(std::string_view key) { return std::string(kPrefix) + std::string(key); }

bool isCardRecords(std::string_view name) {
  return name.substr(0, kPrefix.size()) == kPrefix && validCardAppKey(name.substr(kPrefix.size()));
}

CardRecords::CardRecords(Files* files, const Env& env, Categories& categories, CardCopy& copy, Backups& backups,
                         QuietCompaction& compaction)
    : files_(files), env_(env), categories_(categories), copy_(copy), backups_(backups), compaction_(compaction) {
  backups_.setCardRecords(this);
}

CardRecords::~CardRecords() { backups_.setCardRecords(nullptr); }

void CardRecords::find() {
  std::vector<std::string> names;
  // When they cannot all be told, those that can: one left out is taken up
  // when its app is opened.
  if (files_ && !files_->list(names) && env_.log) env_.log("ui: card records list=failed");
  // The same order at every boot. A temp without its file is the first
  // write cut off, or one a rename left (collection.h): load() settles it.
  std::sort(names.begin(), names.end());
  for (std::string& n : names) {
    if (const size_t tmp = n.rfind(".db.tmp"); tmp != n.npos && tmp + 7 == n.size()) n.resize(tmp + 3);
    if (n.size() > 3 && n.compare(n.size() - 3, 3, ".db") == 0) open(std::string_view(n).substr(0, n.size() - 3));
  }
}

Collection* CardRecords::open(std::string_view name) {
  if (!isCardRecords(name)) return nullptr;
  if (Collection* c = get(name)) return c;
  all_.push_back(std::make_unique<Collection>(std::string(name).c_str(), files_, env_));
  Collection& c = *all_.back();
  c.setCardForm(categories_.form(categories_.join(c.name())));
  c.load();
  copy_.add(&c, c.name().c_str());
  backups_.add(&c, rules());
  compaction_.add(&c);
  return &c;
}

Collection* CardRecords::get(std::string_view name) const {
  for (const auto& c : all_)
    if (c->name() == name) return c.get();
  return nullptr;
}

void CardRecords::flush() {
  for (const auto& c : all_) c->flush();
}

}  // namespace store
