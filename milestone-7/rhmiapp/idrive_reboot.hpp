// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// "Restart iDrive" row: the confirmation + guard decision, pure logic (host-tested in
// tests/test_idrive_reboot.cpp). The row runs `OnOffDSICommander ecureset` - the HU's own full ECU reset,
// which the OnOff manager turns into its planned shutdown (persistency flush, ordered app stop, audio mute)
// and then resets the head unit through its V850. Evidence and alternatives: docs/idrive-reboot.md.
//
// Two presses: the first only arms the row for kConfirmWindowS; the second inside that window executes, and
// only if the car is not moving and no software update is running. Every refusal has its own result so the app
// can log (and show) why.
#ifndef NBT_AAD_IDRIVE_REBOOT_HPP
#define NBT_AAD_IDRIVE_REBOOT_HPP

namespace nbt {
namespace idrivereboot {

const long kConfirmWindowS = 10;   // the second press must come within this

// CDS driving.gear (src/car/vehicle.hpp): 1 N, 2 R, 3 P, 4..14 driving, 0/15/other = unknown.
const int kGearNeutral = 1;
const int kGearReverse = 2;
const int kGearPark    = 3;
const int kGearDriveFirst = 4;
const int kGearDriveLast  = 14;

// -1 / 0 / 15 and anything else: the car said nothing yet ("nothing is sent before the first shift").
inline bool gearMeansMoving(int gear) {
    return gear == kGearReverse || (gear >= kGearDriveFirst && gear <= kGearDriveLast);
}

inline bool gearIsKnownRest(int gear) { return gear == kGearPark || gear == kGearNeutral; }

enum Result {
    kArm,            // first press: armed, nothing else happened
    kExecute,        // second press inside the window, guards passed
    kRefuseMoving,   // a driving gear is selected (R or 4..14)
    kRefuseUpdate,   // SwdlMaster/SwdlSlave is running (software update)
    kRefuseBusy      // a stop/restart is already in progress
};

struct Press {
    bool armed;       // the first press already happened
    long armedAtS;    // its wall-clock second (0 = never)
    long nowS;
    int gear;
    bool updateActive;
    bool busy;
};

// Order matters: a hard refusal always wins over arming, and arming is only possible when the car is at rest.
// An expired arm is treated as no arm (the caller re-arms on this press).
inline Result decide(const Press& p) {
    if (p.busy) return kRefuseBusy;
    if (p.updateActive) return kRefuseUpdate;
    if (gearMeansMoving(p.gear)) return kRefuseMoving;
    if (!p.armed || p.armedAtS <= 0 || p.nowS - p.armedAtS > kConfirmWindowS) return kArm;
    return kExecute;
}

}  // namespace idrivereboot
}  // namespace nbt

#endif
