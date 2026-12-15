// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/screen_gate.hpp: Android Auto is on screen only while iDrive sits on the iDrive app's blank state.
#include "screen_gate.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt::screengate;

static const bool WANT = true, SHOWN = true, HIDDEN = false;

int main() {
    // 1. An app that never reports (one without the gate, or NBT_AA_HOLD=0): nothing is gated.
    {
        Gate g;
        assert(g.allow(WANT, HIDDEN, kNeverReported, 1000));
        assert(g.allow(WANT, SHOWN, kNeverReported, 2000));
        assert(!g.waiting());
    }
    // 2. Start with the car on a unit that refuses the state from its own screens (F30 NBTevo_Y24073J): the picture
    //    stays down for as long as the app reports 0, and comes up the moment it reports 1.
    {
        Gate g;
        for (uint32_t t = 1000; t < 121000; t += 250) assert(!g.allow(WANT, HIDDEN, kUnheld, t));
        assert(g.waiting() && g.waitedMs(121000) >= 119000);
        assert(g.allow(WANT, HIDDEN, kHeld, 121000));
        assert(!g.waiting() && g.waitedMs(121250) == 0);
    }
    // 3. On screen, a hard key takes iDrive off the state and the app puts it back within the grace: nothing happens.
    {
        Gate g;
        g.configure(true, 4000);
        assert(g.allow(WANT, SHOWN, kHeld, 10000));
        assert(g.allow(WANT, SHOWN, kUnheld, 10250));
        assert(g.allow(WANT, SHOWN, kUnheld, 12000));
        assert(g.unheldForMs(12000) >= 1700);
        assert(g.allow(WANT, SHOWN, kHeld, 12250));
        assert(g.unheldForMs(12500) == 0);
        // a second, later loss gets the whole grace again
        assert(g.allow(WANT, SHOWN, kUnheld, 20000));
        assert(g.allow(WANT, SHOWN, kUnheld, 23900));
    }
    // 4. On screen and iDrive stays off the state: Android Auto steps aside after the grace and stays down until the
    //    state is back, however long that takes.
    {
        Gate g;
        g.configure(true, 4000);
        assert(g.allow(WANT, SHOWN, kHeld, 10000));
        assert(g.allow(WANT, SHOWN, kUnheld, 10250));
        assert(g.allow(WANT, SHOWN, kUnheld, 14000));
        assert(!g.allow(WANT, SHOWN, kUnheld, 14300));       // 4050 ms off the state
        assert(g.waiting());
        for (uint32_t t = 14500; t < 60000; t += 250) assert(!g.allow(WANT, HIDDEN, kUnheld, t));
        assert(g.allow(WANT, HIDDEN, kHeld, 60000));
        assert(g.allow(WANT, SHOWN, kHeld, 60250));
        // and the next loss is tolerated for the grace again, not counted from the old one
        assert(g.allow(WANT, SHOWN, kUnheld, 61000));
        assert(g.allow(WANT, SHOWN, kUnheld, 64900));
        assert(!g.allow(WANT, SHOWN, kUnheld, 65100));
    }
    // 5. The driver asked from our menu and iDrive refuses the state (a unit that never takes it): shown anyway.
    {
        Gate g;
        assert(!g.allow(WANT, HIDDEN, kUnheld, 1000));
        assert(g.allow(WANT, HIDDEN, kShowAnyway, 7000));
        assert(g.allow(WANT, SHOWN, kShowAnyway, 60000));
    }
    // 6. Nothing wanted (no session, reverse, the driver's exit): never shown, and the timers start over.
    {
        Gate g;
        assert(!g.allow(WANT, HIDDEN, kUnheld, 1000));
        assert(g.waiting());
        assert(!g.allow(false, HIDDEN, kUnheld, 2000));
        assert(!g.waiting());
        assert(!g.allow(false, HIDDEN, kHeld, 3000));
        assert(g.allow(WANT, HIDDEN, kHeld, 4000));
        // reverse with the picture up and iDrive off the state for the camera: back with a fresh grace
        assert(g.allow(WANT, SHOWN, kUnheld, 5000));
        assert(!g.allow(false, SHOWN, kUnheld, 6000));
        assert(!g.allow(false, HIDDEN, kUnheld, 30000));
        assert(!g.allow(WANT, HIDDEN, kUnheld, 30250));      // not shown: waits for the state, no grace
        assert(g.allow(WANT, HIDDEN, kHeld, 30500));
    }
    // 7. NBT_AA_HOLD_GATE=0: as before the gate, whatever the app reports.
    {
        Gate g;
        g.configure(false, 4000);
        assert(g.allow(WANT, HIDDEN, kUnheld, 1000));
        assert(g.allow(WANT, SHOWN, kUnheld, 100000));
        assert(!g.allow(false, SHOWN, kUnheld, 100250));
        assert(!g.waiting());
    }
    // 8. The 32-bit millisecond clock wraps after 49 days, and a "| 1u" stamp can be 1 ms ahead of now.
    {
        Gate g;
        g.configure(true, 4000);
        assert(g.allow(WANT, SHOWN, kHeld, 0xFFFFF000u));
        assert(g.allow(WANT, SHOWN, kUnheld, 0xFFFFFF00u));  // stamp 0xFFFFFF01
        assert(g.allow(WANT, SHOWN, kUnheld, 0xFFFFFF00u));  // now 1 ms before the stamp: no underflow
        assert(g.allow(WANT, SHOWN, kUnheld, 0x00000800u));  // ~2.3 s later, across the wrap
        assert(!g.allow(WANT, SHOWN, kUnheld, 0x00001000u)); // ~4.3 s later
        assert(since(5, 6) == 0 && since(0x10u, 0xFFFFFFF0u) == 0x20u);
    }
    printf("test_screen_gate OK\n");
    return 0;
}
