// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// What serviceHold() does when iDrive keeps state 13 visible but takes its focus away (host-tested in
// tests/test_hold_rules.cpp).
//
// #400 (F30, NBTevo_Y24073J, v1.9.124, "Show iDrive warnings" off): a driving-mode change raises iDrive's mode display
// (context 1695) for ~8 s. The change counts as driver input for 5 s only, event 52 is refused while the display is up,
// so the 4th check (7 s after the change) took it for a car screen and Android Auto stepped aside until the entry was
// chosen: the driver was left on "Connected over Wi-Fi". The display closes by itself and iDrive gives the focus back
// to state 13, so for 15 s after a driving-mode / DSC change we only wait: no step-aside, no event 52.
#ifndef NBT_HOLD_RULES_HPP
#define NBT_HOLD_RULES_HPP

namespace nbt {

static const int kDriveModeDisplayS = 15;   // driving-mode / DSC display: 2.6-8 s in the car logs, plus margin

enum FocusLossAction {
    FL_WAIT,          // iDrive's driving-mode / DSC display: it gives the focus back by itself
    FL_CAR_ASIDE,     // a car screen with no driver input: step aside until the entry is chosen
    FL_WARN_ASIDE,    // Show iDrive warnings: ask the overlay watch to step aside until it closes
    FL_REHOLD         // event 52 back to state 13 (OPTIONS panel and the like)
};

struct FocusLossIn {
    bool input;              // driver input at any check of this focus loss
    bool blocked;            // reverse gear / park assist: left to that logic
    bool carAside;           // NBT_AA_CAR_ASIDE (default on)
    bool warnings;           // Show iDrive warnings
    bool driveModeDisplay;   // a driving-mode / DSC change in the last kDriveModeDisplayS seconds
};

inline FocusLossAction focusLossAction(const FocusLossIn& in) {
    if (in.blocked) return FL_REHOLD;          // the camera / park assist logic decides (as before)
    if (in.driveModeDisplay) return FL_WAIT;
    if (in.input) return FL_REHOLD;
    if (in.carAside && !in.warnings) return FL_CAR_ASIDE;
    if (in.warnings) return FL_WARN_ASIDE;
    return FL_REHOLD;
}

}  // namespace nbt

#endif
