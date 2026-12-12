#include "script_vm.h"

#include <algorithm>
#include <climits>  // before Lua's headers, whose own look for it misses LLONG_MAX in the firmware's build
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef ESP_PLATFORM
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <multi_heap.h>
#else
#include <chrono>
#endif

#include "card_fields.h"

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
// Lua's loops in C, as they go (third_party/lua/VENDORED.md).
void pxos_lua_work(lua_State* L, size_t n);
}

namespace ui {

namespace {
// One entry of a script's `state` as it is kept: "n = 12".
struct StateEntry {
  enum class Type : uint8_t { Text, Number, Yes, No } type = Type::Text;
  std::string name, value;
};

bool isName(const char* s) {
  const char* p = s;
  for (; (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || *p == '_' || (p > s && *p >= '0' && *p <= '9'); ++p) {
  }
  return p > s && p - s <= 40 && *p == '\0';
}

// A kept state's entries. A line that is not one is passed over.
std::vector<StateEntry> parseState(const std::string& s) {
  std::vector<StateEntry> out;
  for (size_t at = 0; at < s.size();) {
    const size_t nl = std::min(s.find('\n', at), s.size());
    const std::string line = s.substr(at, nl - at);
    at = nl + 1;
    const size_t eq = line.find(" = ");
    if (eq == std::string::npos || eq + 3 >= line.size()) continue;
    StateEntry e;
    e.name = line.substr(0, eq);
    if (!isName(e.name.c_str())) continue;
    const std::string v = line.substr(eq + 3);
    if (v == "true" || v == "false") {
      e.type = v == "true" ? StateEntry::Type::Yes : StateEntry::Type::No;
    } else if (v[0] != '"') {
      e.type = StateEntry::Type::Number;
      e.value = v;
    } else {
      for (size_t i = 1; i < v.size() && v[i] != '"'; ++i) {
        char c = v[i];
        if (c == '\\' && i + 1 < v.size()) {
          c = v[++i];
          c = c == 'n' ? '\n' : c == 't' ? '\t' : c;
        }
        e.value += c;
      }
    }
    out.push_back(std::move(e));
  }
  return out;
}

// Text that can be kept and read again on a computer: UTF-8, with no
// control character but a tab and a line's end.
bool plainText(const char* s, size_t n) {
  for (size_t i = 0; i < n;) {
    const auto c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
      if ((c < ' ' && c != '\n' && c != '\t') || c == 0x7F) return false;
      ++i;
      continue;
    }
    const size_t len = c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
    if (len == 0 || n - i < len) return false;
    for (size_t k = 1; k < len; ++k)
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    i += len;
  }
  return true;
}

uint32_t msNow() {
#ifdef ESP_PLATFORM
  return static_cast<uint32_t>(xTaskGetTickCount() * portTICK_PERIOD_MS);
#else
  using namespace std::chrono;
  return static_cast<uint32_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}
}  // namespace

// On the device: the task Lua runs on, and its memory. Elsewhere nothing.
struct ScriptVm::Runner {
#ifdef ESP_PLATFORM
  ScriptVm* vm = nullptr;
  void* block = nullptr;
  multi_heap_handle_t heap = nullptr;
  SemaphoreHandle_t go = nullptr, done = nullptr;
  TaskHandle_t task = nullptr;
  int status = LUA_OK;

