// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the "switch to USB?" offer (usb_offer.hpp) and its picture (usb_offer_pill.hpp). Also writes
// tests/build/usb_offer_*.ppm to look at.
#include "usb_offer.hpp"
#include "usb_offer_pill.hpp"

#include <stdio.h>
#include <string.h>
#include <vector>

using namespace nbt;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

// Ticks of the main loop (250 ms) from t, returning the last step()'s answer.
static int run(UsbOffer& o, uint32_t& t, uint32_t ms, bool wifi, bool waiting, bool onScreen) {
    int s = 0;
    for (uint32_t end = t + ms; t < end;) {
        t += 250;
        s = o.step(t, wifi, waiting, onScreen);
    }
    return s;
}

static void testOffer() {
    uint32_t t = 1000;
    {   // No Wi-Fi session: nothing to offer (USB starts on its own then).
        UsbOffer o;
        CHECK(run(o, t, 3000, false, true, true) == 0);
        CHECK(!o.visible());
    }
    {   // During Wi-Fi: 10 s, counting down, then gone; not again while the phone stays plugged in.
        UsbOffer o;
        CHECK(run(o, t, 250, true, true, true) == 10);
        CHECK(o.visible());
        CHECK(run(o, t, 1000, true, true, true) == 9);
        CHECK(run(o, t, 8000, true, true, true) == 1);
        CHECK(run(o, t, 1000, true, true, true) == 0);
        CHECK(!o.visible());
        CHECK(run(o, t, 20000, true, true, true) == 0);
        CHECK(!o.takeoverGranted());
        // A blip shorter than kUnplugMs is not an unplug ...
        CHECK(run(o, t, 1000, true, false, true) == 0);
        CHECK(run(o, t, 1000, true, true, true) == 0);
        // ... a real unplug is: the next plug-in asks again.
        CHECK(run(o, t, 3000, true, false, true) == 0);
        CHECK(run(o, t, 250, true, true, true) == 10);
    }
    {   // Plugged in while iDrive has the screen: shown once Android Auto is back, and only on-screen time counts.
        UsbOffer o;
        CHECK(run(o, t, 5000, true, true, false) == 0);
        CHECK(run(o, t, 250, true, true, true) == 10);
        CHECK(run(o, t, 3000, true, true, true) == 7);
        CHECK(run(o, t, 4000, true, true, false) == 0);   // iDrive again: paused
        CHECK(run(o, t, 250, true, true, true) == 7);
    }
    {   // The phone drops off the bus for half a second during the countdown (car 2026-12-01): the popup stays up.
        UsbOffer o;
        CHECK(run(o, t, 250, true, true, true) == 10);
        CHECK(run(o, t, 2000, true, true, true) == 8);
        CHECK(run(o, t, 500, true, false, true) == 8);
        CHECK(o.visible());
        CHECK(run(o, t, 250, true, true, true) == 8);
        // Gone for longer: the popup goes, and a new plug-in asks again from 10.
        CHECK(run(o, t, 2500, true, false, true) == 0);
        CHECK(run(o, t, 250, true, true, true) == 10);
    }
    {   // The Wi-Fi session ends during the offer: the popup goes (USB takes the phone by itself then).
        UsbOffer o;
        CHECK(run(o, t, 250, true, true, true) == 10);
        CHECK(run(o, t, 250, false, true, true) == 0);
    }
    {   // Accepted: hidden at once, the takeover is granted until the USB session starts.
        UsbOffer o;
        CHECK(!o.accept());   // nothing up: the press is the phone's
        CHECK(run(o, t, 250, true, true, true) == 10);
        CHECK(o.accept());
        CHECK(!o.visible());
        CHECK(o.takeoverGranted());
        CHECK(!o.accept());   // a second press goes to the phone
        CHECK(run(o, t, 250, true, false, true) == 0);   // the watcher now sees the owner as free: nothing waiting
        CHECK(o.takeoverGranted());
        o.takeoverDone();
        CHECK(!o.takeoverGranted());
        CHECK(run(o, t, 5000, false, false, true) == 0);
    }
    for (uint32_t odd = 0; odd < 2; ++odd) {
        // The press and an unplug blip on an even and an odd millisecond. Car 2026-12-01: the takeover was stored as
        // now | 1 and dropped on the very next tick whenever now was even (now - (now | 1) wraps to ~49 days).
        UsbOffer o;
        uint32_t u = 5000 + odd;
        CHECK(run(o, u, 250, true, true, true) == 10);
        CHECK(o.accept());
        CHECK(run(o, u, 250, true, false, true) == 0);
        CHECK(o.takeoverGranted());
        CHECK(run(o, u, 20000, true, false, true) == 0);
        CHECK(o.takeoverGranted());

        UsbOffer p;
        uint32_t v = 9000 + odd;
        CHECK(run(p, v, 250, true, true, true) == 10);
        CHECK(run(p, v, 10500, true, true, true) == 0);   // timed out
        CHECK(run(p, v, 500, true, false, true) == 0);    // a blip ...
        CHECK(run(p, v, 250, true, true, true) == 0);     // ... is not an unplug: not offered again
    }
    {   // Accepted, but the phone never comes over USB: Wi-Fi stays, and the offer is not repeated on this plug-in.
        UsbOffer o;
        CHECK(run(o, t, 250, true, true, true) == 10);
        CHECK(o.accept());
        CHECK(run(o, t, 29000, true, false, true) == 0);
        CHECK(o.takeoverGranted());
        CHECK(run(o, t, 1500, true, true, true) == 0);
        CHECK(!o.takeoverGranted());
    }
}

