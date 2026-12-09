// Host tests for Drive's pure parts (docs/drive.md): when a session ends
// (src/drive/drive_session.h), the records PxOS and the Drive image pass
// through NVS and the Drive image's id (drive_records.h), what PxOS makes of
// a share (reportOf), and the FAT volume's clean mark (fat_volume.h).
//
// The probe's first device session ended as `idle` 17 s in, during a
// write, because the poll compared its own time with a later one the USB
// task had taken and the unsigned difference wrapped. The session tests
// keep that from coming back, and check that nothing but the computer's
// eject, the bus going quiet, a card error or a long hold of the power
// button ends a session while the computer holds the drive.
//
// Build and run: scripts/host_test.sh

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

#include "../../src/drive/drive_records.h"
#include "../../src/drive/drive_session.h"
#include "../../src/drive/fat_volume.h"

using namespace drive;

namespace {

int failures = 0;
int checks = 0;

#define CHECK(cond)                                                                 \
  do {                                                                              \
    ++checks;                                                                       \
    if (!(cond)) {                                                                  \
      ++failures;                                                                   \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
    }                                                                               \
  } while (0)

// --- The session ---------------------------------------------------------------------------------

// A computer and a card, as the poll sees them.
struct Host {
  SessionInputs in;
  void mount() { in.mounted = true; }
  // A read or write that starts and finishes between two polls.
  void io() {
    ++in.ioStarted;
    ++in.ioFinished;
  }
  void begin() { ++in.ioStarted; }
  void end() { ++in.ioFinished; }
};

// Polls every 20 ms from `from` until before `to` (both on a clock that may
// wrap), or until the session ends. Returns why it ended (End::None if it
// did not) and when, in `at`.
End run(Session& s, Host& h, uint32_t from, uint32_t to, uint32_t& at, bool ioEachPoll = false) {
  const uint32_t polls = (to - from + 19) / 20;
  for (uint32_t i = 0; i < polls; ++i) {
    const uint32_t t = from + i * 20;
    if (ioEachPoll) h.io();
    const End e = s.step(t, h.in);
    if (e != End::None) {
      at = t;
      return e;
    }
  }
  at = to;
  return End::None;
}

void test_elapsed() {
  CHECK(elapsedMs(1000, 400) == 600);
  CHECK(elapsedMs(400, 400) == 0);
  // millis() wrapping past 2^32.
  CHECK(elapsedMs(5, 0xFFFFFFF0u) == 21);
  // A time a little later than now (another task's millis() taken after
  // the poll's): no wait at all, not 4 294 967 295 ms.
  CHECK(elapsedMs(1000, 1001) == 0);
  CHECK(elapsedMs(1000, 1000 + 60000) == 0);
}

// The probe's device session: a 10 MB write that takes 11 s, polled every
// 20 ms, with the reads and writes counted on the other task. Nothing ends
// it; and once it is over, the computer still holds the drive, so no timer
// ends it either, however long it sits.
void test_mounted_never_times_out() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(1000);
  h.mount();
  CHECK(s.step(1020, h.in) == End::None && s.hostSetUp() && s.holding());
  for (uint32_t now = 1040; now < 12000; now += 20) {
    h.begin();
    CHECK(s.step(now, h.in) == End::None);
    CHECK(s.active());
    h.end();
    h.io();
  }
  uint32_t at = 0;
  // An hour, mounted and untouched (the probe's idle rule ended this at
  // 5 min, an unsafe removal to the Mac).
  CHECK(run(s, h, 12000, 12000 + 3600u * 1000u, at) == End::None);
  CHECK(!s.active() && s.holding());
}

// The idle backstop counts only once the computer let go: after an eject
// or a suspend, with a transfer that never finishes.
void test_idle_backstop() {
  SessionTiming t;
  t.idleMs = 60000;
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    uint32_t at = 0;
    CHECK(run(s, h, 0, 1000, at, true) == End::None);
    h.begin();  // a transfer that hangs
    h.in.ejected = true;
    CHECK(run(s, h, 1000, 1000 + t.idleMs - 100, at) == End::None);
    CHECK(run(s, h, 1000 + t.idleMs - 100, 1000 + t.idleMs + 100, at) == End::Idle);
    // From the poll that saw the transfer start (1000).
    CHECK(at == 1000 + t.idleMs);
  }
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    uint32_t at = 0;
    CHECK(run(s, h, 0, 1000, at, true) == End::None);
    h.begin();
    h.in.suspended = true;  // a suspend holds off unplug while the transfer runs
    CHECK(run(s, h, 1000, 1000 + t.idleMs + 100, at) == End::Idle);
    CHECK(at == 1000 + t.idleMs);
  }
}

