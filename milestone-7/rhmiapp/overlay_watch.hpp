// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_RHMIAPP_OVERLAY_WATCH_HPP
#define NBT_RHMIAPP_OVERLAY_WATCH_HPP

// "Show iDrive warnings": which iDrive screens Android Auto steps aside for, driven by CDS hmi.graphicalContext.
//
// Blocklist, not allowlist (issue thread, 2026-11-05): the screens a car can raise on its own (Check Control, collision
// / obstacle warnings, climate, the 360 camera, intelligent safety, seat memory, TA/TP, driver profile, notices...) vary
// too much between models to list. So: any context that appears while Android Auto is on screen, with no driver
// input behind it, is iDrive's own overlay -> step aside at once. Not overlays: our blank state (13), our menu (10 and
// its Settings page 14), contexts listed in NBT_AA_WARN_IGNORE (screens Android Auto already shows itself), the radio
// pages (radioFollowPage), anything within 2 s of our own iDrive moves (event 52, show, the entry), and
// GFXIDENTIFIER_INVALID transitions.
//
// Our own states come from their focus notifications (onOwnState), not from hmi.graphicalContext: CDS numbers them the
// framework's way (50002 for 13, 50000 for 10 on the Supra) and reports 13 only as GFXIDENTIFIER_INVALID, so without it
// the watch never saw iDrive come back to us (rhmiapp-37: the safety button pressed twice in a row looked like no change).
// A knob turn or push alone (daemon overlay 5) is driver input only where iDrive's focus was not on our blank state,
// which does nothing with either. takeAside() is the caller's net for a screen that holds iDrive's focus although the
// watch let it through.
//
// While aside, nothing re-holds iDrive (the caller's popup-aside flag). Android Auto comes back once when iDrive has been
// back on the screen it showed under Android Auto (or on 13 / 10) for 2 s - not on a timer, and not during a 681/20
// ping-pong. If the overlay closes onto a different screen, the driver went on in iDrive: stay aside, the Android Auto
// entry brings it back.
//
// Pure logic, no I/O: times are monotonic ms from the caller, unit test tests/test_overlay_watch.cpp.

#include <string.h>
#include <stdint.h>
#include <stdlib.h>

namespace nbt {

// hmi.graphicalContext reported with widget GFXIDENTIFIER_INVALID: true = iDrive between two screens (skipped by the
// watch), false = a real screen that just reports no widget. Untitled ones and our own states (50000+, "Android Auto")
// are transitions; a titled iDrive screen is real: Max eDRIVE's 'eDRIVE mode' (context 1534, NBTevo_Y21272I,
// 2026-11-09) never reported a widget, so the watch never saw it and the hold put Android Auto back over it. The other
// eDRIVE modes reported LT_Button_1Row and worked.
inline bool betweenScreens(int vc, const char* widget, const char* title) {
    if (!widget || strcmp(widget, "GFXIDENTIFIER_INVALID") != 0) return false;
    if (!title || !title[0]) return true;
    return vc >= 50000;
}

class OverlayWatch {
public:
    enum Act { NONE, STEP_ASIDE, COME_BACK, DRIVER, BLOCKED, OWN_SOURCE };

    OverlayWatch() : nIgnore_(0), cur_(-1), curSince_(0), home_(-1), pend_(-1), pendMs_(0), pendInput_(false),
                     pendKnob_(true), aside_(-1), asideFrom_(-1), asideMs_(0), isAside_(false), ownMs_(0),
                     ownSet_(false), srcMs_(0), srcSet_(false), srcLag_(0) {}

    // False if already listed, not a context id, or the list is full.
    bool addIgnore(int vc) {
        if (vc <= 0 || isIgnored(vc) || nIgnore_ >= kMaxIgnore) return false;
        ignore_[nIgnore_++] = vc;
        return true;
    }
    bool isIgnored(int vc) const {
        for (int i = 0; i < nIgnore_; ++i) if (ignore_[i] == vc) return true;
        return false;
    }

    // We moved iDrive ourselves (event 52, "show", the entry): what follows for 2 s is not a car overlay.
    void own(uint32_t now) { ownMs_ = now; ownSet_ = true; }

    // nbt-aad's last audio source build ("audioconn -b", state record field 6; 0 = none / older daemon). iDrive opens
    // its Media/Radio screen for it (car 2026-11-28: build 833.05, context 20 at 833.27, Android Auto stepped aside as
    // for a popup). Set on every status poll: the record can reach us after the screen's hmi.graphicalContext.
    void ownSource(uint32_t buildMs) { srcSet_ = buildMs != 0; srcMs_ = buildMs; }
    int sourceLagMs() const { return srcLag_; }    // screen time - build time of the last OWN_SOURCE