static void testOrder() {
    char out[80];
    usbOfferRenderOrder(out, sizeof(out), "0x501,0x502", 0x501, 0x504);
    CHECK(!strcmp(out, "0x501,0x504,0x502"));
    usbOfferRenderOrder(out, sizeof(out), "0x501,0x503,0x502,0x100", 0x501, 0x504);
    CHECK(!strcmp(out, "0x501,0x504,0x503,0x502,0x100"));
    usbOfferRenderOrder(out, sizeof(out), "0x502", 0, 0x504);   // no volume pill: the popup goes first
    CHECK(!strcmp(out, "0x504,0x502"));
    usbOfferRenderOrder(out, sizeof(out), "0x501,0x502", 0x501, 0);
    CHECK(!strcmp(out, "0x501,0x502"));
}

static void testTouch() {
    // 1280x480 panel at 720p: scale 1, no offset. The popup at 440,358 400x96.
    CHECK(usbOfferTouchHit(640, 400, 1, 1, 0, 0, 440, 358, 400, 96));
    CHECK(!usbOfferTouchHit(640, 300, 1, 1, 0, 0, 440, 358, 400, 96));
    CHECK(!usbOfferTouchHit(439, 400, 1, 1, 0, 0, 440, 358, 400, 96));
    // 480p canvas (0.625): the panel's 640,400 arrives as 400,250.
    CHECK(usbOfferTouchHit(400, 250, 0.625, 0.625, 0, 0, 440, 358, 400, 96));
    // MINI round display: x offset -20 at 720p.
    CHECK(usbOfferTouchHit(425, 400, 1, 1, -20, 0, 440, 358, 400, 96));
    CHECK(!usbOfferTouchHit(400, 400, 0, 1, 0, 0, 440, 358, 400, 96));
}

static int R(uint32_t c) { return c & 0xFF; }
static int G(uint32_t c) { return (c >> 8) & 0xFF; }
static int B(uint32_t c) { return (c >> 16) & 0xFF; }
static int A(uint32_t c) { return c >> 24; }

struct Frame {
    std::vector<uint32_t> px;
    PillCanvas cv;
    explicit Frame(const PillLayout& L) : px((size_t)L.pw * L.ph, 0x12345678u) {
        cv.px = &px[0]; cv.w = L.pw; cv.h = L.ph; cv.stride = L.pw;
    }
    uint32_t at(int x, int y) const { return px[(size_t)y * cv.stride + x]; }
};

static void writePpm(const Frame& f, const PillLayout& L, const char* name) {
    char path[128];
    snprintf(path, sizeof(path), "tests/build/usb_offer_%s.ppm", name);
    FILE* o = fopen(path, "wb");
    if (!o) return;
    const int x0 = L.x - 20, y0 = L.y - 20, w = L.w + 40, h = L.h + 40;
    fprintf(o, "P6\n%d %d\n255\n", w, h);
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) {
            const uint32_t c = f.at(x, y);
            const int a = A(c), bg = 0x9A;
            const unsigned char rgb[3] = { (unsigned char)((R(c) * a + bg * (255 - a)) / 255),
                                           (unsigned char)((G(c) * a + bg * (255 - a)) / 255),
                                           (unsigned char)((B(c) * a + bg * (255 - a)) / 255) };
            fwrite(rgb, 1, 3, o);
        }
    fclose(o);
}

