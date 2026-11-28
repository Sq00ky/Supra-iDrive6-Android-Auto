// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: BMW-style HUD pictures (cluster/hud_bmw.hpp) on the 126x77 HUD field.
#include "cluster/hud_bmw.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt;
using namespace nbt::hudterm;

static void checkInHud(const Picture& pic) {
    for (size_t i = 0; i < pic.size(); ++i) {
        const Poly& q = pic[i].poly;
        assert(q.type == kPolygon && pic[i].width == kNoWidth);
        assert(q.pts.size() >= 3 && q.pts.size() <= (size_t)kMaxPoints);
        assert(payloadShapeOk(kAddPolygon, addPolygon(14, (uint16_t)i, q.type, q.pts)));
        for (size_t k = 0; k < q.pts.size(); ++k) {
            assert(q.pts[k].x >= 0 && q.pts[k].x <= 125);
            assert(q.pts[k].y >= 0 && q.pts[k].y <= 76);
        }
    }
}

static void checkPts(const Poly& p, PolyType type, const int (*want)[2], size_t n) {
    assert(p.type == type && p.pts.size() == n);
    for (size_t i = 0; i < n; ++i)
        assert(p.pts[i].x == want[i][0] && p.pts[i].y == want[i][1]);
}

static void testFarArrow() {
    Picture pic;
    bmwFarArrow(4, pic);
    assert(pic.size() == 2);
    checkInHud(pic);

    const int rim[7][2] = { {52,68}, {52,40}, {43,40}, {59,24}, {75,40}, {66,40}, {66,68} };
    const int core[7][2] = { {55,70}, {55,37}, {50,37}, {59,28}, {68,37}, {63,37}, {63,70} };
    assert(pic[0].colour == 4);
    checkPts(pic[0].poly, kPolygon, rim, 7);
    assert(pic[1].colour == kCut);
    checkPts(pic[1].poly, kPolygon, core, 7);
}

static void testSmallLeftRight() {
    {
        Picture pic;
        assert(bmwSmallSymbol(shapeFor(7, false, 0), 4, pic));
        assert(pic.size() == 3);
        checkInHud(pic);
        const int stem[4][2] = { {82,7}, {82,19}, {86,19}, {86,7} };
        const int head[7][2] = { {84,5}, {76,5}, {76,1}, {68,7}, {76,13}, {76,9}, {84,9} };
        assert(pic[0].colour == 4 && pic[1].colour == 4 && pic[2].colour == 4);
        checkPts(pic[0].poly, kPolygon, stem, 4);
        checkPts(pic[1].poly, kPolygon, head, 7);
    }
    {
        Picture pic;
        assert(bmwSmallSymbol(shapeFor(8, false, 0), 4, pic));
        assert(pic.size() == 3);
        checkInHud(pic);
        const int stem[4][2] = { {86,7}, {86,19}, {82,19}, {82,7} };
        const int head[7][2] = { {84,5}, {92,5}, {92,1}, {100,7}, {92,13}, {92,9}, {84,9} };
        assert(pic[0].colour == 4 && pic[1].colour == 4 && pic[2].colour == 4);
        checkPts(pic[0].poly, kPolygon, stem, 4);
        checkPts(pic[1].poly, kPolygon, head, 7);
    }
}

static void testSmallSlight() {
    {
        Picture pic;
        assert(bmwSmallSymbol(shapeFor(5, false, 0), 4, pic));
        assert(pic.size() == 3);
        checkInHud(pic);
        const int stem[4][2] = { {82,11}, {82,19}, {86,19}, {86,11} };
        const int head[7][2] = { {86,10}, {81,5}, {84,2}, {74,1}, {75,11}, {78,8}, {82,12} };
        assert(pic[0].colour == 4 && pic[1].colour == 4 && pic[2].colour == 4);
        checkPts(pic[0].poly, kPolygon, stem, 4);
        checkPts(pic[2].poly, kPolygon, head, 7);
    }
    {
        Picture pic;
        assert(bmwSmallSymbol(shapeFor(6, false, 0), 4, pic));
        assert(pic.size() == 3);
        checkInHud(pic);
        const int stem[4][2] = { {86,11}, {86,19}, {82,19}, {82,11} };
        const int head[7][2] = { {82,10}, {87,5}, {84,2}, {94,1}, {93,11}, {90,8}, {86,12} };
        assert(pic[0].colour == 4 && pic[1].colour == 4 && pic[2].colour == 4);
        checkPts(pic[0].poly, kPolygon, stem, 4);
        checkPts(pic[2].poly, kPolygon, head, 7);
    }
}

