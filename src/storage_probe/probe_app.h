// Storage and clock probe: the status screen, the touch and serial commands,
// and what runs at boot. Pure C++ with no Arduino or SDK headers, so the host
// tests in test/host/ drive exactly this code. The device side is
// storage_probe_main.cpp, which implements Device.
//
// It measures three things for the storage design (docs/storage-probe.md):
//   1. How long creating and cold-scanning 100, 500 and 1,000 small record
//      files takes, on littlefs in internal flash and on the card's FAT.
//   2. What a reset in the middle of a save leaves on each: the crash test
//      saves records in a loop, and every boot checks both volumes.
//   3. Whether the board's clock chip answers, can be set, and keeps time
//      across a reset.
//
// Every log line starts with "sprobe: " and uses key=value.
#pragma once

#include <cstddef>
#include <cstdint>

#include "../probe/geometry.h"
#include "../storage/card.h"
#include "fat_check.h"
#include "records.h"
#include "rtc.h"
#include "store_tests.h"

namespace sprobe {

using probe::Point;
using probe::Rect;

// ---- Flash ---------------------------------------------------------------------
//
// The probe runs from app1, like the organizer. Its littlefs scratch area is
// the last 6 MiB of app0, the stock firmware's slot, mounted by offset and
// size, not through the partition table. The partition table, bootloader,
// otadata, NVS layout, app1 and the organizer's littlefs partition are never
// written by it. The first ~1.9 MB of app0 are left alone too, so the start
// of the stock image survives, but the stock app will not boot once the
// probe has used the scratch area (its image's hash covers all of it).
constexpr uint32_t kApp0Offset = 0x10000;
constexpr uint32_t kApp0Size = 0x7E0000;
constexpr uint32_t kApp1Offset = 0x7F0000;
constexpr uint32_t kScratchSize = 0x600000;                           // 6 MiB, 1536 blocks of 4 KB
constexpr uint32_t kScratchOffset = kApp0Offset + kApp0Size - kScratchSize;  // 0x1F0000
constexpr uint32_t kScratchEnd = kScratchOffset + kScratchSize;            // 0x7F0000, exclusive
static_assert(kScratchOffset == 0x1F0000, "scratch area moved: update docs/storage-probe.md");
static_assert(kScratchEnd == kApp1Offset, "the scratch area must end where app1 starts");
static_assert(kScratchOffset % 4096 == 0 && kScratchSize % 4096 == 0, "scratch area must be 4 KB aligned");
static_assert(kScratchOffset >= kApp0Offset && kScratchEnd <= kApp0Offset + kApp0Size,
              "the scratch area must lie inside app0");

struct ScratchState {
  bool allowed = false;     // the device checked that it runs from app1 and app0 is where expected
  const char* reason = "";  // why not, when not
};

// The I2C bus the clock chip shares with touch and the fuel gauge.
struct BusInfo {
  int sda = -1, scl = -1;
  uint8_t rtcAddr = 0, touchAddr = 0, touchAlt = 0, gaugeAddr = 0;
};

class Device : public Env {
 public:
  virtual uint32_t nowMs() = 0;
  // The panel's 1-bit framebuffer, drawn through probe::Canvas.
  virtual uint8_t* frameBuffer() = 0;
  virtual int widthBytes() = 0;
  virtual void refresh(bool full) = 0;

  virtual Volume& lfs() = 0;
  virtual Volume& card() = 0;
  virtual ScratchState scratch() = 0;
  // Unmounts the scratch area, erases it and makes an empty littlefs there.
  // Only ever the scratch range. Logs "sprobe: lfs format".
  virtual bool formatLfs() = 0;
  // The card's last check, as the organizer's Storage panel shows it.
  virtual const storage::CardStatus& cardStatus() = 0;
  // One raw 512-byte sector of the card, for the FAT check.
  virtual bool readCardSector(uint32_t lba, uint8_t* out) = 0;

