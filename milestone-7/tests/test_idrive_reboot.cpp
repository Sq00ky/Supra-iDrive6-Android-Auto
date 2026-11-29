// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/idrive_reboot.hpp: the "Restart iDrive" confirmation and its guards.
#include "../rhmiapp/idrive_reboot.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt::idrivereboot;

static Press at(long nowS, int gear, bool armed, long armedAtS, bool update = false, bool busy = false) {
    Press p;
    p.armed = armed;
    p.armedAtS = armedAtS;
    p.nowS = nowS;
    p.gear = gear;
    p.updateActive = update;
    p.busy = busy;
    return p;
}

int main() {
    const long t0 = 1793836800L;

    // One press never executes: it only arms, and the row says "press again".
    assert(decide(at(t0, 3, false, 0)) == kArm);
    assert(decide(at(t0, 1, false, 0)) == kArm);          // N is a rest position too
    assert(decide(at(t0, -1, false, 0)) == kArm);         // gear unknown yet (nothing before the first shift)

    // Two presses inside the window execute, exactly at the edge and not after it.
    assert(decide(at(t0 + 1, 3, true, t0)) == kExecute);
    assert(decide(at(t0 + kConfirmWindowS, 3, true, t0)) == kExecute);
    assert(decide(at(t0 + kConfirmWindowS + 1, 3, true, t0)) == kArm);   // expired: this press re-arms

    // A driving gear is refused, first or second press, and an arm from before does not survive it.
    for (int g = 4; g <= 14; ++g) {
        assert(decide(at(t0, g, false, 0)) == kRefuseMoving);
        assert(decide(at(t0 + 1, g, true, t0)) == kRefuseMoving);
    }
    assert(decide(at(t0, kGearReverse, false, 0)) == kRefuseMoving);
    assert(gearMeansMoving(kGearReverse) && !gearMeansMoving(kGearPark) && !gearMeansMoving(kGearNeutral));
    assert(!gearMeansMoving(0) && !gearMeansMoving(15) && !gearMeansMoving(-1000));   // unknown: not a "moving"

    // A software update blocks both presses, and it wins over everything else.
    assert(decide(at(t0, 3, false, 0, true)) == kRefuseUpdate);
    assert(decide(at(t0 + 1, 3, true, t0, true)) == kRefuseUpdate);
    assert(decide(at(t0, 5, false, 0, true)) == kRefuseUpdate);

    // A stop/restart already running blocks the row.
    assert(decide(at(t0, 3, false, 0, false, true)) == kRefuseBusy);
    assert(decide(at(t0 + 1, 3, true, t0, false, true)) == kRefuseBusy);

    // A zero timestamp is never a valid arm (time() may fail): it re-arms instead of executing.
    assert(decide(at(t0, 3, true, 0)) == kArm);

    printf("test_idrive_reboot: all passed\n");
    return 0;
}
