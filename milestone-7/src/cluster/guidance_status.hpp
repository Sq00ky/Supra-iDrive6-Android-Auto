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
        kDistanceMs = 5000    // the navigation sends its distance every second while its route runs
    };

    GuidanceStatus()
        : up_(false), told_(false), givenUp_(false), navGuiding_(false), haveDistance_(false), held_(false), offMs_(0),
          distanceMs_(0), heldMs_(0) {}

    // Our picture goes up (before its drawing is sent), or went off.
    void picture(bool up, uint32_t now) {
        if (up == up_) return;
        up_ = up;
        if (up) givenUp_ = false;
        else offMs_ = now;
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
    // The daemon stops: "over" without the wait.
    void over(uint32_t now) {
        up_ = false;
        offMs_ = now - kReleaseMs;
    }

    // A message to send now, and its value. Then sent(), and notSent() if that failed.
    bool due(uint32_t now, bool& active) const {
        active = up_;
        if (up_) return !told_ && !givenUp_ && !held(now);
        return told_ && !navRoute(now) && now - offMs_ >= kReleaseMs;
    }
    void sent(bool active) { told_ = active; }
    void notSent() {
        told_ = false;
        givenUp_ = true;
    }

private:
    bool held(uint32_t now) const { return held_ && now - heldMs_ < kNavFirstMs; }
    void navTold(bool active, uint32_t now) {
        told_ = active;
        givenUp_ = false;
        if (active || held(now)) return;
        held_ = true;
        heldMs_ = now;
    }

    bool up_;            // our picture
    bool told_;          // the cluster's last word is "active": ours to take back unless the navigation's route runs
    bool givenUp_;       // could not be sent: not again for this picture
    bool navGuiding_, haveDistance_;
    bool held_;          // no "active" of ours for kNavFirstMs from heldMs_
    uint32_t offMs_, distanceMs_, heldMs_;
};

} // namespace hudterm
} // namespace nbt

#endif
