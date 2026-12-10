#include "script_vm.h"

#if X4_UI_SCRIPT_APPS

#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
#include "lauxlib.h"
#include "lua.h"
#include "lualib.h"
}

namespace ui {

// One call into Lua, as entry() carries it out.
struct ScriptVm::Call {
  enum What : uint8_t { Start, View, Button, MenuItem, Minute, Declared, Save } what;
  ScriptVm* vm = nullptr;
  int a = 0, b = 0;
  const std::string* source = nullptr;
  const std::string* state = nullptr;
  ScriptView* view = nullptr;
  std::string* text = nullptr;
  std::vector<ScriptPref>* prefs = nullptr;
};

// The functions Lua calls. Any of them may leave by longjmp(), so none
// holds a C++ object with a destructor.
struct ScriptLua {
  static constexpr int kStepsEvery = 1000;
  static constexpr const char* kViewKey = "pxos.view";

  static ScriptVm* vm(lua_State* L) { return *static_cast<ScriptVm**>(lua_getextraspace(L)); }

  static void* alloc(void* ud, void* p, size_t was, size_t size) {
    ScriptVm* v = static_cast<ScriptVm*>(ud);
    if (!p) was = 0;  // then `was` is the kind of object
    if (size == 0) {
      std::free(p);
      v->bytes_ -= was;
      return nullptr;
    }
    if (size > was && v->bytes_ - was + size > ScriptVm::kMaxBytes) return nullptr;
    void* q = std::realloc(p, size);
    if (!q) return nullptr;
    v->bytes_ += size - was;
    if (v->bytes_ > v->peak_) v->peak_ = v->bytes_;
    return q;
  }

  static void hook(lua_State* L, lua_Debug*) {
    ScriptVm* v = vm(L);
    v->steps_ += kStepsEvery;
    if (v->steps_ <= ScriptVm::kMaxSteps) return;
    luaL_where(L, 0);  // where it is, not who called it
    lua_pushliteral(L, "It ran for too long, and was stopped.");
    lua_concat(L, 2);
    lua_error(L);
  }

  // --- What a script calls ---

  // The argument must be a table whose named entries are all in `names`.
  static void part(lua_State* L, const char* kind, std::initializer_list<const char*> names) {
    if (!lua_istable(L, 1)) luaL_error(L, "%s takes a table: %s { … }", kind, kind);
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
    if (t != LUA_TNIL && t != LUA_TSTRING) luaL_error(L, "%s's '%s' is not text", kind, key);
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
    part(L, "screen", {"title", "menus"});
    textOrNil(L, "screen", "title");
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
      if (!isBig && !isRow) luaL_error(L, "screen holds big and buttons parts");
      bigs += isBig;
      rows += isRow;
      lua_settop(L, 1);
    }
    if (bigs > 1 || rows > 1) luaL_error(L, "screen holds one big and one buttons at most");
    lua_settop(L, 1);
    return 1;
  }

