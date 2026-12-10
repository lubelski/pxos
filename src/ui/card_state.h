// What card apps keep (card_apps.h): each one's `state` and its
// preferences, a record per app in the store's collection "app-state"
// (/store/app-state.db), which gets what Memos and Tasks get: the text copy
// on the card, snapshots, Restore and the Mac's backup. The records are the
// device's, found by the app's key whatever is on the card: taking the card
// out, or deleting the app, loses none. Pure C++.
//
//   app: counter          the app's folder, /pxos/apps/counter
//   pref-step: 5          the word chosen; one the app no longer has is kept
//
//   n = 12                `state`, a line an entry, as script_vm.h writes it
#pragma once

#include <string>
#include <utility>
#include <vector>

#include "../store/collection.h"
#include "../store/import.h"

namespace ui {

constexpr const char* kCardStateCollection = "app-state";

struct CardAppState {
  std::vector<std::pair<std::string, std::string>> prefs;  // key and word, as saved
  std::string state;
};

class CardStateBook {
 public:
  // `c` null: in memory only.
  explicit CardStateBook(store::Collection* c) : own_(kCardStateCollection, nullptr), c_(c ? c : &own_) {}
  store::LoadReport load() { return c_->load(); }
  int count() const { return c_->count(); }
  // What app `key` keeps; empty when it keeps nothing.
  CardAppState get(const std::string& key) const;
  // False when it did not reach flash.
  bool save(const std::string& key, const CardAppState& s);
  // Deletes it. False when there was none.
  bool forget(const std::string& key);

 private:
  int indexOf(const std::string& key) const;

  store::Collection own_;
  store::Collection* c_;
};

// What snapshots, Import and Restore need to know of them.
store::AppRules cardStateRules();

}  // namespace ui
