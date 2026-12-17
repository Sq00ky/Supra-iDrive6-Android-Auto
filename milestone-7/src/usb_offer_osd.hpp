// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_USB_OFFER_OSD_HPP
#define NBT_USB_OFFER_OSD_HPP

// The "switch to USB?" popup's window (NBT_USB_OFFER=1): a QNX Screen window of its own on LayerManager surface 1284,
// built like the volume pill's (volume_osd.cpp: full panel, RGBA, transparent outside the popup) but separate from it.
// VideoManager puts the surface in the Android Auto layer right under the volume pill while the picture is shown, so
// the popup leaves with the picture. A failure only means "no popup": the offer is then never shown and Wi-Fi stays.

#include "usb_offer_pill.hpp"

#include <pthread.h>

namespace nbt {

class UsbOfferOsd {
public:
    // 1281 is the volume pill's, 1282 Android Auto's (NBT_AA_SURFACE), 1283 the favourites strip's.
    static const int kSurfaceId = 1284;

    UsbOfferOsd();
    ~UsbOfferOsd();

    // Spawns the drawing thread, which creates the window in a context of its own. parentWindow (the projection window)
    // is only read for the panel size. False when Screen cannot provide a window.
    // Never runs two loops at once: a previous one that stop() did not reap is joined first (same surface 1284).
    bool start(void* parentWindow);
    // Ends the drawing thread and WAITS for it (bounded: its sleeps are 20 ms steps inside ~300 ms retries). Only then
    // is it safe to restart or destroy: a thread still alive would clear the next start's ready_/surfaceReady_ and
    // destroy the window the next one published (#419 review F1).
    void stop();

    // Thread-safe: the popup with this many seconds left on its countdown, 0 = no popup. Redrawn when it changes.
    void setSecondsLeft(int s) { want_ = s; }

    // True once LayerManager has surface kSurfaceId for this window and it is set up: only then may VideoManager put it
    // in the Android Auto layer's render order.
    bool surfaceReady() const { return surfaceReady_; }

    // Where the popup is, in panel pixels (for a tap on it). False until the window is laid out.
    bool rect(int& x, int& y, int& w, int& h) const;

private:
    static void* threadThunk(void* self);
    void loop();

    volatile bool running_;
    volatile bool ready_;
    volatile bool surfaceReady_;
    volatile int want_;
    volatile int rx_, ry_, rw_, rh_;
    void* parent_;
    pthread_t thread_;          // joinable on purpose: stop() joins it (never detached)
    bool threadAlive_;          // a created thread has not been joined yet
};

} // namespace nbt

#endif // NBT_USB_OFFER_OSD_HPP
