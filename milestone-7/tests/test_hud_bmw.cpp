// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: BMW-style HUD pictures (cluster/hud_bmw.hpp) on the 126x77 HUD field.
#include "cluster/hud_bmw.hpp"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

using namespace nbt;
using namespace nbt::hudterm;

static void checkInHud(const Picture& pic, int bottom = 76) {
    for (size_t i = 0; i < pic.size(); ++i) {
        const Poly& q = pic[i].poly;
        assert(q.type == kPolygon && pic[i].width == kNoWidth);
        assert(q.pts.size() >= 3 && q.pts.size() <= (size_t)kMaxPoints);
        assert(payloadShapeOk(kAddPolygon, addPolygon(14, (uint16_t)i, q.type, q.pts)));
        for (size_t k = 0; k < q.pts.size(); ++k) {
            assert(q.pts[k].x >= 0 && q.pts[k].x <= 125);
            assert(q.pts[k].y >= 0 && q.pts[k].y <= bottom);
        }
    }
}

static void checkPts(const Poly& p, PolyType type, const int (*want)[2], size_t n) {
    assert(p.type == type && p.pts.size() == n);
    for (size_t i = 0; i < n; ++i)
        assert(p.pts[i].x == want[i][0] && p.pts[i].y == want[i][1]);
}

// The polygon's bounding box.
static Rect extent(const Poly& p) {
    Rect r = { p.pts[0].x, p.pts[0].y, p.pts[0].x, p.pts[0].y };
    for (size_t i = 1; i < p.pts.size(); ++i) {
        if (p.pts[i].x < r.x0) r.x0 = p.pts[i].x;
        if (p.pts[i].x > r.x1) r.x1 = p.pts[i].x;
        if (p.pts[i].y < r.y0) r.y0 = p.pts[i].y;
        if (p.pts[i].y > r.y1) r.y1 = p.pts[i].y;
    }
    return r;
}
static bool near2(int a, int b) { return a - b <= 2 && b - a <= 2; }