static void testSmallRoundabout() {
    Picture ccw;
    assert(bmwSmallSymbol(shapeFor(35, true, 90), 4, ccw));
    assert(ccw.size() == 8);
    checkInHud(ccw);
    // Outer ring (fill) then inner cutout disc (kCut), 3 BMW cutout notches (kCut), 3 BMW arrowheads (fill).
    assert(ccw[0].colour == 4 && ccw[0].poly.pts.size() == 16);
    assert(ccw[1].colour == kCut && ccw[1].poly.pts.size() == 16);
    const int cut0[4][2] = { {84,11}, {82,17}, {82,19}, {76,16} };
    const int cut1[4][2] = { {84,11}, {92,16}, {92,11}, {90,11} };
    const int cut2[4][2] = { {84,11}, {81,6}, {80,5}, {84,1} };
    assert(ccw[2].colour == kCut); checkPts(ccw[2].poly, kPolygon, cut0, 4);
    assert(ccw[3].colour == kCut); checkPts(ccw[3].poly, kPolygon, cut1, 4);
    assert(ccw[4].colour == kCut); checkPts(ccw[4].poly, kPolygon, cut2, 4);
    const int tip0[4][2] = { {81,4}, {85,7}, {85,1}, {81,4} };
    const int tip1[4][2] = { {80,18}, {80,13}, {75,16}, {80,18} };
    const int tip2[4][2] = { {92,12}, {87,14}, {92,17}, {92,12} };
    assert(ccw[5].colour == 4); checkPts(ccw[5].poly, kPolygon, tip0, 4);
    assert(ccw[6].colour == 4); checkPts(ccw[6].poly, kPolygon, tip1, 4);
    assert(ccw[7].colour == 4); checkPts(ccw[7].poly, kPolygon, tip2, 4);

    Picture cw;
    assert(bmwSmallSymbol(shapeFor(33, true, 90), 4, cw));
    assert(cw.size() == ccw.size());
    checkInHud(cw);
    for (size_t i = 0; i < ccw.size(); ++i) {
        assert(cw[i].colour == ccw[i].colour && cw[i].poly.pts.size() == ccw[i].poly.pts.size());
        for (size_t k = 0; k < ccw[i].poly.pts.size(); ++k)
            assert(cw[i].poly.pts[k].x == 168 - ccw[i].poly.pts[k].x && cw[i].poly.pts[k].y == ccw[i].poly.pts[k].y);
    }

    Picture noAngle;
    assert(bmwSmallSymbol(shapeFor(34, false, 0), 4, noAngle));
    assert(noAngle.size() == ccw.size());
    checkInHud(noAngle);
}

static void testSmallFallback() {
    int fallbacks[] = { 36, 9, 10, 11, 12, 22, 25, 26, 39 };
    for (size_t i = 0; i < sizeof(fallbacks) / sizeof(fallbacks[0]); ++i) {
        Picture pic;
        assert(!bmwSmallSymbol(shapeFor(fallbacks[i], false, 0), 4, pic));
        assert(pic.empty());
    }
}

static void testRoundabout90() {
    Picture roads, route;
    bmwRoundaboutRoads(true, 90, false, 1, 3, 4, roads);
    bmwRoundaboutRoute(true, 90, false, 4, route);
    checkInHud(roads);
    checkInHud(route);

    // Roads: outer disc (r=22), entry bar, exit bar (all road=3), inner hole disc (r=11, kCut=10).
    assert(roads.size() == 4);
    assert(roads[0].colour == 3 && roads[0].poly.pts.size() == 24);
    assert(roads[1].colour == 3 && roads[1].poly.pts.size() == 4);
    assert(roads[2].colour == 3 && roads[2].poly.pts.size() == 4);
    assert(roads[3].colour == kCut && roads[3].poly.pts.size() == 24);
    for (size_t k = 0; k < roads[0].poly.pts.size(); ++k) {
        assert(roads[0].poly.pts[k].x >= 38 && roads[0].poly.pts[k].x <= 82);
        assert(roads[0].poly.pts[k].y >= 13 && roads[0].poly.pts[k].y <= 57);
    }

    // Route: outer disc (r=19, 4), inner hole (r=14, 10), exact BMW kCut90 (10), entry bar (4), exit bar (4), head (4).
    const int cut[11][2]  = { {38,35}, {41,24}, {50,16}, {60,13}, {71,16}, {79,24}, {82,35},
                              {60,35}, {60,57}, {49,54}, {41,46} };
    const int head[3][2]  = { {85,29}, {93,35}, {85,41} };
    assert(route.size() == 6);
    assert(route[0].colour == 4 && route[0].poly.pts.size() == 24);
    assert(route[1].colour == kCut && route[1].poly.pts.size() == 24);
    assert(route[2].colour == kCut); checkPts(route[2].poly, kPolygon, cut, 11);
    assert(route[3].colour == 4 && route[3].poly.pts.size() == 4);
    assert(route[4].colour == 4 && route[4].poly.pts.size() == 4);
    assert(route[5].colour == 4); checkPts(route[5].poly, kPolygon, head, 3);
}

