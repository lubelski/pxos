#include "card_state.h"

#include <string_view>

namespace ui {

namespace {

constexpr const char* kAppKey = "app";
constexpr std::string_view kPrefPrefix = "pref-";
constexpr uint16_t kVersion = 1;

// `fields` with `key` set to `value`.
void setField(store::Fields& fields, std::string_view key, std::string_view value) {
  for (store::Field& f : fields)
    if (std::string_view(f.key) == key) {
      f.value = store::Text(value);
      return;
    }
  fields.push_back({store::Text(key), store::Text(value)});
}

// Read from the card by Import or Restore: its title is the app it is for.
void normalise(store::Incoming& in) {
  for (const store::Field& f : in.fields)
    if (std::string_view(f.key) == kAppKey) in.title = f.value;
}

}  // namespace

int CardStateBook::indexOf(const std::string& key) const {
  // The last changed, should Import have made two.
  int at = -1;
  for (int i = 0; i < c_->count(); ++i)
    if (std::string_view(c_->at(i).title) == key && (at < 0 || c_->at(i).seq > c_->at(at).seq)) at = i;
  return at;
}

CardAppState CardStateBook::get(const std::string& key) const {
  CardAppState out;
  const int i = indexOf(key);
  if (i < 0) return out;
  const store::Record& r = c_->at(i);
  out.state = std::string(r.body);
  for (const store::Field& f : r.fields) {
    const std::string_view k(f.key);
    if (k.substr(0, kPrefPrefix.size()) == kPrefPrefix)
      out.prefs.emplace_back(k.substr(kPrefPrefix.size()), std::string_view(f.value));
  }
  return out;
}

bool CardStateBook::save(const std::string& key, const CardAppState& s) {
  const int i = indexOf(key);
  store::Fields fields;
  if (i >= 0) fields = c_->at(i).fields;
  setField(fields, kAppKey, key);
  for (const auto& [k, word] : s.prefs) setField(fields, std::string(kPrefPrefix) + k, word);
  bool stored = false;
  return c_->put(i >= 0 ? c_->at(i).id : 0, kVersion, key, fields, s.state, stored) >= 0 && stored;
}

bool CardStateBook::forget(const std::string& key) {
  const int i = indexOf(key);
  return i >= 0 && c_->remove(c_->at(i).id);
}

store::AppRules cardStateRules() {
  store::AppRules r;
  r.label = "App state";
  r.one = "record";
  r.many = "records";
  r.v = kVersion;
  r.maxBody = 4096;
  r.normalise = normalise;
  return r;
}

}  // namespace ui
