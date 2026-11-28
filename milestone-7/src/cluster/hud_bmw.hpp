// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_HUD_BMW_HPP
#define CLUSTER_HUD_BMW_HPP

// Factory-style HUD pictures for the 126x77 6WA HUD field: hollow far arrow and small maneuver symbols.
#include "cluster/hudterm_junction.hpp"

namespace nbt {
namespace hudterm {

const uint8_t kCut = 10;
const Rect kBmwSmallFallbackBox = { 75, 1, 93, 19 };

namespace bmw {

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

} // namespace bmw

inline void bmwFarArrow(uint8_t fill, Picture& out) {
    static const int kRim[7][2]  = { {52,68}, {52,40}, {43,40}, {59,24}, {75,40}, {66,40}, {66,68} };
    static const int kCore[7][2] = { {55,70}, {55,37}, {50,37}, {59,28}, {68,37}, {63,37}, {63,70} };
    bmw::addPoly(out, fill, 0, kPolygon, kRim, 7);
    bmw::addPoly(out, kCut, 0, kPolygon, kCore, 7);
}

inline bool bmwSmallSymbol(const ShapeSpec& spec, uint8_t fill, Picture& out) {
    if (spec.kind == kShapeArrow && spec.stub == kNoStub) {
        if (spec.angle == -90 || spec.angle == 90) {
            static const int kStem[4][2] = { {82,7}, {82,19}, {86,19}, {86,7} };
            static const int kHead[7][2] = { {84,5}, {76,5}, {76,1}, {68,7}, {76,13}, {76,9}, {84,9} };
            static const int kDot[1][2]  = { {84,7} };
            int mir = spec.angle == 90 ? 84 : -1;
            bmw::addPoly(out, fill, 0, kPolygon, kStem, 4, mir);
            bmw::addPoly(out, fill, 0, kPolygon, kHead, 7, mir);
            bmw::addPoly(out, fill, 3, kPolyline, kDot, 1, mir);
            return true;
        }
        if (spec.angle == -45 || spec.angle == 45) {
            static const int kStem[4][2] = { {82,11}, {82,19}, {86,19}, {86,11} };
            static const int kDot[1][2]  = { {84,11} };
            static const int kHead[7][2] = { {86,10}, {81,5}, {84,2}, {74,1}, {75,11}, {78,8}, {82,12} };
            int mir = spec.angle == 45 ? 84 : -1;
            bmw::addPoly(out, fill, 0, kPolygon, kStem, 4, mir);
            bmw::addPoly(out, fill, 3, kPolyline, kDot, 1, mir);
            bmw::addPoly(out, fill, 0, kPolygon, kHead, 7, mir);
            return true;
        }
    }
    if (spec.kind == kShapeRoundabout) {
        static const int kCenter[1][2] = { {84,11} };
        static const int kCut0[4][2]   = { {84,11}, {82,17}, {82,19}, {76,16} };
        static const int kCut1[4][2]   = { {84,11}, {92,16}, {92,11}, {90,11} };
        static const int kCut2[4][2]   = { {84,11}, {81,6}, {80,5}, {84,1} };
        static const int kTip0[4][2]   = { {81,4}, {85,7}, {85,1}, {81,4} };
        static const int kTip1[4][2]   = { {80,18}, {80,13}, {75,16}, {80,18} };
        static const int kTip2[4][2]   = { {92,12}, {87,14}, {92,17}, {92,12} };
        int mir = spec.clockwise ? 84 : -1;
        bmw::addPoly(out, kCut, 15, kPolyline, kCenter, 1, mir);
        bmw::addPoly(out, kCut, 11, kPolyline, kCenter, 1, mir);
        bmw::addPoly(out, kCut, 0, kPolygon, kCut0, 4, mir);
        bmw::addPoly(out, kCut, 0, kPolygon, kCut1, 4, mir);
        bmw::addPoly(out, kCut, 0, kPolygon, kCut2, 4, mir);
        bmw::addPoly(out, fill, 0, kPolygon, kTip0, 4, mir);
        bmw::addPoly(out, fill, 0, kPolygon, kTip1, 4, mir);
        bmw::addPoly(out, fill, 0, kPolygon, kTip2, 4, mir);
        return true;
    }
    return false;
}

namespace bmw {

inline void addDigit7Seg(Picture& out, uint8_t colour, int digit, int x0, int y0, int x1, int y1) {
    int ym = (y0 + y1) / 2, xm = (x0 + x1) / 2;
    switch (digit) {
        case 0: {
            const int p[5][2] = { {x0,y0}, {x1,y0}, {x1,y1}, {x0,y1}, {x0,y0} };
            addPoly(out, colour, 1, kPolyline, p, 5);
            break;
        }
        case 1: {
            const int p[2][2] = { {xm,y0}, {xm,y1} };
            addPoly(out, colour, 1, kPolyline, p, 2);
            break;
        }
        case 2: {
            const int p[6][2] = { {x0,y0}, {x1,y0}, {x1,ym}, {x0,ym}, {x0,y1}, {x1,y1} };
            addPoly(out, colour, 1, kPolyline, p, 6);
            break;
        }
        case 3: {
            const int p[7][2] = { {x0,y0}, {x1,y0}, {x1,ym}, {x0,ym}, {x1,ym}, {x1,y1}, {x0,y1} };
            addPoly(out, colour, 1, kPolyline, p, 7);
            break;
        }
        case 4: {
            const int p[5][2] = { {x0,y0}, {x0,ym}, {x1,ym}, {x1,y0}, {x1,y1} };
            addPoly(out, colour, 1, kPolyline, p, 5);
            break;
        }
        case 5: {
            const int p[6][2] = { {x1,y0}, {x0,y0}, {x0,ym}, {x1,ym}, {x1,y1}, {x0,y1} };
            addPoly(out, colour, 1, kPolyline, p, 6);
            break;
        }
        case 6: {
            const int p[6][2] = { {x1,y0}, {x0,y0}, {x0,y1}, {x1,y1}, {x1,ym}, {x0,ym} };
            addPoly(out, colour, 1, kPolyline, p, 6);
            break;
        }
        case 7: {
            const int p[3][2] = { {x0,y0}, {x1,y0}, {x1,y1} };
            addPoly(out, colour, 1, kPolyline, p, 3);
            break;
        }
        case 8: {
            const int p[7][2] = { {x0,ym}, {x1,ym}, {x1,y0}, {x0,y0}, {x0,y1}, {x1,y1}, {x1,ym} };
            addPoly(out, colour, 1, kPolyline, p, 7);
            break;
        }
        case 9: {
            const int p[6][2] = { {x0,y1}, {x1,y1}, {x1,y0}, {x0,y0}, {x0,ym}, {x1,ym} };
            addPoly(out, colour, 1, kPolyline, p, 6);
            break;
        }
        default: break;
    }
}

} // namespace bmw

// BMW near-view roundabout roads on the 126x77 HUD field (centre 60,35).
inline void bmwRoundaboutRoads(bool hasAngle, int exitAngle, bool clockwise, int exitNumber,
                               uint8_t fill, Picture& out) {
    const int mir = clockwise ? 60 : -1;
    static const int kCenter[1][2] = { {60,35} };
    static const int kEntry[2][2]  = { {60,52}, {60,71} };
    bmw::addPoly(out, fill, 44, kPolyline, kCenter, 1, mir);
    bmw::addPoly(out, fill, 11, kPolyline, kEntry, 2, mir);
    bmw::addPoly(out, fill, 7, kPolyline, kEntry, 2, mir);
    if (hasAngle && exitAngle >= 1 && exitAngle <= 360) {
        int s = isin(exitAngle), c = icos(exitAngle);
        int ex[2][2] = {
            { 60 + mulTrig(17, s), 35 + mulTrig(17, c) },
            { 60 + mulTrig(22, s), 35 + mulTrig(22, c) }
        };
        bmw::addPoly(out, fill, 11, kPolyline, ex, 2, mir);
        bmw::addPoly(out, fill, 7, kPolyline, ex, 2, mir);
    }
    bmw::addPoly(out, fill, 40, kPolyline, kCenter, 1, mir);
    bmw::addPoly(out, fill, 26, kPolyline, kCenter, 1, mir);
    bmw::addPoly(out, fill, 22, kPolyline, kCenter, 1, mir);
    if (!hasAngle && exitNumber >= 1 && exitNumber <= 99) {
        if (exitNumber < 10) {
            bmw::addDigit7Seg(out, fill, exitNumber, 57, 30, 63, 40);
        } else {
            bmw::addDigit7Seg(out, fill, exitNumber / 10, 53, 30, 58, 40);
            bmw::addDigit7Seg(out, fill, exitNumber % 10, 62, 30, 67, 40);
        }
    }
}

// BMW near-view roundabout route overlay (7/8). Empty when no exit angle is known.
inline void bmwRoundaboutRoute(bool hasAngle, int exitAngle, bool clockwise, uint8_t fill, Picture& out) {
    if (!hasAngle || exitAngle < 1 || exitAngle > 360) return;
    const int mir = clockwise ? 60 : -1;
    const int s = isin(exitAngle), c = icos(exitAngle);
    int head[3][2] = {
        { 60 + mulTrig(25, s) + mulTrig(6, c), 35 + mulTrig(25, c) - mulTrig(6, s) },
        { 60 + mulTrig(33, s),                 35 + mulTrig(33, c)                 },
        { 60 + mulTrig(25, s) - mulTrig(6, c), 35 + mulTrig(25, c) + mulTrig(6, s) }
    };
    static const int kCenter[1][2] = { {60,35} };
    bmw::addPoly(out, fill, kNoWidth, kPolygon, head, 3, mir);
    bmw::addPoly(out, fill, 38, kPolyline, kCenter, 1, mir);
    bmw::addPoly(out, fill, 28, kPolyline, kCenter, 1, mir);

    uint8_t tailCol = fill;
    if (exitAngle == 90) {
        static const int kCut90[11][2] = {
            {38,35}, {41,24}, {50,16}, {60,13}, {71,16}, {79,24}, {82,35},
            {60,35}, {60,57}, {49,54}, {41,46}
        };
        bmw::addPoly(out, kCut, 28, kPolygon, kCut90, 11, mir);
        tailCol = kCut;
    } else if (exitAngle < 355) {
        Item cut;
        cut.colour = kCut;
        cut.width = 28;
        cut.poly.type = kPolygon;
        int span = 360 - exitAngle;
        int n = (span + 29) / 30;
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
        tailCol = kCut;
    }

    int exX = 60 + mulTrig(17, s), exY = 35 + mulTrig(17, c);
    int ex2X = 60 + mulTrig(27, s), ex2Y = 35 + mulTrig(27, c);
    int dEx[1][2]  = { {exX, exY} };
    static const int kDIn[1][2]  = { {60,52} };
    static const int kLIn[2][2]  = { {60,52}, {60,72} };
    int lEx[2][2]  = { {exX, exY}, {ex2X, ex2Y} };
    bmw::addPoly(out, tailCol, 5, kPolyline, dEx, 1, mir);
    bmw::addPoly(out, tailCol, 5, kPolyline, kDIn, 1, mir);
    bmw::addPoly(out, tailCol, 5, kPolyline, kLIn, 2, mir);
    bmw::addPoly(out, tailCol, 5, kPolyline, lEx, 2, mir);
}

} // namespace hudterm
} // namespace nbt

#endif
