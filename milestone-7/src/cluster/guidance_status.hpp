// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_GUIDANCE_STATUS_HPP
#define CLUSTER_GUIDANCE_STATUS_HPP

// When to tell the cluster that a guidance is active, or over, as the factory navigation does for its own routes: some
// 6WA clusters accept every drawing on their HUDTerminal, but show it only while they are told so. Pure, times in ms.

#include <stdint.h>

namespace nbt {
namespace hudterm {

class GuidanceStatus {
public:
    enum {
        kReleaseMs = 2000,    // "over" waits this long: an iDrive route may be why our picture went off, and its "active"
                              // must not be followed by our "over"
        kNavFirstMs = 1000,   // the navigation's own word to the cluster goes first: we only see copies of it, or nothing
        kDistanceMs = 5000,   // the navigation sends its distance every second while its route runs
        kRedrawMs = 10000     // from the first late redraw of a picture to the next, then twice as long each time
    };

    GuidanceStatus()
        : up_(false), told_(false), givenUp_(false), navGuiding_(false), haveDistance_(false), held_(false),
          redraw_(false), offMs_(0), waitMs_(0), distanceMs_(0), heldMs_(0), redrawMs_(0), redrawGapMs_(0) {}

    // Our picture goes up (before its drawing is sent), or went off.
    void picture(bool up, uint32_t now) {
        if (up == up_) return;
        up_ = up;
        givenUp_ = redraw_ = false;
        redrawGapMs_ = 0;
        if (!up) waitFrom(now, kReleaseMs);
    }
    bool pictureUp() const { return up_; }

    // The navigation says that its route starts, or ends. True when that is news.
    bool navStatus(bool active, uint32_t now) {
        const bool news = active != navGuiding_;
        navGuiding_ = active;
        navTold(active, now);
        return news;
    }
    // Its distance to the destination; not valid without a route.
    void navDistance(bool valid, uint32_t now) {
        haveDistance_ = valid;
        distanceMs_ = now;
    }
    bool navRoute(uint32_t now) const { return navGuiding_ || (haveDistance_ && now - distanceMs_ < kDistanceMs); }

    // The cluster asks anew, and the navigation answers it.
    void subscribed(uint32_t now) { navTold(navGuiding_, now); }
    // Another cluster: it has heard nothing of us.
    void forget() { told_ = navGuiding_; }
    // We hear again after a gap, in which an iDrive route may have started.
    void listen(uint32_t now) { waitFrom(now, kDistanceMs); }
    // The daemon stops: "over" without the wait.
    void over(uint32_t now) {
        up_ = false;
        waitFrom(now, 0);
    }

    // A message to send now, and its value. Then sent(), and notSent() if that failed.
    bool due(uint32_t now, bool& active) const {
        active = up_;
        if (up_) return owed() && !held(now);
        return told_ && !navRoute(now) && now - offMs_ >= waitMs_;
    }
    // late: our picture was already up, so the cluster showed none of it.
    void sent(bool active, bool late) {
        told_ = active;
        if (active && late) redraw_ = true;
    }
    void notSent(bool active, uint32_t now) {
        told_ = !active;
        if (active) givenUp_ = true;
        else waitFrom(now, waitMs_ ? 2 * waitMs_ : kReleaseMs);
    }
    // Our picture has to be drawn again. Less and less often: a cluster may keep asking.
    bool redraw(uint32_t now) {
        if (!redraw_ || !told_ || (redrawGapMs_ && now - redrawMs_ < redrawGapMs_)) return false;
        redraw_ = false;
        redrawMs_ = now;
        redrawGapMs_ = redrawGapMs_ ? 2 * redrawGapMs_ : kRedrawMs;
        return true;
    }

private:
    bool owed() const { return up_ && !told_ && !givenUp_; }
    bool held(uint32_t now) const { return held_ && now - heldMs_ < kNavFirstMs; }
    void waitFrom(uint32_t now, uint32_t ms) {
        offMs_ = now;
        waitMs_ = ms;
    }
    void navTold(bool active, uint32_t now) {
        if (!active && !owed()) {
            held_ = true;
            heldMs_ = now;
        }
        told_ = active;
        givenUp_ = false;
    }

    bool up_;            // our picture
    bool told_;          // the cluster's last word is "active": ours to take back unless the navigation's route runs
    bool givenUp_;       // could not be sent: not again for this picture
    bool navGuiding_, haveDistance_;
    bool held_;          // no "active" of ours for kNavFirstMs from heldMs_
    bool redraw_;        // told late: our picture is still to be drawn again
    uint32_t offMs_, waitMs_;             // no "over" for waitMs_ from offMs_
    uint32_t distanceMs_, heldMs_;
    uint32_t redrawMs_, redrawGapMs_;     // the last late redraw of this picture (gap 0: none), and the wait for the next
};

} // namespace hudterm
} // namespace nbt

#endif
