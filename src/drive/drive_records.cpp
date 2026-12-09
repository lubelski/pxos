// What PxOS and the Drive image tell each other (drive_records.h).

#include "drive_records.h"

#include <cstring>

namespace drive {

namespace {

constexpr uint32_t kHandoffMagic = 0x44484f31;  // "DHO1"
constexpr uint32_t kResultMagic = 0x44525331;   // "DRS1"

// Little-endian fields, written and read in order.
struct Writer {
  uint8_t* p;
  size_t at = 0;
  void u8(uint8_t v) { p[at++] = v; }
  void u16(uint16_t v) {
    u8(static_cast<uint8_t>(v));
    u8(static_cast<uint8_t>(v >> 8));
  }
  void u32(uint32_t v) {
    u16(static_cast<uint16_t>(v));
    u16(static_cast<uint16_t>(v >> 16));
  }
  void u64(uint64_t v) {
    u32(static_cast<uint32_t>(v));
    u32(static_cast<uint32_t>(v >> 32));
  }
  void bytes(const char* s, size_t n) {
    std::memcpy(p + at, s, n);
    at += n;
  }
};

struct Reader {
  const uint8_t* p;
  size_t at = 0;
  uint8_t u8() { return p[at++]; }
  uint16_t u16() {
    const uint16_t lo = u8();
    return static_cast<uint16_t>(lo | u8() << 8);
  }
  uint32_t u32() {
    const uint32_t lo = u16();
    return lo | static_cast<uint32_t>(u16()) << 16;
  }
  uint64_t u64() {
    const uint64_t lo = u32();
    return lo | static_cast<uint64_t>(u32()) << 32;
  }
  void bytes(char* s, size_t n) {
    std::memcpy(s, p + at, n);
    at += n;
  }
};

// A record's frame: magic, format, the body, then the CRC of everything
// before it in its last 4 bytes.
void seal(uint8_t* out, size_t len) {
  const uint32_t c = crc32(out, len - 4);
  Writer w{out, len - 4};
  w.u32(c);
}

bool opens(const uint8_t* in, size_t len, size_t want, uint32_t magic) {
  if (!in || len != want) return false;
  Reader r{in};
  if (r.u32() != magic || r.u32() != kRecordFormat) return false;
  Reader tail{in, want - 4};
  return tail.u32() == crc32(in, want - 4);
}

bool terminated(const char* s, size_t n) { return std::memchr(s, 0, n) != nullptr; }

}  // namespace

uint32_t crc32(const uint8_t* p, size_t n) {
  uint32_t c = 0xFFFFFFFFu;
  for (size_t i = 0; i < n; ++i) {
    c ^= p[i];
    for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
  }
  return c ^ 0xFFFFFFFFu;
}

void copyBuild(char (&dst)[kBuildBytes], const char* src) {
  std::memset(dst, 0, sizeof(dst));
  if (src) std::strncpy(dst, src, sizeof(dst) - 1);
}

const char* fatStateName(FatState f) {
  switch (f) {
    case FatState::Unknown:
      return "unknown";
    case FatState::Clean:
      return "clean";
    case FatState::Dirty:
      return "dirty";
    case FatState::NotFat:
      return "not_fat";
  }
  return "unknown";
}

void encodeHandoff(const Handoff& h, uint8_t out[kHandoffBytes]) {
  std::memset(out, 0, kHandoffBytes);
  Writer w{out};
  w.u32(kHandoffMagic);
  w.u32(kRecordFormat);
  w.u32(h.session);
  w.u8(h.orientation);
  w.u8(h.fontFamily);
  w.u16(h.noHostS);
  w.bytes(h.build, kBuildBytes);
  seal(out, kHandoffBytes);
}

bool decodeHandoff(const uint8_t* in, size_t len, Handoff& out) {
  if (!opens(in, len, kHandoffBytes, kHandoffMagic)) return false;
  Reader r{in, 8};
  Handoff h;
  h.session = r.u32();
  h.orientation = r.u8();
  h.fontFamily = r.u8();
  h.noHostS = r.u16();
  r.bytes(h.build, kBuildBytes);
  if (!terminated(h.build, kBuildBytes)) return false;
  out = h;
  return true;
}

void encodeResult(const Result& x, uint8_t out[kResultBytes]) {
  std::memset(out, 0, kResultBytes);
  Writer w{out};
  w.u32(kResultMagic);
  w.u32(kRecordFormat);
  w.u32(x.session);
  w.u8(static_cast<uint8_t>(x.end));
  w.u8(static_cast<uint8_t>((x.started ? 1 : 0) | (x.hostSetUp ? 2 : 0) | (x.forced ? 4 : 0)));
  w.u8(static_cast<uint8_t>(x.fatBefore));
  w.u8(static_cast<uint8_t>(x.fatAfter));
  w.u32(x.seconds);
  w.u32(x.ejectAfterMs);
  w.u64(x.cardBytes);
  w.u64(x.readBytes);
  w.u64(x.writtenBytes);
  w.u32(x.readMs);
  w.u32(x.writeMs);
  w.u32(x.errors);
  w.u32(static_cast<uint32_t>(x.lastError));
  w.u16(x.ejects);
  w.u16(x.suspends);
  w.bytes(x.build, kBuildBytes);
  seal(out, kResultBytes);
}

bool decodeResult(const uint8_t* in, size_t len, Result& out) {
  if (!opens(in, len, kResultBytes, kResultMagic)) return false;
  Reader r{in, 8};
  Result x;
  x.session = r.u32();
  const uint8_t end = r.u8();
  const uint8_t flags = r.u8();
  const uint8_t before = r.u8();
  const uint8_t after = r.u8();
  if (end >= kEndCount || before > 3 || after > 3) return false;
  x.end = static_cast<End>(end);
  x.started = (flags & 1) != 0;
  x.hostSetUp = (flags & 2) != 0;
  x.forced = (flags & 4) != 0;
  x.fatBefore = static_cast<FatState>(before);
  x.fatAfter = static_cast<FatState>(after);
  x.seconds = r.u32();
  x.ejectAfterMs = r.u32();
  x.cardBytes = r.u64();
  x.readBytes = r.u64();
  x.writtenBytes = r.u64();
  x.readMs = r.u32();
  x.writeMs = r.u32();
  x.errors = r.u32();
  x.lastError = static_cast<int32_t>(r.u32());
  x.ejects = r.u16();
  x.suspends = r.u16();
  r.bytes(x.build, kBuildBytes);
  if (!terminated(x.build, kBuildBytes)) return false;
  out = x;
  return true;
}

bool parseImageId(const uint8_t* in, size_t len, ImageId& out) {
  if (!in || len < kImageIdBytes) return false;
  ImageIdBytes b;
  std::memcpy(&b, in, sizeof(b));
  if (std::memcmp(b.magic, "PXOSDRV", 8) != 0) return false;
  if (!terminated(b.build, kBuildBytes)) return false;
  ImageId id;
  id.format = b.format;
  std::memcpy(id.build, b.build, kBuildBytes);
  out = id;
  return true;
}

const char* outcomeName(Outcome o) {
  switch (o) {
    case Outcome::Ejected:
      return "ejected";
    case Outcome::ComputerLocked:
      return "computer_locked";
    case Outcome::Unplugged:
      return "unplugged";
    case Outcome::Stopped:
      return "stopped";
    case Outcome::Cancelled:
      return "cancelled";
    case Outcome::NoComputer:
      return "no_computer";
    case Outcome::Idle:
      return "idle";
    case Outcome::CardError:
      return "card_error";
    case Outcome::NoCard:
      return "no_card";
    case Outcome::UsbError:
      return "usb_error";
    case Outcome::Lost:
      return "lost";
  }
  return "lost";
}

Report reportOf(const Handoff& h, bool haveResult, const Result& r, const char* pxosBuild, uint32_t ejectQuickMs) {
  Report out;
  out.haveResult = haveResult && r.session == h.session;
  if (!out.haveResult) {
    // The Drive image stopped without saying how: the card may have been
    // in the middle of anything.
    out.outcome = Outcome::Lost;
    out.unclean = true;
    return out;
  }
  out.result = r;
  out.buildDiffers = pxosBuild && std::strncmp(r.build, pxosBuild, kBuildBytes) != 0;
  switch (r.end) {
    case End::Eject:
      out.outcome = r.writtenBytes == 0 && r.ejectAfterMs <= ejectQuickMs ? Outcome::ComputerLocked : Outcome::Ejected;
      break;
    case End::Unplugged:
      out.outcome = Outcome::Unplugged;
      break;
    case End::Button:
      // Held while the computer held the drive: Stopped. Before a computer
      // had it: Cancelled. After it let go: as its eject, or, with no eject
      // (the bus was suspended), as a pulled cable.
      out.outcome = r.forced       ? Outcome::Stopped
                    : !r.hostSetUp ? Outcome::Cancelled
                    : r.ejects > 0 ? Outcome::Ejected
                                   : Outcome::Unplugged;
      break;
    case End::NoHost:
      out.outcome = Outcome::NoComputer;
      break;
    case End::Idle:
      out.outcome = Outcome::Idle;
      break;
    case End::Error:
      out.outcome = Outcome::CardError;
      break;
    case End::NoCard:
      out.outcome = Outcome::NoCard;
      break;
    case End::Usb:
      out.outcome = Outcome::UsbError;
      break;
    case End::None:
      out.outcome = Outcome::Lost;
      break;
  }
  // The card's own mark is the best word on it; where it could not be read,
  // an end while the computer held the drive is taken as unclean.
  if (r.fatAfter == FatState::Dirty) {
    out.unclean = true;
  } else if (r.fatAfter == FatState::Clean) {
    out.unclean = false;
  } else {
    out.unclean = out.outcome == Outcome::Unplugged || out.outcome == Outcome::Stopped ||
                  out.outcome == Outcome::CardError;
  }
  return out;
}

}  // namespace drive