// The same across millis() wrapping, which a running device reaches after
// 49.7 days.
void test_wrap_during_session() {
  SessionTiming t;
  t.idleMs = 60000;
  Session s(t);
  Host h;
  const uint32_t start = 0xFFFFFFFFu - 5000;
  s.start(start);
  h.mount();
  uint32_t at = 0;
  CHECK(run(s, h, start, start + 20000, at, true) == End::None);  // wraps at +5000
  CHECK(run(s, h, start + 20000, start + 200000, at) == End::None);
  // Ejected after the wrap: the grace still counts right.
  h.in.ejected = true;
  CHECK(run(s, h, start + 200000, start + 210000, at) == End::Eject);
  CHECK(at == start + 200000 + t.ejectGraceMs);
}

// A read or write in progress holds off eject and unplug; a card error
// ends it at once.
void test_busy_holds_off_timers() {
  SessionTiming t;
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    s.step(20, h.in);
    h.begin();  // a write that runs long (a slow card)
    h.in.suspended = true;
    h.in.ejected = true;
    uint32_t at = 0;
    CHECK(run(s, h, 40, 10000, at) == End::None);
    h.end();
    h.in.suspended = false;
    // Finished: the eject, long past its grace, ends it at the next poll.
    CHECK(run(s, h, 10000, 11000, at) == End::Eject);
    CHECK(at == 10000);
    CHECK(s.ejectSeen());
  }
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    h.begin();
    h.in.failed = true;
    CHECK(s.step(20, h.in) == End::Error);
  }
}

// The power button: before a computer has the drive, a press cancels.
// While it holds the drive, a press only shows the notice, for noticeMs
// after it comes up; held forceMs it ends the session, marked forced.
// After the computer let go, a press ends it.
void test_button() {
  SessionTiming t;
  uint32_t at = 0;
  {
    Session s(t);
    Host h;
    s.start(0);
    h.in.buttonDown = true;
    CHECK(run(s, h, 0, t.buttonMs - 20, at) == End::None);
    h.in.buttonDown = false;
    CHECK(s.step(t.buttonMs, h.in) == End::None);  // a bounce
    h.in.buttonDown = true;
    CHECK(run(s, h, 1000, 2000, at) == End::Button);
    CHECK(at == 1000 + t.buttonMs);
    CHECK(!s.forced());
  }
  {
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    CHECK(run(s, h, 0, 1000, at, true) == End::None);
    CHECK(s.notice(1000) == Notice::None);
    // A press of a second: the notice, no end.
    h.in.buttonDown = true;
    CHECK(run(s, h, 1000, 2000, at, true) == End::None);
    CHECK(s.notice(2000) == Notice::EjectFirst);
    h.in.buttonDown = false;
    CHECK(run(s, h, 2000, 2000 + t.noticeMs - 100, at, true) == End::None);
    CHECK(s.notice(2000 + t.noticeMs - 100) == Notice::EjectFirst);
    CHECK(s.step(2000 + t.noticeMs + 100, h.in) == End::None);
    CHECK(s.notice(2000 + t.noticeMs + 100) == Notice::None);
    // Held: ends at forceMs, forced, even during a copy.
    h.in.buttonDown = true;
    const uint32_t from = 20000;
    CHECK(run(s, h, from, from + t.forceMs + 100, at, true) == End::Button);
    CHECK(at == from + t.forceMs);
    CHECK(s.forced());
  }
  {
    // Suspended (the computer let go of the bus): a press ends it.
    Session s(t);
    Host h;
    s.start(0);
    h.mount();
    CHECK(run(s, h, 0, 1000, at, true) == End::None);
    h.in.suspended = true;
    h.in.buttonDown = true;
    CHECK(run(s, h, 1000, 2000, at) == End::Button);
    CHECK(at == 1000 + t.buttonMs && !s.forced());
  }
}

void test_no_host() {
  SessionTiming t;
  CHECK(t.noHostMs == 180000);
  Session s(t);
  Host h;
  s.start(500);
  uint32_t at = 0;
  CHECK(run(s, h, 500, 500 + t.noHostMs + 100, at) == End::NoHost);
  CHECK(at == 500 + t.noHostMs);
  // A computer in time: no no_host.
  Session s2(t);
  Host h2;
  s2.start(500);
  CHECK(run(s2, h2, 500, 30000, at) == End::None);
  h2.mount();
  CHECK(run(s2, h2, 30000, 500 + t.noHostMs + 5000, at, true) == End::None);
}

