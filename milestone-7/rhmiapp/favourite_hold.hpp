// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Favourite keys over Android Auto: the two decisions the iDrive app makes about them, pure and host-tested
// (tests/test_favourite_hold.cpp).
//
// While a favourite key is touched over Android Auto, nbt-aad shows iDrive's favourites strip (the daemon's "peek"
// flag) and the app suspends its screen-hold logic. Car 2026-12-15 (J29, rhmiapp-108-temps2) showed two faults:
//  1. Android Auto came on screen (session start over iDrive's Sport displays) and key 1 was pressed 1.4 s later: the
//     first status poll that saw the overlay also saw the peek, recorded the overlay as already known and returned, so
//     the rise was lost. State 13 was never held, iDrive still believed Sport displays was on screen, and favourite 2
//     (Sport displays) changed nothing: Android Auto never stepped aside.
//  2. When state 13 was held, favourite 2 took iDrive to Sport displays 0.3 s after the press, but Android Auto only
//     stepped aside 1.2 s after it: the app waited for the strip to end (release + 450 ms) and then its 1 s poll.
#ifndef NBT_FAVOURITE_HOLD_HPP
#define NBT_FAVOURITE_HOLD_HPP

namespace nbt {
namespace favhold {

// The overlay value serviceHold() remembers while the strip is shown. A fall during the strip is the favourite's own
// doing and must not send iDrive to its main menu later, so it is taken as known; a rise is Android Auto coming on screen
// and stays pending (the remembered value keeps 0), so the first poll after the strip still holds state 13.
inline int prevOverlayDuringPeek(bool overlay, int prev) {
    if (overlay && !prev) return 0;
    return overlay ? 1 : 0;
}

// iDrive just left our blank state 13 (it is no longer visible). When that happens during a favourite key's strip, the
// key took iDrive to the favourite's screen: Android Auto steps aside at once, without waiting for the strip and the poll.
// Not when we are not holding (already aside, reverse, a call...) or a hide was already sent.
inline bool stepAsideNow(bool visible, bool holding, bool hideSent, bool peek, bool connected, bool overlay) {
    return !visible && holding && !hideSent && peek && connected && overlay;
}

}  // namespace favhold
}  // namespace nbt

#endif
