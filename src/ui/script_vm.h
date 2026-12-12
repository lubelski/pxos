// A card app's script (card_apps.h): runs its main.lua in Lua, asks what it
// shows, and calls its handlers. docs/card-apps.md lists what a script can
// use, for the people who write them.
//
// On the device Lua runs on a task of its own, made when the app opens and
// gone when it is left, whose stack is in PSRAM (kStackBytes); the UI's
// task waits for each call. So Lua can never overflow the UI's 16 KB, and a
// call that does not come back is stopped by ending that task. Its memory
// is one block of PSRAM (kMaxBytes), given back whole. A script that does
// too much, runs too long or asks for too much memory ends with an error;
// none of them can freeze the device or restart it.
//
// Nothing here throws. Lua's errors are longjmp()s, so no C++ object with a
// destructor lives in a function Lua calls. Pure C++ but for that task.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "clock.h"

struct lua_State;

namespace ui {

struct CardFields;
class RecordBook;

// What a script's view() described.
struct ScriptView {
  struct Menu {
    std::string title;
    std::vector<std::string> items;
    bool operator==(const Menu&) const = default;
  };
  // A part of the screen's body. Big: a value, a unit on its baseline and a
  // line under it. Text: words, in `value`.
  struct Part {
    enum class Kind : uint8_t { Big, Text } kind = Kind::Text;
    std::string value, unit, caption;
    bool operator==(const Part&) const = default;
  };
  std::vector<Menu> menus;
  std::vector<Part> parts;
  std::vector<std::string> buttons;  // their labels
  bool operator==(const ScriptView&) const = default;
};

class ScriptVm {
 public:
  // Each for one app. A call past the first two, or memory past the third,
  // ends the app with an error. kKillMs is for a call that none of those
  // stops: its task is ended. The device's only, and nothing known reaches
  // it but stuck(), made to.
  static constexpr int kMaxSteps = 1000000;  // Lua instructions, and work counted in C
  static constexpr uint32_t kMaxMs = 2000;
  static constexpr size_t kMaxBytes = 256 * 1024;
  static constexpr uint32_t kKillMs = 4000;
  static constexpr uint32_t kStackBytes = 96 * 1024;
  // What a script may put on the screen, and keep.
  static constexpr size_t kMaxText = 200, kMaxParts = 8, kMaxMenus = 4, kMaxItems = 6, kMaxButtons = 6;
  static constexpr size_t kMaxStateBytes = 4000;

  explicit ScriptVm(const std::string& key) : key_(key) {}
  ~ScriptVm();
  ScriptVm(const ScriptVm&) = delete;
  ScriptVm& operator=(const ScriptVm&) = delete;

  // What clock() and `pref` give from the next call on: clock()'s `time`
  // follows the device's 12-hour or 24-hour clock.
  void setClock(bool known, const DateTime& now, TimeFormat f) { clockKnown_ = known, now_ = now, timeFormat_ = f; }
  void setPrefs(std::vector<std::pair<std::string, std::string>> p) { prefs_ = std::move(p); }
  // What records() goes over from the next call on, in an app that has
  // them: those on the list, all of them or a category's.
  void setRecords(const CardFields* f, const RecordBook* book, bool every, uint32_t category) {
    fields_ = f, book_ = book, every_ = every, category_ = category;
  }
  // Before start(): the script gets stuck(), a loop nothing counts, for
  // trying the one case that ends with its task being ended.
  void allowStuck() { stuck_ = true; }

  // Each is false after an error, which error...() describe: the app
  // cannot go on.
  // Runs main.lua. `state` is as view() last gave it.
  bool start(const std::string& source, const std::string& state);
  // What to show now, and the script's `state` as it stands: a line an
  // entry, "n = 12", "name = \"Ada\"", in the names' order.
  bool view(ScriptView& out, std::string& state);
  // The same of an app with records: what its footer() says, if it has one.
  bool footer(std::string& out, std::string& state);
  bool button(int i);  // the view's button `i` tapped
  bool menuItem(int menu, int item);

  // "counter/main.lua:12" (no line when Lua gives none), and what went wrong.
  const std::string& errorWhere() const { return where_; }
  const std::string& errorWhat() const { return what_; }

  size_t peakBytes() const { return peak_; }
  uint32_t longestMs() const { return longestMs_; }  // of its calls
  uint32_t stackFree() const;  // the least left of kStackBytes; 0 off the device

 private:
  struct Call;
  struct Runner;
  bool show(Call& c, std::string& state);
  friend struct ScriptLua;
  friend void scriptWork(lua_State* L, size_t n);
  bool run(Call& c);

  std::string key_;
  Runner* runner_ = nullptr;  // the device's task and memory
  lua_State* lua_ = nullptr;
  bool clockKnown_ = false, stuck_ = false;
  DateTime now_ = {};
  TimeFormat timeFormat_ = TimeFormat::TwelveHour;
  std::vector<std::pair<std::string, std::string>> prefs_;
  const CardFields* fields_ = nullptr;
  const RecordBook* book_ = nullptr;
  bool every_ = true;
  uint32_t category_ = 0;
  int steps_ = 0, sinceLook_ = 0;
  uint32_t callStart_ = 0, longestMs_ = 0;
  size_t bytes_ = 0, peak_ = 0;
  std::string where_, what_;
};

}  // namespace ui