void test_eject() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(0);
  uint32_t at = 0;
  CHECK(run(s, h, 0, 1000, at) == End::None);
  h.mount();
  CHECK(run(s, h, 1000, 3000, at, true) == End::None);
  CHECK(s.ejectAfterHostMs() == UINT32_MAX);
  h.in.ejected = true;
  CHECK(s.step(3000, h.in) == End::None && s.ejectSeen() && !s.holding());
  CHECK(s.ejectAfterHostMs() == 2000);
  CHECK(run(s, h, 3020, 4000, at) == End::Eject);
  CHECK(at == 3000 + t.ejectGraceMs);
}

void test_unplugged() {
  SessionTiming t;
  Session s(t);
  Host h;
  s.start(0);
  h.mount();
  uint32_t at = 0;
  CHECK(run(s, h, 0, 1000, at, true) == End::None);
  // A short suspend, then back: no end, one suspend counted.
  h.in.suspended = true;
  CHECK(run(s, h, 1000, 1000 + t.goneMs - 100, at) == End::None);
  h.in.suspended = false;
  CHECK(run(s, h, 1000 + t.goneMs - 100, 6000, at, true) == End::None);
  CHECK(s.suspends() == 1);
  // A suspend that lasts: the cable is out.
  h.in.suspended = true;
  CHECK(run(s, h, 6000, 20000, at) == End::Unplugged);
  // From the last poll that saw it awake (5980).
  CHECK(at == 5980 + t.goneMs);
  CHECK(s.suspends() == 2);
  // Unconfigured after set-up (a bus reset that does not come back) too.
  Session s2(t);
  Host h2;
  s2.start(0);
  h2.mount();
  CHECK(s2.step(20, h2.in) == End::None);
  h2.in.mounted = false;
  CHECK(run(s2, h2, 40, 10000, at) == End::Unplugged);
  CHECK(at == 20 + t.goneMs);
}

void test_names() {
  CHECK(std::strcmp(endName(End::Idle), "idle") == 0);
  CHECK(std::strcmp(endName(End::Unplugged), "unplugged") == 0);
  CHECK(std::strcmp(endName(End::NoHost), "no_host") == 0);
  CHECK(std::strcmp(endName(End::NoCard), "no_card") == 0);
  CHECK(std::strcmp(fatStateName(FatState::Dirty), "dirty") == 0);
  CHECK(std::strcmp(outcomeName(Outcome::ComputerLocked), "computer_locked") == 0);
  for (int i = 0; i < kEndCount; ++i) CHECK(std::strcmp(endName(static_cast<End>(i)), "unknown") != 0);
}

// --- The records ---------------------------------------------------------------------------------

void test_handoff_record() {
  Handoff h;
  h.session = 0xA5A5A5A5u;
  h.orientation = 2;
  h.fontFamily = 3;
  h.noHostS = 240;
  copyBuild(h.build, "b158 3f8bc68+");
  uint8_t b[kHandoffBytes];
  encodeHandoff(h, b);
  Handoff back;
  CHECK(decodeHandoff(b, sizeof(b), back));
  CHECK(back.session == h.session && back.orientation == 2 && back.fontFamily == 3 && back.noHostS == 240);
  CHECK(std::strcmp(back.build, "b158 3f8bc68+") == 0);
  // Any byte changed: none.
  for (size_t i = 0; i < sizeof(b); ++i) {
    uint8_t c[kHandoffBytes];
    std::memcpy(c, b, sizeof(c));
    c[i] ^= 0x40;
    Handoff x;
    CHECK(!decodeHandoff(c, sizeof(c), x));
  }
  // Short, long, or none.
  CHECK(!decodeHandoff(b, sizeof(b) - 1, back));
  CHECK(!decodeHandoff(nullptr, sizeof(b), back));
  // A result is not a handoff, even of the right size.
  Result r;
  uint8_t rb[kResultBytes];
  encodeResult(r, rb);
  CHECK(!decodeHandoff(rb, kHandoffBytes, back));
  // A build id too long is cut and still terminated.
  copyBuild(h.build, "b99999 0123456789abcdef0123456789");
  CHECK(std::strlen(h.build) == kBuildBytes - 1);
}

