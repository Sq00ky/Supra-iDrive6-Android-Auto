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

namespace nbt {
namespace kombinav {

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
