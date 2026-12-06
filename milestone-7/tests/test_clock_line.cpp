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
    if (!fails) printf("[PASS] test_clock_line\n");
    return fails ? 1 : 0;
}