static void testRoundaboutAnglesAndMirror() {
    // 180 deg: exit straight up, cutout covers the left half (x <= 60).
    {
        Picture roads, route;
        bmwRoundaboutRoads(true, 180, false, 2, 3, 4, roads);
        bmwRoundaboutRoute(true, 180, false, 4, route);
        checkInHud(roads);
        checkInHud(route);
        assert(route[5].poly.pts[1].x == 60 && route[5].poly.pts[1].y == 2);
        assert(route[2].colour == kCut);
        for (size_t k = 0; k < route[2].poly.pts.size(); ++k)
            assert(route[2].poly.pts[k].x <= 60);
    }
    // 270 deg: exit left, cutout covers only the bottom-left quadrant (x <= 60, y >= 35).
    {
        Picture roads, route;
        bmwRoundaboutRoads(true, 270, false, 3, 3, 4, roads);
        bmwRoundaboutRoute(true, 270, false, 4, route);
        checkInHud(roads);
        checkInHud(route);
        assert(route[5].poly.pts[1].x == 27 && route[5].poly.pts[1].y == 35);
        assert(route[2].colour == kCut);
        for (size_t k = 0; k < route[2].poly.pts.size(); ++k)
            assert(route[2].poly.pts[k].x <= 60 && route[2].poly.pts[k].y >= 35);
    }
    // Sweep every 15 deg + clockwise mirror check + ring never below y 67.
    for (int a = 15; a <= 360; a += 15) {
        Picture rCcw, tCcw, rCw, tCw;
        bmwRoundaboutRoads(true, a, false, 0, 3, 4, rCcw);
        bmwRoundaboutRoute(true, a, false, 4, tCcw);
        bmwRoundaboutRoads(true, a, true, 0, 3, 4, rCw);
        bmwRoundaboutRoute(true, a, true, 4, tCw);
        checkInHud(rCcw); checkInHud(tCcw);
        checkInHud(rCw);  checkInHud(tCw);
        for (size_t k = 0; k < rCcw[0].poly.pts.size(); ++k)
            assert(rCcw[0].poly.pts[k].y <= 67);
        assert(rCcw.size() == rCw.size() && tCcw.size() == tCw.size());
        for (size_t i = 0; i < rCcw.size(); ++i)
            for (size_t k = 0; k < rCcw[i].poly.pts.size(); ++k)
                assert(rCw[i].poly.pts[k].x == 120 - rCcw[i].poly.pts[k].x &&
                       rCw[i].poly.pts[k].y == rCcw[i].poly.pts[k].y);
        for (size_t i = 0; i < tCcw.size(); ++i)
            for (size_t k = 0; k < tCcw[i].poly.pts.size(); ++k)
                assert(tCw[i].poly.pts[k].x == 120 - tCcw[i].poly.pts[k].x &&
                       tCw[i].poly.pts[k].y == tCcw[i].poly.pts[k].y);
    }
}

static void testRoundaboutNoAngle() {
    Picture route;
    bmwRoundaboutRoute(false, 0, false, 4, route);
    assert(route.empty());

    // Without exit number: 3 road items (outer disc, entry bar, inner hole).
    Picture base;
    bmwRoundaboutRoads(false, 0, false, 0, 3, 4, base);
    assert(base.size() == 3);
    checkInHud(base);

    // Single digits 1..9: filled polygons centred around (60,35) inside the inner ring hole.
    for (int n = 1; n <= 9; ++n) {
        Picture pic;
        bmwRoundaboutRoads(false, 0, false, n, 3, 4, pic);
        assert(pic.size() >= 4 && pic.size() <= 6);
        checkInHud(pic);
        for (size_t i = 3; i < pic.size(); ++i) {
            assert(pic[i].colour == 4 || pic[i].colour == kCut);
            for (size_t k = 0; k < pic[i].poly.pts.size(); ++k) {
                assert(pic[i].poly.pts[k].x >= 55 && pic[i].poly.pts[k].x <= 65);
                assert(pic[i].poly.pts[k].y >= 28 && pic[i].poly.pts[k].y <= 42);
            }
        }
    }
    // Two-digit numbers: two digits side by side inside the inner ring hole.
    int two[] = { 10, 12, 48, 88, 99 };
    for (size_t idx = 0; idx < sizeof(two) / sizeof(two[0]); ++idx) {
        Picture pic;
        bmwRoundaboutRoads(false, 0, false, two[idx], 3, 4, pic);
        assert(pic.size() >= 5 && pic.size() <= 9);
        checkInHud(pic);
        int minX = 200, maxX = 0;
        for (size_t i = 3; i < pic.size(); ++i) {
            for (size_t k = 0; k < pic[i].poly.pts.size(); ++k) {
                int x = pic[i].poly.pts[k].x, y = pic[i].poly.pts[k].y;
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                assert(x >= 50 && x <= 70 && y >= 28 && y <= 42);
            }
        }
        assert(minX < 59 && maxX > 61);
    }
}

int main() {
    testFarArrow();
    testSmallLeftRight();
    testSmallSlight();
    testSmallRoundabout();
    testSmallFallback();
    testRoundabout90();
    testRoundaboutAnglesAndMirror();
    testRoundaboutNoAngle();
    printf("test_hud_bmw: all passed\n");
    return 0;
}
