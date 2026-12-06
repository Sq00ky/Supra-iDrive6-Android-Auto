// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef SCREEN_GATE_HPP
#define SCREEN_GATE_HPP

// Screen gate (issue #40): Android Auto is on screen only while iDrive sits on the iDrive app's blank state.
//
// The controller's messages are copies: iDrive gets every turn, push, tilt and key the phone gets, and acts on whatever
// it shows under the picture (a call from the phone book, the radio, split-screen settings: F30 NBTevo_Y24073J logs).
// The only thing that makes iDrive inert is the iDrive app's blank state 13 (the Fork F hold), and iDrive honours the
// request for it only while that app is the active one. When Android Auto comes up by itself (start with the car, a
// phone that reconnects) the request can be refused, and until v1.9.57 the picture went up anyway.
//
// So the picture now waits for the hold. The iDrive app reports "hold <n>" on the control port:
//   0  iDrive is not on the blank state
//   1  it is (or a phone call that started with the picture up, where iDrive shows its own call screen)
//   2  the driver asked for Android Auto from our menu and iDrive still refuses the state: show it anyway
// and the daemon's state file tells the app that Android Auto wants the screen (its fourth field), so the app asks for
// the state before anything is shown.
//   - Not on screen yet: it comes up only once the app reports 1 (or 2).
//   - On screen: a hard key takes iDrive off the state for a moment and the app puts it back, so a report of 0 is
//     tolerated for graceMs. After that Android Auto steps aside until the state is back: whatever took iDrive's focus
//     is then visible, and the knob drives what the driver sees.
// An app that never reports (one without this gate, or NBT_AA_HOLD=0) gates nothing, and NBT_AA_HOLD_GATE=0 turns the
// gate off.
//
// Pure logic, no I/O: times are monotonic ms from the caller, unit test tests/test_screen_gate.cpp.

#include <stdint.h>

namespace nbt {
namespace screengate {

// Milliseconds from then to now on a wrapping clock. A stamp made with "| 1u" can be 1 ms ahead of now: never below 0.
inline uint32_t since(uint32_t now, uint32_t then) {
    int32_t d = (int32_t)(now - then);
    return d < 0 ? 0u : (uint32_t)d;
}

enum { kNeverReported = -1, kUnheld = 0, kHeld = 1, kShowAnyway = 2 };

class Gate {
public:
    Gate() : enabled_(true), graceMs_(4000), unheldMs_(0), waitMs_(0) {}

    void configure(bool enabled, uint32_t graceMs) {
        enabled_ = enabled;
        graceMs_ = graceMs;
    }

    // want: a phone session is up and nothing else owns the screen (reverse, park assist, a camera, the driver's exit).
    // shown: Android Auto is on screen now. hold: the iDrive app's last report (kNeverReported until the first one).
    // Returns whether Android Auto may be on screen.
    bool allow(bool want, bool shown, int hold, uint32_t now) {
        if (!want) {
            unheldMs_ = 0;
            waitMs_ = 0;
            return false;
        }
        if (!enabled_ || hold != kUnheld) {              // off, never reported, held, or shown anyway
            unheldMs_ = 0;
            waitMs_ = 0;
            return true;
        }
        if (shown) {
            if (!unheldMs_) unheldMs_ = now | 1u;
            if (since(now, unheldMs_) < graceMs_) return true;
        }
        if (!waitMs_) waitMs_ = now | 1u;
        return false;
    }

    // Wanted, but held back until iDrive is on the blank state. waitedMs: for how long.
    bool waiting() const { return waitMs_ != 0; }
    uint32_t waitedMs(uint32_t now) const { return waitMs_ ? since(now, waitMs_) : 0u; }
    // On screen with iDrive off the blank state: for how long.
    uint32_t unheldForMs(uint32_t now) const { return unheldMs_ ? since(now, unheldMs_) : 0u; }
    bool enabled() const { return enabled_; }
    uint32_t graceMs() const { return graceMs_; }

private:
    bool enabled_;
    uint32_t graceMs_;
    uint32_t unheldMs_;    // on screen, and the app reported 0 since then (0 = not the case)
    uint32_t waitMs_;      // held back since then (0 = not the case)
};

} // namespace screengate
} // namespace nbt

#endif