  static int big(lua_State* L) {
    part(L, "big", {"unit", "caption", "empty"});
    textOrNil(L, "big", "unit");
    textOrNil(L, "big", "caption");
    const int t = lua_geti(L, 1, 1), e = lua_getfield(L, 1, "empty");
    if (t != LUA_TSTRING && t != LUA_TNUMBER && e != LUA_TTABLE) luaL_error(L, "big takes a value to show");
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

  // The device's time, as it shows it, or nil while it is not set.
  static int clock(lua_State* L) {
    const ScriptVm* v = vm(L);
    if (!v->clockKnown_) return 0;
    char text[48];
    lua_createtable(L, 0, 3);
    formatShortTime(v->now_, text, sizeof(text));
    lua_pushstring(L, text);
    lua_setfield(L, -2, "time");
    lua_pushstring(L, v->now_.hour < 12 ? "am" : "pm");
    lua_setfield(L, -2, "ampm");
    formatLongDate(v->now_, text, sizeof(text));
    lua_pushstring(L, text);
    lua_setfield(L, -2, "date");
    return 1;
  }
  static int setTime(lua_State* L) {
    vm(L)->request_ = ScriptRequest::SetTime;
    return 0;
  }
  static int setDate(lua_State* L) {
    vm(L)->request_ = ScriptRequest::SetDate;
    return 0;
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
    lua_register(L, "buttons", buttons);
    lua_register(L, "clock", clock);
    lua_newtable(L);
    lua_pushcfunction(L, setTime);
    lua_setfield(L, -2, "set_time");
    lua_pushcfunction(L, setDate);
    lua_setfield(L, -2, "set_date");
    lua_setglobal(L, "system");
  }

  // `state` as saved: each entry its type, its key and its value, the last
  // two with their lengths ("i1:n2:15").
  static void pushState(lua_State* L, const std::string& s) {
    lua_newtable(L);
    const char *p = s.data(), *end = p + s.size();
    const auto word = [&p, end](const char*& at, size_t& n) {
      n = 0;
      while (p < end && *p >= '0' && *p <= '9') n = n * 10 + static_cast<size_t>(*p++ - '0');
      if (p >= end || *p != ':' || n > static_cast<size_t>(end - p - 1)) return false;
      at = p + 1;
      p = at + n;
      return true;
    };
    while (p < end) {
      const char type = *p++;
      const char *key, *value;
      size_t kn, vn;
      if (!word(key, kn) || !word(value, vn)) break;
      lua_pushlstring(L, key, kn);
      lua_pushlstring(L, value, vn);
      if (type == 'b') {
        lua_pushboolean(L, vn == 1 && *value == '1');
        lua_replace(L, -2);
      } else if (type == 'n') {
        if (lua_stringtonumber(L, lua_tostring(L, -1)) == 0) lua_pushinteger(L, 0);
        lua_replace(L, -2);
      }
      lua_rawset(L, -3);
    }
  }
  static void saveState(lua_State* L, std::string& out) {
    if (lua_getglobal(L, "state") != LUA_TTABLE) luaL_error(L, "state is not a table");
    const auto word = [&out](const char* s, size_t n) {
      char len[24];
      std::snprintf(len, sizeof(len), "%zu:", n);
      out.append(len).append(s, n);
    };
    lua_pushnil(L);
    while (lua_next(L, -2) != 0) {
      const int t = lua_type(L, -1);
      if (lua_type(L, -2) != LUA_TSTRING || (t != LUA_TSTRING && t != LUA_TNUMBER && t != LUA_TBOOLEAN))
        luaL_error(L, "state holds text, numbers and true or false, by name");
      out.push_back(t == LUA_TSTRING ? 's' : t == LUA_TNUMBER ? 'n' : 'b');
      size_t n;
      const char* s = lua_tolstring(L, -2, &n);
      word(s, n);
      if (t == LUA_TBOOLEAN) {
        word(lua_toboolean(L, -1) ? "1" : "0", 1);
      } else {
        s = lua_tolstring(L, -1, &n);  // a copy's, popped below: the key stays as it is
        word(s, n);
      }
      lua_pop(L, 1);
    }
  }

  static void assign(lua_State* L, int at, std::string& out) {
    size_t n;
    const char* s = lua_tolstring(L, at, &n);
    if (s) out.assign(s, n);
  }

  static void view(lua_State* L, ScriptView& v) {
    if (lua_getglobal(L, "view") != LUA_TFUNCTION) luaL_error(L, "there is no view()");
    lua_call(L, 0, 1);
    if (!isPart(L, 2, "screen")) luaL_error(L, "view() did not return a screen");
    lua_pushvalue(L, 2);
    lua_setfield(L, LUA_REGISTRYINDEX, kViewKey);
    if (lua_getfield(L, 2, "title") != LUA_TSTRING) lua_getglobal(L, "name");
    assign(L, -1, v.title);
    if (lua_getfield(L, 2, "menus") == LUA_TTABLE) {
      const int menus = lua_gettop(L);
      for (int m = 1; lua_geti(L, menus, m) != LUA_TNIL; ++m) {
        ScriptView::Menu& menu = v.menus.emplace_back();
        lua_geti(L, -1, 1);
        assign(L, -1, menu.title);
        lua_pop(L, 1);
        for (int i = 2; lua_geti(L, -1, i) != LUA_TNIL; ++i) {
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
          lua_geti(L, -1, 1);
          assign(L, -1, v.buttons.emplace_back());
          lua_pop(L, 2);
        }
      } else {
        v.hasBig = true;
        lua_geti(L, 3, 1);
        assign(L, -1, v.value);
        lua_getfield(L, 3, "unit");
        assign(L, -1, v.unit);
        lua_getfield(L, 3, "caption");
        assign(L, -1, v.caption);
        if (lua_getfield(L, 3, "empty") == LUA_TTABLE)
          for (int e = 1; lua_geti(L, -1, e) != LUA_TNIL; ++e) {
            assign(L, -1, v.empty.emplace_back());
            lua_pop(L, 1);
          }
      }
      lua_settop(L, 2);
    }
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

  static void declared(lua_State* L, ScriptVm::Call& c) {
    if (lua_getglobal(L, "name") == LUA_TSTRING) assign(L, -1, *c.text);
    if (lua_getglobal(L, "prefs") != LUA_TTABLE) return;
    const int prefs = lua_gettop(L);
    for (int i = 1; lua_geti(L, prefs, i) == LUA_TTABLE; ++i) {
      ScriptPref& p = c.prefs->emplace_back();
      const int at = lua_gettop(L);
      lua_getfield(L, at, "key");
      assign(L, -1, p.key);
      lua_getfield(L, at, "label");
      assign(L, -1, p.label);
      const int choices = lua_getfield(L, at, "choices");
      if (p.key.empty() || p.label.empty() || choices != LUA_TTABLE) luaL_error(L, "a pref has a key, a label and choices");
      for (int k = 1; lua_geti(L, at + 3, k) != LUA_TNIL; ++k) {
        assign(L, -1, p.choices.emplace_back());
        lua_pop(L, 1);
      }
      lua_settop(L, prefs);
    }
  }

  static int entry(lua_State* L) {
    ScriptVm::Call& c = *static_cast<ScriptVm::Call*>(lua_touserdata(L, 1));
    using Call = ScriptVm::Call;
    if (c.what == Call::Start) {
      open(L);
      lua_settop(L, 0);
      pushState(L, *c.state);
      lua_setglobal(L, "state");
      char chunk[40];
      std::snprintf(chunk, sizeof(chunk), "=%s/main.lua", c.vm->key_.c_str());
      if (luaL_loadbufferx(L, c.source->data(), c.source->size(), chunk, "t") != LUA_OK) lua_error(L);
      lua_call(L, 0, 0);
      return 0;
    }
    lua_createtable(L, 0, static_cast<int>(c.vm->prefs_.size()));
    for (const auto& p : c.vm->prefs_) {
      lua_pushstring(L, p.second.c_str());
      lua_setfield(L, -2, p.first.c_str());
    }
    lua_setglobal(L, "pref");
    switch (c.what) {
      case Call::View: view(L, *c.view); break;
      case Call::Button:
      case Call::MenuItem: tapped(L, c); break;
      case Call::Minute:
        if (lua_getglobal(L, "minute") == LUA_TFUNCTION) lua_call(L, 0, 0);
        break;
      case Call::Declared: declared(L, c); break;
      case Call::Save: saveState(L, *c.text); break;
      case Call::Start: break;
    }
    return 0;
  }
};

ScriptVm::~ScriptVm() {
  if (lua_) lua_close(lua_);
}

bool ScriptVm::run(Call& c) {
  c.vm = this;
  steps_ = 0;
  request_ = ScriptRequest::None;
  lua_settop(lua_, 0);
  lua_pushcfunction(lua_, ScriptLua::entry);
  lua_pushlightuserdata(lua_, &c);
  if (lua_pcall(lua_, 1, 0, 0) == LUA_OK) return true;
  const char* m = lua_tostring(lua_, -1);
  const std::string msg = m ? m : "it failed";
  // "counter/main.lua:12: what"
  where_ = key_ + "/main.lua";
  what_ = msg;
  if (msg.rfind(where_ + ":", 0) == 0) {
    const size_t colon = msg.find(": ", where_.size() + 1);
    if (colon != std::string::npos) {
      what_ = msg.substr(colon + 2);
      where_ = msg.substr(0, colon);
    }
  }
  return false;
}

bool ScriptVm::start(const std::string& source, const std::string& state) {
  lua_ = lua_newstate(ScriptLua::alloc, this);
  if (!lua_) return false;
  *static_cast<ScriptVm**>(lua_getextraspace(lua_)) = this;
  lua_sethook(lua_, ScriptLua::hook, LUA_MASKCOUNT, ScriptLua::kStepsEvery);
  Call c{Call::Start};
  c.source = &source;
  c.state = &state;
  return run(c);
}

bool ScriptVm::view(ScriptView& out) {
  out = {};
  Call c{Call::View};
  c.view = &out;
  return run(c);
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

bool ScriptVm::minute() {
  Call c{Call::Minute};
  return run(c);
}

bool ScriptVm::declared(std::string& name, std::vector<ScriptPref>& prefs) {
  Call c{Call::Declared};
  c.text = &name;
  c.prefs = &prefs;
  return run(c);
}

bool ScriptVm::saveState(std::string& out) {
  out.clear();
  Call c{Call::Save};
  c.text = &out;
  return run(c);
}

}  // namespace ui

#endif  // X4_UI_SCRIPT_APPS
