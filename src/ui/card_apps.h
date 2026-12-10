// Card apps: apps kept on the microSD card, each a folder in /pxos/apps/,
// read when it is opened and gone from memory when it is left. A probe
// (X4_UI_CARD_APPS): a firmware built without that flag has none of it.
//
//   /pxos/apps/expenses/app.txt    a field list (record_schema.h): the app
//                                  is a list of records and their form
//   /pxos/apps/expenses/main.lua   a script (script_vm.h). With a field
//                                  list, its footer() is what stands at the
//                                  list's foot; with none, its view() is
//                                  the whole app
//
// Only those two files are read, and nothing outside /pxos/apps/ is listed,
// read or named. Nothing is written to the card but by developer mode's `dev
// apps put` and `dev apps remove` (src/main.cpp), and they write nothing but
// those files. What an app keeps goes in files of its own in flash, outside the record store (src/main.cpp,
// kCardAppDir). Pure C++.
#pragma once

#if X4_UI_CARD_APPS

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "../storage/card.h"
#include "../store/collection.h"
#include "../store/files.h"
#include "../store/memory.h"

namespace ui {

constexpr const char* kCardAppsFolder = "/pxos/apps";
constexpr int kMaxCardApps = 16;
constexpr size_t kMaxCardAppFile = 16 * 1024;
constexpr const char* kCardAppSchema = "app.txt";
constexpr const char* kCardAppScript = "main.lua";

// An app's folder: 1 to 12 of a-z, 0-9 and '-'. Any other name is not an
// app and is passed by without a word (a Mac's "._" files, say).
bool validCardAppKey(const std::string& key);
// "SD Expenses": what the launcher calls the app in `key`. No built-in
// app's name starts so.
std::string cardAppLabel(const std::string& key);

// The apps on a card, read under the card's lock while `ready` says it can
// be used, as the Reader's books are (book/card_books.h).
class CardAppSource {
 public:
  CardAppSource(storage::CardDriver& driver, std::mutex& lock, std::function<bool()> ready)
      : d_(driver), lock_(lock), ready_(std::move(ready)) {}
  bool ready() const { return ready_(); }
  // The apps' folders, A to Z, at most kMaxCardApps. None when the card is
  // not ready or has no such folder.
  std::vector<std::string> list();
  // `file` is kCardAppSchema or kCardAppScript. False when it is not there.
  bool read(const std::string& key, const char* file, std::string& out);
  // For developer mode: one of an app's two files written, its folder made
  // as needed; an app's files and folder deleted, and the apps' folder too
  // once it is empty. False for any other name.
  bool write(const std::string& key, const std::string& file, const std::string& text);
  bool remove(const std::string& key);

 private:
  storage::CardDriver& d_;
  std::mutex& lock_;
  std::function<bool()> ready_;
};

// What the App needs for card apps.
struct CardAppHost {
  CardAppSource* source = nullptr;
  store::Files* files = nullptr;  // where they keep things: "<key>.db", "<key>.state"
  store::Env env;
  uint32_t (*micros)() = nullptr;
};

// What the last app opened cost, in microseconds, and Lua's time since it
// was last taken.
struct CardAppCost {
  std::string key;
  uint32_t findUs = 0;   // listing the apps' folder (at the last scan)
  uint32_t readUs = 0;   // reading its files from the card
  uint32_t storeUs = 0;  // reading its records from flash
  uint32_t startUs = 0;  // Lua's state and libraries
  uint32_t compileUs = 0;
  uint32_t firstUs = 0;  // what it first shows, not counting the draw
  uint32_t openUs = 0;   // all of it, the find left out
  uint32_t luaUs = 0, luaCalls = 0;
  uint32_t luaBytes = 0, luaPeak = 0;
  uint32_t luaStackFree = 0;  // the least left of the script's stack
};

}  // namespace ui

#endif  // X4_UI_CARD_APPS
