// Refresh and tap probe: the screens, the tests and their log lines, in pure
// C++ with no Arduino or SDK headers, so the host tests in test/host/ drive
// exactly this code. src/refresh_probe/refresh_probe_main.cpp is the device
// side: it implements Device with FreeInk's display and touch drivers and
// feeds touches in.
//
// It answers two questions for an on-screen keyboard on the X4 Pro:
//   1. How long does a windowed refresh of a strip take, against a full-screen
//      fast refresh, and does it look clean after many updates?
//   2. Are taps lost while the panel refreshes, and does reading touch during
//      the refresh (a busy-wait hook, or FreeInk's async refresh) keep them?
//
// Every log line starts with "rprobe: " and uses key=value. Coordinates are
// portrait (480 x 800, x right, y down, device upright) unless named panel.
#pragma once

#include <cstddef>
#include <cstdint>

#include "../probe/geometry.h"
#include "../probe/render.h"

namespace rprobe {

using probe::Point;
using probe::Rect;

constexpr int kW = probe::kPortraitW;
constexpr int kH = probe::kPortraitH;

// A rectangle in the panel's native 800 x 480 frame, as
// FreeInkDisplay::displayWindow takes it.
struct PanelRect {
  int x, y, w, h;
  bool operator==(const PanelRect& o) const { return x == o.x && y == o.y && w == o.w && h == o.h; }
};

// probe::portraitToPanel sends portrait (px, py) to panel (py, 479 - px), so
// a portrait rectangle's rows become panel columns.
constexpr PanelRect toPanel(const Rect& r) { return {r.y, probe::kPanelH - r.x - r.w, r.h, r.w}; }

// The test Uc8279X4Driver::displayWindow makes before it refreshes only the
// window (FreeInk at the vendored commit): panel x and w multiples of 8, and
// the rectangle inside the panel. Otherwise it does a whole-panel fast
// refresh. The panel x axis is portrait y, so a portrait strip needs its top
// and height on multiples of 8.
constexpr bool driverTakesWindow(const Rect& r) {
  const PanelRect p = toPanel(r);
  return p.w > 0 && p.h > 0 && p.x >= 0 && p.y >= 0 && p.x + p.w <= probe::kPanelW && p.y + p.h <= probe::kPanelH &&
         p.x % 8 == 0 && p.w % 8 == 0;
}

// Layout. The keyboard design puts the cursor line at y 336 to 392 inside a
// 480 x 400 text area under a 56 px title bar.
constexpr int kTitleH = 56;
constexpr Rect kLineRect = {0, 336, kW, 56};
constexpr Rect kHalfLineRect = {0, 336, kW / 2, 56};
constexpr Rect kCellRect = {8, 336, 24, 56};  // one character of the typing line
constexpr Rect kColumnRect = {8, 56, 24, 400};
constexpr Rect kTextAreaRect = {0, 56, kW, 400};
constexpr Rect kLineLowerRect = {0, 340, kW, 56};  // top not on a multiple of 8
constexpr Rect kLineTallRect = {0, 336, kW, 60};   // height not a multiple of 8
constexpr Rect kNoRect = {0, 0, 0, 0};

enum class Refresh : uint8_t {
  Full,       // displayBuffer(FULL_REFRESH)
  Fast,       // displayBuffer(FAST_REFRESH)
  Window,     // displayWindow(toPanel(rect))
  FastAsync,  // displayBufferAsync(FAST_REFRESH), then refreshBusy() and waitRefreshComplete()
};
const char* refreshName(Refresh r);

// What one blocking refresh call cost, measured by the device.
struct Timing {
  uint32_t callMs = 0;    // how long the driver call blocked
  uint32_t doneMs = 0;    // call start to the end of its last long BUSY wait; 0 if there was none
  uint32_t waitMs = 0;    // time in BUSY waits longer than 20 ms (FreeInk's hook threshold), within 2 ms
  uint8_t longWaits = 0;  // how many such waits
  uint16_t polls = 0;     // touch polls made from inside the waits
};

// The device under the probe. The firmware implements it with FreeInk; the
// host tests with a fake panel and a virtual clock.
class Device {
 public:
  virtual ~Device() = default;
  virtual uint32_t now() = 0;
  virtual void log(const char* line) = 0;
  // The panel's 1-bit framebuffer, drawn through probe::Canvas.
  virtual uint8_t* frameBuffer() = 0;
  virtual int widthBytes() = 0;
  // A blocking refresh. `window` is used by Refresh::Window only.
  virtual Timing refresh(Refresh kind, const Rect& window) = 0;
  // FreeInk's async refresh. startAsync() returns how long the call blocked.
  virtual bool asyncSupported() = 0;
  virtual uint32_t startAsync() = 0;
  virtual bool asyncBusy() = 0;
  virtual uint32_t finishAsync() = 0;
  // While on, the device reads touch from inside refresh waits and calls
  // Probe::touchDown from there.
  virtual void setPollDuringRefresh(bool on) = 0;
  // Edges and edge groups seen on the touch controller's interrupt line since
  // boot, counted by an interrupt handler, so they include taps made while the
  // firmware is inside a refresh. Zero where the line is not wired.
  virtual uint32_t intEdges() = 0;
  virtual uint32_t intGroups() = 0;
};

// One case of the timing test.
struct TimingCase {
  const char* name;   // in the log
  const char* label;  // on screen
  Refresh kind;
  Rect rect;  // the part that changes; the window for Refresh::Window
  int reps;   // even, so each case ends with the screen as it began
};
constexpr int kTimingCaseCount = 9;
constexpr int kMaxReps = 6;
extern const TimingCase kTimingCases[kTimingCaseCount];

enum class Screen : uint8_t { Menu, Timing, TimingDone, Typing, Taps, TapsDone };
enum class TapMode : uint8_t {
  Plain,   // line refresh, touch read only between refreshes (the organizer's loop)
  Polled,  // line refresh, touch read inside the refresh's BUSY wait; taps queue
  Full,    // whole-screen fast refresh, touch read only between refreshes
  Async,   // whole-screen fast refresh started async; touch read while it runs
};
const char* screenName(Screen s);
const char* tapModeName(TapMode m);

// The menu's buttons, top to bottom.
constexpr int kMenuCount = 6;
Rect menuButton(int i);

// The typing keyboard. Codes below 0x20 are the function keys.
constexpr char kKeyDelete = 1;
constexpr char kKeyMode = 2;
constexpr char kKeyClean = 3;
struct Key {
  Rect r;
  char code;
};
constexpr int kKeyCount = 10 + 9 + 8 + 3;
Key keyAt(int i);
int keyIndexAt(Point p);  // -1 when no key is under p
constexpr int kLineMaxChars = 17;

constexpr Rect kTapBox = {16, 472, kW - 32, 312};
constexpr uint32_t kTapsIdleMs = 3000;      // a lost-taps run ends this long after its last touch
constexpr uint32_t kTimingStartMs = 2000;   // pause after the timing screen appears
constexpr uint32_t kTimingGapMs = 400;      // pause between timing refreshes
constexpr int kMaxPending = 32;             // presses logged after the refresh they arrived in

class Probe {
 public:
  Probe(Device& device, const char* buildId);

