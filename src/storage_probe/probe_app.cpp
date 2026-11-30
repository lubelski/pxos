#include "probe_app.h"

#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../probe/render.h"

namespace sprobe {

namespace {

constexpr int kW = probe::kPortraitW;
constexpr int kMargin = 16;
constexpr int kTitleH = 56;
constexpr int kLineTop = 68;
constexpr int kLinePitch = 22;
constexpr int kButtonTop = 380;
constexpr int kButtonH = 62;
constexpr int kButtonPitch = 70;

int gOverflows = 0;

// The status lines, built with printf formats.
struct Lines {
  static constexpr int kMax = 14;
  char text[kMax][48] = {};
  int n = 0;
  void operator()(const char* fmt, ...) __attribute__((format(printf, 2, 3))) {
    if (n >= kMax) return;
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(text[n++], sizeof(text[0]), fmt, ap);
    va_end(ap);
  }
};

const char* volName(int vol) { return vol == kVolLfs ? "lfs" : "card"; }

// "1.9 GB"
void bytesText(uint64_t b, char* out, size_t len) { storage::formatBytes(b, out, len); }

void timeText(const RtcTime& t, char* out, size_t len) {
  std::snprintf(out, len, "%04d-%02d-%02d %02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

}  // namespace

void drawText(uint8_t* fb, int widthBytes, const char* s, int x, int y, int scale, bool black) {
  char up[96];
  size_t i = 0;
  for (; s[i] && i + 1 < sizeof(up); ++i) up[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[i])));
  up[i] = '\0';
  if (x + probe::Canvas::textWidth(up, scale) > kW) ++gOverflows;
  probe::Canvas c(fb, widthBytes);
  c.text(up, x, y, scale, black);
}

int textOverflows() { return gOverflows; }

Rect buttonRect(int i) { return {kMargin, kButtonTop + i * kButtonPitch, kW - 2 * kMargin, kButtonH}; }

Probe::Probe(Device& d, const char* buildId, const BusInfo& bus, const RtcTime& buildTime)
    : d_(d), build_(buildId), bus_(bus), buildTime_(buildTime) {}

// ---- Boot ----------------------------------------------------------------------

void Probe::boot() {
  const ScratchState sc = d_.scratch();
  logf(d_, "sprobe: boot build=\"%s\" reset=%s scratch_offset=0x%06lx scratch_size=0x%06lx scratch=%s reason=%s", build_,
       d_.resetReason(), static_cast<unsigned long>(kScratchOffset), static_cast<unsigned long>(kScratchSize),
       sc.allowed ? "allowed" : "refused", sc.allowed ? "none" : sc.reason);

  // Mount both, never format: a failed mount after a reset is a finding.
  if (sc.allowed) d_.lfs().mount();
  d_.card().mount();
  for (int vol = 0; vol < 2; ++vol) {
    Volume& v = vol == kVolLfs ? d_.lfs() : d_.card();
    uint64_t used = 0, total = 0;
    const bool m = v.mounted() && v.space(used, total);
    logf(d_, "sprobe: volume vol=%s mounted=%d used_kb=%llu total_kb=%llu err=%d", volName(vol), v.mounted() ? 1 : 0,
         static_cast<unsigned long long>(m ? used / 1024 : 0), static_cast<unsigned long long>(m ? total / 1024 : 0),
         v.mounted() ? 0 : v.lastError());
  }

  clockBoot();

  // A crash test has run when its committed counter exists.
  uint32_t seq = 0;
  if (d_.nvsGet("seq", seq)) {
    committed_ = seq;
    uint32_t armed = 0, boots = 0;
    armed_ = d_.nvsGet("armed", armed) && armed == 1;
    d_.nvsGet("boots", boots);
    boots_ = boots + 1;
    d_.nvsSet("boots", boots_);
    logf(d_, "sprobe: crash boot boot=%lu committed=%lu armed=%d reset=%s", static_cast<unsigned long>(boots_),
         static_cast<unsigned long>(committed_), armed_ ? 1 : 0, d_.resetReason());
    crashCheck("boot");
  }
  show(true);
}

// ---- Input ---------------------------------------------------------------------

void Probe::tap(Point p) {
  for (int i = 0; i < kButtonCount; ++i) {
    if (!buttonRect(i).contains(p)) continue;
    logf(d_, "sprobe: tap button=%d x=%d y=%d", i, p.x, p.y);
    act(static_cast<Action>(i));
    return;
  }
}

void Probe::bottomButton() {
  d_.log("sprobe: bottom redraw");
  show(true);
}

void Probe::act(Action a) {
  switch (a) {
    case Action::TimeLfs:
      timeVolume(kVolLfs, 0);
      break;
    case Action::TimeCard:
      timeVolume(kVolCard, 0);
      break;
    case Action::Crash:
      if (armed_) {
        crashStop();
      } else {
        crashStart();
      }
      break;
    case Action::CheckNow:
      crashCheck("request");
      show(false);
      break;
    case Action::SetClock:
      clockSet(buildTime_, "build");
      show(false);
      break;
    case Action::Restart:
      clockRestart();
      break;
  }
}

void Probe::command(const char* line) {
  char copy[96];
  std::snprintf(copy, sizeof(copy), "%s", line);
  char* tok[4] = {};
  int n = 0;
  for (char* s = std::strtok(copy, " \t\r\n"); s && n < 4; s = std::strtok(nullptr, " \t\r\n")) tok[n++] = s;
  if (n == 0) return;
  auto is = [&](int i, const char* w) { return i < n && std::strcmp(tok[i], w) == 0; };
  logf(d_, "sprobe: command line=\"%s\"", line);

  if (is(0, "help")) {
    d_.log("sprobe: help timing lfs|card|all [100|500|1000]; crash start|stop|check|report|clear; clock read|set build|set "
           "YYYY-MM-DD HH:MM:SS|restart; restart; lfs format; status");
  } else if (is(0, "timing") && n >= 2) {
    int only = 0;
    if (n >= 3) {
      only = std::atoi(tok[2]);
      bool known = false;
      for (int s : kTimingSizes) known = known || s == only;
      if (!known) {
        logf(d_, "sprobe: command ok=0 reason=size_not_100_500_1000");
        return;
      }
    }
    if (is(1, "lfs") || is(1, "all")) timeVolume(kVolLfs, only);
    if (is(1, "card") || is(1, "all")) timeVolume(kVolCard, only);
    if (!is(1, "lfs") && !is(1, "card") && !is(1, "all")) d_.log("sprobe: command ok=0 reason=volume_not_lfs_card_all");
  } else if (is(0, "crash") && n >= 2) {
    if (is(1, "start")) {
      crashStart();
    } else if (is(1, "stop")) {
      crashStop();
    } else if (is(1, "check")) {
      crashCheck("request");
      show(false);
    } else if (is(1, "clear")) {
      crashClear();
    } else if (is(1, "report")) {
      crashReport();
    } else {
      d_.log("sprobe: command ok=0 reason=unknown");
    }
  } else if (is(0, "clock") && n >= 2) {
    if (is(1, "read")) {
      clockRead("request");
    } else if (is(1, "set") && is(2, "build")) {
      clockSet(buildTime_, "build");
      show(false);
    } else if (is(1, "set") && n == 4) {
      char when[24];
      std::snprintf(when, sizeof(when), "%s %s", tok[2], tok[3]);
      RtcTime t;
      if (!parseRtcTime(when, t)) {
        d_.log("sprobe: clock set ok=0 reason=bad_time");
        return;
      }
      clockSet(t, "serial");
      show(false);
    } else if (is(1, "restart")) {
      clockRestart();
    } else {
      d_.log("sprobe: command ok=0 reason=unknown");
    }
  } else if (is(0, "restart")) {
    clockRestart();
  } else if (is(0, "lfs") && is(1, "format")) {
    if (armed_) {
      d_.log("sprobe: lfs format ok=0 reason=crash_test_running");
      return;
    }
    if (d_.scratch().allowed) {
      d_.formatLfs();
      d_.lfs().mount();
    } else {
      logf(d_, "sprobe: lfs format ok=0 reason=%s", d_.scratch().reason);
    }
    show(false);
  } else if (is(0, "status")) {
    logf(d_, "sprobe: status crash=%d committed=%lu boots=%lu saves=%lu lfs=%d card=%d clock=%d", armed_ ? 1 : 0,
         static_cast<unsigned long>(committed_), static_cast<unsigned long>(boots_), static_cast<unsigned long>(saves_),
         d_.lfs().mounted() ? 1 : 0, d_.card().mounted() ? 1 : 0, clockFound_ ? 1 : 0);
  } else {
    d_.log("sprobe: command ok=0 reason=unknown");
  }
}

void Probe::tick() {
  if (armed_ && !crashFailed_) crashSave();
  const uint32_t now = d_.nowMs();
  if (now - lastAliveMs_ >= kAliveMs) {
    lastAliveMs_ = now;
    char when[24] = "none";
    if (clockFound_) {
      RtcRead r;
      uint8_t regs[kRtcRegisterCount];
      if (readClock(r, regs) && r.valid) formatRtcTime(r.time, when, sizeof(when));
    }
    logf(d_, "sprobe: alive t=%lu rtc=%s crash=%d committed=%lu saves=%lu", static_cast<unsigned long>(now), when,
         armed_ ? 1 : 0, static_cast<unsigned long>(committed_), static_cast<unsigned long>(saves_));
  }
}

// ---- Volumes and timing --------------------------------------------------------

bool Probe::ensureLfs() {
  const ScratchState sc = d_.scratch();
  if (!sc.allowed) {
    logf(d_, "sprobe: lfs ok=0 reason=%s", sc.reason);
    return false;
  }
  Volume& v = d_.lfs();
  if (v.mounted() || v.mount()) return true;
  // The scratch area holds no littlefs yet (the first run finds the stock
  // image's bytes there). Formatting it is what the probe is allowed to do.
  d_.log("sprobe: lfs mount=failed, formatting the scratch area");
  if (!d_.formatLfs()) return false;
  return v.mount();
}

bool Probe::ensureCard() {
  Volume& v = d_.card();
  return v.mounted() || v.mount();
}

void Probe::timeVolume(int vol, int onlyN) {
  if (armed_) {
    d_.log("sprobe: timing ok=0 reason=crash_test_running");
    return;
  }
  const bool ok = vol == kVolLfs ? ensureLfs() : ensureCard();
  if (!ok) {
    logf(d_, "sprobe: timing vol=%s ok=0 reason=not_mounted", volName(vol));
    show(false);
    return;
  }
  drawRunning(vol == kVolLfs ? "TIMING LITTLEFS" : "TIMING THE CARD", "100, 500, 1000 FILES");
  Volume& v = vol == kVolLfs ? d_.lfs() : d_.card();
  for (int i = 0; i < kTimingSizeCount; ++i) {
    if (onlyN != 0 && kTimingSizes[i] != onlyN) continue;
    timing_[vol][i] = sprobe::runTiming(v, kTimingSizes[i], d_, buf_);
    if (!v.mounted()) break;  // a failed remount: nothing more to time
  }
  show(false);
}

// ---- Crash test ----------------------------------------------------------------

void Probe::crashStart() {
  if (!ensureLfs() || !ensureCard()) {
    logf(d_, "sprobe: crash start ok=0 reason=%s", d_.lfs().mounted() ? "no_card" : "no_lfs");
    show(false);
    return;
  }
  bool ok = true;
  for (Volume* v : {&d_.lfs(), &d_.card()}) ok = clearCrashDir(*v) && v->makeDir(kCrashDir) && ok;
  ok = d_.nvsSet("seq", 0) && d_.nvsSet("boots", 0) && d_.nvsSet("armed", 1) && ok;
  committed_ = 0;
  boots_ = 0;
  saves_ = 0;
  crashFailed_ = !ok;
  armed_ = ok;
  checked_ = false;
  logf(d_, "sprobe: crash start ok=%d records=%d", ok ? 1 : 0, kCrashRecords);
  show(false);
}

void Probe::crashStop() {
  armed_ = false;
  d_.nvsSet("armed", 0);
  logf(d_, "sprobe: crash stop committed=%lu boots=%lu saves=%lu", static_cast<unsigned long>(committed_),
       static_cast<unsigned long>(boots_), static_cast<unsigned long>(saves_));
  show(false);
}

void Probe::crashClear() {
  armed_ = false;
  d_.nvsErase("seq");
  d_.nvsErase("armed");
  d_.nvsErase("boots");
  bool ok = true;
  for (Volume* v : {&d_.lfs(), &d_.card()})
    if (v->mounted()) ok = clearCrashDir(*v) && ok;
  committed_ = boots_ = saves_ = 0;
  checked_ = false;
  logf(d_, "sprobe: crash clear ok=%d", ok ? 1 : 0);
  show(false);
}

namespace {
bool readSectorThunk(void* ctx, uint32_t lba, uint8_t* out) { return static_cast<Device*>(ctx)->readCardSector(lba, out); }
}  // namespace

void Probe::crashCheck(const char* why) {
  logf(d_, "sprobe: crash checking why=%s committed=%lu", why, static_cast<unsigned long>(committed_));
  // The card's allocation first, before anything on it is written.
  if (d_.card().mounted()) {
    fat_ = checkFat(readSectorThunk, &d_, d_);
    logFatReport(fat_, d_);
  } else {
    fat_ = FatReport{};
    fat_.result = "no_card";
    d_.log("sprobe: fat check result=no_card");
  }
  for (int vol = 0; vol < 2; ++vol) {
    Volume& v = vol == kVolLfs ? d_.lfs() : d_.card();
    checks_[vol] = checkCrash(v, committed_, d_, buf_);
    logCrashCheck(checks_[vol], volName(vol), d_);
  }
  checked_ = true;
  // Put both back to the committed state so the loop can go on.
  for (int vol = 0; vol < 2; ++vol) {
    Volume& v = vol == kVolLfs ? d_.lfs() : d_.card();
    if (v.mounted()) repairCrash(v, checks_[vol], d_, buf_);
  }
}

void Probe::crashReport() {
  logf(d_, "sprobe: crash report boot=%lu checked=%d armed=%d committed=%lu saves=%lu reset=%s",
       static_cast<unsigned long>(boots_), checked_ ? 1 : 0, armed_ ? 1 : 0, static_cast<unsigned long>(committed_),
       static_cast<unsigned long>(saves_), d_.resetReason());
  if (!checked_) return;
  logFatReport(fat_, d_);
  for (int vol = 0; vol < 2; ++vol) logCrashCheck(checks_[vol], volName(vol), d_);
  d_.log("sprobe: crash report end");
}

void Probe::crashSave() {
  const uint32_t n = committed_ + 1;
  char id[8];
  crashRecordId(static_cast<int>(n % kCrashRecords), id);
  const uint64_t t0 = d_.nowUs();
  const SaveResult l = saveRecord(d_.lfs(), kCrashDir, id, n, buf_);
  const uint64_t t1 = d_.nowUs();
  const SaveResult c = l.ok ? saveRecord(d_.card(), kCrashDir, id, n, buf_) : SaveResult{};
  const uint64_t t2 = d_.nowUs();
  if (!l.ok || !c.ok) {
    crashFailed_ = true;
    logf(d_, "sprobe: crash save n=%lu id=%s ok=0 vol=%s step=%s err=%d", static_cast<unsigned long>(n), id,
         l.ok ? "card" : "lfs", l.ok ? c.failed : l.failed, l.ok ? d_.card().lastError() : d_.lfs().lastError());
    show(false);
    return;
  }
  const bool committed = d_.nvsSet("seq", n);
  const uint64_t t3 = d_.nowUs();
  if (!committed) {
    crashFailed_ = true;
    logf(d_, "sprobe: crash save n=%lu id=%s ok=0 step=commit", static_cast<unsigned long>(n), id);
    return;
  }
  committed_ = n;
  ++saves_;
  logf(d_, "sprobe: crash save n=%lu id=%s lfs_us=%lu card_us=%lu commit_us=%lu", static_cast<unsigned long>(n), id,
       static_cast<unsigned long>(t1 - t0), static_cast<unsigned long>(t2 - t1), static_cast<unsigned long>(t3 - t2));
}

// ---- Clock ---------------------------------------------------------------------

bool Probe::readClock(RtcRead& r, uint8_t regs[kRtcRegisterCount]) {
  if (!d_.i2cRead(bus_.rtcAddr, 0x00, regs, kRtcRegisterCount)) return false;
  r = decodeRtc(regs);
  return true;
}

void Probe::clockBoot() {
  // Which addresses answer on the shared bus.
  char found[160] = "";
  int count = 0;
  for (uint8_t a = 0x08; a <= 0x77; ++a) {
    if (!d_.i2cProbe(a)) continue;
    const char* name = i2cDeviceName(a, bus_.touchAddr, bus_.touchAlt, bus_.rtcAddr, bus_.gaugeAddr);
    char item[24];
    std::snprintf(item, sizeof(item), "%s0x%02X:%s", count ? "," : "", a, name ? name : "unknown");
    std::strncat(found, item, sizeof(found) - std::strlen(found) - 1);
    ++count;
  }
  logf(d_, "sprobe: i2c scan sda=%d scl=%d count=%d found=%s", bus_.sda, bus_.scl, count, count ? found : "none");
  const bool conflict = bus_.rtcAddr == bus_.touchAddr || bus_.rtcAddr == bus_.touchAlt || bus_.rtcAddr == bus_.gaugeAddr;
  logf(d_, "sprobe: i2c addresses rtc=0x%02X touch=0x%02X touch_alt=0x%02X gauge=0x%02X conflict=%d", bus_.rtcAddr,
       bus_.touchAddr, bus_.touchAlt, bus_.gaugeAddr, conflict ? 1 : 0);

  clockFound_ = bus_.rtcAddr != 0 && d_.i2cProbe(bus_.rtcAddr);
  clockRead("boot");

  // A restart from "Restart, check clock" left the time it read just before.
  uint32_t before = 0;
  if (d_.nvsGet("clk_rst", before)) {
    d_.nvsErase("clk_rst");
    if (clockFound_ && clock_.valid) {
      resetChecked_ = true;
      resetGap_ = secondsSince2000(clock_.time) - static_cast<int64_t>(before);
      const bool kept = resetGap_ >= 0 && resetGap_ <= kResetGapMaxS && !clock_.voltageLow && !clock_.stopped;
      char a[24], b[24];
      formatRtcTime(fromSecondsSince2000(before), a, sizeof(a));
      formatRtcTime(clock_.time, b, sizeof(b));
      logf(d_, "sprobe: clock reset_check before=%s after=%s gap_s=%lld kept=%d reset=%s", a, b,
           static_cast<long long>(resetGap_), kept ? 1 : 0, d_.resetReason());
    } else {
      d_.log("sprobe: clock reset_check ok=0 reason=no_clock_reading");
    }
  }
}

void Probe::clockRead(const char* why) {
  if (!clockFound_) {
    logf(d_, "sprobe: clock read why=%s found=0 addr=0x%02X", why, bus_.rtcAddr);
    return;
  }
  uint8_t regs[kRtcRegisterCount] = {};
  RtcRead r;
  if (!readClock(r, regs)) {
    logf(d_, "sprobe: clock read why=%s found=1 ok=0 reason=i2c", why);
    return;
  }
  clock_ = r;
  char hex[kRtcRegisterCount * 2 + 1];
  for (int i = 0; i < kRtcRegisterCount; ++i) std::snprintf(hex + 2 * i, 3, "%02x", regs[i]);
  char when[24];
  formatRtcTime(r.time, when, sizeof(when));
  logf(d_, "sprobe: clock read why=%s found=1 ok=1 valid=%d time=%s vl=%d stop=%d century=%d weekday=%d regs=%s t=%lu",
       why, r.valid ? 1 : 0, when, r.voltageLow ? 1 : 0, r.stopped ? 1 : 0, r.century ? 1 : 0, r.time.weekday, hex,
       static_cast<unsigned long>(d_.nowMs()));
}

void Probe::clockSet(const RtcTime& t, const char* source) {
  char when[24];
  formatRtcTime(t, when, sizeof(when));
  if (!clockFound_) {
    logf(d_, "sprobe: clock set ok=0 reason=not_found to=%s", when);
    return;
  }
  uint8_t regs[kRtcRegisterCount];
  RtcRead before;
  bool ok = readClock(before, regs);
  // Start the clock if it was stopped or in test mode; leave the alarm,
  // timer and interrupt settings in control/status 2 alone.
  if (ok && (regs[0] & (kRtcStopBit | 0x08))) {
    const uint8_t c1 = static_cast<uint8_t>(regs[0] & ~(kRtcStopBit | 0x08));
    ok = d_.i2cWrite(bus_.rtcAddr, 0x00, &c1, 1);
  }
  uint8_t out[7];
  encodeRtcTime(t, out);
  ok = ok && d_.i2cWrite(bus_.rtcAddr, kRtcTimeRegister, out, sizeof(out));
  RtcRead after;
  ok = ok && readClock(after, regs);
  if (ok) clock_ = after;
  char back[24] = "none";
  if (ok) formatRtcTime(after.time, back, sizeof(back));
  const bool matches = ok && after.valid && secondsSince2000(after.time) - secondsSince2000(t) >= 0 &&
                       secondsSince2000(after.time) - secondsSince2000(t) <= 2;
  if (matches) d_.nvsSet("clk_set", static_cast<uint32_t>(secondsSince2000(t)));
  logf(d_, "sprobe: clock set ok=%d source=%s to=%s readback=%s vl=%d stop=%d", matches ? 1 : 0, source, when, back,
       ok && after.voltageLow ? 1 : 0, ok && after.stopped ? 1 : 0);
}

void Probe::clockRestart() {
  RtcRead r;
  uint8_t regs[kRtcRegisterCount];
  if (clockFound_ && readClock(r, regs) && r.valid) {
    d_.nvsSet("clk_rst", static_cast<uint32_t>(secondsSince2000(r.time)));
    char when[24];
    formatRtcTime(r.time, when, sizeof(when));
    logf(d_, "sprobe: clock restart before=%s t=%lu", when, static_cast<unsigned long>(d_.nowMs()));
  } else {
    d_.log("sprobe: clock restart before=none (no valid clock reading)");
  }
  d_.restart();
}

// ---- Screen --------------------------------------------------------------------

void Probe::show(bool full) {
  draw();
  d_.refresh(full);
}

void Probe::drawRunning(const char* what, const char* detail) {
  uint8_t* fb = d_.frameBuffer();
  const int wb = d_.widthBytes();
  probe::Canvas c(fb, wb);
  c.clear();
  c.fillRect({0, 0, kW, kTitleH}, true);
  drawText(fb, wb, "STORAGE PROBE", kMargin, (kTitleH - 21) / 2, 3, false);
  drawText(fb, wb, "RUNNING", (kW - probe::Canvas::textWidth("RUNNING", 6)) / 2, 280, 6);
  drawText(fb, wb, what, (kW - probe::Canvas::textWidth(what, 3)) / 2, 360, 3);
  drawText(fb, wb, detail, (kW - probe::Canvas::textWidth(detail, 2)) / 2, 400, 2);
  const char* hint = "RESULTS GO TO THE SERIAL LOG";
  drawText(fb, wb, hint, (kW - probe::Canvas::textWidth(hint, 2)) / 2, 440, 2);
  d_.refresh(false);
}

void Probe::draw() {
  uint8_t* fb = d_.frameBuffer();
  const int wb = d_.widthBytes();
  probe::Canvas c(fb, wb);
  c.clear();
  c.fillRect({0, 0, kW, kTitleH}, true);
  drawText(fb, wb, "STORAGE PROBE", kMargin, (kTitleH - 21) / 2, 3, false);
  drawText(fb, wb, build_, kW - kMargin - probe::Canvas::textWidth(build_, 2), (kTitleH - 14) / 2, 2, false);

  Lines lines;
  auto& add = lines;

  const ScratchState sc = d_.scratch();
  if (sc.allowed) {
    add("SCRATCH 0X%06lX-0X%06lX (%lu MB)", static_cast<unsigned long>(kScratchOffset),
        static_cast<unsigned long>(kScratchEnd), static_cast<unsigned long>(kScratchSize >> 20));
  } else {
    add("SCRATCH OFF: %s", sc.reason);
  }

  uint64_t used = 0, total = 0;
  char a[16], b[16];
  if (d_.lfs().mounted() && d_.lfs().space(used, total)) {
    bytesText(used, a, sizeof(a));
    bytesText(total, b, sizeof(b));
    add("LFS: %s USED OF %s", a, b);
  } else {
    add("LFS: NOT MOUNTED");
  }

  const storage::CardStatus& cs = d_.cardStatus();
  if (cs.mounted) {
    bytesText(cs.sizeBytes, a, sizeof(a));
    bytesText(cs.freeBytes, b, sizeof(b));
    add("CARD: %s, %s, %s FREE", storage::fsTypeName(cs.fs), a, b);
  } else if (!cs.present) {
    add("CARD: NONE");
  } else {
    add("CARD: NOT USABLE (%s)", cs.reason);
  }

  if (!clockFound_) {
    add("CLOCK: NONE AT 0X%02X", bus_.rtcAddr);
  } else if (!clock_.valid) {
    add("CLOCK: AT 0X%02X, NO VALID TIME", bus_.rtcAddr);
  } else {
    char when[24];
    timeText(clock_.time, when, sizeof(when));
    add("CLOCK: %s%s%s", when, clock_.voltageLow ? " VL" : "", clock_.stopped ? " STOP" : "");
  }
  if (resetChecked_) {
    const bool kept = resetGap_ >= 0 && resetGap_ <= kResetGapMaxS;
    add("RESET: CLOCK %s, %+lld S", kept ? "KEPT" : "LOST", static_cast<long long>(resetGap_));
  } else {
    add("RESET: NOT CHECKED");
  }

  if (armed_ || committed_ > 0 || boots_ > 0) {
    add("CRASH: %s, SAVE %lu, BOOT %lu", crashFailed_ ? "FAILED" : armed_ ? "ON" : "OFF",
        static_cast<unsigned long>(committed_), static_cast<unsigned long>(boots_));
  } else {
    add("CRASH: NOT STARTED");
  }
  if (checked_) {
    add("CHECK: LFS %s, CARD %s", verdictName(checks_[kVolLfs].verdict), verdictName(checks_[kVolCard].verdict));
    if (std::strcmp(fat_.result, "ok") == 0) {
      add("FAT: LOST %lu, CROSS %lu, BAD %lu", static_cast<unsigned long>(fat_.lost),
          static_cast<unsigned long>(fat_.crossLinked), static_cast<unsigned long>(fat_.badChains + fat_.sizeMismatch));
    } else {
      add("FAT: %s", fat_.result);
    }
  } else {
    add("CHECK: NONE YET");
    add("FAT: NOT CHECKED");
  }

  for (int vol = 0; vol < 2; ++vol) {
    for (int i = 0; i < kTimingSizeCount; ++i) {
      const TimingSummary& t = timing_[vol][i];
      const char* v = vol == kVolLfs ? "LFS " : "CARD";
      if (!t.ran) {
        add("%s %4d: NOT RUN", v, kTimingSizes[i]);
      } else if (!t.ok) {
        add("%s %4d: FAILED (%s)", v, kTimingSizes[i], t.failedStep);
      } else {
        add("%s %4d: MAKE %lu SCAN %lu MS", v, kTimingSizes[i], static_cast<unsigned long>(t.createMs),
            static_cast<unsigned long>(t.scanMs));
      }
    }
  }

  for (int i = 0; i < lines.n; ++i) {
    for (char* p = lines.text[i]; *p; ++p)
      if (*p == '_') *p = ' ';  // the font has no underscore
    drawText(fb, wb, lines.text[i], kMargin, kLineTop + i * kLinePitch, 2);
  }

  const char* labels[kButtonCount] = {"TIME LITTLEFS", "TIME THE CARD", armed_ ? "CRASH TEST: STOP" : "CRASH TEST: START",
                                      "CHECK SAVES NOW", "SET CLOCK", "RESTART, CHECK CLOCK"};
  for (int i = 0; i < kButtonCount; ++i) {
    const Rect r = buttonRect(i);
    c.strokeRect(r, 3, true);
    drawText(fb, wb, labels[i], r.x + (r.w - probe::Canvas::textWidth(labels[i], 3)) / 2, r.y + (r.h - 21) / 2, 3);
  }
}

}  // namespace sprobe
