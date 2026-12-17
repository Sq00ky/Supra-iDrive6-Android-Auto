// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_USB_OFFER_HPP
#define NBT_USB_OFFER_HPP

// "Switch to USB?" (NBT_USB_OFFER=1, off by default). Wi-Fi stays the transport: a phone plugged in while a Wi-Fi session
// runs is offered USB by a popup (usb_offer_osd.hpp) for kShowMs, and only the driver's knob push or tap on it switches.
// Doing nothing leaves Wi-Fi alone. With no session running the cable is used at once (the USB watcher's own rule,
// session_owner.hpp). Once per plug-in: unplugging is what makes the next plug-in ask again.
//
// Threads: step() runs on the main loop; accept() on the knob / touch threads; takeoverGranted() / takeoverDone() on
// the USB watch thread and in startSession(). Plain volatile flags, like the rest of the daemon (QNX GCC 4.4: no atomics).
// Header-only and free of QNX (tests/test_usb_offer.cpp).

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace nbt {

class UsbOffer {
public:
    static const uint32_t kShowMs = 10000;       // time on screen; time while iDrive has the screen does not count
    static const uint32_t kUnplugMs = 2000;      // no phone waiting this long = unplugged (enumeration blips are shorter)
    static const uint32_t kTakeoverMs = 30000;   // accepted, but no USB session after this long: Wi-Fi stays

    UsbOffer() : offered_(false), shownMs_(0), lastMs_(0), wasVisible_(false), gone_(false), goneSince_(0),
                 visible_(false), acceptReq_(false), granted_(false), grantedAt_(0) {}

    // Main loop, every tick. wifi: a Wi-Fi session runs. phoneWaiting: a phone on the cable that USB leaves alone because
    // of that session (UsbAccessory::phoneWaiting). onScreen: the Android Auto picture is shown (the popup is in its
    // layer). Returns the whole seconds left (kShowMs / 1000 .. 1) while the popup is up, 0 = no popup.
    int step(uint32_t now, bool wifi, bool phoneWaiting, bool onScreen) {
        const uint32_t dt = lastMs_ ? now - lastMs_ : 0;
        lastMs_ = now;

        if (acceptReq_) {
            acceptReq_ = false;
            grantedAt_ = now;     // plain time: granted_ says whether it is set (never now | 1: now - (now | 1) wraps)
            granted_ = true;
            shownMs_ = kShowMs;   // answered: not shown again on this plug-in, even if USB never comes
            wasVisible_ = false;  // ... and not logged as "not pressed" below
        }
        if (granted_ && now - grantedAt_ >= kTakeoverMs) {
            granted_ = false;
            printf("[UsbOffer] no USB session %u s after the press: Wi-Fi stays (unplug and replug to be asked again)\n",
                   (unsigned)(kTakeoverMs / 1000));
        }

        if (phoneWaiting) {
            gone_ = false;
        } else if (offered_ && !granted_) {
            if (!gone_) {
                gone_ = true;
                goneSince_ = now;
            }
            if (now - goneSince_ >= kUnplugMs) {
                offered_ = false;   // the next plug-in asks again
                gone_ = false;
                printf("[UsbOffer] no phone waiting on the cable any more: the next plug-in asks again\n");
            }
        }

        // A phone that drops off the bus for a moment (it changed its own USB mode: car 2026-12-01, usb0.2.0 -> 0.3.0 in
        // 0.5 s) keeps its popup: only kUnplugMs without it counts as gone.
        const bool present = phoneWaiting || (gone_ && now - goneSince_ < kUnplugMs);
        bool show = false;
        if (wifi && present && !granted_) {
            if (!offered_) {
                offered_ = true;
                shownMs_ = 0;
                printf("[UsbOffer] phone on the USB cable during a Wi-Fi session: offering USB for %u s%s\n",
                       (unsigned)(kShowMs / 1000), onScreen ? "" : " (once Android Auto is on screen)");
            }
            if (wasVisible_ && onScreen) shownMs_ += dt;
            if (shownMs_ >= kShowMs) {
                if (wasVisible_) printf("[UsbOffer] not pressed: Wi-Fi stays\n");
            } else {
                show = onScreen;
            }
        }
        wasVisible_ = show;
        visible_ = show;
        if (!show) return 0;
        return (int)((kShowMs - shownMs_ + 999) / 1000);
    }

    // Knob push or tap on the popup. True: taken (the popup was up), the press must not reach the phone.
    bool accept() {
        if (!visible_) return false;
        acceptReq_ = true;   // step() grants it; the popup is hidden from the next tick on
        visible_ = false;
        return true;
    }

    bool visible() const { return visible_; }
    // Accepted and handed to the main loop (main loop only; takeoverGranted() also covers a press not yet stepped).
    bool granted() const { return granted_; }

    // USB may take the session from Wi-Fi now (accepted, no USB session yet).
    bool takeoverGranted() const { return granted_ || acceptReq_; }
    // The USB session started.
    void takeoverDone() { granted_ = false; acceptReq_ = false; }

private:
    // Main loop only.
    bool offered_;          // offered on this plug-in (shown, waiting to be shown, timed out or accepted)
    uint32_t shownMs_;      // time the popup has been on screen
    uint32_t lastMs_;
    bool wasVisible_;
    bool gone_;             // no phone waiting since goneSince_
    uint32_t goneSince_;
    // Shared.
    volatile bool visible_;
    volatile bool acceptReq_;
    volatile bool granted_;
    uint32_t grantedAt_;    // main loop
};

// Layer 0x80000000's render order (first = top) with the popup's surface added right under the volume pill, so a volume
// change still shows over it. order: what favouriteRenderOrder() made. offer <= 0: copied unchanged.
inline void usbOfferRenderOrder(char* out, size_t size, const char* order, int pill, int offer) {
    if (!out || !size) return;
    if (offer <= 0) {
        snprintf(out, size, "%s", order);
        return;
    }
    const char* comma = pill > 0 ? strchr(order, ',') : NULL;
    if (comma)
        snprintf(out, size, "%.*s,0x%x%s", (int)(comma - order), order, (unsigned)offer, comma);
    else
        snprintf(out, size, "0x%x,%s", (unsigned)offer, order);
}

// Whether a touch in the phone's canvas coordinates lands on the popup (rx..ry in panel pixels). The touch forwarder maps
// panel pixels as canvas = panel * s + o (touch_probe.cpp); this is the way back.
inline bool usbOfferTouchHit(int cx, int cy, double sx, double sy, double ox, double oy, int rx, int ry, int rw, int rh) {
    if (sx <= 0 || sy <= 0 || rw <= 0 || rh <= 0) return false;
    const double px = (cx - ox) / sx, py = (cy - oy) / sy;
    return px >= rx && px < rx + rw && py >= ry && py < ry + rh;
}

} // namespace nbt

#endif // NBT_USB_OFFER_HPP
