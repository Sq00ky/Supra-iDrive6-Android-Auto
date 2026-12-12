// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/hold_rules.hpp: replays #400 (F30, NBTevo_Y24073J, v1.9.124) - a driving-mode change, iDrive's
// mode display (context 1695) holds state 13's focus for ~8 s, "Show iDrive warnings" off.
#include "../rhmiapp/hold_rules.hpp"
#include <assert.h>
#include <math.h>
#include <stdio.h>

using namespace nbt;

struct Result { int asideAt; int reholds; int waits; };

// The focus-loss branch of serviceHold() at the 1 s status poll: two unfocused polls in a row, then a decision; the
// change counts as driver input for 5 s (driverInputNow), whole seconds as time() gives them. withFix = false is the
// rule before the fix (no driving-mode display input).
static Result replay(double changeAt, double focusLost, double focusBack, bool warnings, bool withFix, bool reverse = false,
                     double until = 0) {
    Result r = { -1, 0, 0 };
    long change = (long)floor(changeAt);
    int unfocused = 0;
    bool unfocusedInput = false;
    if (until <= 0) until = focusBack + 5;
    for (double t = floor(focusLost) + 0.1; t < until; t += 1.0) {
        long now = (long)floor(t);
        bool lost = t >= focusLost && t < focusBack;
        if (!lost) { unfocused = 0; unfocusedInput = false; continue; }
        if (now - change < 5) unfocusedInput = true;
        if (++unfocused < 2) continue;
        unfocused = 0;
        FocusLossIn in;
        in.input = unfocusedInput;
        in.blocked = reverse;
        in.carAside = true;
        in.warnings = warnings;
        in.driveModeDisplay = withFix && now - change < kDriveModeDisplayS;
        unfocusedInput = false;
        switch (focusLossAction(in)) {
        case FL_WAIT: ++r.waits; break;
        case FL_REHOLD: ++r.reholds; break;
        case FL_CAR_ASIDE: case FL_WARN_ASIDE: if (r.asideAt < 0) r.asideAt = (int)(t * 10); return r;
        }
    }
    return r;
}

int main() {
    // 1. #400 mode 3 -> 7: change 1805.908, focus lost 1805.954, back on state 13 at 1813.946.
    {
        Result old = replay(1805.908, 1805.954, 1813.946, false, false);
        assert(old.asideAt >= 0);                       // what the reporter got: stepped aside, "Connected over Wi-Fi"
        assert(old.reholds >= 2);
        printf("before the fix: stepped aside at %.1f s after %d refused event 52s (as in the #400 log)\n",
               old.asideAt / 10.0, old.reholds);
        Result fix = replay(1805.908, 1805.954, 1813.946, false, true);
        assert(fix.asideAt < 0 && fix.reholds == 0 && fix.waits >= 3);
        printf("with the fix: waited %d checks, no step-aside, no event 52\n", fix.waits);
    }
    // 2. #400 mode 7 -> 3: change 1826.668, focus lost 1826.713, back 1834.688.
    {
        assert(replay(1826.668, 1826.713, 1834.688, false, false).asideAt >= 0);
        Result fix = replay(1826.668, 1826.713, 1834.688, false, true);
        assert(fix.asideAt < 0 && fix.reholds == 0);
        printf("mode 7 -> 3 OK\n");
    }
    // 3. Show iDrive warnings on: no event 52 at the display either (the overlay watch's 15 s guard already held).
    {
        Result fix = replay(1805.908, 1805.954, 1813.946, true, true);
        assert(fix.asideAt < 0 && fix.reholds == 0);
        printf("warnings on OK\n");
    }
    // 4. A screen that still holds the focus once the 15 s are over is a car screen again: stepped aside.
    {
        Result fix = replay(100.2, 100.3, 1e9, false, true, false, 140);
        assert(fix.asideAt >= 1150 && fix.asideAt < 1190);
        printf("still unfocused after 15 s: stepped aside at %.1f s\n", fix.asideAt / 10.0);
    }
    // 5. Reverse gear during the window: left to the camera logic, as before.
    {
        Result fix = replay(100.2, 100.3, 108.0, false, true, true);
        assert(fix.waits == 0 && fix.reholds >= 1 && fix.asideAt < 0);
        printf("reverse OK\n");
    }
    // 6. No driving-mode change: an OPTIONS panel with driver input is re-held, a car screen without it steps aside.
    {
        FocusLossIn in = { true, false, true, false, false };
        assert(focusLossAction(in) == FL_REHOLD);
        in.input = false;
        assert(focusLossAction(in) == FL_CAR_ASIDE);
        in.warnings = true;
        assert(focusLossAction(in) == FL_WARN_ASIDE);
        in.carAside = false; in.warnings = false;
        assert(focusLossAction(in) == FL_REHOLD);
        printf("rules without a driving-mode change unchanged\n");
    }
    printf("[PASS] test_hold_rules\n");
    return 0;
}
