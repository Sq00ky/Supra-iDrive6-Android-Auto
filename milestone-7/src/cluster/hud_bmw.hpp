// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_HUD_BMW_HPP
#define CLUSTER_HUD_BMW_HPP

// Factory-style HUD pictures for the 126x77 6WA HUD field using filled polygons and SetFillColor only (BMW's own
// polylines rely on ImageSetLineColor 0x218 via op=Start, which is absent from ResultAck captures).
#include "cluster/hudterm_junction.hpp"

#include <math.h>

namespace nbt {
namespace hudterm {

const uint8_t kCut = 10;
const Rect kBmwSmallFallbackBox = { 75, 1, 93, 19 };

namespace bmw {

inline int roundHalf(int v) { return v >= 0 ? (v + 1) / 2 : (v - 1) / 2; }

inline void addPoly(Picture& out, uint8_t colour, uint8_t width, PolyType type, const int (*pts)[2], size_t n,
                    int mirrorX = -1) {
    Item it;
    it.colour = colour;
    it.width = width;
    it.poly.type = type;
    it.poly.pts.reserve(n);
    for (size_t i = 0; i < n; ++i) {
        int x = mirrorX >= 0 ? 2 * mirrorX - pts[i][0] : pts[i][0];
        it.poly.pts.push_back(shapes::pt(x, pts[i][1]));
    }
    out.push_back(it);
}

inline void addRect(Picture& out, uint8_t colour, int x0, int y0, int x1, int y1, int mirrorX = -1) {
    const int p[4][2] = { {x0,y0}, {x1,y0}, {x1,y1}, {x0,y1} };
    addPoly(out, colour, kNoWidth, kPolygon, p, 4, mirrorX);
}

inline void addDisc(Picture& out, uint8_t colour, int cx, int cy, int diam, int n, int mirrorX = -1) {
    Item it;
    it.colour = colour;
    it.width = kNoWidth;
    it.poly.type = kPolygon;
    it.poly.pts.reserve((size_t)n);
    for (int i = 0; i < n; ++i) {
        int deg = i * 360 / n;
        int x = cx + roundHalf(mulTrig(diam, isin(deg)));
        int y = cy + roundHalf(mulTrig(diam, icos(deg)));
        if (mirrorX >= 0) x = 2 * mirrorX - x;
        it.poly.pts.push_back(shapes::pt(x, y));
    }
    out.push_back(it);
}

inline void addBar(Picture& out, uint8_t colour, int cx, int cy, int deg, int r0, int r1, int halfW,
                   int mirrorX = -1) {
    const int s = isin(deg), c = icos(deg);
    const int x0 = cx + mulTrig(r0, s), y0 = cy + mulTrig(r0, c);
    const int x1 = cx + mulTrig(r1, s), y1 = cy + mulTrig(r1, c);
    const int px = mulTrig(halfW, c), py = -mulTrig(halfW, s);
    const int q[4][2] = { {x0 + px, y0 + py}, {x1 + px, y1 + py}, {x1 - px, y1 - py}, {x0 - px, y0 - py} };
    addPoly(out, colour, kNoWidth, kPolygon, q, 4, mirrorX);
}

inline void addDigitOuter(Picture& out, uint8_t colour, int digit, int x0, int y0, int x1, int y1) {
    const int t = 2;
    const int xa = x0 + t, xb = x1 - t, ya = y0 + t, yb = y1 - t;
    const int ym0 = (y0 + y1) / 2 - 1, ym1 = ym0 + t;
    switch (digit) {
        case 0:
        case 8:
            addRect(out, colour, x0, y0, x1, y1);
            break;
        case 1:
            addRect(out, colour, xa, y0, xb, y1);
            break;
        case 2: {
            const int p[12][2] = { {x0,y0}, {x1,y0}, {x1,ym1}, {xa,ym1}, {xa,yb}, {x1,yb},
                                   {x1,y1}, {x0,y1}, {x0,ym0}, {xb,ym0}, {xb,ya}, {x0,ya} };
            addPoly(out, colour, kNoWidth, kPolygon, p, 12);
            break;
        }
        case 3: {
            const int p[12][2] = { {x0,y0}, {x1,y0}, {x1,y1}, {x0,y1}, {x0,yb}, {xb,yb},
                                   {xb,ym1}, {x0,ym1}, {x0,ym0}, {xb,ym0}, {xb,ya}, {x0,ya} };
            addPoly(out, colour, kNoWidth, kPolygon, p, 12);
            break;
        }
        case 4: {
            const int p[10][2] = { {x0,y0}, {xa,y0}, {xa,ym0}, {xb,ym0}, {xb,y0},
                                   {x1,y0}, {x1,y1}, {xb,y1}, {xb,ym1}, {x0,ym1} };
            addPoly(out, colour, kNoWidth, kPolygon, p, 10);
            break;
        }
        case 5: {
            const int p[12][2] = { {x0,y0}, {x1,y0}, {x1,ya}, {xa,ya}, {xa,ym0}, {x1,ym0},
                                   {x1,y1}, {x0,y1}, {x0,yb}, {xb,yb}, {xb,ym1}, {x0,ym1} };
            addPoly(out, colour, kNoWidth, kPolygon, p, 12);
            break;
        }
        case 6: {
            const int p[8][2] = { {x0,y0}, {x1,y0}, {x1,ya}, {xa,ya}, {xa,ym0}, {x1,ym0}, {x1,y1}, {x0,y1} };
            addPoly(out, colour, kNoWidth, kPolygon, p, 8);
            break;
        }
        case 7: {
            const int p[6][2] = { {x0,y0}, {x1,y0}, {x1,y1}, {xb,y1}, {xb,ya}, {x0,ya} };
            addPoly(out, colour, kNoWidth, kPolygon, p, 6);
            break;
        }
        case 9: {
            const int p[8][2] = { {x0,y0}, {x1,y0}, {x1,y1}, {x0,y1}, {x0,yb}, {xb,yb}, {xb,ym1}, {x0,ym1} };
            addPoly(out, colour, kNoWidth, kPolygon, p, 8);
            break;
        }
        default: break;
    }
}

inline void addDigitHoles(Picture& out, int digit, int x0, int y0, int x1, int y1) {
    const int t = 2;
    const int xa = x0 + t, xb = x1 - t, ya = y0 + t, yb = y1 - t;
    const int ym0 = (y0 + y1) / 2 - 1, ym1 = ym0 + t;
    switch (digit) {
        case 0: addRect(out, kCut, xa, ya, xb, yb); break;
        case 6: addRect(out, kCut, xa, ym1, xb, yb); break;
        case 8: addRect(out, kCut, xa, ya, xb, ym0); addRect(out, kCut, xa, ym1, xb, yb); break;
        case 9: addRect(out, kCut, xa, ya, xb, ym0); break;
        default: break;
    }
}

} // namespace bmw

inline void bmwFarArrow(uint8_t fill, Picture& out) {
    static const int kRim[7][2]  = { {52,68}, {52,40}, {43,40}, {59,24}, {75,40}, {66,40}, {66,68} };
    static const int kCore[7][2] = { {55,70}, {55,37}, {50,37}, {59,28}, {68,37}, {63,37}, {63,70} };
    bmw::addPoly(out, fill, kNoWidth, kPolygon, kRim, 7);
    bmw::addPoly(out, kCut, kNoWidth, kPolygon, kCore, 7);
}

inline bool bmwSmallSymbol(const ShapeSpec& spec, uint8_t fill, Picture& out) {
    if (spec.kind == kShapeArrow && spec.stub == kNoStub) {
        if (spec.angle == -90 || spec.angle == 90) {
            static const int kStem[4][2] = { {82,7}, {82,19}, {86,19}, {86,7} };
            static const int kHead[7][2] = { {84,5}, {76,5}, {76,1}, {68,7}, {76,13}, {76,9}, {84,9} };
            int mir = spec.angle == 90 ? 84 : -1;
            bmw::addPoly(out, fill, kNoWidth, kPolygon, kStem, 4, mir);
            bmw::addPoly(out, fill, kNoWidth, kPolygon, kHead, 7, mir);
            bmw::addRect(out, fill, 82, 5, 86, 9, mir);
            return true;
        }
        if (spec.angle == -45 || spec.angle == 45) {
            static const int kStem[4][2] = { {82,11}, {82,19}, {86,19}, {86,11} };
            static const int kHead[7][2] = { {86,10}, {81,5}, {84,2}, {74,1}, {75,11}, {78,8}, {82,12} };
            int mir = spec.angle == 45 ? 84 : -1;
            bmw::addPoly(out, fill, kNoWidth, kPolygon, kStem, 4, mir);
            bmw::addRect(out, fill, 82, 9, 86, 13, mir);
            bmw::addPoly(out, fill, kNoWidth, kPolygon, kHead, 7, mir);
            return true;
        }
    }
    if (spec.kind == kShapeRoundabout) {
        static const int kCut0[4][2] = { {84,11}, {82,17}, {82,19}, {76,16} };
        static const int kCut1[4][2] = { {84,11}, {92,16}, {92,11}, {90,11} };
        static const int kCut2[4][2] = { {84,11}, {81,6}, {80,5}, {84,1} };
        static const int kTip0[4][2] = { {81,4}, {85,7}, {85,1}, {81,4} };
        static const int kTip1[4][2] = { {80,18}, {80,13}, {75,16}, {80,18} };
        static const int kTip2[4][2] = { {92,12}, {87,14}, {92,17}, {92,12} };
        int mir = spec.clockwise ? 84 : -1;
        bmw::addDisc(out, fill, 84, 11, 15, 16, mir);
        bmw::addDisc(out, kCut, 84, 11, 11, 16, mir);
        bmw::addPoly(out, kCut, kNoWidth, kPolygon, kCut0, 4, mir);
        bmw::addPoly(out, kCut, kNoWidth, kPolygon, kCut1, 4, mir);
        bmw::addPoly(out, kCut, kNoWidth, kPolygon, kCut2, 4, mir);
        bmw::addPoly(out, fill, kNoWidth, kPolygon, kTip0, 4, mir);
        bmw::addPoly(out, fill, kNoWidth, kPolygon, kTip1, 4, mir);
        bmw::addPoly(out, fill, kNoWidth, kPolygon, kTip2, 4, mir);
        return true;
    }
    return false;
}

// BMW near-view roundabout roads on the 126x77 HUD field (centre 60,35, outer r=22, inner hole r=11), with BMW's rim:
// edge 44 / core 40 / edge 26 / hole 22, arms 10 edge / 6 core.
inline void bmwRoundaboutRoads(bool hasAngle, int exitAngle, bool clockwise, int exitNumber,
                               uint8_t edge, uint8_t road, uint8_t fill, Picture& out) {
    const int mir = clockwise ? 60 : -1;
    const bool exitArm = hasAngle && exitAngle >= 1 && exitAngle <= 360;
    bmw::addDisc(out, edge, 60, 35, 44, 24, mir);
    bmw::addBar(out, edge, 60, 35, 0, 16, 36, 5, mir);
    if (exitArm) bmw::addBar(out, edge, 60, 35, exitAngle, 16, 22, 5, mir);
    bmw::addBar(out, road, 60, 35, 0, 16, 36, 3, mir);
    if (exitArm) bmw::addBar(out, road, 60, 35, exitAngle, 16, 22, 3, mir);
    bmw::addDisc(out, road, 60, 35, 40, 24, mir);
    bmw::addDisc(out, edge, 60, 35, 26, 24, mir);
    bmw::addDisc(out, kCut, 60, 35, 22, 24, mir);
    if (!hasAngle && exitNumber >= 1 && exitNumber <= 99) {
        if (exitNumber < 10) {
            bmw::addDigitOuter(out, fill, exitNumber, 57, 30, 63, 40);
            bmw::addDigitHoles(out, exitNumber, 57, 30, 63, 40);
        } else {
            int d1 = exitNumber / 10, d2 = exitNumber % 10;
            bmw::addDigitOuter(out, fill, d1, 52, 30, 58, 40);
            bmw::addDigitOuter(out, fill, d2, 62, 30, 68, 40);
            bmw::addDigitHoles(out, d1, 52, 30, 58, 40);
            bmw::addDigitHoles(out, d2, 62, 30, 68, 40);
        }
    }
}

// BMW near-view roundabout route overlay (7/8): 5 px ring (r=14..19) cut to the driven arc, entry, exit, arrowhead.
inline void bmwRoundaboutRoute(bool hasAngle, int exitAngle, bool clockwise, uint8_t fill, Picture& out) {
    if (!hasAngle || exitAngle < 1 || exitAngle > 360) return;
    const int mir = clockwise ? 60 : -1;
    const int s = isin(exitAngle), c = icos(exitAngle);
    int head[3][2] = {
        { 60 + mulTrig(25, s) + mulTrig(6, c), 35 + mulTrig(25, c) - mulTrig(6, s) },
        { 60 + mulTrig(33, s),                 35 + mulTrig(33, c)                 },
        { 60 + mulTrig(25, s) - mulTrig(6, c), 35 + mulTrig(25, c) + mulTrig(6, s) }
    };
    bmw::addDisc(out, fill, 60, 35, 38, 24, mir);
    bmw::addDisc(out, kCut, 60, 35, 28, 24, mir);
    if (exitAngle == 90) {
        static const int kCut90[11][2] = {
            {38,35}, {41,24}, {50,16}, {60,13}, {71,16}, {79,24}, {82,35},
            {60,35}, {60,57}, {49,54}, {41,46}
        };
        bmw::addPoly(out, kCut, kNoWidth, kPolygon, kCut90, 11, mir);
    } else if (exitAngle < 355) {
        Item cut;
        cut.colour = kCut;
        cut.width = kNoWidth;
        cut.poly.type = kPolygon;
        int span = 360 - exitAngle;
        int n = (span + 19) / 20;
        cut.poly.pts.reserve((size_t)n + 2);
        cut.poly.pts.push_back(shapes::pt(60, 35));
        for (int i = 0; i <= n; ++i) {
            int deg = exitAngle + span * i / n;
            int x = 60 + mulTrig(22, isin(deg));
            int y = 35 + mulTrig(22, icos(deg));
            if (mir >= 0) x = 2 * mir - x;
            cut.poly.pts.push_back(shapes::pt(x, y));
        }
        out.push_back(cut);
    }
    bmw::addBar(out, fill, 60, 35, 0, 15, 37, 2, mir);
    bmw::addBar(out, fill, 60, 35, exitAngle, 15, 27, 2, mir);
    bmw::addPoly(out, fill, kNoWidth, kPolygon, head, 3, mir);
}

namespace bmw {

inline int divRound(int n, int d) {
    const bool neg = (n < 0) != (d < 0);
    const int an = n < 0 ? -n : n, ad = d < 0 ? -d : d;
    const int q = (an + ad / 2) / ad;
    return neg ? -q : q;
}

// Where the line through a0 along A meets the line through b0 along B, rounded half away from q (mirror-safe); false
// when they run parallel.
inline bool meet(const Point& q, const Point& a0, int ax, int ay, const Point& b0, int bx, int by, Point& out) {
    const int cross = ax * by - ay * bx;
    if (cross == 0) return false;
    const int sn = (b0.x - a0.x) * by - (b0.y - a0.y) * bx;
    out = shapes::pt(q.x + (a0.x - q.x) + divRound(ax * sn, cross), q.y + (a0.y - q.y) + divRound(ay * sn, cross));
    return true;
}

// Leg j's edge `off` beside the path: the leg moved by its own rounded offset.
inline Point legEdge(const Path& p, size_t j, int off) {
    const Point o = shapes::along(0, 0, p.heads[j], 0, off);
    return shapes::pt(p.pts[j].x + o.x, p.pts[j].y + o.y);
}

// The edge `off` beside the path at point i: a corner is where the neighbouring legs' edges meet, so every edge runs
// parallel to its leg.
inline Point bandEdge(const Path& p, size_t i, int off) {
    const size_t n = p.pts.size();
    const Point& q = p.pts[i];
    if (i == 0) return legEdge(p, 0, off);
    const Point o = shapes::along(0, 0, p.heads[i - 1], 0, off);
    if (i + 1 == n) return shapes::pt(q.x + o.x, q.y + o.y);
    Point x;
    if (!meet(q, legEdge(p, i - 1, off), q.x - p.pts[i - 1].x, q.y - p.pts[i - 1].y, legEdge(p, i, off),
              p.pts[i + 1].x - q.x, p.pts[i + 1].y - q.y, x))
        return legEdge(p, i, off);
    const int lim = 3 * (off < 0 ? -off : off) + 2, rx = x.x - q.x, ry = x.y - q.y;
    if (rx > lim || rx < -lim || ry > lim || ry < -lim) return junction::offsetAt(p, i, off);
    return x;
}

// One side of the band. A leg shorter than the band is wide (the bevel inside a sharp turn) would turn its edge
// round; there the legs either side of it meet directly.
inline std::vector<Point> bandSide(const Path& p, int off) {
    const size_t n = p.pts.size();
    std::vector<Point> e(n);
    for (size_t i = 0; i < n; ++i) e[i] = bandEdge(p, i, off);
    for (size_t i = 1; i + 2 < n; ++i) {
        const int cx = p.pts[i + 1].x - p.pts[i].x, cy = p.pts[i + 1].y - p.pts[i].y;
        if ((e[i + 1].x - e[i].x) * cx + (e[i + 1].y - e[i].y) * cy >= 0) continue;
        Point x;
        if (meet(p.pts[i], legEdge(p, i - 1, off), p.pts[i].x - p.pts[i - 1].x, p.pts[i].y - p.pts[i - 1].y,
                 legEdge(p, i + 1, off), p.pts[i + 2].x - p.pts[i + 1].x, p.pts[i + 2].y - p.pts[i + 1].y, x))
            e[i] = e[i + 1] = x;
    }
    return e;
}

// The path as one polygon w wide (left edge forward, the head, right edge back), edges parallel to their legs.
inline Poly band(const Path& p, int w, int headL = 0, int headW = 0) {
    Poly q;
    q.type = kPolygon;
    if (p.pts.size() < 2) return q;
    const int h = w / 2;
    const std::vector<Point> l = bandSide(p, -h), r = bandSide(p, h);
    q.pts = l;
    if (headL > 0) {
        const Point& e = p.pts.back();
        const int hd = p.heads.back();
        q.pts.push_back(shapes::along(e.x, e.y, hd, 0, -headW));
        q.pts.push_back(shapes::along(e.x, e.y, hd, headL, 0));
        q.pts.push_back(shapes::along(e.x, e.y, hd, 0, headW));
    }
    for (size_t i = r.size(); i-- > 0;) q.pts.push_back(r[i]);
    return q;
}

// BMW near-view road/route paths on the 126x77 HUD field (visible y 0..67, centre 60,35, entry y=71).
inline bool nearPaths(int aa_type, bool has_exit_angle, int64_t exit_angle, std::vector<Path>& roads, Path& route) {
    roads.clear();
    route = Path();
    ShapeSpec s = shapeFor(aa_type, has_exit_angle, exit_angle);
    if (s.kind == kShapeFlag || s.kind == kShapeRoundabout) return false;
    const int dir = kombinav::kombiDirection(aa_type);
    const int yBottom = 71;
    Path p;
    if (s.kind == kShapeUTurn) {
        const int side = s.angle < 0 ? -1 : 1, r = 10, cy = 24, stemX = 60 - side * r;
        p.start(stemX, yBottom);
        p.line(0, yBottom - cy);
        p.arc(60, cy, r, -side * 90, side * 90, 20);
        p.line(180, 66 - cy);
        roads.push_back(p);
        route.start(stemX, yBottom);
        route.line(0, yBottom - cy);
        route.arc(60, cy, r, -side * 90, side * 90, 20);
        route.line(180, 20);
    } else if (dir == 28 || dir == 29) {
        const int side = dir == 29 ? 1 : -1, jx = 60 - side * 6, jy = 46;
        p.start(jx, yBottom);
        p.line(0, yBottom - 10);
        roads.push_back(p);
        p.start(jx, yBottom);
        p.line(0, yBottom - jy);
        p.line(side * 25, 14);
        p.line(side * 45, 27);
        roads.push_back(p);
        route.start(jx, yBottom);
        route.line(0, yBottom - jy);
        route.line(side * 25, 14);
        route.line(side * 45, 11);
    } else if (dir == 37 || dir == 38) {
        const int side = dir == 38 ? 1 : -1, jy = 48;
        const int bs[2] = { -side, side };
        for (int i = 0; i < 2; ++i) {
            p.start(60, yBottom);
            p.line(0, yBottom - jy);
            p.line(bs[i] * 45, 17);
            p.line(0, 29);
            roads.push_back(p);
        }
        route.start(60, yBottom);
        route.line(0, yBottom - jy);
        route.line(side * 45, 17);
        route.line(0, 12);
    } else {
        const int a = s.angle < -180 ? -180 : s.angle > 180 ? 180 : s.angle;
        const int m = a < 0 ? -a : a;
        if (m < 23) {
            p.start(60, yBottom);
            p.line(0, yBottom - 10);
            roads.push_back(p);
            route.start(60, yBottom);
            route.line(0, yBottom - 26);
        } else if (m > 112) {
            const int jy = 28;
            p.start(60, yBottom);
            p.line(0, yBottom - jy);
            p.line(a / 2, 4);
            p.line(a, 32);
            roads.push_back(p);
            route.start(60, yBottom);
            route.line(0, yBottom - jy);
            route.line(a / 2, 4);
            route.line(a, 15);
        } else {
            const int jy = m >= 68 ? 35 : 38;
            const int roadLen = m >= 68 ? 34 : 36;
            const int routeLen = m >= 68 ? 16 : 18;
            p.start(60, yBottom);
            p.line(0, yBottom - jy);
            p.line(a, roadLen);
            roads.push_back(p);
            route.start(60, yBottom);
            route.line(0, yBottom - jy);
            route.line(a, routeLen);
        }
    }
    return true;
}

} // namespace bmw

// BMW-style near-view roads (10 edge / 6 core) on the 126x77 HUD field for turns, forks, exits and U-turns.
inline bool bmwNearRoads(int aa_type, bool has_exit_angle, int64_t exit_angle, const JunctionColours& c, Picture& out) {
    std::vector<Path> roads;
    Path route;
    if (!bmw::nearPaths(aa_type, has_exit_angle, exit_angle, roads, route)) return false;
    for (int pass = 0; pass < 2; ++pass) {
        const int w = pass ? 6 : 10;
        const uint8_t col = pass ? c.road : c.edge;
        for (size_t i = 0; i < roads.size(); ++i) {
            Item it;
            it.colour = col;
            it.poly = bmw::band(roads[i], w);
            out.push_back(it);
        }
    }
    return true;
}

// BMW-style near-view route matching bmwNearRoads: 4 wide on the road's core like BMW's, no edge of its own; head 14
// wide and 12 long.
inline void bmwNearRoute(int aa_type, bool has_exit_angle, int64_t exit_angle, const JunctionColours& c, Picture& out) {
    std::vector<Path> roads;
    Path route;
    if (!bmw::nearPaths(aa_type, has_exit_angle, exit_angle, roads, route)) return;
    Item it;
    it.colour = c.route;
    it.poly = bmw::band(route, 4, 12, 7);
    out.push_back(it);
}

// BMW's lanes on the lane buffers (9/10), from the factory navigation's own drawing (rec-0053): a flat road in
// perspective in rows 74..89 around x 91, a triangle in each recommended lane. Colours as BMW: bed, triangle, lines.
const uint8_t kBmwLaneBed = 8, kBmwLaneTake = 7, kBmwLaneLine = 5;

namespace bmw {

// BMW's own polygons for two and three lanes: the road, its lines (left edge, dashes, right edge) and, per lane from
// the right, the lane and its triangle; a left lane is the right one mirrored about x 91.
static const int k3Bed[4][2] = { {151,89}, {31,89}, {47,74}, {135,74} };
static const int k3Lines[8][4][2] = {
    { {43,74}, {48,74}, {33,88}, {26,88} }, { {76,74}, {78,74}, {77,76}, {75,76} },
    { {74,79}, {76,79}, {75,81}, {73,81} }, { {71,86}, {73,86}, {72,88}, {70,88} },
    { {105,74}, {107,74}, {107,76}, {106,76} }, { {107,79}, {109,79}, {109,81}, {107,81} },
    { {109,86}, {111,86}, {112,88}, {110,88} }, { {135,74}, {140,74}, {156,88}, {149,88} } };
static const int k3Lane[2][2][4][2] = {                              // [middle, right][lane, triangle]
    { { {111,89}, {76,89}, {80,74}, {106,74} }, { {91,79}, {96,88}, {86,88}, {91,79} } },
    { { {151,89}, {116,89}, {109,74}, {135,74} }, { {124,79}, {136,88}, {125,88}, {124,79} } } };
static const int k2Bed[4][2] = { {131,89}, {51,89}, {62,74}, {121,74} };
static const int k2Lines[5][4][2] = {
    { {58,74}, {63,74}, {53,88}, {46,88} }, { {90,74}, {92,74}, {92,76}, {90,76} },
    { {90,79}, {92,79}, {92,81}, {90,81} }, { {90,86}, {92,86}, {92,88}, {90,88} },
    { {120,74}, {125,74}, {136,88}, {129,88} } };
static const int k2Lane[2][4][2] = { { {131,89}, {96,89}, {95,74}, {121,74} }, { {107,79}, {116,88}, {106,88}, {107,79} } };

inline int rnd(double v) { return (int)floor(v + 0.5); }

// The rule behind BMW's drawing for other lane counts: a lane 40 wide at the bottom (narrower from five lanes on, to
// fit), 22/30 of that at the top; x of the line left of lane i at row y.
struct LaneRoad {
    double bw, tw, bl, tl;
    explicit LaneRoad(int n) {
        bw = n * 40 > 168 ? 168.0 / n : 40.0;
        tw = bw * 22.0 / 30.0;
        bl = 91 - bw * n / 2;
        tl = 91 - tw * n / 2;
    }
    double x(int i, int y) const {
        const double t = tl + tw * i, b = bl + bw * i;
        return t + (b - t) * (y - 74) / 15.0;
    }
};

inline void addLaneQuad(Picture& out, uint8_t colour, int x0, int y0, int x1, int y1, int x2, int y2, int x3, int y3) {
    const int p[4][2] = { {x0,y0}, {x1,y1}, {x2,y2}, {x3,y3} };
    addPoly(out, colour, kNoWidth, kPolygon, p, 4);
}

} // namespace bmw

// BMW's lanes for AA's lanes: false (nothing drawn) without a recommended lane or with more than six lanes.
inline bool bmwLanes(const std::vector<kombinav::AaLane>& lanes, Picture& out) {
    out.clear();
    const int n = (int)lanes.size();
    if (n < 1 || n > 6) return false;
    std::vector<bool> take(n, false);
    bool any = false;
    for (int i = 0; i < n; ++i)
        for (size_t k = 0; k < lanes[i].size(); ++k)
            if (lanes[i][k].highlighted) take[i] = any = true;
    if (!any) return false;
    if (n == 2 || n == 3) {
        bmw::addPoly(out, kBmwLaneBed, kNoWidth, kPolygon, n == 3 ? bmw::k3Bed : bmw::k2Bed, 4);
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < n; ++i) {
                if (!take[i]) continue;
                const int fromRight = n - 1 - i, mir = i < n - 1 - i ? 91 : -1;
                const int (*q)[2] = n == 2 ? bmw::k2Lane[pass]
                                           : bmw::k3Lane[fromRight == 1 ? 0 : 1][pass];
                bmw::addPoly(out, pass ? kBmwLaneTake : kBmwLaneBed, kNoWidth, kPolygon, q, 4, mir);
            }
        const int nl = n == 3 ? 8 : 5;
        for (int k = 0; k < nl; ++k)
            bmw::addPoly(out, kBmwLaneLine, kNoWidth, kPolygon, n == 3 ? bmw::k3Lines[k] : bmw::k2Lines[k], 4);
        return true;
    }
    const bmw::LaneRoad r(n);
    const int tl = bmw::rnd(r.tl), tr = 182 - tl, bl = bmw::rnd(r.bl), br = 182 - bl;
    bmw::addLaneQuad(out, kBmwLaneBed, br, 89, bl, 89, tl, 74, tr, 74);
    for (int i = 0; i < n; ++i) {
        if (!take[i]) continue;
        const int ax = bmw::rnd((r.x(i, 79) + r.x(i + 1, 79)) / 2), bx = bmw::rnd((r.x(i, 88) + r.x(i + 1, 88)) / 2);
        bmw::addLaneQuad(out, kBmwLaneTake, ax, 79, bx + 5, 88, bx - 5, 88, ax, 79);
    }
    const int l88 = bmw::rnd(r.x(0, 88)), r88 = bmw::rnd(r.x(n, 88));
    bmw::addLaneQuad(out, kBmwLaneLine, tl - 4, 74, tl + 1, 74, l88 + 1, 88, l88 - 6, 88);
    static const int rows[3][2] = { {74,76}, {79,81}, {86,88} };
    for (int i = 1; i < n; ++i)
        for (int k = 0; k < 3; ++k) {
            const int a = (int)floor(r.x(i, rows[k][0])), b = (int)floor(r.x(i, rows[k][1]));
            bmw::addLaneQuad(out, kBmwLaneLine, a, rows[k][0], a + 2, rows[k][0], b + 2, rows[k][1], b, rows[k][1]);
        }
    bmw::addLaneQuad(out, kBmwLaneLine, tr, 74, tr + 5, 74, r88 + 6, 88, r88 - 1, 88);
    return true;
}

} // namespace hudterm
} // namespace nbt

#endif
