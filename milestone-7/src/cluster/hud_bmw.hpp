// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_HUD_BMW_HPP
#define CLUSTER_HUD_BMW_HPP

// Factory-style HUD pictures for the 126x77 6WA HUD field using filled polygons and SetFillColor only (BMW's own
// polylines rely on ImageSetLineColor 0x218 via op=Start, which is absent from ResultAck captures).
#include "cluster/hudterm_junction.hpp"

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

// BMW near-view roundabout roads on the 126x77 HUD field (centre 60,35, outer r=22, inner hole r=11).
inline void bmwRoundaboutRoads(bool hasAngle, int exitAngle, bool clockwise, int exitNumber,
                               uint8_t road, uint8_t fill, Picture& out) {
    const int mir = clockwise ? 60 : -1;
    bmw::addDisc(out, road, 60, 35, 44, 24, mir);
    bmw::addBar(out, road, 60, 35, 0, 16, 36, 5, mir);
    if (hasAngle && exitAngle >= 1 && exitAngle <= 360)
        bmw::addBar(out, road, 60, 35, exitAngle, 16, 22, 5, mir);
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

} // namespace hudterm
} // namespace nbt

#endif
