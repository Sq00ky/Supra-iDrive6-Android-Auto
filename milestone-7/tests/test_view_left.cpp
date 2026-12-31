// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/view_left.hpp, with the event orders of the car log of 2026-12-28.
#include "../rhmiapp/view_left.hpp"
#include <assert.h>
#include <stdio.h>

int main() {
    {   // Android Auto on screen, reverse, camera, BACK (742.8 .. 748.8 s)
        nbt::ViewLeft v;
        v.onState(true, false);                          // gear R
        v.onState(true, true);                           // context 692
        assert(!v.onFocus(false, true));
        assert(v.onFocus(true, true));
        assert(!v.onFocus(true, true));                  // once
    }
    {   // From iDrive's main menu: our page had no focus to lose (773.7 .. 777.9 s)
        nbt::ViewLeft v;
        v.onState(true, false);
        v.onState(true, true);
        v.onState(true, false);                          // context 50010: the camera is gone, gear and sensors are not
        assert(v.onFocus(true, true));
    }
    {   // Our own page gets the focus between the gear and the camera picture: the camera is still to come
        nbt::ViewLeft v;
        v.onState(true, false);
        assert(!v.onFocus(true, true));
        v.onState(true, true);
        assert(!v.onFocus(false, true));
        assert(v.onFocus(true, true));
    }
    {   // The view ended by itself: the normal rules bring Android Auto back
        nbt::ViewLeft v;
        v.onState(true, true);
        v.onState(false, false);
        assert(!v.onFocus(true, false));
        v.onState(true, false);                          // and nothing is left over for the next time
        assert(!v.onFocus(true, true));
    }
    {   // An ordinary iDrive screen before reversing is not a view
        nbt::ViewLeft v;
        assert(!v.onFocus(false, false));
        v.onState(true, false);
        assert(!v.onFocus(true, true));
    }
    printf("test_view_left: all passed\n");
    return 0;
}