  // A few numbers that survive a reset (NVS, namespace "sprobe").
  virtual bool nvsGet(const char* key, uint32_t& value) = 0;
  virtual bool nvsSet(const char* key, uint32_t value) = 0;
  virtual void nvsErase(const char* key) = 0;

  virtual bool i2cProbe(uint8_t addr) = 0;
  virtual bool i2cRead(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) = 0;
  virtual bool i2cWrite(uint8_t addr, uint8_t reg, const uint8_t* buf, size_t n) = 0;

  virtual const char* resetReason() = 0;
  // A software reset. Does not return on the device.
  virtual void restart() = 0;
};

// The screen's buttons, top to bottom.
enum class Action : uint8_t { TimeLfs, TimeCard, Crash, CheckNow, SetClock, Restart };
constexpr int kButtonCount = 6;
Rect buttonRect(int i);

constexpr int kVolLfs = 0;
constexpr int kVolCard = 1;
constexpr uint32_t kAliveMs = 10000;
// A reset check passes when the clock moved forward by at most this much
// across the restart.
constexpr int64_t kResetGapMaxS = 30;

class Probe {
 public:
  Probe(Device& d, const char* buildId, const BusInfo& bus, const RtcTime& buildTime);

  // Mounts both volumes (never formats), checks the clock, checks the crash
  // test's records if a crash test has run, and draws the screen.
  void boot();
  void tap(Point p);
  // The pad under the screen: redraw with a full refresh.
  void bottomButton();
  // One line from the serial port; "help" lists them.
  void command(const char* line);
  // Every loop pass: one save while the crash test runs, and the alive line.
  void tick();

  // State, for the host tests.
  bool crashArmed() const { return armed_; }
  uint32_t committed() const { return committed_; }
  uint32_t crashBoots() const { return boots_; }
  const TimingSummary& timing(int vol, int sizeIdx) const { return timing_[vol][sizeIdx]; }
  const CrashCheck& lastCheck(int vol) const { return checks_[vol]; }
  const FatReport& lastFat() const { return fat_; }
  bool clockFound() const { return clockFound_; }
  const RtcRead& lastClock() const { return clock_; }
  int resetGapS() const { return static_cast<int>(resetGap_); }
  bool resetChecked() const { return resetChecked_; }

 private:
  void act(Action a);
  void show(bool full);
  void draw();
  void drawRunning(const char* what, const char* detail);

  bool ensureLfs();
  bool ensureCard();
  void timeVolume(int vol, int onlyN);

  void crashStart();
  void crashStop();
  void crashClear();
  void crashCheck(const char* why);
  // Logs the last check again, for a host that connected after the boot lines.
  void crashReport();
  void crashSave();

  void clockBoot();
  bool readClock(RtcRead& r, uint8_t regs[kRtcRegisterCount]);
  void clockRead(const char* why);
  void clockSet(const RtcTime& t, const char* source);
  void clockRestart();

  Device& d_;
  const char* build_;
  BusInfo bus_;
  RtcTime buildTime_;
  uint8_t buf_[kRecordMax] = {};

  TimingSummary timing_[2][kTimingSizeCount];
  CrashCheck checks_[2];
  bool checked_ = false;
  FatReport fat_;
  bool armed_ = false;
  uint32_t committed_ = 0;
  uint32_t boots_ = 0;
  uint32_t saves_ = 0;  // this boot
  bool crashFailed_ = false;

  bool clockFound_ = false;
  RtcRead clock_;
  bool resetChecked_ = false;
  int64_t resetGap_ = 0;
  uint32_t lastAliveMs_ = 0;
};

// Draws text in upper case at a portrait point with the probe's 5x7 font,
// counting any string that would run past the right edge (for the host
// tests).
void drawText(uint8_t* fb, int widthBytes, const char* s, int x, int y, int scale, bool black = true);
int textOverflows();

}  // namespace sprobe
