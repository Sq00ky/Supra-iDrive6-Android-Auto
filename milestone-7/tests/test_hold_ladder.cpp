// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/hold_ladder.hpp: the attempt to get iDrive onto the blank state when it does not come at once.
#include "../rhmiapp/hold_ladder.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt::holdladder;

static const bool MENU = true, IDRIVE = false;
static const uint32_t STILL = 0xFFFFFFFFu;   // iDrive's screen has not changed for ages

// Fires what next() asks for at `t`, as the app does.
// Times in this test are odd: the ladder stamps "now | 1u", so an even time would be stamped 1 ms later.
static Step step(Ladder& l, uint32_t t, bool menu = IDRIVE, int budget = 40, uint32_t stable = STILL) {
    Step s = l.next(t, menu, budget, stable);
    if (s != kWait && s != kGiveUp) l.fired(t);
    return s;
}

int main() {
    // 1. From iDrive's own screens: the caller's event 52, then our menu, state 13 by its HMI id, the Media/Radio list,
    //    our menu, the main menu, our menu - a poll or two apart (iDrive needs up to a second to show a state).
    {
        Ladder l;
        l.fired(10001);                                          // event 52 when Android Auto starts wanting the screen
        assert(l.count() == 1);
        assert(step(l, 11001) == kWait);
        assert(step(l, 11899) == kWait);
        assert(step(l, 11901) == kOpenMenu);
        assert(step(l, 13701) == kWait);
        assert(step(l, 13801) == kAskNative);
        assert(step(l, 15701) == kMediaList);
        assert(step(l, 17601) == kOpenMenu);
        assert(step(l, 19501) == kGoHome);
        assert(step(l, 21401) == kOpenMenu);
        assert(l.count() == 7);
        // 2. Then every 6 s: native, state, menu.
        assert(step(l, 27301) == kWait);
        assert(step(l, 27401) == kAskNative);
        assert(step(l, 33401) == kAskState);
        assert(step(l, 39401) == kOpenMenu);
        assert(l.count() == 10);
        // 3. Then after long pauses, and only on a screen that has stood still for 10 s.
        assert(step(l, 69301) == kWait);                         // 29.9 s
        assert(step(l, 69401, IDRIVE, 40, 9999) == kWait);       // due, but the screen changed 10 s ago: not yet
        assert(step(l, 75001, IDRIVE, 40, 10000) == kAskNative);
        assert(step(l, 105001) == kOpenMenu);                    // 30 s
        assert(step(l, 164999) == kWait);
        assert(step(l, 165001) == kAskState);                    // 60 s
        assert(step(l, 225001) == kAskNative);                   // 60 s
        assert(step(l, 345001) == kOpenMenu);                    // 120 s
        assert(step(l, 465001) == kAskState);                    // 120 s
        assert(l.count() == 16 && !l.gaveUp());
        // 4. Sixteen requests and the attempt is over, once.
        assert(step(l, 465101) == kGiveUp && l.gaveUp());
        for (uint32_t t = 466000; t < 2000000; t += 5000) assert(step(l, t) == kWait);
        // 5. A screen change after that: three more requests once the new screen stands still for 4 s.
        l.screenChanged();
        assert(l.inShortAttempt() && l.rearms() == 1);
        assert(step(l, 2000001, IDRIVE, 40, 3999) == kWait);
        assert(step(l, 2000501, IDRIVE, 40, 4000) == kOpenMenu);
        assert(step(l, 2002301, IDRIVE, 40, 6000) == kWait);
        assert(step(l, 2002401, IDRIVE, 40, 6000) == kAskNative);
        assert(step(l, 2004301, IDRIVE, 40, 8000) == kAskState);
        assert(!l.inShortAttempt());
        assert(step(l, 2010000) == kWait);                       // given up before: still
        l.screenChanged();
        l.screenChanged();                                       // ignored: a short attempt is running
        assert(l.rearms() == 2);
        for (int i = 0; i < 3; ++i) assert(step(l, 2020000 + 2000u * (uint32_t)i) != kWait);
        l.screenChanged();
        for (int i = 0; i < 3; ++i) assert(step(l, 2030000 + 2000u * (uint32_t)i) != kWait);
        assert(l.rearms() == 3);
        l.screenChanged();                                       // at most three per episode
        assert(!l.inShortAttempt() && step(l, 2040000) == kWait);
        // A new episode starts over.
        l.reset();
        assert(!l.gaveUp() && l.count() == 0 && l.rearms() == 0);
        assert(step(l, 2100000) == kAskState);                   // nothing fired yet: the state first
    }
    // 6. A screen change during the first ten requests changes nothing: the schedule is still running.
    {
        Ladder l;
        l.fired(1000);
        l.screenChanged();
        assert(!l.inShortAttempt());
        assert(step(l, 2901) == kOpenMenu);
    }
    // 7. Our menu has the focus (our own event 53 was taken, or the driver opened the entry): only the state is asked
    //    for, whatever is due - never a native move away from it.
    {
        Ladder l;
        l.fired(1000);
        for (int i = 0; i < 9; ++i) assert(step(l, 3000 + 7000u * (uint32_t)i, MENU) == kAskState);
        assert(l.count() == 10);
    }
    // 8. No budget left from the background (a car that refused them all): give up at once, fire nothing.
    {
        Ladder l;
        l.fired(1000);
        assert(step(l, 3000, IDRIVE, 0) == kGiveUp);
        assert(step(l, 4000, IDRIVE, 5) == kWait);               // stays given up until reset
    }
    // 9. The 32-bit clock wraps; a "| 1u" stamp can be 1 ms ahead.
    {
        Ladder l;
        l.fired(0xFFFFFFF0u);
        assert(step(l, 0xFFFFFFF0u) == kWait);                   // stamp is 0xFFFFFFF1: 1 ms ahead, no underflow
        assert(step(l, 0x00000400u) == kWait);                   // ~1 s later, across the wrap
        assert(step(l, 0x00000800u) == kOpenMenu);               // ~2 s later
    }
    printf("test_hold_ladder OK\n");
    return 0;
}
