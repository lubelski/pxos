// What a script app costs on this host beside a native one: opening it, a
// tap, a minute, a draw, and Lua's memory (apps/, src/ui/script_vm.h). Host
// times are not device times. Not a test.
//
// Build and run: scripts/script_bench.sh, from the repository's root

#include <chrono>
#include <cstdio>
#include <string>
#include <vector>

#include "../../src/ui/app.h"
#include "../../src/ui/app_layout.h"

using namespace ui;

namespace {

std::vector<uint8_t> tones(static_cast<size_t>(kScreenW) * kScreenH);

template <typename F>
double usPer(F&& f) {
  using clock = std::chrono::steady_clock;
  int n = 0;
  const auto start = clock::now();
  auto now = start;
  do {
    f();
    ++n;
    now = clock::now();
  } while (now - start < std::chrono::milliseconds(500));
  return std::chrono::duration<double, std::micro>(now - start).count() / n;
}
void report(const char* what, double us) { std::printf("  %-52s %9.2f us\n", what, us); }

std::string source(const char* key) {
  std::FILE* f = std::fopen((std::string("apps/") + key + "/main.lua").c_str(), "rb");
  std::string s;
  char buf[4096];
  for (size_t n; f && (n = std::fread(buf, 1, sizeof(buf), f)) > 0;) s.append(buf, n);
  if (f) std::fclose(f);
  return s;
}

}  // namespace

int main() {
  Surface s(tones.data(), RenderMode::Mono);
  bool found;
  App native(Settings::defaults(), 1000, nullptr), script(Settings::defaults(), 1000, nullptr),
      counter(Settings::defaults(), 1000, nullptr), calc(Settings::defaults(), 1000, nullptr);
  script.addScriptApp("clock", source("clock"));
  counter.addScriptApp("counter", source("counter"));
  uint32_t t = 2000;
  std::printf("on this host, -Os, no sanitizers:\n");
  native.devOpenApp("Clock", t, found);
  script.openScriptApp("clock", t);
  counter.openScriptApp("counter", t);
  calc.devOpenApp("Calc", t, found);
  report("native Clock: draw", usPer([&] { native.draw(s, t); }));
  report("script Clock: draw", usPer([&] { script.draw(s, t); }));
  report("counter: draw", usPer([&] { counter.draw(s, t); }));
  // A minute on the hour or off it costs the same here.
  uint32_t a = t, b = t;
  report("native Clock: a minute's tick", usPer([&] { native.tick(a += 60000); }));
  report("script Clock: a minute's tick, with its view", usPer([&] { script.tick(b += 60000); }));
  report("native Clock: a tick between minutes", usPer([&] { native.tick(a); }));
  report("script Clock: a tick between minutes", usPer([&] { script.tick(b); }));
  const Point plus = counter.tapPoint(counter.lowerLeftButtonAt(1));
  report("counter: tap +, with its view", usPer([&] { counter.tap(plus.x, plus.y, t += 1000); }));
  int k = 0;
  report("native Calc: tap a digit, or C every eighth", usPer([&] {
           if (++k % 8 == 0) calc.tap(60, 320, t += 1000); else calc.tap(60, 420, t += 1000);
         }));
  report("native Clock: open and Home", usPer([&] {
           native.devOpenApp("Clock", t += 1000, found);
           native.devHome(t);
         }));
  report("script Clock: open (a new Lua state) and Home", usPer([&] {
           script.openScriptApp("clock", t += 1000);
           script.devHome(t);
         }));
  report("counter: open (a new Lua state) and Home", usPer([&] {
           counter.openScriptApp("counter", t += 1000);
           counter.devHome(t);
         }));

  std::printf("Lua's memory, bytes (64-bit pointers):\n");
  for (const char* key : {"clock", "counter"}) {
    ScriptVm vm(key);
    ScriptView v;
    vm.setClock(true, fromSeconds(849260460));
    vm.setPrefs({{"step", "1"}});
    vm.start(source(key), "");
    const size_t started = vm.bytes();
    vm.view(v);
    const size_t shown = vm.bytes();
    for (int i = 0; i < 10000; ++i) {
      if (!v.buttons.empty()) vm.button(1);
      vm.view(v);
    }
    std::printf("  %-8s loaded %zu, shown %zu, peak after 10,000 events %zu\n", key, started, shown, vm.peakBytes());
    report("its view() alone", usPer([&] { vm.view(v); }));
  }
  {
    ScriptVm vm("empty");
    vm.start("", "");
    std::printf("  nothing  loaded %zu\n", vm.bytes());
  }

  // How long the limit on steps takes to act.
  {
    ScriptVm vm("endless");
    const double us = usPer([&] {
      ScriptVm e("endless");
      e.start("while true do end", "");
    });
    std::printf("an endless loop is stopped after %.1f ms\n", us / 1000);
  }
  // What it cannot stop: work inside one call to Lua's own C code.
  for (int n : {6, 7, 8}) {
    ScriptVm vm("pattern");
    char src[160];
    std::snprintf(src, sizeof(src), "local r = string.find(('a'):rep(32), ('a-'):rep(%d) .. 'b')", n);
    const auto start = std::chrono::steady_clock::now();
    vm.start(src, "");
    std::printf("string.find, 32 letters against %d '-': %.1f ms\n", n,
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
  }
  return 0;
}
