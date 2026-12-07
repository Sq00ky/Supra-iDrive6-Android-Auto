// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// "Day and time when no song plays": the cluster's idle text (the road-name line of a guidance graph, as the song title
// uses) while nothing plays. "Sun 6:42 PM", or "Sun 18:42" with NBT_KOMBI_CLOCK_24H=1. Pure, host-tested
// (tests/test_clock_line.cpp); the caller passes the local time.
#ifndef CLUSTER_CLOCK_LINE_HPP
#define CLUSTER_CLOCK_LINE_HPP

#include <stdio.h>
#include <string>
#include <time.h>
#include <stdint.h>
#include <stddef.h>

namespace nbt {
namespace kombinav {

// The car's own local clock: MOST E0/01 fkt 515 Status, sent every ~5 s by the gateway (5000) to the HU apps, e.g.
// 00 00 01 | 14 21 33 | 06 07 0c 07 ea = 20:33:51, day 6, weekday 7 (Mon=1..Sun=7), month 12, year 2026 (big-endian).
// QNX has no TZ set on these units (localtime() is UTC), so this is where the driver's time comes from.
const uint16_t kCarClockFBlock = 0xE0, kCarClockFkt = 0x515;
const uint8_t  kCarClockInst = 0x01;

inline long daysFromCivil(int y, unsigned m, unsigned d) {    // days since 1970-01-01 (Howard Hinnant)
    y -= m <= 2;
    const long era = (y >= 0 ? y : y - 399) / 400;
    const unsigned yoe = unsigned(y - era * 400);
    const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + long(doe) - 719468;
}

// Seconds since the epoch as if the car's local wall time were UTC; false on a malformed / unset frame.
inline bool parseCarClock(const uint8_t* d, size_t len, long* wall) {
    if (!d || len < 11) return false;
    const unsigned hh = d[3], mm = d[4], ss = d[5], day = d[6], mon = d[8];
    const int year = (d[9] << 8) | d[10];
    if (hh > 23 || mm > 59 || ss > 60 || day < 1 || day > 31 || mon < 1 || mon > 12 || year < 2020 || year > 2100)
        return false;
    *wall = daysFromCivil(year, mon, day) * 86400L + long(hh) * 3600 + long(mm) * 60 + long(ss);
    return true;
}

// car local - system time, rounded to the quarter hour (time zones are whole quarter hours; the two clocks drift by
// seconds). kNoCarClock until the first frame. One aligned 32-bit word: atomic enough for a reader on another thread.
const long kNoCarClock = -0x7fffffffL;
inline volatile long& carClockOffset() { static volatile long v = kNoCarClock; return v; }
inline long roundToQuarterHour(long s) { return (s >= 0 ? s + 450 : s - 450) / 900 * 900; }

// The local time to show: the car's zone when known, else what the system says.
inline bool carLocalTime(time_t now, struct tm* out) {
    const long off = carClockOffset();
    if (off == kNoCarClock) return localtime_r(&now, out) != NULL;
    const time_t shifted = now + off;
    return gmtime_r(&shifted, out) != NULL;
}

inline std::string clockLine(const struct tm& t, bool h24) {
    static const char* const kDays[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    const char* day = (t.tm_wday >= 0 && t.tm_wday < 7) ? kDays[t.tm_wday] : "";
    const int hour = (t.tm_hour >= 0 && t.tm_hour < 24) ? t.tm_hour : 0;
    const int min = (t.tm_min >= 0 && t.tm_min < 60) ? t.tm_min : 0;
    char buf[32];
    if (h24) snprintf(buf, sizeof(buf), "%s %02d:%02d", day, hour, min);
    else snprintf(buf, sizeof(buf), "%s %d:%02d %s", day, hour % 12 ? hour % 12 : 12, min, hour < 12 ? "AM" : "PM");
    return buf;
}

} // namespace kombinav
} // namespace nbt

#endif
