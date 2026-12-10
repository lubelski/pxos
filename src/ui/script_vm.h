// A script app's Lua state: runs an app's main.lua, asks what it shows, and
// calls its handlers. Part of card apps (card_apps.h), a probe: a build
// without X4_UI_CARD_APPS has none of it.
//
// What a script sees: `screen`, `big` and `buttons`, the three parts;
// `state`, a table kept from one opening to the next; `clock()`, the
// device's time as it shows it; `system.set_time` and `system.set_date`;
// and of Lua's own library the string, table and math functions and the
// plain base ones. An app with a field list (record_schema.h) sees
// `records()` too: "for r in records() do" gives each record its list is
// showing, in order, as a table of its fields by key (a number field's a
// number, or nil when it holds none; a yes-no's true or false; the rest
// text), a copy: changing it changes nothing. It gives: `name` and
// `view()`, or, with a field list, `footer()`, the text at the list's foot.
//
// On the device Lua runs on a task of its own, made when the app opens and
// gone when it is left, whose stack is in PSRAM (kStackBytes); the UI's task
// waits for each call. So Lua can never overflow the UI's 16 KB, and a call
// that does not come back is stopped by ending that task. Its memory is one
// block of PSRAM (kMaxBytes), given back whole.
//
// Nothing here throws. Lua's errors are longjmp()s, so no C++ object with a
// destructor lives in a function Lua calls. Pure C++ but for that task.
#pragma once

#if X4_UI_CARD_APPS

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "clock.h"
#include "record_schema.h"

struct lua_State;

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

// What a handler asked the shell to open.
enum class ScriptRequest : uint8_t { None, SetTime, SetDate };

class ScriptVm {
 public:
  // Each per app. A call past the first two, or memory past the third, ends
  // the app with an error. kKillMs is for a call that none of those stops:
  // its task is ended. The device's only; nothing known reaches it.
  static constexpr int kMaxSteps = 1000000;  // Lua instructions, and work counted in C
  static constexpr uint32_t kMaxMs = 2000;
  static constexpr size_t kMaxBytes = 256 * 1024;
  static constexpr uint32_t kKillMs = 4000;
  static constexpr uint32_t kStackBytes = 96 * 1024;
  // What a script may put on the screen, and keep.
  static constexpr size_t kMaxText = 200, kMaxItems = 8, kMaxStateBytes = 4000;

  ScriptVm(const std::string& key, uint32_t (*micros)()) : key_(key), micros_(micros) {}
  ~ScriptVm();
  ScriptVm(const ScriptVm&) = delete;
  ScriptVm& operator=(const ScriptVm&) = delete;

  // What clock() gives from now on.
  void setClock(bool known, const DateTime& now) { clockKnown_ = known, now_ = now; }
  // What records() walks: both outlive the next call.
  void setRecords(const RecordSchema* s, const RecordBook* b, const store::List<int>* list) {
    schema_ = s, book_ = b, list_ = list;
  }

  // Each is false after a script error, which error...() describe: the app
  // cannot go on.
  bool start(const std::string& source, const std::string& state);
  bool view(ScriptView& out);
  bool button(int i);           // the view's button `i` tapped
  bool menuItem(int menu, int item);
  bool footer(std::string& out);     // its footer()'s text; empty when it has none
  bool saveState(std::string& out);  // `state`, as start() takes it

  ScriptRequest takeRequest() { return std::exchange(request_, ScriptRequest::None); }
  // "counter/main.lua:12" (no line when Lua gives none), and what went wrong.
  const std::string& errorWhere() const { return where_; }
  const std::string& errorWhat() const { return what_; }
  size_t bytes() const { return bytes_; }
  size_t peakBytes() const { return peak_; }
  // What the calls took, in microseconds, and how many there were.
  uint32_t startUs() const { return startUs_; }
  uint32_t compileUs() const { return compileUs_; }
  uint32_t us() const { return us_; }
  uint32_t calls() const { return calls_; }
  uint32_t stackFree() const;  // the least left of kStackBytes; 0 off the device

 private:
  struct Call;
  struct Runner;
  friend struct ScriptLua;
  friend void scriptWork(lua_State* L, size_t n);
  bool run(Call& c);
  uint32_t micros() const { return micros_ ? micros_() : 0; }

  std::string key_;
  uint32_t (*micros_)();
  Runner* runner_ = nullptr;  // the device's task and memory
  lua_State* lua_ = nullptr;
  bool clockKnown_ = false;
  DateTime now_ = {};
  const RecordSchema* schema_ = nullptr;
  const RecordBook* book_ = nullptr;
  const store::List<int>* list_ = nullptr;
  ScriptRequest request_ = ScriptRequest::None;
  int steps_ = 0, sinceLook_ = 0;
  uint32_t callStart_ = 0;
  size_t bytes_ = 0, peak_ = 0;
  uint32_t startUs_ = 0, compileUs_ = 0, us_ = 0, calls_ = 0;
  std::string where_, what_;
};

}  // namespace ui

#endif  // X4_UI_CARD_APPS
