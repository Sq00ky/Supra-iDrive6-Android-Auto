// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Host test: the popup window's drawing thread (src/usb_offer_osd.cpp) must not outlive stop() and must never run
// twice on surface 1284 (#419 review F1). The Screen API, LayerManagerControl's popen and the clock are faked here;
// the OSD code under test is the production one, including its surface retry loop.
//
// The interesting case is exactly what serviceUsbOffer() (src/main.cpp) does when the projection window changes:
// stop() and start() again while the old loop is still inside its 300 ms retry - the old code returned from stop()
// after 20 ms, detached, and the old thread then destroyed the new thread's window.
#include "usb_offer_osd.hpp"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "screen_video.h"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static long nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

// ---- Screen fake: counts how many windows/contexts are open at the same time (2 = two loops on 1284) ------------
static volatile int g_openWindows = 0, g_maxWindows = 0;
static volatile int g_openContexts = 0, g_maxContexts = 0;
static volatile int g_posts = 0;
static int g_ctxSeq = 0, g_winSeq = 0;
static unsigned char g_pixels[2][1280 * 480 * 4];
static void* g_bufIds[2] = { (void*)0x2001, (void*)0x2002 };

int screen_create_context(screen_context_t* ctx, int) {
    const int n = __sync_add_and_fetch(&g_openContexts, 1);
    if (n > g_maxContexts) g_maxContexts = n;
    *ctx = (void*)(long)(16 * (++g_ctxSeq));
    return 0;
}
int screen_destroy_context(screen_context_t) { return __sync_sub_and_fetch(&g_openContexts, 1); }

int screen_create_window_type(screen_window_t* win, screen_context_t, int) {
    const int n = __sync_add_and_fetch(&g_openWindows, 1);
    if (n > g_maxWindows) g_maxWindows = n;
    *win = (void*)(long)(16 * (++g_winSeq) + 1);
    return 0;
}
int screen_destroy_window(screen_window_t) { return __sync_sub_and_fetch(&g_openWindows, 1); }

int screen_set_window_property_cv(screen_window_t, int, int, const char*) { return 0; }
int screen_set_window_property_iv(screen_window_t, int, const int*) { return 0; }
int screen_create_window_buffers(screen_window_t, int) { return 0; }
int screen_get_window_property_pv(screen_window_t, int prop, void** val) {
    if (prop == SCREEN_PROPERTY_RENDER_BUFFERS) { val[0] = g_bufIds[0]; val[1] = g_bufIds[1]; }
    return 0;
}
int screen_get_buffer_property_pv(screen_buffer_t buf, int prop, void** val) {
    if (prop == SCREEN_PROPERTY_POINTER) *val = buf == g_bufIds[0] ? (void*)g_pixels[0] : (void*)g_pixels[1];
    return 0;
}
// The parent (projection) window is only read for the panel size.
int screen_get_window_property_iv(screen_window_t, int, int* val) {
    val[0] = 1280;
    val[1] = 480;
    return 0;
}
int screen_post_window(screen_window_t, screen_buffer_t, int, const int*, int) {
    __sync_add_and_fetch(&g_posts, 1);
    return 0;
}

// ---- LayerManagerControl fake: popen() answers in g_lmDelayMs, and says so while it is inside ----------------
static volatile int g_inPopen = 0, g_popenCalls = 0, g_lmDelayMs = 0;
static char g_popenBuf[4][64];
static volatile int g_popenNext = 0;

FILE* popen(const char*, const char*) {
    const int idx = __sync_add_and_fetch(&g_popenNext, 1) & 3;
    __sync_add_and_fetch(&g_popenCalls, 1);
    g_inPopen = 1;
    for (int slept = 0; slept < g_lmDelayMs; slept += 10) usleep(10 * 1000);
    snprintf(g_popenBuf[idx], sizeof(g_popenBuf[idx]), "native surface: 42\n");
    return fmemopen(g_popenBuf[idx], strlen(g_popenBuf[idx]), "r");
}
int pclose(FILE* f) { return fclose(f); }

static void waitInPopen() {
    for (int t = 0; t < 500 && !g_inPopen; ++t) usleep(1000);
    CHECK(g_inPopen == 1);
}

int main() {
    nbt::UsbOfferOsd osd;
    void* const parent = (void*)0x1000;                 // the projection window: panel size only

    // A plain start/stop: the window exists, the popup draws, and nothing of the loop is left after stop().
    CHECK(osd.start(parent));
    for (int i = 0; i < 300 && !osd.surfaceReady(); ++i) usleep(10 * 1000);
    CHECK(osd.surfaceReady());
    int x = 0, y = 0, w = 0, h = 0;
    CHECK(osd.rect(x, y, w, h) && x >= 0 && y >= 0 && w > 0 && h > 0);
    osd.setSecondsLeft(7);
    const int posts = g_posts;
    usleep(250 * 1000);
    CHECK(g_posts > posts);                             // the loop keeps posting after start() returned
    osd.stop();
    CHECK(g_openWindows == 0);                          // the loop destroyed its window before stop() returned
    const int postsAtStop = g_posts;
    usleep(400 * 1000);
    CHECK(g_posts == postsAtStop);                      // and nothing of it runs afterwards (it was joined)
    osd.stop();                                         // idempotent
    CHECK(g_openWindows == 0);

    // The restart serviceUsbOffer() does: stop() + start() while the old loop sits in the surface retry.
    g_lmDelayMs = 400;                                  // a slow LayerManagerControl widens that window
    g_maxWindows = g_maxContexts = 0;
    for (int round = 0; round < 3; ++round) {
        g_inPopen = 0;
        CHECK(osd.start(parent));
        waitInPopen();
        CHECK(osd.start(parent));                       // start() with a loop still alive reaps it first
        const long t0 = nowMs();
        osd.stop();
        CHECK(nowMs() - t0 < 2000);                     // bounded join, not a wait for the 3 s retry budget
        CHECK(g_openWindows == 0);
    }
    CHECK(g_maxWindows == 1);                           // never two windows (two loops) on surface 1284
    CHECK(g_maxContexts == 1);
    CHECK(g_openWindows == 0 && g_openContexts == 0);

    // And a start() immediately after stop() with no work in flight at all.
    g_lmDelayMs = 0;
    for (int round = 0; round < 5; ++round) {
        CHECK(osd.start(parent));
        osd.stop();
        CHECK(g_openWindows == 0);
    }
    CHECK(g_maxWindows == 1);

    printf("%s: popup thread lifetime - stop() joins, restart never runs two loops on surface 1284\n",
           fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