// Whether the point (x, y) lies inside p (even-odd).
static bool inside(const Poly& p, double x, double y) {
    bool in = false;
    for (size_t i = 0, j = p.pts.size() - 1; i < p.pts.size(); j = i++) {
        double xi = p.pts[i].x, yi = p.pts[i].y, xj = p.pts[j].x, yj = p.pts[j].y;
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
}

// The picture as the HUD fills it: each item over the ones before, pixel centres, even-odd.
static void raster(const Picture& pic, int grid[77][126]) {
    for (int y = 0; y < 77; ++y)
        for (int x = 0; x < 126; ++x) {
            grid[y][x] = 0;
            for (size_t i = 0; i < pic.size(); ++i)
                if (inside(pic[i].poly, x + 0.5, y + 0.5)) grid[y][x] = pic[i].colour;
        }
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

// The same points, in any order.
static bool samePointSet(const Poly& p, const int (*want)[2], size_t n) {
    if (p.pts.size() != n) return false;
    for (size_t i = 0; i < n; ++i) {
        bool found = false;
        for (size_t k = 0; k < n && !found; ++k) found = p.pts[k].x == want[i][0] && p.pts[k].y == want[i][1];
        if (!found) return false;
    }
    return true;
}

// BMW's approach (rec-0053 544.6 s): the far view's hollow arrow, the next maneuver's small symbol 24 px left, on its
// tip; a symbol BMW has none for: the parametric shape in the fallback box, moved likewise.
static void testApproachPicture() {
    Picture arrow;
    bmwFarArrow(4, arrow);
    Picture slight;                                                   // slight right, as BMW drew it
    bmwApproachPicture(shapeFor(6, false, 0), 4, slight);
    assert(slight.size() == arrow.size() + 3);
    checkInHud(slight);
    for (size_t i = 0; i < slight.size(); ++i) assert(slight[i].colour == 4 || (i == 1 && slight[i].colour == kCut));
    for (size_t i = 0; i < arrow.size(); ++i) {
        assert(slight[i].poly.pts.size() == arrow[i].poly.pts.size());
        for (size_t k = 0; k < arrow[i].poly.pts.size(); ++k) {
            const Point& g = slight[i].poly.pts[k];
            assert(g.x == arrow[i].poly.pts[k].x && g.y == arrow[i].poly.pts[k].y);
        }
    }
    const int stem[4][2] = { {62,11}, {62,19}, {58,19}, {58,11} };
    const int head[7][2] = { {58,10}, {63,5}, {60,2}, {70,1}, {69,11}, {66,8}, {62,12} };
    assert(samePointSet(slight[2].poly, stem, 4));
    checkPts(slight[4].poly, kPolygon, head, 7);

    // Every symbol (left, AA 7, among them): BMW's moved 24 px left, else the parametric shape in { 51, 1, 69, 19 }
    // without the pieces that box flattens to a line.
    for (int t = 0; t <= 60; ++t)
        for (int a = 0; a <= 360; a += 45) {
            const ShapeSpec spec = shapeFor(t, true, a);
            Picture want, pic;
            if (bmwSmallSymbol(spec, 4, want)) {
                for (size_t i = 0; i < want.size(); ++i)
                    for (size_t k = 0; k < want[i].poly.pts.size(); ++k)
                        want[i].poly.pts[k].x = (int16_t)(want[i].poly.pts[k].x - 24);
            } else {
                const Rect box = { 51, 1, 69, 19 };
                Shape design, fitted;
                drawShape(spec, design);
                fitShape(design, box, fitted);
                for (size_t i = 0; i < fitted.size(); ++i) {
                    long area = 0;
                    for (size_t k = 0; k < fitted[i].pts.size(); ++k) {
                        const Point& u = fitted[i].pts[k];
                        const Point& w = fitted[i].pts[(k + 1) % fitted[i].pts.size()];
                        area += (long)u.x * w.y - (long)w.x * u.y;
                    }
                    if (!area) continue;
                    Item it;
                    it.colour = 4;
                    it.poly = fitted[i];
                    want.push_back(it);
                }
            }
            bmwApproachPicture(spec, 4, pic);
            assert(!want.empty() && pic.size() == arrow.size() + want.size());
            for (size_t i = 0; i < want.size(); ++i) {
                const Item& got = pic[arrow.size() + i];
                assert(got.colour == want[i].colour && got.poly.pts.size() == want[i].poly.pts.size());
                for (size_t k = 0; k < got.poly.pts.size(); ++k) {
                    assert(got.poly.pts[k].x == want[i].poly.pts[k].x && got.poly.pts[k].y == want[i].poly.pts[k].y);
                    assert(got.poly.pts[k].x >= 0 && got.poly.pts[k].x <= 125 && got.poly.pts[k].y <= 76);
                }
            }
        }
}

// How far p's outline strays from the circle of radius r around the roundabout's centre.
static double offCircle(const Poly& p, double r) {
    double worst = 0;
    for (size_t i = 0; i < p.pts.size(); ++i) {
        const Point& a = p.pts[i];
        const Point& b = p.pts[(i + 1) % p.pts.size()];
        for (int k = 0; k < 16; ++k) {
            const double x = a.x + (b.x - a.x) * k / 16.0 - 60, y = a.y + (b.y - a.y) * k / 16.0 - 35;
            const double off = fabs(sqrt(x * x + y * y) - r);
            if (off > worst) worst = off;
        }
    }
    return worst;
}

// The roundabout's circles are round to a third of a pixel, so its edges, its road and the road beside the route keep
// their width all round; every corner turns the same way and none lies on a straight line.
static void testRingRound() {
    Picture roads, route;
    bmwRoundaboutRoads(true, 90, false, 0, 3, 4, roads);
    bmwRoundaboutRoute(true, 90, false, 4, route);
    const Poly* circle[6] = { &roads[0].poly, &roads[5].poly, &roads[6].poly, &roads[7].poly, &route[0].poly, &route[1].poly };
    const int radius[6] = { 22, 20, 13, 11, 19, 14 };
    for (int i = 0; i < 6; ++i) {
        const Poly& p = *circle[i];
        const int r = radius[i];
        const Rect e = extent(p);
        assert(e.x0 == 60 - r && e.x1 == 60 + r && e.y0 == 35 - r && e.y1 == 35 + r);
        assert(offCircle(p, r) < 1.0 / 3);
        const size_t n = p.pts.size();
        for (size_t k = 0; k < n; ++k) {
            const Point& a = p.pts[k];
            const Point& b = p.pts[(k + 1) % n];
            const Point& c = p.pts[(k + 2) % n];
            assert((b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x) < 0);
        }
    }
}

static void testRoundabout90() {
    Picture roads, route;
    bmwRoundaboutRoads(true, 90, false, 1, 3, 4, roads);
    bmwRoundaboutRoute(true, 90, false, 4, route);
    checkInHud(roads);
    checkInHud(route);

    // Roads with BMW's rim: edge disc (r=22), edge arms, core arms, core disc (r=20), edge disc (r=13), hole (r=11).
    const uint8_t want[8] = { 2, 2, 2, 3, 3, 3, 2, kCut };
    const size_t pts[8] = { 32, 4, 4, 4, 4, 32, 20, 20 };
    assert(roads.size() == 8);
    for (size_t i = 0; i < 8; ++i) assert(roads[i].colour == want[i] && roads[i].poly.pts.size() == pts[i]);
    const Rect e1 = extent(roads[1].poly), e3 = extent(roads[3].poly), e5 = extent(roads[5].poly);
    const Rect e6 = extent(roads[6].poly);
    assert(e5.x1 - e5.x0 == 40 && e6.x1 - e6.x0 == 26 && e1.x1 - e1.x0 == 10 && e3.x1 - e3.x0 == 6);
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
    assert(route[1].colour == kCut && route[1].poly.pts.size() == 28);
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

    // Without exit number: edge disc, edge entry, core entry, core disc, inner edge, hole.
    Picture base;
    bmwRoundaboutRoads(false, 0, false, 0, 3, 4, base);
    const size_t nBase = 6;
    assert(base.size() == nBase);
    checkInHud(base);

    // Single digits 1..9: filled polygons centred around (60,35) inside the inner ring hole.
    for (int n = 1; n <= 9; ++n) {
        Picture pic;
        bmwRoundaboutRoads(false, 0, false, n, 3, 4, pic);
        assert(pic.size() >= nBase + 1 && pic.size() <= nBase + 3);
        checkInHud(pic);
        for (size_t i = nBase; i < pic.size(); ++i) {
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
        assert(pic.size() >= nBase + 2 && pic.size() <= nBase + 6);
        checkInHud(pic);
        int minX = 200, maxX = 0;
        for (size_t i = nBase; i < pic.size(); ++i) {
            for (size_t k = 0; k < pic[i].poly.pts.size(); ++k) {
                int x = pic[i].poly.pts[k].x, y = pic[i].poly.pts[k].y;
                if (x < minX) minX = x;
                if (x > maxX) maxX = x;
                assert(x >= 50 && x <= 70 && y >= 28 && y <= 42);
                assert((x - 60) * (x - 60) + (y - 35) * (y - 35) < 11 * 11);
            }
        }
        assert(minX < 59 && maxX > 61);
    }
}

static void testNearTurns() {
    const JunctionColours col = { 7, 3, 4 };

    // Destination keeps its flag (no BMW junction view).
    {
        Picture roads, route;
        assert(!bmwNearRoads(39, false, 0, col.road, roads) && roads.empty());
        bmwNearRoute(39, false, 0, col, route);
        assert(route.empty());
    }

    // Left / right mirror pairs: normal, slight, sharp, U-turn, exit, fork. Mirrored about the pixel column 60, so
    // only to 2 px: the bands sit on whole pixels around that column's centre.
    const int pairs[][2] = { {7, 8}, {5, 6}, {9, 10}, {11, 12}, {21, 22}, {25, 26} };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); ++i) {
        Picture rl, tl, rr, tr;
        assert(bmwNearRoads(pairs[i][0], false, 0, col.road, rl));
        bmwNearRoute(pairs[i][0], false, 0, col, tl);
        assert(bmwNearRoads(pairs[i][1], false, 0, col.road, rr));
        bmwNearRoute(pairs[i][1], false, 0, col, tr);
        assert(rl.size() == rr.size() && tl.size() == tr.size());
        assert(rl.size() == 2 || rl.size() == 4);
        assert(tl.size() == 1 && tl[0].colour == col.route);
        rl.push_back(tl[0]);
        rr.push_back(tr[0]);
        for (size_t p = 0; p < rl.size(); ++p) {
            assert(rl[p].colour == rr[p].colour && rl[p].poly.pts.size() == rr[p].poly.pts.size());
            const Rect l = extent(rl[p].poly), r = extent(rr[p].poly);
            assert(near2(r.x0, 120 - l.x1) && near2(r.x1, 120 - l.x0) && near2(r.y0, l.y0) && near2(r.y1, l.y1));
        }
    }

    // The U-turn stays below the field's top edge.
    {
        Picture ur, ut;
        assert(bmwNearRoads(11, false, 0, col.road, ur));
        bmwNearRoute(11, false, 0, col, ut);
        ur.push_back(ut[0]);
        for (size_t p = 0; p < ur.size(); ++p) assert(extent(ur[p].poly).y0 >= 1);
    }

    // Sweep every AA maneuver type (non-roundabout): every junction view fits in 126 wide, its entry down to y 80
    // (visible to 67).
    for (int t = 0; t <= 60; ++t) {
        ShapeSpec sp = shapeFor(t, false, 0);
        if (sp.kind == kShapeRoundabout || sp.kind == kShapeFlag) continue;
        Picture roads, route;
        assert(bmwNearRoads(t, false, 0, col.road, roads));
        bmwNearRoute(t, false, 0, col, route);
        checkInHud(roads, 80);
        checkInHud(route, 80);
    }
}

// The stem at 1.25x: edge 13, core 9 and route 5 wide, all centred on the pixel column 60.
static void testNearStemB() {
    const JunctionColours col = { 7, 3, 4 };
    Picture roads, route;
    assert(bmwNearRoads(8, false, 0, col.road, roads));
    bmwNearRoute(8, false, 0, col, route);
    assert(roads.size() == 2 && roads[0].colour == kBmwRoadEdge && roads[1].colour == col.road && route.size() == 1);
    const Poly& e = roads[0].poly;
    const Poly& c = roads[1].poly;
    const Poly& r = route[0].poly;
    assert(e.pts[0].x == 54 && e.pts.back().x == 67 && e.pts[0].y == 80 && e.pts.back().y == 80);
    assert(c.pts[0].x == 56 && c.pts.back().x == 65 && c.pts[0].y == 80 && c.pts.back().y == 80);
    assert(r.pts[0].x == 58 && r.pts.back().x == 63 && r.pts[0].y == 80 && r.pts.back().y == 80);
    checkInHud(roads, 80);
    checkInHud(route, 80);
}

// The right turn and the right exit as the approved prototype draws them: the edge of the road the route takes, and the
// route with its head.
static void testNearPinned() {
    const JunctionColours col = { 7, 3, 4 };
    const int rightEdge[6][2] = { {54,80}, {54,29}, {102,29}, {102,42}, {67,42}, {67,80} };
    const int rightRoute[9][2] = { {58,80}, {58,33}, {80,33}, {80,27}, {95,36}, {80,45}, {80,38}, {63,38}, {63,80} };
    const int exitEdge[8][2] = { {46,80}, {46,48}, {56,28}, {79,5}, {89,14}, {66,37}, {59,51}, {59,80} };
    const int exitRoute[11][2] = { {50,80}, {50,49}, {59,31}, {68,22}, {64,17}, {81,13}, {76,30}, {72,25}, {63,34},
                                   {55,50}, {55,80} };
    Picture roads, route;
    assert(bmwNearRoads(8, false, 0, col.road, roads));
    bmwNearRoute(8, false, 0, col, route);
    checkPts(roads[0].poly, kPolygon, rightEdge, 6);
    checkPts(route[0].poly, kPolygon, rightRoute, 9);
    roads.clear();
    route.clear();
    assert(bmwNearRoads(22, false, 0, col.road, roads));
    bmwNearRoute(22, false, 0, col, route);
    assert(roads.size() == 4 && roads[1].colour == kBmwRoadEdge);    // edges through road, slip road; then their cores
    checkPts(roads[1].poly, kPolygon, exitEdge, 8);
    checkPts(route[0].poly, kPolygon, exitRoute, 11);
}

// The route's head: 18 wide across its last leg and 15 long, on every junction view.
static void testNearHead() {
    const JunctionColours col = { 7, 3, 4 };
    for (int t = 0; t <= 60; ++t) {
        ShapeSpec sp = shapeFor(t, false, 0);
        if (sp.kind == kShapeRoundabout || sp.kind == kShapeFlag) continue;
        std::vector<Path> roads;
        Path path;
        assert(bmw::nearPaths(t, false, 0, roads, path));
        Picture route;
        bmwNearRoute(t, false, 0, col, route);
        const std::vector<Point>& q = route[0].poly.pts;
        const size_t m = (q.size() - 3) / 2;
        const Point& l = q[m];
        const Point& tip = q[m + 1];
        const Point& r = q[m + 2];
        const Point& a = path.pts[path.pts.size() - 2];
        const Point& b = path.pts.back();
        const double ex = b.x - a.x, ey = b.y - a.y, len = sqrt(ex * ex + ey * ey);
        const double wide = ((r.x - l.x) * -ey + (r.y - l.y) * ex) / len;
        const double tx = tip.x - (l.x + r.x) / 2.0, ty = tip.y - (l.y + r.y) / 2.0;
        assert(fabs(wide - 18) <= 1 && fabs(sqrt(tx * tx + ty * ty) - 15) <= 1);
    }
}

// Pixel s along row (or column) `line` of the raster; -1 off the field.
static int cell(const int g[77][126], bool row, int line, int s) {
    if (row) return line >= 0 && line < 77 && s >= 0 && s < 126 ? g[line][s] : -1;
    return line >= 0 && line < 126 && s >= 0 && s < 77 ? g[s][line] : -1;
}

// How many pixels of `colour` from s on, stepping by `step`; s ends on the first other pixel.
static int runOf(const int g[77][126], bool row, int line, int& s, int colour, int step) {
    int n = 0;
    while (cell(g, row, line, s) == colour) {
        ++n;
        s += step;
    }
    return n;
}

// Per pixel row (column on a flat leg) the route keeps one width, 5 across its leg, and the core beside it is 2 across
// on the left and on the right (all +-1), on every leg of the route at least as long as the road is wide: at least
// three rows each, 6 px clear of a corner and 4 px of the head. The cores are compared only where both end at the
// road's edge, not where one runs into another leg's.
static void testStripesEven() {
    const JunctionColours col = { 7, 3, 4 };
    const int types[] = { 5, 6, 9, 10, 21, 22, 25, 26 };
    static int g[77][126];
    for (size_t k = 0; k < sizeof(types) / sizeof(types[0]); ++k) {
        std::vector<Path> paths;
        Path route;
        assert(bmw::nearPaths(types[k], false, 0, paths, route));
        size_t own = paths.size();
        for (size_t i = 0; i < paths.size(); ++i) {
            bool same = paths[i].pts.size() == route.pts.size();
            for (size_t j = 0; same && j + 1 < route.pts.size(); ++j)
                same = paths[i].pts[j].x == route.pts[j].x && paths[i].pts[j].y == route.pts[j].y;
            if (same) own = i;
        }
        assert(own < paths.size());
        Picture roads, pic;
        assert(bmwNearRoads(types[k], false, 0, col.road, roads));
        pic.push_back(roads[own]);
        pic.push_back(roads[paths.size() + own]);
        bmwNearRoute(types[k], false, 0, col, pic);
        raster(pic, g);
        const size_t legs = route.pts.size() - 1;
        for (size_t j = 0; j < legs; ++j) {
            const Point& a = route.pts[j];
            const Point& b = route.pts[j + 1];
            const int ex = b.x - a.x, ey = b.y - a.y;
            const double len = sqrt((double)(ex * ex + ey * ey));
            if (len < 13) continue;
            const bool row = abs(ey) >= abs(ex);
            const int s0 = row ? a.y : a.x, s1 = row ? b.y : b.x;
            const double across = len / abs(s1 - s0);    // a row's run per pixel across the leg
            int wMin = 1000, wMax = -1, checked = 0;
            for (int line = s0 < s1 ? s0 : s1; line < (s0 < s1 ? s1 : s0); ++line) {
                const double f = (line + 0.5 - s0) / (s1 - s0);
                if (f * len < 6 || (1 - f) * len < (j + 1 == legs ? 4 : 6) || (row && line >= 77)) continue;
                const int mid = (int)floor((row ? a.x : a.y) + 0.5 + f * (row ? ex : ey));
                assert(cell(g, row, line, mid) == col.route);
                int lo = mid, hi = mid;
                const int w = runOf(g, row, line, lo, col.route, -1) + runOf(g, row, line, hi, col.route, 1) - 1;
                assert(cell(g, row, line, lo) == col.road && cell(g, row, line, hi) == col.road);
                assert(fabs(w - 5 * across) <= 1);
                if (w < wMin) wMin = w;
                if (w > wMax) wMax = w;
                ++checked;
                const int before = runOf(g, row, line, lo, col.road, -1), after = runOf(g, row, line, hi, col.road, 1);
                if (cell(g, row, line, lo) != kBmwRoadEdge || cell(g, row, line, hi) != kBmwRoadEdge) continue;
                assert(before - after <= 1 && after - before <= 1);
                assert(fabs(before - 2 * across) <= 1 && fabs(after - 2 * across) <= 1);
            }
            assert(checked >= 3 && wMax - wMin <= 1);
        }
    }
}

// Every junction view keeps some road visible past the route's tip (forks and exits got longer roads for it).
static void testRoadPastTip() {
    const JunctionColours col = { 7, 3, 4 };
    for (int t = 0; t <= 60; ++t) {
        ShapeSpec sp = shapeFor(t, false, 0);
        if (sp.kind == kShapeRoundabout || sp.kind == kShapeFlag) continue;
        Picture roads, route;
        assert(bmwNearRoads(t, false, 0, col.road, roads));
        bmwNearRoute(t, false, 0, col, route);
        const std::vector<Point>& q = route[0].poly.pts;
        const size_t m = (q.size() - 3) / 2;
        const double bx = (q[m].x + q[m + 2].x) / 2.0, by = (q[m].y + q[m + 2].y) / 2.0;
        const double dx = q[m + 1].x - bx, dy = q[m + 1].y - by, len = sqrt(dx * dx + dy * dy);
        const double px = q[m + 1].x + 4 * dx / len, py = q[m + 1].y + 4 * dy / len;
        bool onRoad = false;
        for (size_t i = 0; i < roads.size(); ++i)
            if (roads[i].colour == col.road && inside(roads[i].poly, px, py)) onRoad = true;
        assert(onRoad);
    }
}

// Forks leave at 45 degrees (decision 2026-11-30), so their edges step cleanly.
static void testForks45() {
    for (int t = 25; t <= 26; ++t) {
        std::vector<Path> roads;
        Path route;
        assert(bmw::nearPaths(t, false, 0, roads, route));
        const int dx = route.pts[2].x - route.pts[1].x, dy = route.pts[2].y - route.pts[1].y;
        assert(dx == (t == 26 ? -dy : dy) && dy < 0);
    }
}

// Each edge of a band runs parallel to its leg wherever the legs are on the 45-degree grid: the strips between the
// route and its road keep one width (decision 2026-11-30).
static void testParallelBands() {
    const int types[] = { 2, 5, 6, 7, 8, 25, 26 };
    for (size_t k = 0; k < sizeof(types) / sizeof(types[0]); ++k) {
        std::vector<Path> paths;
        Path route;
        assert(bmw::nearPaths(types[k], false, 0, paths, route));
        paths.push_back(route);
        for (size_t pi = 0; pi < paths.size(); ++pi) {
            const Path& p = paths[pi];
            const int ws[] = { 5, 9, 13 };
            for (int w = 0; w < 3; ++w) {
                Poly b = bmw::band(p, ws[w], bmw::kRouteW);
                const size_t n = p.pts.size();
                assert(b.pts.size() == 2 * n);
                for (size_t i = 0; i + 1 < n; ++i) {
                    if (p.heads[i] % 45) continue;
                    const int cx = p.pts[i + 1].x - p.pts[i].x, cy = p.pts[i + 1].y - p.pts[i].y;
                    const int lx = b.pts[i + 1].x - b.pts[i].x, ly = b.pts[i + 1].y - b.pts[i].y;
                    const int rx = b.pts[2 * n - 2 - i].x - b.pts[2 * n - 1 - i].x;
                    const int ry = b.pts[2 * n - 2 - i].y - b.pts[2 * n - 1 - i].y;
                    assert(lx * cy - ly * cx == 0 && rx * cy - ry * cx == 0);
                }
            }
        }
    }
}

// No edge folds back on itself: on the inside of a sharp turn a band wider than its short middle leg would otherwise
// leave a notch in the corner.
static void testNoFolds() {
    for (int t = 0; t <= 60; ++t) {
        ShapeSpec sp = shapeFor(t, false, 0);
        if (sp.kind == kShapeRoundabout || sp.kind == kShapeFlag) continue;
        std::vector<Path> paths;
        Path route;
        assert(bmw::nearPaths(t, false, 0, paths, route));
        paths.push_back(route);
        for (size_t pi = 0; pi < paths.size(); ++pi) {
            const Path& p = paths[pi];
            const int ws[] = { 5, 9, 13 };
            for (int w = 0; w < 3; ++w) {
                Poly b = bmw::band(p, ws[w], bmw::kRouteW);
                const size_t n = p.pts.size();
                for (size_t i = 0; i + 1 < n; ++i) {
                    const int cx = p.pts[i + 1].x - p.pts[i].x, cy = p.pts[i + 1].y - p.pts[i].y;
                    const int lx = b.pts[i + 1].x - b.pts[i].x, ly = b.pts[i + 1].y - b.pts[i].y;
                    const int rx = b.pts[2 * n - 2 - i].x - b.pts[2 * n - 1 - i].x;
                    const int ry = b.pts[2 * n - 2 - i].y - b.pts[2 * n - 1 - i].y;
                    assert(lx * cx + ly * cy >= 0 && rx * cx + ry * cy >= 0);
                }
            }
        }
    }
}

static std::vector<kombinav::AaLane> laneSet(int n, unsigned takeMask) {
    std::vector<kombinav::AaLane> lanes(n);
    for (int i = 0; i < n; ++i) lanes[i].push_back(kombinav::LaneDirection(1, (takeMask >> i) & 1));
    return lanes;
}

static void checkItems(const Picture& pic, const int want[][9], size_t n) {
    assert(pic.size() == n);
    for (size_t i = 0; i < n; ++i) {
        assert(pic[i].colour == want[i][0] && pic[i].poly.type == kPolygon && pic[i].poly.pts.size() == 4);
        for (int k = 0; k < 4; ++k)
            assert(pic[i].poly.pts[k].x == want[i][1 + 2 * k] && pic[i].poly.pts[k].y == want[i][2 + 2 * k]);
    }
}

// BMW's lanes (rec-0053, Autobahn 2026-11-30): the flat road at y 74..89 of the lane buffers, its own polygons.
static void testBmwLanesExact() {
    const int three[11][9] = {
        { 8, 151,89, 31,89, 47,74, 135,74 }, { 8, 111,89, 76,89, 80,74, 106,74 }, { 7, 91,79, 96,88, 86,88, 91,79 },
        { 5, 43,74, 48,74, 33,88, 26,88 }, { 5, 76,74, 78,74, 77,76, 75,76 }, { 5, 74,79, 76,79, 75,81, 73,81 },
        { 5, 71,86, 73,86, 72,88, 70,88 }, { 5, 105,74, 107,74, 107,76, 106,76 }, { 5, 107,79, 109,79, 109,81, 107,81 },
        { 5, 109,86, 111,86, 112,88, 110,88 }, { 5, 135,74, 140,74, 156,88, 149,88 } };
    Picture p3;
    assert(bmwLanes(laneSet(3, 2), p3));
    checkItems(p3, three, 11);

    const int right3[3][9] = { { 8, 151,89, 31,89, 47,74, 135,74 }, { 8, 151,89, 116,89, 109,74, 135,74 },
                               { 7, 124,79, 136,88, 125,88, 124,79 } };
    Picture r3;
    assert(bmwLanes(laneSet(3, 4), r3) && r3.size() == 11);
    Picture head(r3.begin(), r3.begin() + 3), tail(r3.begin() + 3, r3.end());
    checkItems(head, right3, 3);
    checkItems(tail, three + 3, 8);

    const int two[8][9] = {
        { 8, 131,89, 51,89, 62,74, 121,74 }, { 8, 131,89, 96,89, 95,74, 121,74 }, { 7, 107,79, 116,88, 106,88, 107,79 },
        { 5, 58,74, 63,74, 53,88, 46,88 }, { 5, 90,74, 92,74, 92,76, 90,76 }, { 5, 90,79, 92,79, 92,81, 90,81 },
        { 5, 90,86, 92,86, 92,88, 90,88 }, { 5, 120,74, 125,74, 136,88, 129,88 } };
    Picture p2;
    assert(bmwLanes(laneSet(2, 2), p2));
    checkItems(p2, two, 8);
}

// The left lane is the right one mirrored about BMW's centre line x 91.
static void testBmwLanesMirror() {
    for (int n = 2; n <= 3; ++n) {
        Picture l, r;
        assert(bmwLanes(laneSet(n, 1), l) && bmwLanes(laneSet(n, 1u << (n - 1)), r));
        for (int i = 1; i <= 2; ++i)
            for (int k = 0; k < 4; ++k)
                assert(l[i].poly.pts[k].x == 182 - r[i].poly.pts[k].x && l[i].poly.pts[k].y == r[i].poly.pts[k].y);
    }
}

// Every lane count up to six, with one, several or all lanes recommended, stays in the lane rows and in one batch.
static void testBmwLanesFit() {
    for (int n = 1; n <= 6; ++n) {
        const unsigned masks[] = { 1u, 1u << (n - 1), (1u << n) - 1, 6u & ((1u << n) - 1) };
        for (size_t m = 0; m < sizeof(masks) / sizeof(masks[0]); ++m) {
            if (!masks[m]) continue;
            Picture pic;
            assert(bmwLanes(laneSet(n, masks[m]), pic));
            size_t fills = 0;
            int last = -1, triangles = 0;
            for (size_t i = 0; i < pic.size(); ++i) {
                if (pic[i].colour != last) { ++fills; last = pic[i].colour; }
                if (pic[i].colour == kBmwLaneTake) ++triangles;
                for (size_t k = 0; k < pic[i].poly.pts.size(); ++k) {
                    assert(pic[i].poly.pts[k].x >= 0 && pic[i].poly.pts[k].x <= 183);
                    assert(pic[i].poly.pts[k].y >= 73 && pic[i].poly.pts[k].y <= 89);
                }
            }
            int wantTriangles = 0;
            for (int i = 0; i < n; ++i) wantTriangles += (masks[m] >> i) & 1;
            assert(triangles == wantTriangles);
            assert(pic.size() + fills + 3 <= 32);
        }
    }
    Picture none;
    assert(!bmwLanes(laneSet(7, 1), none) && none.empty());
    assert(!bmwLanes(std::vector<kombinav::AaLane>(), none) && none.empty());
    assert(!bmwLanes(laneSet(3, 0), none) && none.empty());
}

int main() {
    testFarArrow();
    testSmallLeftRight();
    testSmallSlight();
    testSmallRoundabout();
    testSmallFallback();
    testApproachPicture();
    testRingRound();
    testRoundabout90();
    testRoundaboutAnglesAndMirror();
    testRoundaboutNoAngle();
    testNearTurns();
    testNearStemB();
    testNearPinned();
    testNearHead();
    testStripesEven();
    testRoadPastTip();
    testForks45();
    testParallelBands();
    testNoFolds();
    testBmwLanesExact();
    testBmwLanesMirror();
    testBmwLanesFit();
    printf("test_hud_bmw: all passed\n");
    return 0;
}