void test_result_record() {
  Result r;
  r.session = 77;
  r.end = End::Unplugged;
  r.started = true;
  r.hostSetUp = true;
  r.forced = false;
  r.fatBefore = FatState::Clean;
  r.fatAfter = FatState::Dirty;
  r.seconds = 95;
  r.ejectAfterMs = UINT32_MAX;
  r.cardBytes = 31914983424ull;
  r.readBytes = 10760192;
  r.writtenBytes = 5ull << 32;  // past 4 GB
  r.readMs = 2210;
  r.writeMs = 4980;
  r.errors = 0;
  r.lastError = -1;
  r.ejects = 0;
  r.suspends = 3;
  copyBuild(r.build, "b158 3f8bc68");
  uint8_t b[kResultBytes];
  encodeResult(r, b);
  Result x;
  CHECK(decodeResult(b, sizeof(b), x));
  CHECK(x.session == 77 && x.end == End::Unplugged && x.started && x.hostSetUp && !x.forced);
  CHECK(x.fatBefore == FatState::Clean && x.fatAfter == FatState::Dirty);
  CHECK(x.seconds == 95 && x.ejectAfterMs == UINT32_MAX && x.cardBytes == 31914983424ull);
  CHECK(x.readBytes == 10760192 && x.writtenBytes == (5ull << 32));
  CHECK(x.readMs == 2210 && x.writeMs == 4980 && x.lastError == -1 && x.suspends == 3);
  CHECK(std::strcmp(x.build, "b158 3f8bc68") == 0);
  for (size_t i = 0; i < sizeof(b); i += 7) {
    uint8_t c[kResultBytes];
    std::memcpy(c, b, sizeof(c));
    c[i] ^= 1;
    CHECK(!decodeResult(c, sizeof(c), x));
  }
  // Another format's record reads as none (bytes 4 to 7, sealed again).
  uint8_t c[kResultBytes];
  std::memcpy(c, b, sizeof(c));
  c[4] = static_cast<uint8_t>(kRecordFormat + 1);
  const uint32_t crc = crc32(c, sizeof(c) - 4);
  for (int k = 0; k < 4; ++k) c[sizeof(c) - 4 + k] = static_cast<uint8_t>(crc >> (8 * k));
  CHECK(!decodeResult(c, sizeof(c), x));
  // An end this build does not know reads as none.
  std::memcpy(c, b, sizeof(c));
  c[12] = kEndCount;
  const uint32_t crc2 = crc32(c, sizeof(c) - 4);
  for (int k = 0; k < 4; ++k) c[sizeof(c) - 4 + k] = static_cast<uint8_t>(crc2 >> (8 * k));
  CHECK(!decodeResult(c, sizeof(c), x));
}

void test_image_id() {
  const ImageIdBytes id = {"PXOSDRV", kRecordFormat, "b158 3f8bc68", {}};
  uint8_t b[kImageIdBytes];
  std::memcpy(b, &id, sizeof(b));
  ImageId out;
  CHECK(parseImageId(b, sizeof(b), out));
  CHECK(out.format == kRecordFormat && std::strcmp(out.build, "b158 3f8bc68") == 0);
  CHECK(!parseImageId(b, sizeof(b) - 1, out));
  // PxOS's own image has a path there (esp_app_desc's neighbour).
  uint8_t pxos[kImageIdBytes] = {};
  std::memcpy(pxos, "/home/builder/pxos/.pio-core/pa", 31);
  CHECK(!parseImageId(pxos, sizeof(pxos), out));
  // Erased flash.
  uint8_t erased[kImageIdBytes];
  std::memset(erased, 0xFF, sizeof(erased));
  CHECK(!parseImageId(erased, sizeof(erased), out));
  // A build id with no end.
  ImageIdBytes bad = id;
  std::memset(bad.build, 'x', sizeof(bad.build));
  std::memcpy(b, &bad, sizeof(b));
  CHECK(!parseImageId(b, sizeof(b), out));
  CHECK(kImageIdOffset == 0x20 + 256);
}

// --- What PxOS makes of a share ------------------------------------------------------------------

Result resultOf(End end, uint32_t session = 9) {
  Result r;
  r.session = session;
  r.end = end;
  r.started = true;
  r.hostSetUp = true;
  r.writtenBytes = 3u << 20;
  r.ejects = end == End::Eject ? 1 : 0;
  r.ejectAfterMs = end == End::Eject ? 95000 : UINT32_MAX;
  r.fatBefore = r.fatAfter = FatState::Clean;
  copyBuild(r.build, "b1 aaaaaaa");
  return r;
}

