// Card apps: small apps kept on the microSD card as text files, each a
// folder in /pxos/apps/, read when it is opened and gone from memory when
// it is left. docs/card-apps.md says it for the people who write them.
//
//   /pxos/apps/counter/app.txt    what it is called, its launcher category,
//                                 its preferences, and its fields if it
//                                 keeps records (parseAppText)
//   /pxos/apps/counter/main.lua   what it does (script_vm.h); an app with
//                                 fields need not have one
//   /pxos/apps/counter/icon.txt   its icon, if it has one (parseIconText)
//
// Only those three files are read, and nothing outside /pxos/apps/ is listed,
// read, logged or named. Nothing is written but by developer mode's `dev
// apps put` and `dev apps remove` (src/dev/dev_apps.h), and they write
// nothing but those files. What an app keeps is in the device's store
// (card_state.h), not on the card. Pure C++.
#pragma once

#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

#include "../storage/card.h"
#include "../store/card_records.h"
#include "../store/memory.h"
#include "card_fields.h"

namespace ui {

constexpr const char* kCardAppsFolder = "/pxos/apps";
constexpr int kMaxCardApps = 16;
constexpr size_t kMaxCardAppFile = 16 * 1024;
constexpr const char* kCardAppText = "app.txt";
constexpr const char* kCardAppScript = "main.lua";
constexpr const char* kCardAppIcon = "icon.txt";
// One of an app's files, by name.
bool cardAppFile(std::string_view name);
// The format of app.txt this build reads: its first line's "pxos-app: 1".
constexpr int kCardAppFormat = 1;

// --- app.txt ------------------------------------------------------------------

// A preference an app has: a choice among words, the first its default.
struct CardAppPref {
  std::string key, label;
  std::vector<std::string> choices;
  bool operator==(const CardAppPref&) const = default;
};
constexpr size_t kMaxCardAppPrefs = 8, kMaxCardAppChoices = 8;

// What app.txt says:
//
//   pxos-app: 1
//   # a comment
//   name: Counter
//   category: Utilities
//   preference: step "Step" 1, 5, 10
//   field: amount number 2 decimals     (and the rest of card_fields.h's)
struct AppText {
  std::string name;      // empty when it gives none
  std::string category;  // the launcher's, by name
  std::vector<CardAppPref> prefs;
  CardFields fields;  // none for an app that is a script
  // What keeps the app from opening, and its line (0: no one line's). Its
  // name and category are read all the same, so that the launcher can show
  // the app and opening it can say what is wrong.
  std::string error;
  int errorLine = 0;
};
AppText parseAppText(std::string_view text);

// --- icon.txt -----------------------------------------------------------------

// An app's icon as the launcher draws it (drawCardIcon() in icons.h): a bit
// a pixel, in the store's memory (PSRAM on the device). Empty: it has none.
using CardIcon = store::List<uint8_t>;

// What icon.txt says: kIconSize lines of kIconSize, a `#` for each black
// pixel and a `.` for each white one. An app whose icon is wrong goes
// without one, and opens all the same.
struct IconText {
  CardIcon icon;      // none when it is wrong
  std::string error;  // what is wrong with it, and its line (0: no one line's)
  int errorLine = 0;
};
IconText parseIconText(std::string_view text);

// --- The apps on the card -------------------------------------------------------

// An app's folder: 1 to 16 of a-z, 0-9 and '-'. Any other name is not an
// app's and is passed by (a Mac's "._" files, say).
using store::validCardAppKey;

// One of the card's apps, as the launcher knows it.
struct CardApp {
  std::string key;       // its folder
  std::string name;      // app.txt's, or the key with a capital
  std::string category;  // app.txt's
  CardIcon icon = {};    // icon.txt's
  bool operator==(const CardApp&) const = default;
};
// A list of them as text, to keep through a deep sleep, and back; and their
// icons, which are kept apart from it, and given back to those in a list
// that had one. No icons, or bytes that are not icons', are none.
std::string cardAppsText(const std::vector<CardApp>& apps);
std::vector<CardApp> parseCardAppsText(std::string_view text);
std::vector<uint8_t> cardIconsBytes(const std::vector<CardApp>& apps);
void giveCardIcons(std::vector<CardApp>& apps, const std::vector<uint8_t>& bytes);

// The card, for its apps: it can be read, it cannot, or it is not known yet
// (asleep, or just awake and not looked at).
enum class CardAt : uint8_t { Out, Checking, In };
enum class CardRead : uint8_t { Read, Missing, TooLarge, NoCard };

// The card's apps, read under the card's lock, as the Reader's books are
// (book/card_books.h). What the card is doing is the derived class's to say.
class CardAppSource {
 public:
  CardAppSource(storage::CardDriver& driver, std::mutex& lock) : d_(driver), lock_(lock) {}
  virtual ~CardAppSource() = default;
  virtual CardAt at() const = 0;

  // The folders there, A to Z, at most kMaxCardApps. None without a card.
  std::vector<std::string> list();
  // The app in folder `key` as the launcher knows it. False when the folder
  // holds neither app.txt nor main.lua.
  bool look(const std::string& key, CardApp& out);
  // Its icon, or what is wrong with it. Neither: it has none.
  IconText icon(const std::string& key);
  // Both of an app's files, for opening it: what the first that could not
  // be read came to, and which that was. An app with fields and no script
  // has an empty one.
  CardRead read(const std::string& key, std::string& text, std::string& script, const char*& file);

  // Developer mode's: one of an app's files written, its folder made as
  // needed; an app's files and folder deleted. False for any other name.
  bool write(const std::string& key, const std::string& file, const std::string& text);
  bool remove(const std::string& key);
  // One file, to check what was written.
  CardRead read(const std::string& key, const char* file, std::string& out);

 protected:
  // Holding the lock, with the card in or being checked: whether it can be
  // read now, looking if need be.
  virtual bool mounted() = 0;
  // An app that was listed could not be read: the card may be out.
  virtual void readFailed() = 0;

 private:
  bool can() { return at() != CardAt::Out && mounted(); }  // holding the lock
  CardRead readLocked(const std::string& key, const char* file, std::string& out);

  storage::CardDriver& d_;
  std::mutex& lock_;
};

}  // namespace ui
