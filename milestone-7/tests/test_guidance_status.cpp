// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: when the cluster is told that a guidance is active, or over (cluster/guidance_status.hpp). Times in ms.
#include "cluster/guidance_status.hpp"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>

using namespace nbt::hudterm;

// -1: nothing to send now, else the value to send.
static int due(const GuidanceStatus& g, uint32_t now) {
    bool active = false;
    return g.due(now, active) ? (active ? 1 : 0) : -1;
}

// Our picture is up since t, and the cluster was told so.
static GuidanceStatus shown(uint32_t t) {
    GuidanceStatus g;
    g.picture(true, t);
    g.sent(true, false);
    return g;
}

static void testPicture() {
    GuidanceStatus g;
    assert(due(g, 0) == -1);
    g.picture(true, 100);
    assert(due(g, 100) == 1);
    g.sent(true, false);
    assert(due(g, 100) == -1 && !g.redraw(100));
    g.picture(false, 500);
    assert(due(g, 2499) == -1 && due(g, 2500) == 0);
    g.sent(false, false);
    assert(due(g, 9000) == -1);
}

static void testShortGap() {
    GuidanceStatus g = shown(100);
    g.picture(false, 500);
    g.picture(true, 1500);
    assert(due(g, 1500) == -1 && due(g, 9000) == -1);
}

// An iDrive route is why our picture went off: its 01 stands, and its end is its own message.
static void testRouteStarts() {
    GuidanceStatus g = shown(100);
    g.picture(false, 500);
    g.navStatus(true, 700);
    assert(due(g, 9000) == -1);
    g.navStatus(false, 60000);
    assert(due(g, 90000) == -1);
}

// An iDrive route ends under our picture. Its 00 reaches us as several copies: the later ones do not put ours off.
static void testRouteEnds() {
    GuidanceStatus g = shown(100);
    g.navStatus(true, 1000);
    assert(due(g, 1000) == -1);
    g.navStatus(false, 5000);
    g.navStatus(false, 5500);
    assert(due(g, 5999) == -1 && due(g, 6000) == 1);
}

// The daemon started during an iDrive route and never saw its 01: only the distance tells.
static void testDistanceOnly() {
    GuidanceStatus g = shown(100);
    g.navDistance(true, 1000);
    g.picture(false, 1100);
    g.navDistance(true, 4000);
    assert(due(g, 8999) == -1 && due(g, 9000) == 0);
}

static void testDistanceEnds() {
    GuidanceStatus g = shown(100);
    g.picture(false, 1100);
    g.navDistance(true, 4000);
    assert(due(g, 4400) == -1);
    g.navDistance(false, 4500);
    assert(due(g, 4500) == 0);
}

// The navigation answers the cluster's question with its own 00, unseen by us.
static void testSubscribed() {
    GuidanceStatus g = shown(100);
    g.subscribed(5000);
    assert(due(g, 5999) == -1 && due(g, 6000) == 1);
}

// Asked again while ours is still owed: it goes out when it was going to.
static void testSubscribedAgain() {
    GuidanceStatus g = shown(100);
    g.subscribed(5000);
    g.subscribed(5900);
    assert(due(g, 6000) == 1);
    g.subscribed(6000);
    assert(due(g, 6000) == 1);
}

// Told late, the picture is drawn again: at once, then with longer and longer gaps, but never forgotten.
static void testRedraw() {
    GuidanceStatus g = shown(0);
    g.subscribed(1000);
    assert(!g.redraw(2000));                              // not before the cluster was told
    g.sent(true, true);
    assert(g.redraw(2000) && !g.redraw(2000));
    g.subscribed(3000);
    g.sent(true, true);
    assert(!g.redraw(11999) && g.redraw(12000));
    g.subscribed(13000);
    g.sent(true, true);
    assert(!g.redraw(31999) && g.redraw(32000));
    g.picture(false, 40000);
    g.picture(true, 41000);
    g.subscribed(42000);
    g.sent(true, true);
    assert(g.redraw(43000));                              // a new picture starts over

    GuidanceStatus off = shown(0);
    off.subscribed(1000);
    off.sent(true, true);
    off.picture(false, 1500);
    assert(!off.redraw(2000));
}

