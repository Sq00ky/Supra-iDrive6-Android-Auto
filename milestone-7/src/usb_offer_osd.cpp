// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// The "switch to USB?" popup's window: the volume pill's window recipe (volume_osd.cpp, car-verified on surface 1281),
// repeated here for surface 1284 so the two features stay apart. The picture is usb_offer_pill.cpp's.
#include "usb_offer_osd.hpp"
#include "screen_video.h"
#include "usb_offer.hpp"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <pthread.h>

namespace nbt {

namespace {

// Paints the next of the two buffers (secondsLeft 0 = transparent) and posts it; returns screen_post_window's result.
int postFrame(screen_window_t win, void* const* bufs, void* const* ptrs, int& frame, const PillLayout& L,
              const UsbOfferArt& art, int secondsLeft) {
    PillCanvas cv;
    cv.px = (uint32_t*)ptrs[frame % 2];
    cv.w = L.pw;
    cv.h = L.ph;
    cv.stride = L.pw;
    if (secondsLeft > 0) art.paint(cv, secondsLeft, (int)(UsbOffer::kShowMs / 1000));
    else pillClear(cv);
    int rect[4] = { 0, 0, L.pw, L.ph };
    const int rc = screen_post_window(win, (screen_buffer_t)bufs[frame % 2], 1, rect, 0);
    ++frame;
    return rc;
}

// Sleeps up to ms in 20 ms steps while running_ holds, so stop()'s join never waits for a whole retry interval: the
// 300 ms surface-retry sleep is the longest wait in loop() (#419 review F1).
void nap(const volatile bool& running, int ms) {
    for (int done = 0; done < ms; done += 20) {
        if (!running) return;
        usleep(20 * 1000);
    }
}

// A surface LayerManager makes for a window has an empty source region and visibility 0 (osd1281probe): give it the
// panel and make it visible; the Android Auto layer's render order then decides whether it is drawn. Returns the native
// surface LayerManager reports: <= 0 or 4294967295 = no window bound (yet), -1 = no answer.
long long lmSetupSurface(int id, int w, int h) {
    const char* const L = "/opt/sys/bin/LayerManagerControl";
    char cmd[640];
    snprintf(cmd, sizeof(cmd),
             "%s set surface %d source region 0 0 %d %d 2>/dev/null; "
             "%s set surface %d destination region 0 0 %d %d 2>/dev/null; "
             "%s set surface %d visibility 1 2>/dev/null; "
             "%s get surface %d 2>&1",
             L, id, w, h, L, id, w, h, L, id, L, id);
    FILE* p = popen(cmd, "r");
    if (!p) return -1;
    char line[256];
    long long native = -1;
    while (fgets(line, sizeof(line), p)) {
        const char* k = strstr(line, "native surface:");
        if (k) native = strtoll(k + 15, NULL, 10);
    }
    pclose(p);
    return native;
}

} // namespace

const int UsbOfferOsd::kSurfaceId;

UsbOfferOsd::UsbOfferOsd() : running_(false), ready_(false), surfaceReady_(false), want_(0), rx_(0), ry_(0), rw_(0),
                             rh_(0), parent_(0), threadAlive_(false) {
    memset(&thread_, 0, sizeof(thread_));
}

UsbOfferOsd::~UsbOfferOsd() { stop(); }

void* UsbOfferOsd::threadThunk(void* self) {
    static_cast<UsbOfferOsd*>(self)->loop();
    return 0;
}

bool UsbOfferOsd::start(void* parentWindow) {
    if (threadAlive_) stop();                            // a previous loop is still finishing: reap it first
    surfaceReady_ = false;
    ready_ = false;
    parent_ = parentWindow;
    running_ = true;
    if (pthread_create(&thread_, NULL, &UsbOfferOsd::threadThunk, this) != 0) {
        running_ = false;
        printf("[UsbOffer] could not start the popup's drawing thread\n");
        return false;
    }
    threadAlive_ = true;
    for (int i = 0; i < 50 && !ready_ && running_; ++i) usleep(10 * 1000);
    printf("[UsbOffer] %s\n", ready_ ? "popup window up (panel-sized, transparent)" : "no popup window: USB is not offered");
    return ready_;
}

void UsbOfferOsd::stop() {
    running_ = false;
    if (!threadAlive_) return;
    if (!pthread_equal(pthread_self(), thread_)) {
        pthread_join(thread_, NULL);                     // bounded: loop() wakes every 20 ms and sees running_ == false
        threadAlive_ = false;
    }
    ready_ = false;                                      // the loop's tail has already run: these are ours to clear
    surfaceReady_ = false;
}

bool UsbOfferOsd::rect(int& x, int& y, int& w, int& h) const {
    if (rw_ <= 0) return false;
    x = rx_;
    y = ry_;
    w = rw_;
    h = rh_;
    return true;
}

void UsbOfferOsd::loop() {
    int pw = 0, ph = 0;
    if (parent_) {
        int sz[2] = { 0, 0 };
        if (screen_get_window_property_iv((screen_window_t)parent_, SCREEN_PROPERTY_SOURCE_SIZE, sz) == 0 &&
            sz[0] > 0 && sz[1] > 0) {
            pw = sz[0];
            ph = sz[1];
        }
    }
    const PillLayout L = pillLayoutFor(pw, ph);   // the volume pill's box: same place, same size
    rx_ = L.x;
    ry_ = L.y;
    rh_ = L.h;
    rw_ = L.w;
    printf("[UsbOffer] panel %dx%d -> popup %dx%d at %d,%d (scale %.2f)\n", L.pw, L.ph, L.w, L.h, L.x, L.y, L.s);

    // A top-level window named "1284": LayerManagerService makes (or finds) the surface with that number on the first
    // post and binds the window to it. No z-order, no VISIBLE property: LayerManager alone decides what is drawn.
    screen_context_t ctx = 0;
    screen_window_t win = 0;
    if (screen_create_context(&ctx, SCREEN_APPLICATION_CONTEXT) != 0) {
        printf("[UsbOffer] screen_create_context failed errno=%d\n", errno);
        running_ = false;
        return;
    }
    if (screen_create_window_type(&win, ctx, SCREEN_APPLICATION_WINDOW) != 0) {
        printf("[UsbOffer] screen_create_window_type failed errno=%d\n", errno);
        screen_destroy_context(ctx);
        running_ = false;
        return;
    }
    char idstr[12];
    snprintf(idstr, sizeof(idstr), "%d", kSurfaceId);
    screen_set_window_property_cv(win, SCREEN_PROPERTY_ID_STRING, (int)strlen(idstr), idstr);
    int usage = SCREEN_USAGE_NATIVE | SCREEN_USAGE_WRITE;
    screen_set_window_property_iv(win, SCREEN_PROPERTY_USAGE, &usage);
    int format = SCREEN_FORMAT_RGBA8888;   // an alpha format: source-over transparency (see volume_osd.cpp)
    screen_set_window_property_iv(win, SCREEN_PROPERTY_FORMAT, &format);
    int size[2] = { L.pw, L.ph };
    screen_set_window_property_iv(win, SCREEN_PROPERTY_SOURCE_SIZE, size);
    int pos[2] = { 0, 0 };
    screen_set_window_property_iv(win, SCREEN_PROPERTY_POSITION, pos);

    void* bufs[2] = { 0, 0 };
    void* ptrs[2] = { 0, 0 };
    if (screen_create_window_buffers(win, 2) == 0) {
        screen_get_window_property_pv(win, SCREEN_PROPERTY_RENDER_BUFFERS, bufs);
        for (int i = 0; i < 2 && bufs[0] && bufs[1]; ++i)
            screen_get_buffer_property_pv((screen_buffer_t)bufs[i], SCREEN_PROPERTY_POINTER, &ptrs[i]);
    }
    if (!ptrs[0] || !ptrs[1]) {
        printf("[UsbOffer] no window buffers (errno=%d)\n", errno);
        screen_destroy_window(win);
        screen_destroy_context(ctx);
        running_ = false;
        return;
    }
    ready_ = true;

    UsbOfferArt art;   // drawn after start() has its answer: the shapes take a moment on the head unit
    int frame = 0;
    const int rc = postFrame(win, bufs, ptrs, frame, L, art, 0);   // the first post makes the surface
    if (rc) printf("[UsbOffer] first post of window \"%s\" failed (errno=%d)\n", idstr, errno);
    art.build(L);   // while LayerManager makes the surface; the popup is only offered once that is ready
    for (int tries = 0; running_ && !surfaceReady_ && tries < 10; ++tries) {
        nap(running_, 300);
        if (!running_) break;
        const long long native = lmSetupSurface(kSurfaceId, L.pw, L.ph);
        if (native > 0 && native != 4294967295LL) {
            surfaceReady_ = true;
            printf("[UsbOffer] LayerManager surface %d ready (native surface %lld, %dx%d)\n", kSurfaceId, native, L.pw,
                   L.ph);
        }
    }
    if (running_ && !surfaceReady_)
        printf("[UsbOffer] LayerManager made no surface %d within 3 s: the popup cannot be shown this run\n", kSurfaceId);

    int cur = 0;
    while (running_) {
        const int s = want_;
        if (s != cur) {
            postFrame(win, bufs, ptrs, frame, L, art, s);
            cur = s;
        }
        nap(running_, 100);
    }

    if (cur) postFrame(win, bufs, ptrs, frame, L, art, 0);
    surfaceReady_ = false;                               // stop() joined this thread, so this never races a new start
    screen_destroy_window(win);
    screen_destroy_context(ctx);
    ready_ = false;
}

} // namespace nbt
