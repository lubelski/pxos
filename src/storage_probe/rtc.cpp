#include "rtc.h"

#include <cstdio>
#include <cstring>

namespace sprobe {

namespace {

bool bcd(uint8_t v, int& out) {
  const int hi = v >> 4, lo = v & 0x0F;
  if (hi > 9 || lo > 9) return false;
  out = hi * 10 + lo;
  return true;
}
uint8_t toBcd(int v) { return static_cast<uint8_t>((v / 10) << 4 | (v % 10)); }

bool leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
int daysIn(int y, int m) {
  static const int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return m == 2 && leap(y) ? 29 : kDays[m - 1];
}

// Days from 1970-01-01 to a civil date (Howard Hinnant's days_from_civil).
int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}
constexpr int64_t kDays2000 = 10957;  // daysFromCivil(2000, 1, 1)

bool num(const char*& s, int digits, int& out) {
  out = 0;
  for (int i = 0; i < digits; ++i, ++s) {
    if (*s < '0' || *s > '9') return false;
    out = out * 10 + (*s - '0');
  }
  return true;
}

}  // namespace

bool validTime(const RtcTime& t) {
  return t.year >= 2000 && t.year <= 2099 && t.month >= 1 && t.month <= 12 && t.day >= 1 &&
         t.day <= daysIn(t.year, t.month) && t.hour >= 0 && t.hour <= 23 && t.minute >= 0 && t.minute <= 59 &&
         t.second >= 0 && t.second <= 59;
}

int weekdayOf(int year, int month, int day) {
  const int64_t d = daysFromCivil(year, month, day);  // 1970-01-01 was a Thursday
  return static_cast<int>(((d % 7) + 11) % 7);
}

RtcRead decodeRtc(const uint8_t regs[kRtcRegisterCount]) {
  RtcRead r;
  r.stopped = (regs[0x00] & kRtcStopBit) != 0;
  r.voltageLow = (regs[0x02] & 0x80) != 0;
  r.century = (regs[0x07] & 0x80) != 0;
  int yy = 0;
  RtcTime& t = r.time;
  bool ok = bcd(regs[0x02] & 0x7F, t.second) && bcd(regs[0x03] & 0x7F, t.minute) && bcd(regs[0x04] & 0x3F, t.hour) &&
            bcd(regs[0x05] & 0x3F, t.day) && bcd(regs[0x07] & 0x1F, t.month) && bcd(regs[0x08], yy);
  t.weekday = regs[0x06] & 0x07;
  t.year = 2000 + yy;
  r.valid = ok && validTime(t) && t.weekday <= 6;
  return r;
}

void encodeRtcTime(const RtcTime& t, uint8_t out[7]) {
  out[0] = toBcd(t.second);  // VL cleared
  out[1] = toBcd(t.minute);
  out[2] = toBcd(t.hour);
  out[3] = toBcd(t.day);
  out[4] = static_cast<uint8_t>(weekdayOf(t.year, t.month, t.day));
  out[5] = toBcd(t.month);  // century bit clear: 20xx
  out[6] = toBcd(t.year - 2000);
}

int64_t secondsSince2000(const RtcTime& t) {
  const int64_t days = daysFromCivil(t.year, t.month, t.day) - kDays2000;
  return days * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
}

RtcTime fromSecondsSince2000(int64_t s) {
  RtcTime t;
  int64_t days = s / 86400;
  int64_t rem = s % 86400;
  if (rem < 0) {
    rem += 86400;
    --days;
  }
  t.hour = static_cast<int>(rem / 3600);
  t.minute = static_cast<int>(rem / 60 % 60);
  t.second = static_cast<int>(rem % 60);
  int y = 2000;
  while (days >= (leap(y) ? 366 : 365)) days -= leap(y++) ? 366 : 365;
  int m = 1;
  while (days >= daysIn(y, m)) days -= daysIn(y, m++);
  t.year = y;
  t.month = m;
  t.day = static_cast<int>(days) + 1;
  t.weekday = weekdayOf(y, m, t.day);
  return t;
}

bool parseRtcTime(const char* s, RtcTime& t) {
  RtcTime r;
  if (!num(s, 4, r.year) || *s++ != '-' || !num(s, 2, r.month) || *s++ != '-' || !num(s, 2, r.day)) return false;
  if (*s != ' ' && *s != 'T') return false;
  ++s;
  if (!num(s, 2, r.hour) || *s++ != ':' || !num(s, 2, r.minute) || *s++ != ':' || !num(s, 2, r.second)) return false;
  if (*s != '\0') return false;
  if (!validTime(r)) return false;
  r.weekday = weekdayOf(r.year, r.month, r.day);
  t = r;
  return true;
}

void formatRtcTime(const RtcTime& t, char* out, size_t len) {
  std::snprintf(out, len, "%04d-%02d-%02dT%02d:%02d:%02d", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

bool parseBuildTime(const char* date, const char* time, RtcTime& t) {
  static const char* const kMonths[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  if (!date || !time || std::strlen(date) != 11 || std::strlen(time) != 8) return false;
  RtcTime r;
  r.month = 0;
  for (int i = 0; i < 12; ++i)
    if (std::strncmp(date, kMonths[i], 3) == 0) r.month = i + 1;
  if (r.month == 0) return false;
  // __DATE__ pads a one-digit day with a space: "Nov  9 2026".
  const char* d = date + 4;
  r.day = (d[0] == ' ' ? 0 : d[0] - '0') * 10 + (d[1] - '0');
  const char* y = date + 7;
  if (!num(y, 4, r.year)) return false;
  const char* s = time;
  if (!num(s, 2, r.hour) || *s++ != ':' || !num(s, 2, r.minute) || *s++ != ':' || !num(s, 2, r.second)) return false;
  if (!validTime(r)) return false;
  r.weekday = weekdayOf(r.year, r.month, r.day);
  t = r;
  return true;
}

const char* i2cDeviceName(uint8_t addr, uint8_t touchAddr, uint8_t touchAlt, uint8_t rtcAddr, uint8_t gaugeAddr) {
  if (addr == rtcAddr) return "rtc";
  if (addr == touchAddr || addr == touchAlt) return "gt911";
  if (addr == gaugeAddr) return "gauge";
  return nullptr;
}

}  // namespace sprobe