void test_report() {
  Handoff h;
  h.session = 9;
  {
    const Report r = reportOf(h, true, resultOf(End::Eject), "b1 aaaaaaa");
    CHECK(r.outcome == Outcome::Ejected && !r.unclean && r.haveResult && !r.buildDiffers);
  }
  {
    // The locked Mac (2026-12-08): ejected 2 s after it set the drive up,
    // with nothing written. Reads may have happened (the Mac probes the
    // volume first).
    Result x = resultOf(End::Eject);
    x.writtenBytes = 0;
    x.readBytes = 64 * 1024;
    x.ejectAfterMs = 2000;
    CHECK(reportOf(h, true, x, "b1 aaaaaaa").outcome == Outcome::ComputerLocked);
    x.ejectAfterMs = 60000;  // looked, read, ejected: an ordinary eject
    CHECK(reportOf(h, true, x, "b1 aaaaaaa").outcome == Outcome::Ejected);
    x.ejectAfterMs = 2000;
    x.writtenBytes = 512;  // it mounted (a Mac writes on mount)
    CHECK(reportOf(h, true, x, "b1 aaaaaaa").outcome == Outcome::Ejected);
  }
  {
    // A pulled cable: the card's own mark says whether it was left open.
    Result x = resultOf(End::Unplugged);
    x.fatAfter = FatState::Dirty;
    Report r = reportOf(h, true, x, "b1 aaaaaaa");
    CHECK(r.outcome == Outcome::Unplugged && r.unclean);
    x.fatAfter = FatState::Clean;  // the computer had nothing open
    CHECK(!reportOf(h, true, x, "b1 aaaaaaa").unclean);
    x.fatAfter = FatState::NotFat;  // exFAT: no mark, so taken as unclean
    CHECK(reportOf(h, true, x, "b1 aaaaaaa").unclean);
  }
  {
    Result x = resultOf(End::Button);
    x.forced = true;
    x.fatAfter = FatState::Unknown;
    Report r = reportOf(h, true, x, "b1 aaaaaaa");
    CHECK(r.outcome == Outcome::Stopped && r.unclean);
    x.forced = false;
    x.hostSetUp = false;
    CHECK(reportOf(h, true, x, "b1 aaaaaaa").outcome == Outcome::Cancelled);
    x.hostSetUp = true;  // after a suspend: as a pulled cable
    CHECK(reportOf(h, true, x, "b1 aaaaaaa").outcome == Outcome::Unplugged);
    x.ejects = 1;  // during the eject's grace: as the eject
    CHECK(reportOf(h, true, x, "b1 aaaaaaa").outcome == Outcome::Ejected);
  }
  CHECK(reportOf(h, true, resultOf(End::NoHost), "b1 aaaaaaa").outcome == Outcome::NoComputer);
  CHECK(reportOf(h, true, resultOf(End::Idle), "b1 aaaaaaa").outcome == Outcome::Idle);
  CHECK(reportOf(h, true, resultOf(End::Error), "b1 aaaaaaa").outcome == Outcome::CardError);
  CHECK(reportOf(h, true, resultOf(End::NoCard), "b1 aaaaaaa").outcome == Outcome::NoCard);
  CHECK(reportOf(h, true, resultOf(End::Usb), "b1 aaaaaaa").outcome == Outcome::UsbError);
  {
    // No result, or another session's: lost, and unclean.
    Report r = reportOf(h, false, Result(), "b1 aaaaaaa");
    CHECK(r.outcome == Outcome::Lost && r.unclean && !r.haveResult);
    r = reportOf(h, true, resultOf(End::Eject, 10), "b1 aaaaaaa");
    CHECK(r.outcome == Outcome::Lost && !r.haveResult);
  }
  CHECK(reportOf(h, true, resultOf(End::Eject), "b2 bbbbbbb").buildDiffers);
}

// --- The FAT volume's clean mark ------------------------------------------------------------------

// A card as sectors in memory; sectors never written read as zeros.
struct Card {
  std::map<uint32_t, std::vector<uint8_t>> sectors;
  bool failAll = false;
  std::vector<uint8_t>& at(uint32_t lba) {
    auto& s = sectors[lba];
    if (s.empty()) s.assign(512, 0);
    return s;
  }
  SectorRead reader() {
    return [this](uint32_t lba, uint8_t* out) {
      if (failAll) return false;
      auto it = sectors.find(lba);
      if (it == sectors.end()) {
        std::memset(out, 0, 512);
      } else {
        std::memcpy(out, it->second.data(), 512);
      }
      return true;
    };
  }
};