    // Driver chose Android Auto through the entry: whatever we stepped aside for is over.
    void reset(uint32_t now) { isAside_ = false; pend_ = -1; own(now); }

    // A hmi.graphicalContext change. invalid: widget GFXIDENTIFIER_INVALID (iDrive between two screens). input: driver
    // input known at the event (knob input included only where knobCounts). aaOnScreen: the daemon has Android Auto up.
    // knobCounts: a knob turn or push alone can explain this screen - false when iDrive's focus was on our blank state.
    void onContext(int vc, bool invalid, bool input, bool aaOnScreen, uint32_t now, bool knobCounts = true) {
        if (invalid || vc <= 0 || vc == cur_) return;
        cur_ = vc;
        curSince_ = now;
        if (isAside_) return;                            // poll() watches for the way back
        if (!aaOnScreen || vc == home_ || isOwn(vc) || (ownSet_ && (uint32_t)(now - ownMs_) < kOwnMs)) {
            home_ = vc;                                  // the screen iDrive shows under / instead of Android Auto
            pend_ = -1;
            return;
        }
        pend_ = vc;
        pendMs_ = now;
        pendInput_ = input;
        pendKnob_ = knobCounts;
    }

    // iDrive's focus is on our blank state (kAaState), our menu (kMenuState) or its Settings page (kSettingsState):
    // from that state's focus notification. A pending screen that iDrive left for us again was a flash.
    void onOwnState(int state, uint32_t now) {
        if (state == cur_) return;
        cur_ = state;
        curSince_ = now;
        if (isAside_) return;                            // poll() takes it as the way back
        home_ = state;
        pend_ = -1;
    }

    // Status poll. inputNow: a key or car control in the daemon's input window. blocked: reverse, park assist or a call
    // own the screen. knobNow: only the knob turned or pushed - counts for the pending screen where onContext() allowed it.
    Act poll(uint32_t now, bool aaOnScreen, bool inputNow, bool blocked, bool knobNow = false) {
        if (isAside_) {
            if (aaOnScreen) {
                // Android Auto is up again (entry, phone, daemon): the aside is over. Not in the first 3 s, while the
                // daemon has not taken our "hide" yet.
                if ((uint32_t)(now - asideMs_) > kHideLagMs) isAside_ = false;
                return NONE;
            }
            bool back = cur_ == asideFrom_ || isOwnState(cur_);
            if (back && !blocked && (uint32_t)(now - curSince_) >= kBackMs) {
                isAside_ = false;
                own(now);
                return COME_BACK;
            }
            return NONE;
        }
        if (pend_ < 0) return NONE;
        if (cur_ != pend_) { pend_ = -1; return NONE; }  // gone again before we acted: a flash
        if ((uint32_t)(now - pendMs_) < kSettleMs) return NONE;
        int p = pend_;
        pend_ = -1;
        if (pendInput_ || inputNow || (knobNow && pendKnob_)) { home_ = p; return DRIVER; }
        if (blocked || !aaOnScreen) return BLOCKED;
        if (srcSet_) {
            int32_t lag = (int32_t)(pendMs_ - srcMs_);   // the screen 0.2 s after the build; a little before = clock jitter
            if (lag >= -(int32_t)kSrcEarlyMs && lag < (int32_t)kOwnMs) { home_ = p; srcLag_ = lag; return OWN_SOURCE; }
        }
        aside_ = p;
        asideFrom_ = home_;
        asideMs_ = now;
        isAside_ = true;
        return STEP_ASIDE;
    }

    // The caller saw the current screen hold iDrive's focus over our blank state with no driver input, although the
    // watch let it through (it came up while Android Auto was down, within 2 s of our own event 52, just after a key).
    // Step aside for it like an overlay; it has closed once iDrive is back on 13 / 10 for 2 s. False (nothing done) when
    // the current screen is ours or ignored, or when already aside.
    bool takeAside(uint32_t now) {
        if (isAside_ || cur_ <= 0 || isOwn(cur_)) return false;
        aside_ = cur_;
        asideFrom_ = kAaState;
        asideMs_ = now;
        isAside_ = true;
        pend_ = -1;
        return true;
    }

    bool isAside() const { return isAside_; }
    int aside() const { return aside_; }
    int asideFrom() const { return asideFrom_; }
    int current() const { return cur_; }