  // Draws the menu with a full refresh.
  void start();
  // A touch-down edge at a portrait point. May come from inside a refresh
  // (Device::setPollDuringRefresh); then it is queued, never drawn.
  void touchDown(Point p);
  void touchUp(uint32_t heldMs);
  // The capacitive pad under the screen: back to the menu from anywhere.
  void bottomButton();
  // Every loop pass, after the touch events of that pass.
  void tick(bool fingerDown);

  // State, for the host tests.
  Screen screen() const { return screen_; }
  TapMode tapMode() const { return mode_; }
  uint32_t handled() const { return handled_; }
  uint32_t seen() const { return seen_; }
  uint32_t seenDuringRefresh() const { return seenDuring_; }
  uint32_t ignored() const { return ignored_; }
  uint32_t tapRefreshes() const { return tapRefreshes_; }
  uint32_t updatesSinceFull() const { return updatesSinceFull_; }
  const char* typedText() const { return text_; }
  bool typingFast() const { return typingFast_; }
  bool asyncPending() const { return asyncPending_; }

 private:
  void enter(Screen s, const char* why);
  Timing show(Refresh kind, const Rect& window, const char* why, const char* extra = "");
  void flushPending();

  void drawMenu();
  void drawTiming();
  void drawTimingDone();
  void drawTyping();
  void drawTypingLine();
  void drawTaps();
  void drawTapsCounter();
  void drawTapsDone();

  void menuTap(Point p);
  void timingStep();
  void typingTap(Point p);
  void tapsPress(Point p, uint32_t now, bool during);
  void tapsRefresh();
  void kickAsync();
  void finishAsyncRefresh(uint32_t now);
  void finishTaps();
  void logPress(Point p, uint32_t t, bool during, const char* result);

  Device& d_;
  const char* buildId_;
  Screen screen_ = Screen::Menu;
  bool armed_ = false;
  bool inRefresh_ = false;
  bool pendingMenu_ = false;
  uint32_t refreshCount_ = 0;
  uint32_t pressCount_ = 0;

  struct Pending {
    Point p;
    uint32_t t;
  };
  Pending pending_[kMaxPending] = {};
  int pendingCount_ = 0;
  uint32_t pendingDropped_ = 0;

  // Timing test.
  int caseIdx_ = 0;
  int rep_ = 0;
  uint32_t nextStepAt_ = 0;
  Timing results_[kTimingCaseCount][kMaxReps] = {};

  // Typing test.
  char text_[kLineMaxChars + 1] = {};
  int len_ = 0;
  bool typingFast_ = false;
  uint32_t updatesSinceFull_ = 0;

  // Lost-taps test.
  TapMode mode_ = TapMode::Plain;
  uint32_t seen_ = 0, seenDuring_ = 0, handled_ = 0, ignored_ = 0, queued_ = 0, tapRefreshes_ = 0;
  bool anyPress_ = false;
  uint32_t firstPressAt_ = 0, lastPressAt_ = 0;
  uint32_t intEdges0_ = 0, intGroups0_ = 0, intEdges_ = 0, intGroups_ = 0;
  bool asyncPending_ = false, asyncDirty_ = false;
  uint32_t asyncStartedAt_ = 0, asyncStartMs_ = 0;
};

// Draws text at a portrait point with the probe's 5x7 font and counts any
// string that would run past the screen's right edge (for the host tests).
void drawText(probe::Canvas& c, const char* s, int x, int y, int scale, bool black = true);
// Greedy word wrap within maxW. Returns the y below the last line.
int drawWrapped(probe::Canvas& c, const char* s, int x, int y, int maxW, int scale, int pitch);
int textOverflows();

}  // namespace rprobe
