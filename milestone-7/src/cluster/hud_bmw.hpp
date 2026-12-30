// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_HUD_BMW_HPP
#define CLUSTER_HUD_BMW_HPP

// Factory-style HUD pictures for the 126x77 6WA HUD field using filled polygons and SetFillColor only (BMW's own
// polylines rely on ImageSetLineColor 0x218 via op=Start, which is absent from ResultAck captures).
#include "cluster/hudterm_junction.hpp"

#include <algorithm>
#include <math.h>
#include <stdlib.h>

namespace nbt {
namespace hudterm {

const uint8_t kCut = 10;
const uint8_t kBmwRoadEdge = 2;    // BMW's road edge; the road itself is the profile's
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

// The near roundabout's circles by radius: a quarter of the corners on whole pixels, of the polygon that strays least
// from the circle.
static const int kRing22[][2] = { {2,22}, {7,21}, {11,19}, {14,17}, {17,14}, {19,11}, {21,7}, {22,2} };
static const int kRing20[][2] = { {1,20}, {6,19}, {9,18}, {12,16}, {16,12}, {18,9}, {19,6}, {20,1} };
static const int kRing19[][2] = { {1,19}, {6,18}, {12,15}, {15,12}, {18,6}, {19,1} };
static const int kRing14[][2] = { {2,14}, {5,13}, {7,12}, {10,10}, {12,7}, {13,5}, {14,2} };
static const int kRing13[][2] = { {0,13}, {5,12}, {8,10}, {10,8}, {12,5} };
static const int kRing11[][2] = { {2,11}, {5,10}, {8,8}, {10,5}, {11,2} };

// One of them, around (60,35).
template <size_t N>
inline void addRing(Picture& out, uint8_t colour, const int (&quarter)[N][2], int mirrorX = -1) {
    int p[4 * N][2];
    for (size_t i = 0; i < N; ++i) {
        const int x = quarter[i][0], y = quarter[i][1];
        const int turned[4][2] = { {x,y}, {y,-x}, {-x,-y}, {-y,x} };
        for (int k = 0; k < 4; ++k) {
            p[k * N + i][0] = 60 + turned[k][0];
            p[k * N + i][1] = 35 + turned[k][1];
        }
    }
    addPoly(out, colour, kNoWidth, kPolygon, p, 4 * N, mirrorX);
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

// The next maneuver's small symbol where the far view has it: BMW's, or the parametric shape in kBmwSmallFallbackBox
// without the pieces that box flattens to a line.
inline void bmwSymbol(const ShapeSpec& next, uint8_t fill, Picture& out) {
    if (!bmwSmallSymbol(next, fill, out)) shapePicture(next, kBmwSmallFallbackBox, fill, out, true);
}

// BMW's approach (rec-0053): the far view's hollow arrow with the small symbol 24 px left, on the arrow's tip.
inline void bmwApproachPicture(const ShapeSpec& next, uint8_t fill, Picture& out) {
    bmwFarArrow(fill, out);
    const size_t arrow = out.size();
    bmwSymbol(next, fill, out);
    for (size_t i = arrow; i < out.size(); ++i)
        for (size_t k = 0; k < out[i].poly.pts.size(); ++k) out[i].poly.pts[k].x = (int16_t)(out[i].poly.pts[k].x - 24);
}

// BMW near-view roundabout roads on the 126x77 HUD field (centre 60,35, outer r=22, inner hole r=11), with BMW's rim:
// edge 44 / core 40 / edge 26 / hole 22, arms 10 edge / 6 core.
inline void bmwRoundaboutRoads(bool hasAngle, int exitAngle, bool clockwise, int exitNumber,
                               uint8_t road, uint8_t fill, Picture& out) {
    const int mir = clockwise ? 60 : -1;
    const bool exitArm = hasAngle && exitAngle >= 1 && exitAngle <= 360;
    bmw::addRing(out, kBmwRoadEdge, bmw::kRing22, mir);
    bmw::addBar(out, kBmwRoadEdge, 60, 35, 0, 16, 36, 5, mir);
    if (exitArm) bmw::addBar(out, kBmwRoadEdge, 60, 35, exitAngle, 16, 22, 5, mir);
    bmw::addBar(out, road, 60, 35, 0, 16, 36, 3, mir);
    if (exitArm) bmw::addBar(out, road, 60, 35, exitAngle, 16, 22, 3, mir);
    bmw::addRing(out, road, bmw::kRing20, mir);
    bmw::addRing(out, kBmwRoadEdge, bmw::kRing13, mir);
    bmw::addRing(out, kCut, bmw::kRing11, mir);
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
    bmw::addRing(out, fill, bmw::kRing19, mir);
    bmw::addRing(out, kCut, bmw::kRing14, mir);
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

const int kRouteW = 5;

// Across and along a leg in 1e-6 px: the candidates' keys are integers, so they compare alike whatever the FPU's
// intermediate precision.
const int kMicro = 1000000;

// The farthest a corner may lie from its path point; legs (nearly) in line keep the next leg's own edge.
const int kMaxMiter = 20;

inline int rnd(double v) { return (int)floor(v + 0.5); }

inline Point roundPt(double x, double y) { return shapes::pt(rnd(x), rnd(y)); }

// A whole-pixel offset from a leg: how far it reaches across the leg (v, to its right) and along it (t).
struct Offset {
    int v, t, x, y, first;    // first: when the search first met this v
};

struct ByAcross {
    bool operator()(const Offset& a, const Offset& b) const {
        if (a.v != b.v) return a.v < b.v;
        if (a.t != b.t) return a.t < b.t;
        return a.first < b.first;
    }
};

struct ByDistance {
    double target;
    bool operator()(const Offset& a, const Offset& b) const {
        const double da = fabs(a.v - target), db = fabs(b.v - target);
        return da != db ? da < db : a.first < b.first;
    }
};

// The four offsets reaching closest to `target` across the leg (unit direction dx, dy), each the one least along it.
inline std::vector<Offset> candidates(double dx, double dy, double target) {
    const int r = (int)(fabs(target) / kMicro) + 2;
    std::vector<Offset> all;
    all.reserve((size_t)((2 * r + 1) * (2 * r + 1)));
    for (int ox = -r; ox <= r; ++ox)
        for (int oy = -r; oy <= r; ++oy) {
            Offset o;
            o.v = rnd((ox * -dy + oy * dx) * kMicro);
            o.t = rnd(fabs(ox * dx + oy * dy) * kMicro);
            o.x = ox;
            o.y = oy;
            o.first = (int)all.size();
            all.push_back(o);
        }
    std::sort(all.begin(), all.end(), ByAcross());
    std::vector<Offset> u;
    u.reserve(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        if (u.empty() || u.back().v != all[i].v) u.push_back(all[i]);
        else if (all[i].first < u.back().first) u.back().first = all[i].first;
    }
    ByDistance by;
    by.target = target;
    std::sort(u.begin(), u.end(), by);
    if (u.size() > 4) u.resize(4);
    return u;
}

struct Edges {
    Point l, r;
    double centre;    // across the leg, in 1e-6 px
};

// The offsets of a band w wide around c across the leg: closest width first (the route), or closest centre to 0.1 px
// first (the bands around it), both to 0.001 px; then least along the leg, then the left offset, then the right one.
inline Edges edges(double dx, double dy, double c, int w, bool centreFirst) {
    const int half = w * kMicro / 2;
    const std::vector<Offset> cl = candidates(dx, dy, c - half), cr = candidates(dx, dy, c + half);
    Edges e;
    int best[7];
    bool any = false;
    for (size_t i = 0; i < cl.size(); ++i)
        for (size_t k = 0; k < cr.size(); ++k) {
            const Offset& a = cl[i];
            const Offset& b = cr[k];
            const int we = (abs(b.v - a.v - w * kMicro) + 500) / 1000;
            const int ce = rnd(fabs((a.v + b.v) / 2.0 - c) / 1000);
            const int key[7] = { centreFirst ? (ce + 50) / 100 : we, centreFirst ? we : ce, a.t + b.t,
                                 a.x, a.y, b.x, b.y };
            if (any && !std::lexicographical_compare(key, key + 7, best, best + 7)) continue;
            std::copy(key, key + 7, best);
            any = true;
            e.l = shapes::pt(a.x, a.y);
            e.r = shapes::pt(b.x, b.y);
            e.centre = (a.v + b.v) / 2.0;
        }
    return e;
}

// Leg j's unit direction; up for a leg of no length.
inline void legDir(const Path& p, size_t j, double& dx, double& dy) {
    const double ex = p.pts[j + 1].x - p.pts[j].x, ey = p.pts[j + 1].y - p.pts[j].y, len = sqrt(ex * ex + ey * ey);
    if (len == 0) {
        dx = 0;
        dy = -1;
        return;
    }
    dx = ex / len;
    dy = ey / len;
}

// Where the line through a0 along a meets the one through b0 along b; false when they run parallel.
inline bool meet(double a0x, double a0y, double ax, double ay, double b0x, double b0y, double bx, double by,
                 double& x, double& y) {
    const double cross = ax * by - ay * bx;
    if (fabs(cross) < 1e-9) return false;
    const double t = ((b0x - a0x) * by - (b0y - a0y) * bx) / cross;
    x = a0x + ax * t;
    y = a0y + ay * t;
    return true;
}

// Where leg a's edge (moved by oa, through path point pa) meets leg b's (moved by ob, through path point pb).
inline bool meetLegs(const Path& p, size_t a, size_t pa, const Point& oa, size_t b, size_t pb, const Point& ob,
                     double& x, double& y) {
    const Point& qa = p.pts[pa];
    const Point& qb = p.pts[pb];
    return meet(qa.x + oa.x, qa.y + oa.y, p.pts[a + 1].x - p.pts[a].x, p.pts[a + 1].y - p.pts[a].y, qb.x + ob.x,
                qb.y + ob.y, p.pts[b + 1].x - p.pts[b].x, p.pts[b + 1].y - p.pts[b].y, x, y);
}

// One side of the band from each leg's offset: a corner is where the neighbouring legs' edges meet. A leg shorter than
// the band is wide (the bevel inside a sharp turn) would turn its edge round; there the legs either side of it meet
// directly.
inline std::vector<Point> bandSide(const Path& p, const std::vector<Point>& off) {
    const size_t n = p.pts.size();
    std::vector<Point> e(n);
    for (size_t i = 0; i < n; ++i) {
        const Point& q = p.pts[i];
        const Point& b = off[i + 1 < n ? i : i - 1];
        double x = q.x + b.x, y = q.y + b.y, mx, my;
        if (i > 0 && i + 1 < n && meetLegs(p, i - 1, i, off[i - 1], i, i, b, mx, my) && fabs(mx - q.x) <= kMaxMiter &&
            fabs(my - q.y) <= kMaxMiter) {
            x = mx;
            y = my;
        }
        e[i] = roundPt(x, y);
    }
    for (size_t i = 1; i + 2 < n; ++i) {
        const int cx = p.pts[i + 1].x - p.pts[i].x, cy = p.pts[i + 1].y - p.pts[i].y;
        if ((e[i + 1].x - e[i].x) * cx + (e[i + 1].y - e[i].y) * cy >= 0) continue;
        double mx, my;
        if (meetLegs(p, i - 1, i - 1, off[i - 1], i + 1, i + 1, off[i + 1], mx, my)) e[i] = e[i + 1] = roundPt(mx, my);
    }
    return e;
}

// The path as one polygon w wide (left edge forward, the head, right edge back). On each leg the edges sit on whole
// pixels around the centre line of a route routeW wide, so the stripes beside the route match on both sides.
inline Poly band(const Path& p, int w, int routeW, int headL = 0, int headW = 0) {
    Poly q;
    q.type = kPolygon;
    if (p.pts.size() < 2) return q;
    std::vector<Point> lo, ro;
    for (size_t j = 0; j + 1 < p.pts.size(); ++j) {
        double dx, dy;
        legDir(p, j, dx, dy);
        const double pixels = (0.5 * -dy + 0.5 * dx) * kMicro;    // across the leg: the centre of the path's pixels
        const Edges e = edges(dx, dy, edges(dx, dy, pixels, routeW, false).centre, w, true);
        lo.push_back(e.l);
        ro.push_back(e.r);
    }
    const std::vector<Point> l = bandSide(p, lo), r = bandSide(p, ro);
    q.pts = l;
    if (headL > 0) {
        // On the band's own centre at the end.
        double dx, dy;
        legDir(p, p.pts.size() - 2, dx, dy);
        const double cx = (l.back().x + r.back().x) / 2.0, cy = (l.back().y + r.back().y) / 2.0;
        q.pts.push_back(roundPt(cx + headW * dy, cy - headW * dx));
        q.pts.push_back(roundPt(cx + headL * dx, cy + headL * dy));
        q.pts.push_back(roundPt(cx - headW * dy, cy + headW * dx));
    }
    for (size_t i = r.size(); i-- > 0;) q.pts.push_back(r[i]);
    return q;
}

// BMW's near view at 1.25x about (60,35) on the 126x77 HUD field: entry at y 80, visible y 0..67.
inline bool nearPaths(int aa_type, bool has_exit_angle, int64_t exit_angle, std::vector<Path>& roads, Path& route) {
    roads.clear();
    route = Path();
    ShapeSpec s = shapeFor(aa_type, has_exit_angle, exit_angle);
    if (s.kind == kShapeFlag || s.kind == kShapeRoundabout) return false;
    const int dir = kombinav::kombiDirection(aa_type);
    const int yBottom = 80;
    Path p;
    if (s.kind == kShapeUTurn) {
        const int side = s.angle < 0 ? -1 : 1, r = 12, cy = 21;
        route.start(60 - side * r, yBottom);
        route.line(0, yBottom - cy);
        route.arc(60, cy, r, -side * 90, side * 90, 20);
        p = route;
        p.line(180, 74 - cy);
        route.line(180, 25);
        roads.push_back(p);
    } else if (dir == 28 || dir == 29) {
        const int side = dir == 29 ? 1 : -1, jx = 60 - side * 8, jy = 49;
        p.start(jx, yBottom);
        p.line(0, yBottom - 4);
        roads.push_back(p);
        route.start(jx, yBottom);
        route.line(0, yBottom - jy);
        route.line(side * 25, 18);
        p = route;
        p.line(side * 45, 34);
        route.line(side * 45, 14);
        roads.push_back(p);
    } else if (dir == 37 || dir == 38) {
        const int side = dir == 38 ? 1 : -1, jy = 51;
        Path stem;
        stem.start(60, yBottom);
        stem.line(0, yBottom - jy);
        const int bs[2] = { -side, side };
        for (int i = 0; i < 2; ++i) {
            p = stem;
            p.line(bs[i] * 45, 21);
            p.line(0, 36);
            roads.push_back(p);
        }
        route = stem;
        route.line(side * 45, 21);
        route.line(0, 15);
    } else {
        const int a = s.angle < -180 ? -180 : s.angle > 180 ? 180 : s.angle;
        const int m = a < 0 ? -a : a;
        route.start(60, yBottom);
        p = route;
        if (m < 23) {
            p.line(0, yBottom - 4);
            route.line(0, yBottom - 24);
        } else if (m > 112) {
            route.line(0, yBottom - 26);
            route.line(a / 2, 5);
            p = route;
            p.line(a, 40);
            route.line(a, 19);
        } else {
            // A merge's 30 degrees would leave the field at the top: its road and route stop shorter.
            route.line(0, yBottom - (m >= 68 ? 35 : 39));
            p = route;
            p.line(a, m >= 68 ? 42 : m >= 45 ? 45 : 39);
            route.line(a, m >= 68 ? 20 : m >= 45 ? 22 : 18);
        }
        roads.push_back(p);
    }
    return true;
}

} // namespace bmw

// BMW-style near-view roads (13 edge / 9 core) on the 126x77 HUD field for turns, forks, exits and U-turns.
inline bool bmwNearRoads(int aa_type, bool has_exit_angle, int64_t exit_angle, uint8_t road, Picture& out) {
    std::vector<Path> roads;
    Path route;
    if (!bmw::nearPaths(aa_type, has_exit_angle, exit_angle, roads, route)) return false;
    for (int pass = 0; pass < 2; ++pass) {
        const int w = pass ? 9 : 13;
        const uint8_t col = pass ? road : kBmwRoadEdge;
        for (size_t i = 0; i < roads.size(); ++i) {
            Item it;
            it.colour = col;
            it.poly = bmw::band(roads[i], w, bmw::kRouteW);
            out.push_back(it);
        }
    }
    return true;
}

// BMW-style near-view route matching bmwNearRoads: 5 wide on the road's core, no edge of its own; head 18 wide and 15
// long.
inline void bmwNearRoute(int aa_type, bool has_exit_angle, int64_t exit_angle, const JunctionColours& c, Picture& out) {
    std::vector<Path> roads;
    Path route;
    if (!bmw::nearPaths(aa_type, has_exit_angle, exit_angle, roads, route)) return;
    Item it;
    it.colour = c.route;
    it.poly = bmw::band(route, bmw::kRouteW, bmw::kRouteW, 15, 9);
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
