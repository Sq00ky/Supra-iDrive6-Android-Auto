// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/log_ring.hpp: whole-or-nothing push, drop counting, wrap-around, crash spans.
#include "log_ring.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

using nbt::LogRing;

static void testPushPop() {
    LogRing r(16);
    bool half = true;
    assert(r.push("abc\n", 4, &half) && !half);
    assert(r.push("defgh\n", 6, &half) && half);   // 10 of 16
    char out[32];
    uint32_t dl = 99;
    uint64_t db = 99;
    size_t n = r.pop(out, sizeof(out), &dl, &db);
    assert(n == 10 && !memcmp(out, "abc\ndefgh\n", 10) && dl == 0 && db == 0);
    assert(r.used() == 0 && r.pushedBytes() == 10);
}

static void testDropNewest() {
    LogRing r(16);
    assert(r.push("0123456789\n", 11));
    assert(!r.push("toolong\n", 8));   // 11 + 8 > 16: the new line goes, the old one stays whole
    assert(!r.push("x\nyyyy\n", 7));
    assert(r.push("ok\n", 3));          // still fits
    char out[32];
    uint32_t dl = 0;
    uint64_t db = 0;
    size_t n = r.pop(out, sizeof(out), &dl, &db);
    assert(n == 14 && !memcmp(out, "0123456789\nok\n", 14));
    assert(dl == 2 && db == 15);
    n = r.pop(out, sizeof(out), &dl, &db);   // counters were reset by the first pop
    assert(n == 0 && dl == 0 && db == 0);
}

static void testWrapAndSpans() {
    LogRing r(8);
    char out[16];
    assert(r.push("abcde", 5));
    assert(r.pop(out, 3) == 3 && !memcmp(out, "abc", 3));   // head at 3, "de" left
    assert(r.push("fghij", 5));                              // wraps: 7 used
    const char *a, *b;
    size_t an, bn;
    r.spans(&a, &an, &b, &bn);
    assert(an + bn == 7);
    char joined[16];
    memcpy(joined, a, an);
    memcpy(joined + an, b, bn);
    assert(!memcmp(joined, "defghij", 7));
    assert(r.pop(out, 4) == 4 && !memcmp(out, "defg", 4));   // pop limited by max
    assert(r.pop(out, sizeof(out)) == 3 && !memcmp(out, "hij", 3));
}

int main() {
    testPushPop();
    testDropNewest();
    testWrapAndSpans();
    printf("test_log_ring: OK\n");
    return 0;
}
