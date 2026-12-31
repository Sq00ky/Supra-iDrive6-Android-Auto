// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: MENU short press vs hold (car/menu_hold.hpp, NBT_MENU_HOLD_MS, #545).
#include "car/menu_hold.hpp"
#include <stdio.h>
#include <assert.h>
using nbt::car::MenuHold;

static void testShortPress() {
    MenuHold h;
    assert(!h.timing());
    assert(h.down(1000));
    assert(h.timing());
    assert(!h.tick(1500, 1000));                     // not long enough yet
    assert(h.heldMs(1500) == 500);
    assert(h.up(false) == MenuHold::kShort);         // the phone gets Home now
    assert(!h.timing());
    assert(!h.tick(5000, 1000));                     // nothing left to fire
}

static void testHold() {
    MenuHold h;
    assert(h.down(1000));
    assert(!h.tick(1999, 1000));
    assert(h.tick(2000, 1000));                      // fires once at the hold time
    assert(!h.timing());                             // overlay back to normal: Android Auto is minimizing
    assert(!h.tick(3000, 1000));                     // and only once
    assert(h.up(false) == MenuHold::kAfterHold);     // release swallowed
}

static void testAutoRepeat() {
    MenuHold h;
    assert(h.down(1000));
    assert(!h.down(1400));                           // a repeated down does not restart the timer
    assert(h.tick(2000, 1000));
    assert(!h.down(2100));                           // nor after the hold fired, until the release
    assert(h.up(false) == MenuHold::kAfterHold);
    assert(h.down(3000));                            // the next press starts afresh
    assert(h.up(false) == MenuHold::kShort);
}

static void testNotHeldAndCancel() {
    MenuHold h;
    assert(h.up(false) == MenuHold::kNotHeld);       // a release whose press went to iDrive
    assert(h.down(1000));
    assert(h.up(true) == MenuHold::kCancelled);      // MOST link lost while down: the phone gets nothing
    assert(h.up(false) == MenuHold::kNotHeld);
}

static void testWrap() {
    MenuHold h;
    assert(h.down(0xFFFFFF00u));                     // monoMs() wraps every 49 days
    assert(!h.tick(0x00000100u, 1000));              // 512 ms later, across the wrap
    assert(h.tick(0x00000300u, 1000));
}

int main() {
    testShortPress();
    testHold();
    testAutoRepeat();
    testNotHeldAndCancel();
    testWrap();
    printf("test_menu_hold: OK\n");
    return 0;
}