    static const int kAaState = 13;     // <hmiState id="13">, our blank state (hmi.graphicalContext: 50002 on the Supra)
    static const int kMenuState = 10;   // <hmiState id="10">, our menu (hmi.graphicalContext: 50000 on the Supra)
    static const int kSettingsState = 14; // <hmiState id="14">, the menu's Settings page (its six checkboxes)
    static const int kVersionState = 15;
    static const int kColourState = 16;
    static const int kPickerState = 17;

private:
    static const int kMaxIgnore = 16;
    static const uint32_t kOwnMs = 2000;      // our own iDrive moves settle
    static const uint32_t kSettleMs = 300;    // a hard key's input reaches the daemon's state file (250 ms tick)
    static const uint32_t kBackMs = 2000;     // back on the old screen this long = the overlay is really gone
    static const uint32_t kHideLagMs = 3000;
    static const uint32_t kSrcEarlyMs = 500;  // screen reported up to this long before the recorded build time

    static bool isOwnState(int vc) { return vc == kAaState || vc == kMenuState || vc == kSettingsState || vc == kVersionState || vc == kColourState || vc == kPickerState; }
    bool isOwn(int vc) const { return isOwnState(vc) || isIgnored(vc); }

    int ignore_[kMaxIgnore];
    int nIgnore_;
    int cur_;
    uint32_t curSince_;
    int home_;
    int pend_;
    uint32_t pendMs_;
    bool pendInput_;
    bool pendKnob_;
    int aside_, asideFrom_;
    uint32_t asideMs_;
    bool isAside_;
    uint32_t ownMs_;
    bool ownSet_;
    uint32_t srcMs_;
    bool srcSet_;
    int srcLag_;
};

} // namespace nbt

