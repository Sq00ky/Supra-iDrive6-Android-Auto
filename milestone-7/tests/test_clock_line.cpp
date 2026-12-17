// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The cluster's day/time line (cluster/clock_line.hpp).
#include <stdio.h>
#include <string.h>
#include "cluster/clock_line.hpp"
using nbt::kombinav::clockLine;
static int fails = 0;
static void check(int wday, int h, int m, bool h24, const char* want) {
    struct tm t;
    memset(&t, 0, sizeof(t));
    t.tm_wday = wday; t.tm_hour = h; t.tm_min = m;
    std::string got = clockLine(t, h24);
    if (got != want) { printf("FAIL %d %02d:%02d %s: got '%s' want '%s'\n", wday, h, m, h24 ? "24h" : "12h", got.c_str(), want); ++fails; }
}
int main() {
    check(0, 18, 42, false, "Sun 6:42 PM");
    check(0, 18, 42, true, "Sun 18:42");
    check(1, 0, 5, false, "Mon 12:05 AM");
    check(1, 0, 5, true, "Mon 00:05");
    check(6, 12, 0, false, "Sat 12:00 PM");
    check(3, 11, 59, false, "Wed 11:59 AM");
    check(9, 25, 70, false, " 12:00 AM");            // out of range never crashes
    {   // the car's frame from the log: 20:33:51 Sun 6 Dec 2026 local, system at 01:33:51 UTC Mon 7 Dec -> UTC-5
        const uint8_t f[11] = {0x00, 0x00, 0x01, 0x14, 0x21, 0x33, 0x06, 0x07, 0x0c, 0x07, 0xea};
        long wall = 0;
        if (!nbt::kombinav::parseCarClock(f, sizeof(f), &wall)) { printf("FAIL parse\n"); ++fails; }
        const long utc = nbt::kombinav::daysFromCivil(2026, 12, 7) * 86400L + 1 * 3600 + 33 * 60 + 51 + 7;  // 7 s skew
        const long off = nbt::kombinav::roundToQuarterHour(wall - utc);
        if (off != -5 * 3600) { printf("FAIL offset %ld\n", off); ++fails; }
        nbt::kombinav::carClockOffset() = off;
        struct tm t;
        nbt::kombinav::carLocalTime(time_t(utc), &t);
        std::string got = clockLine(t, false);
        if (got != "Sun 8:33 PM") { printf("FAIL car clock '%s'\n", got.c_str()); ++fails; }
        const uint8_t bad[11] = {0, 0, 1, 25, 0, 0, 6, 7, 12, 0x07, 0xea};
        if (nbt::kombinav::parseCarClock(bad, sizeof(bad), &wall)) { printf("FAIL bad accepted\n"); ++fails; }
    }
    if (!fails) printf("[PASS] test_clock_line\n");
    return fails ? 1 : 0;
}