// The darkest red channel in the 3x3 pixels around x,y: a thin line need not cover the one pixel we look at.
static int darkest(const Frame& f, int x, int y) {
    int m = 255;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            if (R(f.at(x + dx, y + dy)) < m) m = R(f.at(x + dx, y + dy));
    return m;
}

// Bar pixels along the countdown's middle row that are the light fill.
static int barFill(const Frame& f, const PillLayout& L) {
    const int y = L.y + (int)(87 * L.h / 96.0);
    int n = 0;
    for (int x = L.x; x < L.x + L.w; ++x)
        if (G(f.at(x, y)) > 0x90) ++n;
    return n;
}

static void testArt() {
    const int panels[][2] = { { 1280, 480 }, { 1440, 540 }, { 1920, 720 }, { 800, 480 } };
    for (size_t p = 0; p < sizeof(panels) / sizeof(panels[0]); ++p) {
        const PillLayout L = pillLayoutFor(panels[p][0], panels[p][1]);
        UsbOfferArt art;
        CHECK(!art.built());
        art.build(L);
        CHECK(art.built());
        CHECK(art.layout().x == L.x && art.layout().y == L.y && art.layout().w == L.w && art.layout().h == L.h);

        Frame f(L);
        art.paint(f.cv, 10, 10);
        CHECK(f.at(0, 0) == 0);                       // transparent outside: Android Auto shows through
        CHECK(f.at(L.x - 1, L.y + L.h / 2) == 0);
        const uint32_t panel = f.at(L.x + L.w / 2, L.y + 4);   // above the chevrons
        CHECK(A(panel) >= 0xE0 && R(panel) < 0x30);   // the volume pill's dark panel
        const uint32_t button = f.at(L.x + (int)(222 * L.w / 400.0), L.y + (int)(70 * L.h / 96.0));
        CHECK(A(button) == 0xFF && R(button) > 0xD0 && B(button) > 0xE0);   // the light button
        const int sx = L.x + (int)(262 * L.w / 400.0), sy = L.y + (int)(48 * L.h / 96.0);
        int ink = 255;
        for (int x = sx - 1; x <= sx + 1; ++x)
            if (R(f.at(x, sy)) < ink) ink = R(f.at(x, sy));
        CHECK(ink < 0x40);                            // the USB stem, dark on the button
        const int full = barFill(f, L);
        CHECK(full > L.w * 8 / 10);
        // The knob is pressed every other second. Raised (even seconds left): black in the middle, its grey side showing
        // below it, no impact lines. Pressed (odd): still black in the middle, the side gone, impact lines at its corners.
        const int kx = L.x + (int)(330 * L.w / 400.0), ky = L.y + (int)(48 * L.h / 96.0);
        const int sideY = L.y + (int)(69.5 * L.h / 96.0);
        const int lineX = L.x + (int)(303 * L.w / 400.0), lineY = L.y + (int)(34.5 * L.h / 96.0);
        CHECK(R(f.at(kx, ky)) < 0x40);
        CHECK(R(f.at(kx, sideY)) > 0x70 && R(f.at(kx, sideY)) < 0xB0);   // the knob's grey side
        CHECK(darkest(f, lineX, lineY) > 0xD0);                             // no impact line yet
        if (p == 0) writePpm(f, L, "10s");
        art.paint(f.cv, 9, 10);
        CHECK(R(f.at(kx, ky)) < 0x40);
        CHECK(R(f.at(kx, sideY)) > 0xD0);                                   // the button again
        CHECK(darkest(f, lineX, lineY) < 0x60);                             // an impact line
        if (p == 0) writePpm(f, L, "9s");

        art.paint(f.cv, 5, 10);
        const int half = barFill(f, L);
        CHECK(half > full * 4 / 10 && half < full * 6 / 10);
        art.paint(f.cv, 1, 10);
        const int last = barFill(f, L);
        CHECK(last > 0 && last < full * 2 / 10);
        if (p == 0) writePpm(f, L, "1s");
        art.paint(f.cv, 0, 10);
        CHECK(barFill(f, L) == 0);
    }
}

int main() {
    testOffer();
    testOrder();
    testTouch();
    testArt();
    if (fails) {
        printf("[FAIL] test_usb_offer: %d check(s) failed\n", fails);
        return 1;
    }
    printf("[PASS] test_usb_offer\n");
    return 0;
}
