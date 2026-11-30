// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: BMW-style HUD pictures (cluster/hud_bmw.hpp) on the 126x77 HUD field.
#include "cluster/hud_bmw.hpp"
#include <assert.h>
#include <math.h>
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

static int minX(const Poly& p) { int v = 1 << 20; for (size_t i = 0; i < p.pts.size(); ++i) if (p.pts[i].x < v) v = p.pts[i].x; return v; }
static int maxX(const Poly& p) { int v = -(1 << 20); for (size_t i = 0; i < p.pts.size(); ++i) if (p.pts[i].x > v) v = p.pts[i].x; return v; }

// Whether the point (x, y) lies inside p (even-odd).
static bool inside(const Poly& p, double x, double y) {
    bool in = false;
    for (size_t i = 0, j = p.pts.size() - 1; i < p.pts.size(); j = i++) {
        double xi = p.pts[i].x, yi = p.pts[i].y, xj = p.pts[j].x, yj = p.pts[j].y;
        if ((yi > y) != (yj > y) && x < (xj - xi) * (y - yi) / (yj - yi) + xi) in = !in;
    }
    return in;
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
    bmwRoundaboutRoads(true, 90, false, 1, 7, 3, 4, roads);
    bmwRoundaboutRoute(true, 90, false, 4, route);
    checkInHud(roads);
    checkInHud(route);

    // Roads with BMW's rim: edge disc (r=22), edge arms, core arms, core disc (r=20), edge disc (r=13), hole (r=11).
    const uint8_t want[8] = { 7, 7, 7, 3, 3, 3, 7, kCut };
    const size_t pts[8] = { 24, 4, 4, 4, 4, 24, 24, 24 };
    assert(roads.size() == 8);
    for (size_t i = 0; i < 8; ++i) assert(roads[i].colour == want[i] && roads[i].poly.pts.size() == pts[i]);
    assert(maxX(roads[5].poly) - minX(roads[5].poly) == 40 && maxX(roads[6].poly) - minX(roads[6].poly) == 26);
    assert(maxX(roads[1].poly) - minX(roads[1].poly) == 10 && maxX(roads[3].poly) - minX(roads[3].poly) == 6);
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
        bmwRoundaboutRoads(true, 180, false, 2, 7, 3, 4, roads);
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
        bmwRoundaboutRoads(true, 270, false, 3, 7, 3, 4, roads);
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
        bmwRoundaboutRoads(true, a, false, 0, 7, 3, 4, rCcw);
        bmwRoundaboutRoute(true, a, false, 4, tCcw);
        bmwRoundaboutRoads(true, a, true, 0, 7, 3, 4, rCw);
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
    bmwRoundaboutRoads(false, 0, false, 0, 7, 3, 4, base);
    const size_t nBase = 6;
    assert(base.size() == nBase);
    checkInHud(base);

    // Single digits 1..9: filled polygons centred around (60,35) inside the inner ring hole.
    for (int n = 1; n <= 9; ++n) {
        Picture pic;
        bmwRoundaboutRoads(false, 0, false, n, 7, 3, 4, pic);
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
        bmwRoundaboutRoads(false, 0, false, two[idx], 7, 3, 4, pic);
        assert(pic.size() >= nBase + 2 && pic.size() <= nBase + 6);
        checkInHud(pic);
        int minX = 200, maxX = 0;
        for (size_t i = nBase; i < pic.size(); ++i) {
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

static void testNearTurns() {
    const JunctionColours col = { 7, 3, 4 };

    // Destination keeps its flag (no BMW junction view).
    {
        Picture roads, route;
        assert(!bmwNearRoads(39, false, 0, col, roads) && roads.empty());
        bmwNearRoute(39, false, 0, col, route);
        assert(route.empty());
    }

    // Left / right mirror pairs: normal, slight, sharp, U-turn, exit, fork.
    const int pairs[][2] = { {7, 8}, {5, 6}, {9, 10}, {11, 12}, {21, 22}, {25, 26} };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); ++i) {
        Picture rl, tl, rr, tr;
        assert(bmwNearRoads(pairs[i][0], false, 0, col, rl));
        bmwNearRoute(pairs[i][0], false, 0, col, tl);
        assert(bmwNearRoads(pairs[i][1], false, 0, col, rr));
        bmwNearRoute(pairs[i][1], false, 0, col, tr);
        checkInHud(rl); checkInHud(tl);
        checkInHud(rr); checkInHud(tr);
        assert(rl.size() == rr.size() && tl.size() == tr.size());
        assert(rl.size() == 2 || rl.size() == 4);
        assert(tl.size() == 1 && tl[0].colour == col.route);
        for (size_t p = 0; p < rl.size(); ++p) {
            assert(rl[p].colour == rr[p].colour && rl[p].poly.pts.size() == rr[p].poly.pts.size());
            // Mirror check around x = 60 (reversed winding is allowed for symmetric paths).
            int minXl = 200, maxXl = -1, minXr = 200, maxXr = -1;
            int minYl = 200, maxYl = -1, minYr = 200, maxYr = -1;
            for (size_t k = 0; k < rl[p].poly.pts.size(); ++k) {
                int xl = rl[p].poly.pts[k].x, yl = rl[p].poly.pts[k].y;
                int xr = rr[p].poly.pts[k].x, yr = rr[p].poly.pts[k].y;
                if (xl < minXl) minXl = xl;
                if (xl > maxXl) maxXl = xl;
                if (xr < minXr) minXr = xr;
                if (xr > maxXr) maxXr = xr;
                if (yl < minYl) minYl = yl;
                if (yl > maxYl) maxYl = yl;
                if (yr < minYr) minYr = yr;
                if (yr > maxYr) maxYr = yr;
            }
            assert(minXr == 120 - maxXl && maxXr == 120 - minXl);
            assert(minYr == minYl && maxYr == maxYl);
        }
    }

    // Exact BMW road (10/6 px) and route (4 px, no edge of its own) stem widths on a right turn, centred at x=60.
    {
        Picture roads, route;
        assert(bmwNearRoads(8, false, 0, col, roads));
        bmwNearRoute(8, false, 0, col, route);
        assert(roads.size() == 2 && roads[0].colour == col.edge && roads[1].colour == col.road);
        assert(roads[0].poly.pts[0].x == 55 && roads[0].poly.pts.back().x == 65);
        assert(roads[1].poly.pts[0].x == 57 && roads[1].poly.pts.back().x == 63);
        assert(route.size() == 1 && route[0].poly.pts[0].x == 58 && route[0].poly.pts.back().x == 62);
        // Entire U-turn stays cleanly in the visible HUD window (no y=107 overflow).
        Picture ur, ut;
        assert(bmwNearRoads(11, false, 0, col, ur));
        bmwNearRoute(11, false, 0, col, ut);
        for (size_t p = 0; p < ur.size(); ++p)
            for (size_t k = 0; k < ur[p].poly.pts.size(); ++k)
                assert(ur[p].poly.pts[k].y >= 8 && ur[p].poly.pts[k].y <= 71);
    }

    // Sweep every AA maneuver type (non-roundabout): every junction view fits in 126x77.
    for (int t = 0; t <= 60; ++t) {
        ShapeSpec sp = shapeFor(t, false, 0);
        if (sp.kind == kShapeRoundabout || sp.kind == kShapeFlag) continue;
        Picture roads, route;
        assert(bmwNearRoads(t, false, 0, col, roads));
        bmwNearRoute(t, false, 0, col, route);
        checkInHud(roads);
        checkInHud(route);
    }
}

// The route's head (decision 2026-11-30): base 14, 12 long, at the end of today's route.
static void testNearHead() {
    const JunctionColours col = { 7, 3, 4 };
    Picture route;
    bmwNearRoute(8, false, 0, col, route);
    const std::vector<Point>& q = route[0].poly.pts;
    const size_t m = (q.size() - 3) / 2;
    const Point& l = q[m];
    const Point& tip = q[m + 1];
    const Point& r = q[m + 2];
    assert(l.x == r.x && r.y - l.y == 14 && tip.x - l.x == 12 && tip.y == (l.y + r.y) / 2);
}

// Every junction view keeps some road visible past the route's tip (forks and exits got longer roads for it).
static void testRoadPastTip() {
    const JunctionColours col = { 7, 3, 4 };
    for (int t = 0; t <= 60; ++t) {
        ShapeSpec sp = shapeFor(t, false, 0);
        if (sp.kind == kShapeRoundabout || sp.kind == kShapeFlag) continue;
        Picture roads, route;
        assert(bmwNearRoads(t, false, 0, col, roads));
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
            const int ws[] = { 4, 6, 10 };
            for (int w = 0; w < 3; ++w) {
                Poly b = bmw::band(p, ws[w]);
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
            const int ws[] = { 4, 6, 10 };
            for (int w = 0; w < 3; ++w) {
                Poly b = bmw::band(p, ws[w]);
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
    testRoundabout90();
    testRoundaboutAnglesAndMirror();
    testRoundaboutNoAngle();
    testNearTurns();
    testNearHead();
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
