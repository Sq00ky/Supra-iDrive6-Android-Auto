// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// source_watch: pause Android Auto when the car hands the speakers to another source (C03 ConnectionMaster table).
// The C03 payloads below are the real frames captured on an F30 while switching MEDIA/FM (src-switch.pcap, 2026-12-08).
#include "car/source_watch.hpp"

#include <assert.h>
#include <stdio.h>

using namespace nbt;

#define ARR(a) a, sizeof(a)

// Real captured C03 payloads: header 00 00, then one 3-byte entry (ConnId hi, ConnId lo, state).
static const uint8_t kFm[] = {0x00, 0x00, 0x00, 0x01, 0x00};   // FM audible -> ConnId 0x0001
static const uint8_t kAa[] = {0x00, 0x00, 0x01, 0xd0, 0x00};   // Android Auto audible -> ConnId 0x01d0
static const uint8_t kNone[] = {0x00, 0x00};                   // empty table: nothing audible

static void testDecode() {
    assert(audibleConnId(ARR(kFm)) == 0x0001);
    assert(audibleConnId(ARR(kAa)) == 0x01d0);
    assert(audibleConnId(ARR(kNone)) == 0);
    assert(audibleConnId(NULL, 0) == 0);
    const uint8_t bad[] = {0x00, 0x00, 0x00, 0x01};            // length not 2 + 3k
    assert(audibleConnId(ARR(bad)) == 0);
    // A non-audible entry (state != 0) is skipped.
    const uint8_t muted[] = {0x00, 0x00, 0x00, 0x01, 0x02};
    assert(audibleConnId(ARR(muted)) == 0);
}

// FM -> MEDIA -> FM, the phone playing throughout: pause fires once per hand-away, resets when Android Auto is back.
static void testPauseOnSwitch() {
    SourceWatch w(0x1d0);
    assert(!sourceWatchOnC03(w, ARR(kAa), true));    // Android Auto takes the speakers: we own them
    assert(sourceWatchOnC03(w, ARR(kFm), true));     // FM takes over while playing -> pause once
    assert(!sourceWatchOnC03(w, ARR(kFm), true));    // still FM: no repeat
    assert(!sourceWatchOnC03(w, ARR(kAa), true));    // back to Android Auto: armed again
    assert(sourceWatchOnC03(w, ARR(kFm), true));     // FM again -> pause again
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

// If Android Auto never held the speakers (it was never the audible source), picking FM does nothing.
static void testNeverOwnedNoPause() {
    SourceWatch w(0x1d0);
    assert(!sourceWatchOnC03(w, ARR(kFm), true));
    assert(!sourceWatchOnC03(w, ARR(kFm), true));
}

int main() {
    testDecode();
    testPauseOnSwitch();
    testGapDoesNotLoseOwnership();
    testOnlyWhenPlaying();
    testNeverOwnedNoPause();
    printf("test_source_watch: OK\n");
    return 0;
}
