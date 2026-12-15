// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/favourite_hold.hpp, replaying the J29 car log of 2026-12-15.
#include "../rhmiapp/favourite_hold.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt::favhold;

int main() {
    // 1. AA comes on screen while key 1's strip is up: the rise stays pending, then the next poll sees it.
    int prev = 0;
    prev = prevOverlayDuringPeek(true, prev);            // 891.03: connected, overlay 1, peek 1
    assert(prev == 0);
    prev = prevOverlayDuringPeek(true, prev);            // still in the strip: still pending
    assert(prev == 0);
    const bool overlay = true;
    const bool rose = overlay && !prev;                  // first poll after the strip (serviceHold's own test)
    assert(rose);
    // a fall during the strip is taken as known (no Go Home afterwards)
    assert(prevOverlayDuringPeek(false, 1) == 0);
    assert(prevOverlayDuringPeek(false, 0) == 0);
    // an overlay already known stays known
    assert(prevOverlayDuringPeek(true, 1) == 1);
    printf("rise during the strip OK\n");

    // 2. Favourite 2 takes iDrive off state 13 during its strip: step aside now.
    assert(stepAsideNow(false, true, false, true, true, true));
    assert(!stepAsideNow(true, true, false, true, true, true));     // state 13 became visible: nothing to do
    assert(!stepAsideNow(false, false, false, true, true, true));   // not holding (already aside, reverse, call)
    assert(!stepAsideNow(false, true, true, true, true, true));     // hide already sent
    assert(!stepAsideNow(false, true, false, false, true, true));   // no favourite strip: the usual hard-key logic
    assert(!stepAsideNow(false, true, false, true, false, true));   // no phone session
    assert(!stepAsideNow(false, true, false, true, true, false));   // Android Auto not on screen
    printf("step aside on a favourite OK\n");

    printf("[PASS] test_favourite_hold\n");
    return 0;
}
