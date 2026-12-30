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

#include <stdint.h>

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

// #466 (F30, NBTevo_Y24073J, v1.9.132, browser audio): nbt-aad asks for its own Entertainment audio source
// ("audioconn -b 0x1d0") when music starts and again whenever the source is rebuilt - after every Assistant answer, and
// on mic close while NBT_BROWSER_REFOCUS is on. On this car iDrive answers 200-450 ms later by opening its Media/Radio
// screen (context 20 'LT_Button_1Row_1CheckLeft_1IconLeft', once 1796 'Note'), which takes state 13's focus; the status
// poll then found iDrive on a screen with no driver input behind it and stepped aside, so the driver was left on
// "Connected over Wi-Fi" after every voice command (and, in reverse, on an empty Android Auto menu with no camera).
//
// A screen that came up inside that window is iDrive's answer to our own request, not a car screen: put state 13 back
// instead of stepping aside. Once per screen - if it is still there after event 52 the screen really is the car's
// (a Check Control message that happened to arrive then, #68), and the normal rules decide on the next poll.
static const int32_t kOwnSourceEarlyMs = 500;    // the screen reported up to this long before the recorded build time
static const int32_t kOwnSourceLateMs  = 2000;   // car logs: 200-450 ms after the build (373 ms for 'Note' at 328.8)

struct OwnSourceScreenIn {
    bool known;      // a screen arrived and the daemon recorded an audio source build (state record field 6)
    int32_t lagMs;   // screen time - build time, both on the app's nowMs() clock
    bool tried;      // state 13 was already put back for this very screen
};

inline bool ownSourceScreen(const OwnSourceScreenIn& in) {
    if (!in.known || in.tried) return false;
    return in.lagMs >= -kOwnSourceEarlyMs && in.lagMs < kOwnSourceLateMs;
}

// iDrive opens state 13 only below our menu (its parentId), and only once the menu itself has been opened since the head
// unit started; until then event 52 does nothing on any screen. Event 53 opens the menu, but is refused while one of
// iDrive's own popups is up (driving-mode display, camera view).
class MenuFirst {
public:
    enum Ask { ASK_NONE, ASK_MENU, ASK_STATE };

    MenuFirst() : opened_(false), focused_(false), vc_(0), tries_(0), last_(ASK_NONE), stateMs_(0), stateAsked_(false) {}

    bool opened() const { return opened_; }
    int screen() const { return vc_; }                   // iDrive's last reported screen, 0 = none yet
    // True for the first focus notice only.
    bool onMenuFocus() {
        const bool first = !focused_;
        opened_ = focused_ = true;
        return first;
    }

    // What to ask iDrive for while !opened(), at most kTries times per screen. On some boots iDrive sends no focus
    // notice of our states: a plugin state on screen (50000 and up) may then be the menu, so state 13 is tried from it.
    Ask next() const {
        if (tries_ >= kTries) return ASK_NONE;
        return vc_ >= 50000 && last_ == ASK_MENU ? ASK_STATE : ASK_MENU;
    }
    void asked(Ask what, uint32_t now) {
        ++tries_;
        last_ = what;
        if (what == ASK_STATE) { stateAsked_ = true; stateMs_ = now; }
    }
    void onAndroidAutoUp() { tries_ = 0; }

    // hmi.graphicalContext, also called when only the screen's widget changed. True for another screen.
    // callPopup: an app screen may be our popup (CallPopup) instead of state 13.
    bool onScreen(int vc, uint32_t now, bool callPopup = false) {
        if (vc <= 0 || vc == vc_) return false;
        vc_ = vc;
        tries_ = 0;
        if (vc >= 50000 && !callPopup && stateAsked_ && now - stateMs_ < kShownMs) opened_ = true;
        return true;
    }

    static const int kTries = 3;
    static const uint32_t kShownMs = 2500;

private:
    bool opened_;
    bool focused_;
    int vc_;
    int tries_;
    Ask last_;
    uint32_t stateMs_;
    bool stateAsked_;
};

// Connected or dialing, and nothing ringing or waiting on either line (states: cds_parse.hpp).
inline bool callTaken(int line0, int line1) {
    const bool ok0 = line0 == 0 || line0 == 2 || line0 == 3;
    const bool ok1 = line1 == 0 || line1 == 2 || line1 == 3;
    return ok0 && ok1 && (line0 || line1);
}

// iDrive's "Active calls" (context 508) comes up under Android Auto with the focus on "End call", and as a popup it
// refuses event 52. A popup of our own closes it, and iDrive takes event 52 while an app's popup is on top.
class CallPopup {
public:
    enum Step { STEP_NONE, STEP_OPEN, STEP_HOLD, STEP_CLOSE, STEP_GIVE_UP };

    CallPopup() : last_(STEP_NONE), ms_(0), tries_(0), mayBeOpen_(false), line0_(0), line1_(0) {}

    // wanted: Android Auto is up in a call that is taken. focused: state 13 has the focus. vc: iDrive's screen.
    // STEP_GIVE_UP also means: close our popup.
    Step next(bool wanted, bool focused, int vc, int line0, int line1, uint32_t now) {
        if (!wanted) {
            const bool close = mayBeOpen_;
            *this = CallPopup();
            return close ? STEP_CLOSE : STEP_NONE;
        }
        if (line0 != line0_ || line1 != line1_) {
            if (last_ == STEP_GIVE_UP) last_ = STEP_NONE;
            tries_ = 0;
            line0_ = line0;
            line1_ = line1;
        }
        const bool waited = last_ == STEP_NONE || now - ms_ >= kStepMs;
        if (vc == kActiveCalls) {
            if (!waited || last_ == STEP_GIVE_UP) return STEP_NONE;
            mayBeOpen_ = tries_ < kTries;
            return done(tries_++ < kTries ? STEP_OPEN : STEP_GIVE_UP, now);
        }
        if (vc < 50000) return STEP_NONE;
        if (last_ == STEP_OPEN) return done(STEP_HOLD, now);
        if (last_ != STEP_HOLD || !waited) return STEP_NONE;
        mayBeOpen_ = false;
        if (focused) tries_ = 0;
        return done(focused ? STEP_NONE : STEP_CLOSE, now);
    }
    bool mayBeOpen() const { return mayBeOpen_; }        // an app screen may be our popup

    static const int kActiveCalls = 508;
    static const int kTries = 3;
    static const uint32_t kStepMs = 900;

private:
    Step done(Step s, uint32_t now) {
        last_ = s;
        ms_ = now;
        return s;
    }

    Step last_;
    uint32_t ms_;
    int tries_;
    bool mayBeOpen_;
    int line0_;
    int line1_;
};

}  // namespace nbt

#endif