// Camera screens (rhmiapp-46): iDrive contexts that are a camera view. The full-screen camera reports only
// GFXIDENTIFIER_INVALID (1023 on an F-series NBTevo_Y24073J, 2026-11-09: never a real widget, so the overlay watch
// above skips it and the hold's OPTIONS fallback put Android Auto back over the camera within ~2 s, six times in a
// row); 692 is the Supra's Top View (widget TopViewCamera); 835 is Night Vision on a G31 (#412: GFXIDENTIFIER_INVALID,
// no title, once per NiVi button press; NBT_AA_CAMERA_CTX=835 fixed it on two cars). NBT_AA_CAMERA_CTX in nbt-aad.env replaces the list.
// 693 is the button row of 692 (tilt left; LT_Button_Controlbar): still the camera (car 2026-12-28).
// Pure (host-tested): parses "692,1023,835" (any separators) into out[], returns the count; NULL/empty = the default.
namespace nbt {
static const char* const kDefaultCameraCtx = "692,693,1023,835";
inline int parseCameraContexts(const char* s, int* out, int max) {
    if (!s || !*s) s = kDefaultCameraCtx;
    int n = 0;
    for (const char* p = s; *p && n < max;) {
        char* e = 0;
        long v = strtol(p, &e, 10);
        if (e == p) { ++p; continue; }
        if (v > 0) out[n++] = (int)v;
        p = e;
    }
    return n;
}
inline bool isCameraContext(int vc, const int* list, int n) {
    for (int i = 0; i < n; ++i) if (list[i] == vc) return true;
    return false;
}

// Radio pages iDrive raises by itself when the tuner switches frequency (AF), #234 (F30, 2026-11-22): 523 FM list,
// 1325 saved stations; the LT_Button_Ent_ prefix covers AM / DAB pages. Never a step-aside.
static const int kRadioFollowCtx[] = {523, 1325};
inline bool radioFollowPage(int vc, const char* widget) {
    if (vc <= 0 || vc >= 50000) return false;            // 50000+ are our own states
    for (unsigned i = 0; i < sizeof(kRadioFollowCtx) / sizeof(kRadioFollowCtx[0]); ++i)
        if (kRadioFollowCtx[i] == vc) return true;
    return widget && strncmp(widget, "LT_Button_Ent_", 14) == 0;
}

// iDrive notices that come up by themselves and close again, #426 (F06, NBTevo_K17052I, 2026-12-03): context 1013,
// 'Bluetooth: <phone>', each time the phone's Bluetooth SPP service request completes. With no driver input Android Auto
// keeps the screen, as for the radio pages. NBT_AA_CAR_KEEP=<ctx>,<ctx> in nbt-aad.env replaces this default list;
// a value with no number in it (none, 0) empties it.
//
// #418 (i3 I01, NBTevo_Y21432J, v1.9.125): the same page on another HMI build is context 2026 - untitled, widget
// 'LT_Button_1Row_1CheckLeft_1IconLeft' (the Media/Radio source row), 0.78 s after the phone's SPP
// ServiceRequestComplete (daemon 851.810, app 852.561), gone again 5.4 s later by itself. Real iDrive screens are
// titled ('Details', 'Media/Radio'), so an untitled one that follows an SPP request is the Bluetooth notice.
static const int kSelfRaisedNoticeCtx[] = {1013, 2026};
class KeepList {
public:
    KeepList() : n_(0) {
        for (unsigned i = 0; i < sizeof(kSelfRaisedNoticeCtx) / sizeof(kSelfRaisedNoticeCtx[0]); ++i)
            add(kSelfRaisedNoticeCtx[i]);
    }
    // The value of NBT_AA_CAR_KEEP (NULL = not set: the defaults stay).
    void parse(const char* s) {
        if (!s) return;
        n_ = 0;
        for (const char* p = s; *p;) {
            char* e = 0;
            long v = strtol(p, &e, 10);
            if (e == p) { ++p; continue; }
            if (v > 0 && v < 50000) add((int)v);          // 50000+ are our own states
            p = e;
        }
    }
    bool has(int vc) const {
        for (int i = 0; i < n_; ++i) if (v_[i] == vc) return true;
        return false;
    }
    int size() const { return n_; }
    int at(int i) const { return v_[i]; }
    static const int kMax = 16;
private:
    void add(int vc) { if (!has(vc) && n_ < kMax) v_[n_++] = vc; }
    int v_[kMax];
    int n_;
};

// At most kMax immediate re-holds per kWindowMs; past that the status poll's hold logic takes over.
class RadioRehold {
public:
    RadioRehold() : n_(0) {}
    bool allow(uint32_t now) {
        int k = 0;
        for (int i = 0; i < n_; ++i) if ((uint32_t)(now - t_[i]) < kWindowMs) t_[k++] = t_[i];
        n_ = k;
        if (n_ >= kMax) return false;
        t_[n_++] = now;
        return true;
    }
    static const int kMax = 4;
    static const uint32_t kWindowMs = 10000;
private:
    uint32_t t_[kMax];
    int n_;
};

// MENU with "MENU opens iDrive" on: nbt-aad minimizes Android Auto itself and iDrive is already on its main menu
// (context 3). Until the daemon's overlay 0 reaches the state file, the status poll would take iDrive's departure from
// state 13 for a forwarded hard key and put iDrive back on the blank state ("Connected via Wi-Fi") for a second.
// Armed when context 3 and state 13's focus loss come within kPairMs of each other, either order (CDS reports the context
// 15-50 ms before the focus loss); suppress() then holds the re-hold off for kWaitMs. Overlay 2 / 3 (BACK held, a key
// that went to the phone) are not this case: the daemon did not minimize for those. Past kWaitMs with Android Auto still
// up, suppress() returns false (once with gaveUp()): the caller re-holds as before, so Android Auto never stays over
// iDrive's menu with the knob driving it.
class MenuLeave {
public:
    MenuLeave() : ctxMs_(0), lostMs_(0), armMs_(0), gaveUp_(false) {}
    void onContext(int vc, uint32_t now) {
        if (vc != kMainMenu) { ctxMs_ = 0; return; }
        ctxMs_ = now | 1u;                               // | 1: never 0
        if (lostMs_ && (uint32_t)(now - lostMs_) <= kPairMs) arm(now);
    }
    void onFocus(bool focused, uint32_t now) {
        if (focused) { lostMs_ = 0; armMs_ = 0; return; } // iDrive is on state 13 again: nothing to wait for
        lostMs_ = now | 1u;
        if (ctxMs_ && (uint32_t)(now - ctxMs_) <= kPairMs) arm(now);
    }
    // overlay: the daemon's overlay field (0 = Android Auto minimized).
    bool suppress(bool menuIdrive, int overlay, uint32_t now) {
        if (!armMs_) return false;
        if (!menuIdrive || overlay == 0 || overlay == 2 || overlay == 3) { armMs_ = 0; return false; }
        if ((uint32_t)(now - armMs_) < kWaitMs) return true;
        armMs_ = 0;
        gaveUp_ = true;
        return false;
    }
    bool gaveUp() { bool g = gaveUp_; gaveUp_ = false; return g; }
    bool armed() const { return armMs_ != 0; }
    static const int kMainMenu = 3;                      // iDrive main menu (LT_Table_ID6L_Pad_Title)
    static const uint32_t kPairMs = 300;
    static const uint32_t kWaitMs = 1500;
private:
    void arm(uint32_t now) { armMs_ = now | 1u; gaveUp_ = false; ctxMs_ = 0; lostMs_ = 0; }
    uint32_t ctxMs_, lostMs_, armMs_;
    bool gaveUp_;
};
} // namespace nbt

#endif // NBT_RHMIAPP_OVERLAY_WATCH_HPP
