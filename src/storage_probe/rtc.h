// Storage probe: the clock chip. FreeInk's X4 Pro profile names a BM8563 at
// I2C 0x51, register-compatible with the NXP PCF8563, on the touch
// controller's bus (SDA 39, SCL 38). Pure C++: register decoding and
// encoding, and date arithmetic. The device reads and writes the registers.
//
// PCF8563 registers used here (the BM8563 datasheet has the same map):
//   0x00 control/status 1: bit 5 STOP (the clock is stopped), bit 3 TESTC
//   0x01 control/status 2: alarm and timer flags and interrupt enables
//   0x02 seconds, BCD, bit 7 VL: the supply dropped too low and the time
//        may be wrong; cleared only by writing the seconds
//   0x03 minutes, 0x04 hours (24 h), 0x05 day, 0x06 weekday (0-6),
//   0x07 month, BCD, bit 7 century, 0x08 year 00-99, BCD
//   0x09-0x0C alarm, 0x0D CLKOUT, 0x0E timer control, 0x0F timer
#pragma once

#include <cstddef>
#include <cstdint>

namespace sprobe {

constexpr uint8_t kRtcRegisterCount = 16;
constexpr uint8_t kRtcTimeRegister = 0x02;  // seconds; seven time registers from here
constexpr uint8_t kRtcStopBit = 0x20;       // in control/status 1

struct RtcTime {
  int year = 2000;  // 2000-2099
  int month = 1;    // 1-12
  int day = 1;      // 1-31
  int hour = 0, minute = 0, second = 0;
  int weekday = 6;  // 0 = Sunday
};

struct RtcRead {
  bool valid = false;       // every field was in range and valid BCD
  bool voltageLow = false;  // VL: the time may be wrong
  bool stopped = false;     // STOP in control/status 1
  bool century = false;     // the month register's century bit (logged only)
  RtcTime time;
};

// Decodes registers 0x00 to 0x0F.
RtcRead decodeRtc(const uint8_t regs[kRtcRegisterCount]);
// Encodes the seven time registers from 0x02 (VL clear, century bit clear).
void encodeRtcTime(const RtcTime& t, uint8_t out[7]);

// Seconds since 2000-01-01 00:00:00 (the clock holds no time zone), and back.
int64_t secondsSince2000(const RtcTime& t);
RtcTime fromSecondsSince2000(int64_t s);
int weekdayOf(int year, int month, int day);  // 0 = Sunday
bool validTime(const RtcTime& t);

// "2026-11-29 15:04:05" or "2026-11-29T15:04:05".
bool parseRtcTime(const char* s, RtcTime& t);
// "2026-11-29T15:04:05"
void formatRtcTime(const RtcTime& t, char* out, size_t len);
// The compiler's __DATE__ ("Nov 29 2026") and __TIME__ ("15:04:05").
bool parseBuildTime(const char* date, const char* time, RtcTime& t);

// What the probe knows lives at an address on this bus: "gt911", "rtc",
// "gauge", or nullptr.
const char* i2cDeviceName(uint8_t addr, uint8_t touchAddr, uint8_t touchAlt, uint8_t rtcAddr, uint8_t gaugeAddr);

}  // namespace sprobe