// After a gap in what we hear, "over" waits until the distance of an iDrive route would have come.
static void testListen() {
    GuidanceStatus g = shown(0);
    g.picture(false, 1000);
    g.listen(60000);
    assert(due(g, 64999) == -1 && due(g, 65000) == 0);
    g.navDistance(true, 64000);
    assert(due(g, 65000) == -1);
}

static void testSubscribedWithoutPicture() {
    GuidanceStatus g = shown(100);
    g.picture(false, 4000);
    g.subscribed(5000);
    assert(due(g, 9000) == -1);
    g.picture(true, 20000);
    assert(due(g, 20000) == 1);
}

static void testSubscribedDuringRoute() {
    GuidanceStatus g;
    g.navStatus(true, 100);
    g.subscribed(5000);
    g.picture(true, 7000);
    assert(due(g, 7000) == -1);
}

static void testForget() {
    GuidanceStatus g = shown(100);
    g.forget();
    assert(due(g, 200) == 1);
    g.picture(false, 300);
    assert(due(g, 9000) == -1);
}

static void testOver() {
    GuidanceStatus g = shown(100);
    g.over(700);
    assert(due(g, 700) == 0);

    GuidanceStatus route = shown(100);
    route.navStatus(true, 500);
    route.over(700);
    assert(due(route, 700) == -1);

    GuidanceStatus never;
    never.over(700);
    assert(due(never, 700) == -1);
}

// Not again for this picture (each time would draw it anew), but for the next one, or once the navigation spoke.
static void testNotSent() {
    GuidanceStatus g = shown(0);
    g.notSent(true, 0);
    assert(due(g, 0) == -1 && due(g, 90000) == -1);
    g.picture(false, 90000);
    assert(due(g, 95000) == -1);
    g.picture(true, 95000);
    assert(due(g, 95000) == 1);

    GuidanceStatus route = shown(0);
    route.notSent(true, 0);
    route.navStatus(true, 100);
    route.navStatus(false, 5000);
    assert(due(route, 6000) == 1);

    GuidanceStatus late = shown(0);
    late.subscribed(0);
    late.sent(true, true);
    late.notSent(true, 1000);
    assert(!late.redraw(1000));
}

// "Over" stays owed, with longer and longer waits; at the stop it is tried once.
static void testOverNotSent() {
    GuidanceStatus g = shown(0);
    g.picture(false, 100);
    g.sent(false, false);
    g.notSent(false, 2100);
    assert(due(g, 6099) == -1 && due(g, 6100) == 0);
    g.sent(false, false);
    g.notSent(false, 6100);
    assert(due(g, 14099) == -1 && due(g, 14100) == 0);

    GuidanceStatus stop = shown(0);
    stop.over(500);
    stop.sent(false, false);
    stop.notSent(false, 500);
    assert(due(stop, 500) == -1);
}

static void testClockWrap() {
    GuidanceStatus g = shown(0xFFFFFE00u);
    g.picture(false, 0xFFFFFF00u);
    assert(due(g, 0xFFFFFF00u + 1999) == -1 && due(g, 0xFFFFFF00u + 2000) == 0);
}

int main() {
    testPicture();
    testShortGap();
    testRouteStarts();
    testRouteEnds();
    testDistanceOnly();
    testDistanceEnds();
    testSubscribed();
    testSubscribedAgain();
    testRedraw();
    testListen();
    testSubscribedWithoutPicture();
    testSubscribedDuringRoute();
    testForget();
    testOver();
    testNotSent();
    testOverNotSent();
    testClockWrap();
    printf("test_guidance_status: all passed\n");
    return 0;
}
