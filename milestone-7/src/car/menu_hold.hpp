// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// MENU on the iDrive controller with NBT_MENU_HOLD_MS set (#545): a short press is Android Auto's Home, as without it;
// held that long, Android Auto minimizes and iDrive gets its main menu. Off (0) by default; "MENU key opens iDrive"
// wins over it (MENU is then always iDrive's).
//
// It works like the BACK hold: while MENU is down nbt-aad reports overlay 2 ("a key is held"), so the iDrive app leaves
// iDrive alone; the hold then minimizes Android Auto from the main loop, and the iDrive app, seeing it step aside, sends
// iDrive to its main menu (event 50). So it does not depend on iDrive having seen the press: the same with a key hook that
// keeps MENU from iDrive (#561) and without one. A short press reaches the phone only at the release.
//
// The press and the release come on the MOST client thread, tick() on the main loop: one word of state, as g_backState.
// Pure logic, host-tested in tests/test_menu_hold.cpp.
#ifndef CAR_MENU_HOLD_HPP
#define CAR_MENU_HOLD_HPP

#include <stdint.h>

namespace nbt {
namespace car {

class MenuHold {
public:
    enum Release {
        kNotHeld = 0,    // no press was timed (it went to iDrive, or the hold is off): nothing to do
        kShort,          // let go before the hold time: the phone gets the press now
        kAfterHold,      // the hold already minimized Android Auto: the release is swallowed
        kCancelled       // the MOST link went away with MENU down: not a short press, the phone gets nothing
    };

    MenuHold() : state_(kIdle), downMs_(0) {}

    // A MENU press while Android Auto has the screen. False for an auto-repeat (the timer keeps running from the first).
    bool down(uint32_t nowMs) {
        if (state_ != kIdle) return false;
        downMs_ = nowMs;
        state_ = kTiming;
        return true;
    }
    // Main loop: true once, when the press has been held holdMs.
    bool tick(uint32_t nowMs, uint32_t holdMs) {
        if (state_ != kTiming || (uint32_t)(nowMs - downMs_) < holdMs) return false;
        state_ = kFired;
        return true;
    }
    Release up(bool cancel) {
        const int s = state_;
        state_ = kIdle;
        if (s == kIdle) return kNotHeld;
        if (cancel) return kCancelled;
        return s == kFired ? kAfterHold : kShort;
    }
    bool timing() const { return state_ == kTiming; }   // overlay 2: the iDrive app must not re-hold now
    uint32_t heldMs(uint32_t nowMs) const { return (uint32_t)(nowMs - downMs_); }

private:
    enum { kIdle = 0, kTiming = 1, kFired = 2 };
    volatile int state_;
    volatile uint32_t downMs_;
};

}  // namespace car
}  // namespace nbt

#endif
