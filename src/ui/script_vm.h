// A script app's Lua state: runs an app's main.lua, asks its view() what to
// show, and calls its handlers. A probe, built only
// into the host tests and the simulator (X4_UI_SCRIPT_APPS); the firmware
// has none of it.
//
// What a script sees: `screen`, `big` and `buttons`, the three parts;
// `state`, a table kept from one opening to the next; `pref`, its
// preferences' chosen words; `clock()`, the device's time as it shows it;
// `system.set_time` and `system.set_date`; and of Lua's own library the
// string, table and math functions and the plain base ones. It gives:
// `name`, `prefs`, `view()` and, if it wants one, `minute()`.
//
// Nothing here throws. Lua's errors are longjmp()s, so no C++ object with a
// destructor lives in a function Lua calls. Pure C++.
#pragma once

#if X4_UI_SCRIPT_APPS

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "clock.h"

struct lua_State;
struct lua_Debug;

namespace ui {

// What a script's view() described.
struct ScriptView {
  struct Menu {
    std::string title;
    std::vector<std::string> items;
    bool operator==(const Menu&) const = default;
  };
  std::string title;
  std::vector<Menu> menus;
  // The `big` part: a value, a unit on its baseline, a line under it; or,
  // for a value not known yet, lines in its place.
  bool hasBig = false;
  std::string value, unit, caption;
  std::vector<std::string> empty;
  // The `buttons` part's labels.
  std::vector<std::string> buttons;
  bool operator==(const ScriptView&) const = default;
};

// A preference a script declares: a choice among words.
struct ScriptPref {
  std::string key, label;
  std::vector<std::string> choices;
  int initial = 0;
};

// What a handler asked the shell to open.
enum class ScriptRequest : uint8_t { None, SetTime, SetDate };

class ScriptVm {
 public:
  // Both per app; a handler past the first, or memory past the second, ends
  // the app with an error.
  static constexpr int kMaxSteps = 1000000;             // Lua instructions in one call
  static constexpr size_t kMaxBytes = 256 * 1024;

  explicit ScriptVm(const std::string& key) : key_(key) {}
  ~ScriptVm();
  ScriptVm(const ScriptVm&) = delete;
  ScriptVm& operator=(const ScriptVm&) = delete;

  // What clock() and `pref` give from now on.
  void setClock(bool known, const DateTime& now) { clockKnown_ = known, now_ = now; }
  void setPrefs(std::vector<std::pair<std::string, std::string>> p) { prefs_ = std::move(p); }

  // Each is false after a script error, which error() describes: the app
  // cannot go on.
  bool start(const std::string& source, const std::string& state);
  bool view(ScriptView& out);
  bool button(int i);           // the view's button `i` tapped
  bool menuItem(int menu, int item);
  bool minute();                // its minute(), if it has one
  bool declared(std::string& name, std::vector<ScriptPref>& prefs);
  bool saveState(std::string& out);  // `state`, as start() takes it

  ScriptRequest takeRequest() { return std::exchange(request_, ScriptRequest::None); }
  // "counter/main.lua:12" (no line when Lua gives none), and what went wrong.
  const std::string& errorWhere() const { return where_; }
  const std::string& errorWhat() const { return what_; }
  size_t bytes() const { return bytes_; }
  size_t peakBytes() const { return peak_; }

 private:
  struct Call;
  friend struct ScriptLua;
  bool run(Call& c);

  std::string key_;
  lua_State* lua_ = nullptr;
  bool clockKnown_ = false;
  DateTime now_ = {};
  std::vector<std::pair<std::string, std::string>> prefs_;
  ScriptRequest request_ = ScriptRequest::None;
  int steps_ = 0;
  size_t bytes_ = 0, peak_ = 0;
  std::string where_, what_;
};

}  // namespace ui

#endif  // X4_UI_SCRIPT_APPS
