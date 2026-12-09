// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// source_watch: pause Android Auto when the car hands the speakers to another source (C03 ConnectionMaster table).
// The C03 payloads below are the real frames captured on a G30 (ivo1bg, PR #454, NBT_MOST_LOG=1, 2026-12-09) while
// switching AA <-> FM / USB / CD. 0x1c1 (eSRC_TEL_REF) is an always-on phone reference, often listed first; it is why
// "the first up entry" is not the audible source and the watch tracks 0x1d0's presence instead.
#include "car/source_watch.hpp"

#include <assert.h>
#include <stdio.h>

using namespace nbt;

#define ARR(a) a, sizeof(a)

// Real captured C03 payloads: header 00 00, then 3-byte entries (ConnId hi, ConnId lo, state 00 = up).
static const uint8_t kFm[]  = {0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0xc1, 0x00};   // FM 0x001 + TEL_REF 0x1c1
static const uint8_t kAa[]  = {0x00, 0x00, 0x01, 0xc1, 0x00, 0x01, 0xd0, 0x00};   // TEL_REF 0x1c1 + AA 0x1d0
static const uint8_t kUsb[] = {0x00, 0x00, 0x01, 0xc1, 0x00, 0x03, 0x12, 0x00};   // TEL_REF + USB 0x312
static const uint8_t kCd[]  = {0x00, 0x00, 0x01, 0xc1, 0x00};                     // TEL_REF only (CD, no disc)
static const uint8_t kNone[] = {0x00, 0x00};                                      // empty table: nothing up

static void testTableHelpers() {
    assert(tableHasConn(ARR(kAa), 0x1d0));
    assert(!tableHasConn(ARR(kFm), 0x1d0));     // AA not in the FM table, even though 0x1c1 is up
    assert(!tableHasConn(ARR(kUsb), 0x1d0));
    assert(!tableHasConn(ARR(kCd), 0x1d0));
    assert(tableHasConn(ARR(kFm), 0x001));
    assert(tableHasAudible(ARR(kAa)));
    assert(tableHasAudible(ARR(kCd)));          // 0x1c1 alone still counts as "something is up"
    assert(!tableHasAudible(ARR(kNone)));
    assert(!tableHasAudible(NULL, 0));
    const uint8_t bad[] = {0x00, 0x00, 0x00, 0x01};   // length not 2 + 3k
    assert(!tableHasAudible(ARR(bad)));
    assert(!tableHasConn(ARR(bad), 0x001));
    // A down entry (state != 0) does not count.
    const uint8_t down[] = {0x00, 0x00, 0x01, 0xd0, 0x02};
    assert(!tableHasConn(ARR(down), 0x1d0));
    assert(!tableHasAudible(ARR(down)));
}

// AA -> FM -> AA -> USB -> AA -> CD -> AA, the phone playing throughout: pause fires once per hand-away, and re-arms
// each time AA is back in the table. 0x1c1 is present in every frame, so this is exactly the G30 case.
static void testPauseOnSwitch() {
    SourceWatch w(0x1d0);
    assert(!sourceWatchOnC03(w, ARR(kAa), true));    // AA in the table: we own the speakers
    assert(sourceWatchOnC03(w, ARR(kFm), true));     // AA gone, FM up -> pause once
    assert(!sourceWatchOnC03(w, ARR(kFm), true));    // still FM: no repeat
    assert(!sourceWatchOnC03(w, ARR(kAa), true));    // AA back: armed again
    assert(sourceWatchOnC03(w, ARR(kUsb), true));    // USB (0x312) -> pause, no USB handle needed
    assert(!sourceWatchOnC03(w, ARR(kAa), true));    // AA back
    assert(sourceWatchOnC03(w, ARR(kCd), true));     // CD adds no new entry (only 0x1c1) -> still a pause
}

// A momentary empty table between sources must not reset ownership or trigger a pause on its own.
static void testGapDoesNotLoseOwnership() {
    SourceWatch w(0x1d0);
    assert(!sourceWatchOnC03(w, ARR(kAa), true));    // own
    assert(!sourceWatchOnC03(w, ARR(kNone), true));  // transitional gap: ignored
    assert(sourceWatchOnC03(w, ARR(kFm), true));     // FM after the gap -> still a pause
}

static void testOnlyWhenPlaying() {
    SourceWatch w(0x1d0);
    assert(!sourceWatchOnC03(w, ARR(kAa), true));    // own
    assert(!sourceWatchOnC03(w, ARR(kFm), false));   // phone already paused: do nothing
}

// If Android Auto was never in the table, picking another source does nothing.
static void testNeverOwnedNoPause() {
    SourceWatch w(0x1d0);
    assert(!sourceWatchOnC03(w, ARR(kFm), true));
    assert(!sourceWatchOnC03(w, ARR(kUsb), true));
}

int main() {
    testTableHelpers();
    testPauseOnSwitch();
    testGapDoesNotLoseOwnership();
    testOnlyWhenPlaying();
    testNeverOwnedNoPause();
    printf("test_source_watch: OK\n");
    return 0;
}
