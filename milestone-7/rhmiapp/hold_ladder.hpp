// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_RHMIAPP_HOLD_LADDER_HPP
#define NBT_RHMIAPP_HOLD_LADDER_HPP

// Getting iDrive onto our blank state 13 when it does not come at the first request (issue #40).
//
// iDrive takes a focus event from our app while one of our states is on top, and can refuse it from its own screens:
// an F30 (NBTevo_Y24073J, 2026-11-05) refused event 52 eight times after "Start automatically" and took the first one
// sent from our menu; with the screen gate alone Android Auto came up by itself from some screens but not from iDrive's
// media player, where iDrive often starts. So one attempt goes through several requests, each a status poll or two
// apart (iDrive needs up to a second to show a state, 0.03-1.0 s in car logs):
//   kAskState   event 52, the blank state itself
//   kOpenMenu   event 53, our menu (the state the Android Auto entry opens, PR #127); its focus asks for 13 at once
//   kAskNative  a NativeStateID focus to state 13's own HMI id (50002 on both cars logged): the way BMW's ActiveSeating
//               jumps to a native state, which may be taken where a request for a plugin state is not
//   kMediaList  event 51, iDrive's Media/Radio list (native), where our entry sits; our menu is asked for next
//   kGoHome     event 50, iDrive's main menu (native), from where Android Auto came up by itself; our menu next
// Order: 52, 53, native, list, 53, home, 53 a poll or two apart; then native, 52, 53 every 6 s; then one request at
// 30, 30, 60, 60, 120 and 120 s, only while iDrive's screen has stood still for 10 s (the driver is not using it, and a
// screen that is still changing - a source switch, a popup - is not interrupted). A refusal can be temporary.
// A screen change after the first ten requests (the driver left the player, a popup closed) starts a short attempt of
// three (53, native, 52) once that screen has stood still for 4 s, at most three times per episode.
// The caller counts every focus event it fires (fired()), also the ones outside next(): the first request when Android
// Auto starts wanting the screen, the immediate re-holds from the focus notifications, the driver's own request.
//
// Pure logic, no I/O: times are monotonic ms from the caller, unit test tests/test_hold_ladder.cpp.

#include <stdint.h>

namespace nbt {
namespace holdladder {

enum Step {
    kWait,        // nothing now
    kAskState,    // fire event 52 (the blank state)
    kOpenMenu,    // fire event 53 (our menu); the blank state is asked for when it has the focus
    kAskNative,   // fire the NativeStateID focus to state 13's HMI id
    kMediaList,   // fire event 51 (Media/Radio list, native)
    kGoHome,      // fire event 50 (main menu, native)
    kGiveUp       // this attempt is over (returned once)
};

enum {
    kBurstEnd = 7,      // requests 1..7 a poll or two apart (the first one is the caller's)
    kSlowEnd = 10,      // requests 8..10 every 6 s
    kPatientEnd = 16,   // requests 11..16 after long pauses, on a screen that stands still
    kMaxRearms = 3,
    kRearmEvents = 3
};
static const uint32_t kBurstGapMs = 1900;    // two 1 s status polls, less a little for a poll that comes early
static const uint32_t kSlowGapMs = 6000;
static const uint32_t kPatientStableMs = 10000;
static const uint32_t kRearmStableMs = 4000;

inline uint32_t since(uint32_t now, uint32_t then) {
    int32_t d = (int32_t)(now - then);
    return d < 0 ? 0u : (uint32_t)d;
}

// The request after `done` requests of the main schedule.
inline Step scheduled(int done) {
    static const Step kBurst[kBurstEnd] = { kAskState, kOpenMenu, kAskNative, kMediaList, kOpenMenu, kGoHome, kOpenMenu };
    static const Step kSlow[kSlowEnd - kBurstEnd] = { kAskNative, kAskState, kOpenMenu };
    static const Step kPatient[3] = { kAskNative, kOpenMenu, kAskState };
    if (done < 0) done = 0;
    if (done < kBurstEnd) return kBurst[done];
    if (done < kSlowEnd) return kSlow[done - kBurstEnd];
    return kPatient[(done - kSlowEnd) % 3];
}

// The pause before the request after `done` requests.
inline uint32_t gapBefore(int done) {
    static const uint32_t kPatient[kPatientEnd - kSlowEnd] = { 30000, 30000, 60000, 60000, 120000, 120000 };
    if (done < kBurstEnd) return kBurstGapMs;
    if (done < kSlowEnd) return kSlowGapMs;
    if (done < kPatientEnd) return kPatient[done - kSlowEnd];
    return 0xFFFFFFFFu;
}

class Ladder {
public:
    Ladder() : done_(0), lastMs_(0), gaveUp_(false), rearms_(0), short_(0), shortIdx_(0) {}

    // A new attempt: Android Auto wants the screen again, iDrive was on the blank state, or the driver asked.
    void reset() {
        done_ = 0;
        lastMs_ = 0;
        gaveUp_ = false;
        rearms_ = 0;
        short_ = 0;
        shortIdx_ = 0;
    }

    // A focus event went out (52, 53, the native ones). The first one of an attempt, the caller's own, counts as its
    // first request.
    void fired(uint32_t now) {
        if (done_ == 0) done_ = 1;
        lastMs_ = now | 1u;
    }

    // iDrive's visible screen changed by itself or by the driver (not by one of our requests). After the first ten
    // requests, a short attempt follows once the new screen stands still.
    void screenChanged() {
        if (done_ < kSlowEnd || short_ > 0 || rearms_ >= kMaxRearms) return;
        short_ = kRearmEvents;
        shortIdx_ = 0;
        ++rearms_;
    }

    // menuOnTop: our menu or its Settings page has iDrive's focus (only the blank state is left to ask for).
    // budgetLeft: focus events the caller still allows from the background.
    // stableMs: how long iDrive's screen (context, focus, list position) has not changed.
    Step next(uint32_t now, bool menuOnTop, int budgetLeft, uint32_t stableMs) {
        if (short_ > 0) {
            if (budgetLeft <= 0) { short_ = 0; return giveUpOnce(); }
            if (stableMs < kRearmStableMs || (lastMs_ && since(now, lastMs_) < kBurstGapMs)) return kWait;
            static const Step kShort[kRearmEvents] = { kOpenMenu, kAskNative, kAskState };
            const Step s = kShort[shortIdx_++ % kRearmEvents];
            --short_;
            return menuOnTop ? kAskState : s;
        }
        if (gaveUp_) return kWait;
        if (done_ >= kPatientEnd || budgetLeft <= 0) return giveUpOnce();
        if (lastMs_ && since(now, lastMs_) < gapBefore(done_)) return kWait;
        if (done_ >= kSlowEnd && stableMs < kPatientStableMs) return kWait;   // the driver is using iDrive / it settles
        const Step s = scheduled(done_);
        ++done_;
        return menuOnTop ? kAskState : s;
    }

    int count() const { return done_; }
    int rearms() const { return rearms_; }
    bool gaveUp() const { return gaveUp_; }
    bool inShortAttempt() const { return short_ > 0; }

private:
    Step giveUpOnce() {
        if (gaveUp_) return kWait;
        gaveUp_ = true;
        return kGiveUp;
    }

    int done_;          // requests of the main schedule made (the caller's first one included)
    uint32_t lastMs_;
    bool gaveUp_;
    int rearms_;
    int short_;         // requests left in the current short attempt
    int shortIdx_;
};

} // namespace holdladder
} // namespace nbt

#endif // NBT_RHMIAPP_HOLD_LADDER_HPP
