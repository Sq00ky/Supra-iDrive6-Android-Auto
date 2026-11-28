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

} // namespace hudterm
} // namespace nbt

#endif