void put16(std::vector<uint8_t>& s, int at, uint16_t v) {
  s[at] = static_cast<uint8_t>(v);
  s[at + 1] = static_cast<uint8_t>(v >> 8);
}
void put32(std::vector<uint8_t>& s, int at, uint32_t v) {
  put16(s, at, static_cast<uint16_t>(v));
  put16(s, at + 2, static_cast<uint16_t>(v >> 16));
}

// A boot sector at `lba`: FAT16 (a 2 GB card, as the owner's test card) or
// FAT32, with FAT[1]'s clean bit as `clean`.
void makeVolume(Card& c, uint32_t lba, bool fat32, bool clean, bool bootDirty = false) {
  auto& b = c.at(lba);
  b[0] = 0xEB;
  b[1] = 0x3C;
  b[2] = 0x90;
  put16(b, 11, 512);
  b[16] = 2;
  if (fat32) {
    b[13] = 8;
    put16(b, 14, 32);
    put16(b, 17, 0);
    put16(b, 19, 0);
    put32(b, 32, 62333952);  // 30 GB
    put16(b, 22, 0);
    put32(b, 36, 60864);
    b[0x41] = bootDirty ? 1 : 0;
  } else {
    b[13] = 64;
    put16(b, 14, 4);
    put16(b, 17, 512);
    put16(b, 19, 0);
    put32(b, 32, 3862528);  // 1.9 GB
    put16(b, 22, 236);
    b[0x25] = bootDirty ? 1 : 0;
  }
  b[510] = 0x55;
  b[511] = 0xAA;
  const uint16_t reserved = static_cast<uint16_t>(b[14] | b[15] << 8);
  auto& fat = c.at(lba + reserved);
  if (fat32) {
    put32(fat, 0, 0x0FFFFFF8u);
    put32(fat, 4, clean ? 0x0FFFFFFFu : 0x07FFFFFFu);
  } else {
    put16(fat, 0, 0xFFF8);
    put16(fat, 2, clean ? 0xFFFF : 0x7FFF);
  }
}

void test_fat_volume() {
  uint8_t scratch[512];
  for (bool fat32 : {false, true}) {
    Card c;
    makeVolume(c, 0, fat32, true);
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::Clean);
    makeVolume(c, 0, fat32, false);
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::Dirty);
    // Windows' own mark in the boot sector.
    makeVolume(c, 0, fat32, true, true);
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::Dirty);
  }
  {
    // An MBR with the volume at 8192, as most cards come.
    Card c;
    auto& m = c.at(0);
    m[446 + 4] = 0x0C;
    put32(m, 446 + 8, 8192);
    m[510] = 0x55;
    m[511] = 0xAA;
    makeVolume(c, 8192, true, false);
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::Dirty);
    makeVolume(c, 8192, true, true);
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::Clean);
    // exFAT's partition type (0x07): not FAT.
    c.at(0)[446 + 4] = 0x07;
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::NotFat);
    // A GPT's protective entry: not read.
    c.at(0)[446 + 4] = 0xEE;
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::NotFat);
  }
  {
    // An exFAT boot sector at 0: "EXFAT   ", bytes per sector 0.
    Card c;
    auto& b = c.at(0);
    b[0] = 0xEB;
    b[1] = 0x76;
    b[2] = 0x90;
    std::memcpy(&b[3], "EXFAT   ", 8);
    b[510] = 0x55;
    b[511] = 0xAA;
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::NotFat);
  }
  {
    // FAT12 (a tiny volume): no clean bit.
    Card c;
    makeVolume(c, 0, false, false);
    auto& b = c.at(0);
    b[13] = 1;
    put32(b, 32, 0);
    put16(b, 19, 2880);
    put16(b, 22, 9);
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::NotFat);
  }
  {
    Card c;  // blank
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::NotFat);
    makeVolume(c, 0, false, true);
    c.failAll = true;
    CHECK(fatVolumeState(c.reader(), scratch) == FatState::Unknown);
  }
}

}  // namespace

int main() {
  test_elapsed();
  test_mounted_never_times_out();
  test_idle_backstop();
  test_wrap_during_session();
  test_busy_holds_off_timers();
  test_button();
  test_no_host();
  test_eject();
  test_unplugged();
  test_names();
  test_handoff_record();
  test_result_record();
  test_image_id();
  test_report();
  test_fat_volume();
  std::printf("%d checks, %d failures\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