  // Waits for a call, makes it, says so.
  static void main(void* self) {
    Runner& r = *static_cast<Runner*>(self);
    for (;;) {
      xSemaphoreTake(r.go, portMAX_DELAY);
      r.status = lua_pcall(r.vm->lua_, 1, 0, 0);
      xSemaphoreGive(r.done);
    }
  }
  bool start(ScriptVm* v) {
    vm = v;
    block = heap_caps_malloc(kMaxBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (block) heap = multi_heap_register(block, kMaxBytes);
    go = xSemaphoreCreateBinary();
    done = xSemaphoreCreateBinary();
    if (!heap || !go || !done) return false;
    return xTaskCreatePinnedToCoreWithCaps(main, "script", kStackBytes, this, uxTaskPriorityGet(nullptr), &task,
                                           xPortGetCoreID(), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
  }
  void endTask() {
    if (task) vTaskDeleteWithCaps(task);
    task = nullptr;
  }
  ~Runner() {
    endTask();
    if (go) vSemaphoreDelete(go);
    if (done) vSemaphoreDelete(done);
    heap_caps_free(block);
  }
#endif
};

// One call into Lua, as entry() carries it out.
struct ScriptVm::Call {
  enum What : uint8_t { Start, View, Footer, Button, MenuItem } what;
  ScriptVm* vm = nullptr;
  int a = 0, b = 0;  // Button, MenuItem: which
  const std::string* source = nullptr;                 // Start
  const std::vector<StateEntry>* entries = nullptr;    // Start
  ScriptView* view = nullptr;                          // View
  std::string* text = nullptr;                         // Footer
  std::vector<std::string>* lines = nullptr;           // View, Footer: the state's
};

// The functions Lua calls. Any of them may leave by longjmp(), so none
// holds a C++ object with a destructor.
struct ScriptLua {
  static constexpr int kStepsEvery = 200, kLookEvery = 1000;
  static constexpr const char* kViewKey = "pxos.view";

  static ScriptVm* vm(lua_State* L) { return *static_cast<ScriptVm**>(lua_getextraspace(L)); }

  static void* alloc(void* ud, void* p, size_t was, size_t size) {
    ScriptVm* v = static_cast<ScriptVm*>(ud);
    if (!p) was = 0;  // then `was` is the kind of object
    if (size == 0) {
      release(v, p);
      v->bytes_ -= was;
      return nullptr;
    }
    if (size > was && v->bytes_ - was + size > ScriptVm::kMaxBytes) return nullptr;
    void* q = resize(v, p, size);
    if (!q) return nullptr;
    v->bytes_ += size - was;
    if (v->bytes_ > v->peak_) v->peak_ = v->bytes_;
    return q;
  }
#ifdef ESP_PLATFORM
  static void release(ScriptVm* v, void* p) {
    if (p) multi_heap_free(v->runner_->heap, p);
  }
  static void* resize(ScriptVm* v, void* p, size_t size) { return multi_heap_realloc(v->runner_->heap, p, size); }
#else
  static void release(ScriptVm*, void* p) { std::free(p); }
  static void* resize(ScriptVm*, void* p, size_t size) { return std::realloc(p, size); }
#endif

  // True once a call has done too much, or taken too long.
  static bool spent(ScriptVm* v, size_t steps) {
    const int n = steps > ScriptVm::kMaxSteps ? ScriptVm::kMaxSteps : static_cast<int>(steps);
    v->steps_ += n;
    v->sinceLook_ += n;
    if (v->steps_ > ScriptVm::kMaxSteps) return true;
    if (v->sinceLook_ < kLookEvery) return false;
    v->sinceLook_ = 0;
    return msNow() - v->callStart_ > ScriptVm::kMaxMs;
  }
  // `level`: 0 from the VM's own count, where it is; 1 from a function in
  // C, where it was called.
  static void stop(lua_State* L, int level) {
    vm(L)->steps_ = 0;  // so that what the error itself runs is not stopped too
    vm(L)->callStart_ = msNow();
    luaL_where(L, level);
    lua_pushliteral(L, "It ran for too long, and was stopped.");
    lua_concat(L, 2);
    lua_error(L);
  }
  static void hook(lua_State* L, lua_Debug*) {
    // Every instruction's worth of work looks at the clock, so one that is
    // slow (a long table's entries moved) is seen.
    ScriptVm* v = vm(L);
    if (spent(v, kStepsEvery) || msNow() - v->callStart_ > ScriptVm::kMaxMs) stop(L, 0);
  }

  // --- What a script calls ---

  // The argument must be a table whose named entries are all in `names`.
  // `alone`: or text or a number by itself, the same as a table of it.
  static void part(lua_State* L, const char* kind, std::initializer_list<const char*> names, bool alone = false) {
    if (alone && lua_isstring(L, 1)) {
      lua_createtable(L, 1, 1);
      lua_pushvalue(L, 1);
      lua_rawseti(L, -2, 1);
      lua_replace(L, 1);
    }
    if (!lua_istable(L, 1)) luaL_error(L, "%s takes a table: %s { … }", kind, kind);
    lua_settop(L, 1);
    lua_pushnil(L);
    while (lua_next(L, 1) != 0) {
      lua_pop(L, 1);
      if (lua_type(L, -1) != LUA_TSTRING) continue;
      const char* key = lua_tostring(L, -1);
      bool known = false;
      for (const char* n : names) known = known || std::strcmp(n, key) == 0;
      if (!known) luaL_error(L, "%s has no '%s'", kind, key);
    }
    lua_pushstring(L, kind);
    lua_setfield(L, 1, "part");
    lua_settop(L, 1);
  }
  static void textOrNil(lua_State* L, const char* kind, const char* key) {
    const int t = lua_getfield(L, 1, key);
    if (t != LUA_TNIL && t != LUA_TSTRING && t != LUA_TNUMBER) luaL_error(L, "%s's '%s' is not text", kind, key);
    lua_pop(L, 1);
  }
  // The table on top of the stack is a label and the function it runs.
  static void action(lua_State* L, const char* kind) {
    const bool ok = lua_istable(L, -1) && lua_geti(L, -1, 1) == LUA_TSTRING && lua_geti(L, -2, 2) == LUA_TFUNCTION;
    if (!ok) luaL_error(L, "%s takes { \"Label\", function } for each", kind);
    lua_pop(L, 2);
  }
  // Read with lua_geti() and lua_getfield(), never lua_rawgeti(): a script
  // can change a part's table after making it, and those raise an error on
  // something that is not a table, where the raw calls would crash.
  static bool isPart(lua_State* L, int at, const char* kind) {
    if (!lua_istable(L, at)) return false;
    lua_getfield(L, at, "part");
    const char* p = lua_tostring(L, -1);
    const bool is = p && std::strcmp(p, kind) == 0;
    lua_pop(L, 1);
    return is;
  }

  static int screen(lua_State* L) {
    part(L, "screen", {"menus"});
    if (lua_getfield(L, 1, "menus") != LUA_TNIL) {
      luaL_checktype(L, -1, LUA_TTABLE);
      for (int m = 1; lua_geti(L, -1, m) != LUA_TNIL; ++m) {
        if (!lua_istable(L, -1) || lua_geti(L, -1, 1) != LUA_TSTRING)
          luaL_error(L, "a menu is { \"Title\", { \"Item\", function }, … }");
        lua_pop(L, 1);
        for (int i = 2; lua_geti(L, -1, i) != LUA_TNIL; ++i) {
          action(L, "a menu");
          lua_pop(L, 1);
        }
        lua_pop(L, 2);
      }
    }
    lua_settop(L, 1);
    int bigs = 0, rows = 0;
    for (int i = 1; lua_geti(L, 1, i) != LUA_TNIL; ++i) {
      const bool isBig = isPart(L, 2, "big"), isRow = isPart(L, 2, "buttons");
      if (!isBig && !isRow && !isPart(L, 2, "text")) luaL_error(L, "screen holds big, text and buttons parts");
      bigs += isBig;
      rows += isRow;
      lua_settop(L, 1);
    }
    if (bigs > 1 || rows > 1) luaL_error(L, "screen holds one big and one buttons at most");
    lua_settop(L, 1);
    return 1;
  }

  static int big(lua_State* L) {
    part(L, "big", {"unit", "caption"}, true);
    textOrNil(L, "big", "unit");
    textOrNil(L, "big", "caption");
    const int t = lua_geti(L, 1, 1);
    if (t != LUA_TSTRING && t != LUA_TNUMBER) luaL_error(L, "big takes a value to show");
    lua_settop(L, 1);
    return 1;
  }

  static int text(lua_State* L) {
    part(L, "text", {}, true);
    const int t = lua_geti(L, 1, 1);
    if (t != LUA_TSTRING && t != LUA_TNUMBER) luaL_error(L, "text takes the words to show");
    lua_settop(L, 1);
    return 1;
  }

  static int buttons(lua_State* L) {
    part(L, "buttons", {});
    for (int i = 1; lua_geti(L, 1, i) != LUA_TNIL; ++i) {
      action(L, "buttons");
      lua_pop(L, 1);
    }
    lua_settop(L, 1);
    return 1;
  }

  // The device's time, as it shows it and in numbers, or nil while it is
  // not set.
  static int clock(lua_State* L) {
    const ScriptVm* v = vm(L);
    if (!v->clockKnown_) return 0;
    const DateTime& t = v->now_;
    char text[48];
    lua_createtable(L, 0, 9);
    formatShortTime(t, v->timeFormat_, text, sizeof(text));
    lua_pushstring(L, text);
    lua_setfield(L, -2, "time");
    // am or pm on the 12-hour clock; nil on the 24-hour one, whose hour
    // says it.
    if (v->timeFormat_ == TimeFormat::TwelveHour) {
      lua_pushstring(L, amPm(t.hour));
      lua_setfield(L, -2, "ampm");
    }
    formatLongDate(t, text, sizeof(text));
    lua_pushstring(L, text);
    lua_setfield(L, -2, "date");
    const struct {
      const char* name;
      int n;
    } kNumbers[] = {{"year", t.year}, {"month", t.month},   {"day", t.day},
                    {"hour", t.hour}, {"minute", t.minute}, {"weekday", weekdayOf(t)}};
    for (const auto& k : kNumbers) {
      lua_pushinteger(L, k.n);
      lua_setfield(L, -2, k.name);
    }
    return 1;
  }

  // "for r in records() do": each record on the list, as a table of its
  // fields by their keys.
  static int records(lua_State* L) {
    if (!vm(L)->book_) luaL_error(L, "this app has no fields, and so no records");
    lua_pushinteger(L, 0);
    lua_pushcclosure(L, nextRecord, 1);
    return 1;
  }
  static int nextRecord(lua_State* L) {
    const ScriptVm* v = vm(L);
    const store::List<int>& list = v->book_->list(v->every_, v->category_);
    const lua_Integer at = lua_tointeger(L, lua_upvalueindex(1));
    if (at >= static_cast<lua_Integer>(list.size())) return 0;
    lua_pushinteger(L, at + 1);
    lua_replace(L, lua_upvalueindex(1));
    const RecordItem& it = v->book_->all()[static_cast<size_t>(list[static_cast<size_t>(at)])];
    lua_createtable(L, 0, static_cast<int>(v->fields_->fields.size()));
    for (size_t i = 0; i < v->fields_->fields.size(); ++i) {
      const CardField& f = v->fields_->fields[i];
      const store::Text& value = f.type == FieldType::Note ? it.body : it.values[i];
      double n = 0;
      if (f.type == FieldType::Number) {
        if (!fieldNumber(value, n)) continue;
        lua_pushnumber(L, n);
      } else if (f.type == FieldType::YesNo) {
        lua_pushboolean(L, isYes(value));
      } else {
        lua_pushlstring(L, value.data(), value.size());
      }
      lua_setfield(L, -2, f.key.c_str());
    }
    return 1;
  }

  // ScriptVm::allowStuck().
  static int stuck(lua_State* L) {
#ifdef ESP_PLATFORM
    for (volatile uint32_t n = 0;;) n = n + 1;
#endif
    return luaL_error(L, "only the device can end this");
  }

  // --- What the shell calls ---

  // The libraries and functions a script has. Left out of the base library:
  // what reads files or builds code (dofile, loadfile, load), what would
  // catch the shell's own stop (pcall, xpcall), and what a finalizer, which
  // Lua runs with hooks off, would need (setmetatable).
  static void open(lua_State* L) {
    luaL_requiref(L, LUA_GNAME, luaopen_base, 1);
    luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
    luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
    luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
    lua_settop(L, 0);
    for (const char* n : {"dofile", "loadfile", "load", "pcall", "xpcall", "setmetatable", "getmetatable",
                          "collectgarbage", "print", "warn"}) {
      lua_pushnil(L);
      lua_setglobal(L, n);
    }
    // string.dump is bytecode's; table.move loops in C, where the count of
    // steps does not reach.
    const struct { const char *lib, *name; } kLeftOut[] = {{"string", "dump"}, {"table", "move"}};
    for (const auto& f : kLeftOut) {
      lua_getglobal(L, f.lib);
      lua_pushnil(L);
      lua_setfield(L, -2, f.name);
      lua_pop(L, 1);
    }
    lua_register(L, "screen", screen);
    lua_register(L, "big", big);
    lua_register(L, "text", text);
    lua_register(L, "buttons", buttons);
    lua_register(L, "clock", clock);
    lua_register(L, "records", records);
    if (vm(L)->stuck_) lua_register(L, "stuck", stuck);
  }

  static void pushState(lua_State* L, const std::vector<StateEntry>& entries) {
    lua_newtable(L);
    for (const StateEntry& e : entries) {
      lua_pushlstring(L, e.name.data(), e.name.size());
      lua_pushlstring(L, e.value.data(), e.value.size());
      switch (e.type) {
        case StateEntry::Type::Text:
          break;
        case StateEntry::Type::Number:
          if (lua_stringtonumber(L, e.value.c_str()) == 0) lua_pushinteger(L, 0);
          lua_replace(L, -2);
          break;
        case StateEntry::Type::Yes:
        case StateEntry::Type::No:
          lua_pushboolean(L, e.type == StateEntry::Type::Yes);
          lua_replace(L, -2);
          break;
      }
      lua_rawset(L, -3);
    }
  }

  // A number as Lua would write it, and read back the same.
  static void addNumber(lua_State* L, int at, const char* name, std::string& out) {
    char text[40];
    if (lua_isinteger(L, at)) {
      std::snprintf(text, sizeof(text), "%lld", static_cast<long long>(lua_tointeger(L, at)));
    } else {
      const double n = lua_tonumber(L, at);
      if (!std::isfinite(n)) luaL_error(L, "state.%s is not a number that can be kept", name);
      std::snprintf(text, sizeof(text), "%.14g", n);
      if (std::strtod(text, nullptr) != n) std::snprintf(text, sizeof(text), "%.17g", n);
      if (!std::strpbrk(text, ".e")) std::strcat(text, ".0");
    }
    out.append(text);
  }

  static void saveState(lua_State* L, std::vector<std::string>& out) {
    if (lua_getglobal(L, "state") != LUA_TTABLE) luaL_error(L, "state is not a table");
    size_t total = 0;
    lua_pushnil(L);
    while (lua_next(L, -2) != 0) {
      const char* name = lua_type(L, -2) == LUA_TSTRING ? lua_tostring(L, -2) : "";
      if (!isName(name) || std::strlen(name) != lua_rawlen(L, -2))
        luaL_error(L, "state's names are letters, figures and _");
      std::string& line = out.emplace_back();
      line.append(name).append(" = ");
      switch (lua_type(L, -1)) {
        case LUA_TBOOLEAN:
          line.append(lua_toboolean(L, -1) ? "true" : "false");
          break;
        case LUA_TNUMBER:
          addNumber(L, -1, name, line);
          break;
        case LUA_TSTRING: {
          size_t n;
          const char* s = lua_tolstring(L, -1, &n);
          if (!plainText(s, n)) luaL_error(L, "state.%s is not text that can be kept", name);
          if (n > ScriptVm::kMaxStateBytes) tooMuchState(L);
          line.push_back('"');
          for (size_t i = 0; i < n; ++i) {
            if (s[i] == '"' || s[i] == '\\') line.push_back('\\');
            if (s[i] == '\n' || s[i] == '\t') {
              line.append(s[i] == '\n' ? "\\n" : "\\t");
            } else {
              line.push_back(s[i]);
            }
          }
          line.push_back('"');
          break;
        }
        default:
          luaL_error(L, "state.%s is not text, a number, or true or false", name);
      }
      if ((total += line.size() + 1) > ScriptVm::kMaxStateBytes) tooMuchState(L);
      lua_pop(L, 1);
    }
  }
  static void tooMuchState(lua_State* L) {
    luaL_error(L, "state holds more than %d bytes", static_cast<int>(ScriptVm::kMaxStateBytes));
  }

  static void assign(lua_State* L, int at, std::string& out) {
    size_t n = 0;
    const char* s = lua_tolstring(L, at, &n);
    if (n > ScriptVm::kMaxText) luaL_error(L, "text of %d bytes: %d at most", static_cast<int>(n), static_cast<int>(ScriptVm::kMaxText));
    if (s) out.assign(s, n);
  }

  // What goes on a screen is held outside the script's own memory, so
  // there is only so much of it.
  static void room(lua_State* L, size_t held, size_t most, const char* what) {
    if (held >= most) luaL_error(L, "more than %d %s", static_cast<int>(most), what);
  }

  static void view(lua_State* L, ScriptView& v) {
    if (lua_getglobal(L, "view") != LUA_TFUNCTION) luaL_error(L, "there is no view()");
    lua_call(L, 0, 1);
    if (!isPart(L, 2, "screen")) luaL_error(L, "view() did not return a screen");
    lua_pushvalue(L, 2);
    lua_setfield(L, LUA_REGISTRYINDEX, kViewKey);
    if (lua_getfield(L, 2, "menus") == LUA_TTABLE) {
      const int menus = lua_gettop(L);
      for (int m = 1; lua_geti(L, menus, m) != LUA_TNIL; ++m) {
        room(L, v.menus.size(), ScriptVm::kMaxMenus, "menus");
        ScriptView::Menu& menu = v.menus.emplace_back();
        lua_geti(L, -1, 1);
        assign(L, -1, menu.title);
        lua_pop(L, 1);
        for (int i = 2; lua_geti(L, -1, i) != LUA_TNIL; ++i) {
          room(L, menu.items.size(), ScriptVm::kMaxItems, "items in a menu");
          lua_geti(L, -1, 1);
          assign(L, -1, menu.items.emplace_back());
          lua_pop(L, 2);
        }
        lua_pop(L, 2);
      }
    }
    lua_settop(L, 2);
    for (int i = 1; lua_geti(L, 2, i) != LUA_TNIL; ++i) {
      if (isPart(L, 3, "buttons")) {
        for (int b = 1; lua_geti(L, 3, b) != LUA_TNIL; ++b) {
          room(L, v.buttons.size(), ScriptVm::kMaxButtons, "buttons");
          lua_geti(L, -1, 1);
          assign(L, -1, v.buttons.emplace_back());
          lua_pop(L, 2);
        }
      } else {
        room(L, v.parts.size(), ScriptVm::kMaxParts, "parts");
        const bool isBig = isPart(L, 3, "big");
        ScriptView::Part& p = v.parts.emplace_back();
        p.kind = isBig ? ScriptView::Part::Kind::Big : ScriptView::Part::Kind::Text;
        lua_geti(L, 3, 1);
        assign(L, -1, p.value);
        if (isBig) {
          lua_getfield(L, 3, "unit");
          assign(L, -1, p.unit);
          lua_getfield(L, 3, "caption");
          assign(L, -1, p.caption);
        }
      }
      lua_settop(L, 2);
    }
  }

  static void footer(lua_State* L, std::string& out) {
    if (lua_getglobal(L, "footer") == LUA_TNIL) return;
    lua_call(L, 0, 1);
    if (!lua_isstring(L, -1)) luaL_error(L, "footer() did not return text");
    assign(L, -1, out);
  }

  // Calls what the last view() gave for a button or a menu's item.
  static void tapped(lua_State* L, const ScriptVm::Call& c) {
    lua_getfield(L, LUA_REGISTRYINDEX, kViewKey);
    if (c.what == ScriptVm::Call::MenuItem) {
      lua_getfield(L, 2, "menus");
      lua_geti(L, -1, c.a + 1);
      lua_geti(L, -1, c.b + 2);
    } else {
      for (int i = 1; lua_geti(L, 2, i) != LUA_TNIL && !isPart(L, 3, "buttons"); ++i) lua_settop(L, 2);
      lua_geti(L, 3, c.a + 1);
    }
    lua_geti(L, -1, 2);
    lua_call(L, 0, 0);
  }

  static int entry(lua_State* L) {
    ScriptVm::Call& c = *static_cast<ScriptVm::Call*>(lua_touserdata(L, 1));
    using Call = ScriptVm::Call;
    if (c.what == Call::Start) {
      open(L);
      lua_settop(L, 0);
      pushState(L, *c.entries);
      lua_setglobal(L, "state");
    }
    // The preferences as they are now.
    lua_createtable(L, 0, static_cast<int>(c.vm->prefs_.size()));
    for (const auto& [key, word] : c.vm->prefs_) {
      lua_pushlstring(L, word.data(), word.size());
      lua_setfield(L, -2, key.c_str());
    }
    lua_setglobal(L, "pref");
    switch (c.what) {
      case Call::Start: {
        char chunk[40];
        std::snprintf(chunk, sizeof(chunk), "=%s/main.lua", c.vm->key_.c_str());
        if (luaL_loadbufferx(L, c.source->data(), c.source->size(), chunk, "t") != LUA_OK) lua_error(L);
        lua_call(L, 0, 0);
        break;
      }
      case Call::View:
        lua_settop(L, 1);
        view(L, *c.view);
        lua_settop(L, 1);
        saveState(L, *c.lines);
        break;
      case Call::Footer:
        lua_settop(L, 1);
        footer(L, *c.text);
        lua_settop(L, 1);
        saveState(L, *c.lines);
        break;
      case Call::Button:
      case Call::MenuItem:
        lua_settop(L, 1);
        tapped(L, c);
        break;
    }
    return 0;
  }
};

ScriptVm::~ScriptVm() {
#ifdef ESP_PLATFORM
  // Nothing of Lua's is outside its block, so none of it need be closed.
#else
  if (lua_) lua_close(lua_);
#endif
  delete runner_;
}

uint32_t ScriptVm::stackFree() const {
#ifdef ESP_PLATFORM
  return runner_ && runner_->task ? uxTaskGetStackHighWaterMark(runner_->task) : 0;
#else
  return 0;
#endif
}

bool ScriptVm::run(Call& c) {
  where_ = key_ + "/main.lua";
  if (!lua_) {
    what_ = "There is no memory to run it.";
    return false;
  }
  c.vm = this;
  steps_ = sinceLook_ = 0;
  const uint32_t began = callStart_ = msNow();
  lua_settop(lua_, 0);
  lua_pushcfunction(lua_, ScriptLua::entry);
  lua_pushlightuserdata(lua_, &c);
#ifdef ESP_PLATFORM
  xSemaphoreGive(runner_->go);
  if (xSemaphoreTake(runner_->done, pdMS_TO_TICKS(kKillMs)) != pdTRUE) {
    // Nothing known comes here but stuck(): a loop in C that nothing counts.
    runner_->endTask();
    lua_ = nullptr;
    what_ = "It did not stop, and was ended.";
    return false;
  }
  const int status = runner_->status;
#else
  const int status = lua_pcall(lua_, 1, 0, 0);
#endif
  longestMs_ = std::max(longestMs_, msNow() - began);
  if (status == LUA_OK) return true;
  // "counter/main.lua:12: what". A number is not made into text: that asks
  // for memory, outside anything that would catch there being none.
  std::string msg = "It failed, and did not say why.";
  if (status == LUA_ERRMEM) {
    msg = "It ran out of memory.";
  } else if (lua_type(lua_, -1) == LUA_TSTRING) {
    msg = std::string(lua_tostring(lua_, -1), std::min<size_t>(300, lua_rawlen(lua_, -1)));
  }
  what_ = msg;
  if (msg.rfind(where_ + ":", 0) == 0) {
    const size_t colon = msg.find(": ", where_.size() + 1);
    if (colon != std::string::npos) {
      what_ = msg.substr(colon + 2);
      where_ = msg.substr(0, colon);
    }
  }
  for (char& ch : what_)
    if (static_cast<unsigned char>(ch) < ' ') ch = ' ';
  return false;
}

bool ScriptVm::start(const std::string& source, const std::string& state) {
#ifdef ESP_PLATFORM
  runner_ = new Runner;
  if (runner_->start(this)) lua_ = lua_newstate(ScriptLua::alloc, this);
#else
  lua_ = lua_newstate(ScriptLua::alloc, this);
#endif
  if (lua_) {
    *static_cast<ScriptVm**>(lua_getextraspace(lua_)) = this;
    lua_sethook(lua_, ScriptLua::hook, LUA_MASKCOUNT, ScriptLua::kStepsEvery);
  }
  const std::vector<StateEntry> entries = parseState(state);
  Call c{Call::Start};
  c.source = &source;
  c.entries = &entries;
  return run(c);
}

bool ScriptVm::view(ScriptView& out, std::string& state) {
  out = {};
  Call c{Call::View};
  c.view = &out;
  return show(c, state);
}

bool ScriptVm::footer(std::string& out, std::string& state) {
  out.clear();
  Call c{Call::Footer};
  c.text = &out;
  return show(c, state);
}

bool ScriptVm::show(Call& c, std::string& state) {
  std::vector<std::string> lines;
  c.lines = &lines;
  if (!run(c)) return false;
  std::sort(lines.begin(), lines.end());
  state.clear();
  for (const std::string& l : lines) state.append(state.empty() ? "" : "\n").append(l);
  return true;
}

bool ScriptVm::button(int i) {
  Call c{Call::Button};
  c.a = i;
  return run(c);
}

bool ScriptVm::menuItem(int menu, int item) {
  Call c{Call::MenuItem};
  c.a = menu;
  c.b = item;
  return run(c);
}

// Work a script has Lua do in C, counted as its own instructions are.
void scriptWork(lua_State* L, size_t n) {
  if (ScriptLua::spent(ScriptLua::vm(L), n)) ScriptLua::stop(L, 1);
}

}  // namespace ui

extern "C" void pxos_lua_work(lua_State* L, size_t n) { ui::scriptWork(L, n); }
