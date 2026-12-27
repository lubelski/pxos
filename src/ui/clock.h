// Civil date and time for the organizer's clock. Pure C++.
//
// Time is seconds since 2000-01-01 00:00 local time. There is no time zone and
// no daylight saving: the clock shows what the user set.
#pragma once

#include <cstdint>
#include <cstdio>

namespace ui {

struct DateTime {
  int year;    // 2000..2099
  int month;   // 1..12
  int day;     // 1..31
  int hour;    // 0..23
  int minute;  // 0..59
  int second;  // 0..59
};

constexpr int kMinYear = 2000;
constexpr int kMaxYear = 2099;

constexpr bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

constexpr int daysInMonth(int y, int m) {
  constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return m == 2 && isLeap(y) ? 29 : kDays[m - 1];
}

// Days from 2000-01-01 to y-m-d (Howard Hinnant's days_from_civil, shifted).
constexpr int64_t daysFromCivil(int y, int m, int d) {
  y -= m <= 2;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 730425;  // 730425 = days from 0000-03-01 to 2000-01-01
}

constexpr DateTime fromSeconds(int64_t s) {
  int64_t days = s / 86400, rem = s % 86400;
  if (rem < 0) {
    rem += 86400;
    --days;
  }
  int64_t z = days + 730425;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  const int m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  const int y = static_cast<int>(yoe + era * 400 + (m <= 2));
  return {y, m, d, static_cast<int>(rem / 3600), static_cast<int>(rem % 3600 / 60), static_cast<int>(rem % 60)};
}

constexpr int64_t toSeconds(const DateTime& t) {
  return daysFromCivil(t.year, t.month, t.day) * 86400 + t.hour * 3600 + t.minute * 60 + t.second;
}

inline const char* monthAbbrev(int m) {
  static const char* const kNames[12] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                         "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  return kNames[(m - 1) % 12];
}

// 12-hour clock: 0 -> 12 am, 13 -> 1 pm.
constexpr int hour12(int h) { return h % 12 == 0 ? 12 : h % 12; }
// "am" before noon, "pm" from it.
constexpr const char* amPm(int h) { return h % 24 < 12 ? "am" : "pm"; }

// How a time of day is shown, Preferences > Date and Time > Set Time's choice
// (docs/clock.md): the 12-hour clock, "1:30 pm" (the default, as Palm OS
// wrote it), or the 24-hour clock, "13:30". Only what the screen shows
// follows it: records keep minutes from midnight, and the log, the files
// and sync keep the forms they had. The values are stored.
enum class TimeFormat : uint8_t { TwelveHour, TwentyFourHour };
constexpr int kTimeFormatCount = 2;
inline const char* timeFormatName(TimeFormat f) { return f == TimeFormat::TwentyFourHour ? "24-hour" : "12-hour"; }

// The digits alone: "9:41" for 9:41 am and pm on the 12-hour clock,
// "21:41" on the 24-hour one. The hour has no leading zero on either.
inline void formatShortTime(int hour, int minute, TimeFormat f, char* out, size_t len) {
  std::snprintf(out, len, "%d:%02d", f == TimeFormat::TwentyFourHour ? hour % 24 : hour12(hour), minute);
}
inline void formatShortTime(const DateTime& t, TimeFormat f, char* out, size_t len) {
  formatShortTime(t.hour, t.minute, f, out, len);
}
// The time whole: "9:41 am" and "12:05 am" on the 12-hour clock, "9:41"
// and "0:05" on the 24-hour one.
inline void formatTime(int hour, int minute, TimeFormat f, char* out, size_t len) {
  if (f == TimeFormat::TwentyFourHour) {
    std::snprintf(out, len, "%d:%02d", hour % 24, minute);
  } else {
    std::snprintf(out, len, "%d:%02d %s", hour12(hour), minute, amPm(hour));
  }
}
inline void formatTime(const DateTime& t, TimeFormat f, char* out, size_t len) {
  formatTime(t.hour, t.minute, f, out, len);
}
// An hour alone, where room is tight (Datebook's week): "8a", "12p" on
// the 12-hour clock, "8:00", "20:00" on the 24-hour one.
inline void formatHour(int hour, TimeFormat f, char* out, size_t len) {
  if (f == TimeFormat::TwentyFourHour) {
    std::snprintf(out, len, "%d:00", hour % 24);
  } else {
    std::snprintf(out, len, "%d%c", hour12(hour), hour % 24 < 12 ? 'a' : 'p');
  }
}
// "Sunday", "November"; the day of the week, 0 for Sunday.
inline const char* weekdayName(int w) {
  static const char* const kNames[7] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
  return kNames[((w % 7) + 7) % 7];
}
inline const char* monthName(int m) {
  static const char* const kNames[12] = {"January", "February", "March",     "April",   "May",      "June",
                                         "July",    "August",   "September", "October", "November", "December"};
  return kNames[(m - 1) % 12];
}
constexpr int weekdayOf(const DateTime& t) {
  return static_cast<int>((daysFromCivil(t.year, t.month, t.day) % 7 + 13) % 7);  // 2000-01-01 was a Saturday
}
// "Sunday, 29 November 2026"
inline void formatLongDate(const DateTime& t, char* out, size_t len) {
  std::snprintf(out, len, "%s, %d %s %d", weekdayName(weekdayOf(t)), t.day, monthName(t.month), t.year);
}
// "29 Nov 26"
inline void formatDate(const DateTime& t, char* out, size_t len) {
  std::snprintf(out, len, "%d %s %02d", t.day, monthAbbrev(t.month), t.year % 100);
}

}  // namespace ui
