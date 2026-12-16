// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// MINI digital cluster (6WB, F60): the factory navigation's own drawing recipes, element for element, read from the
// cluster's answers in two drive captures (2026-12-09, test_controls -r -k 8200) and the roundabout copy that showed
// identical on the car (hudprobe prova colori v3, 2026-12-09). Panel 1, picture buffers 5/6, route overlay 7/8,
// coordinates in the panel's 120 x 72 area. Colours (MINI table, car-checked): 2 green, 3 grey, 4 white (the picture's
// fill), 6 white, 9 black, 10 transparent. Lines take ImageSetLineColor (ringL on the car), polygons the fill colour.
//
// What Android Auto cannot give and the factory draws, and what is done instead:
//   - the far arrow turns towards the maneuver point: Android Auto sends no bearing, so it stays straight;
//   - the roads around a junction come from the factory map: only the road in and the road out are drawn;
//   - turn angles: slight 45, normal 90, sharp 135 degrees (Android Auto sends the kind of turn, not the angle);
//   - the route line width at junctions is not in the captures (the cluster does not answer ImageSetLineWidth there):
//     5, the width the factory roundabout's route uses.
#ifndef CLUSTER_MINI_OEM_HPP
#define CLUSTER_MINI_OEM_HPP

#include "cluster/hudterm.hpp"
#include "cluster/hudterm_shapes.hpp"   // ShapeSpec, isin/icos/mulTrig

#include <stdint.h>
#include <vector>

namespace nbt {
namespace hudterm {
namespace minioem {

enum { kGreen = 2, kGrey = 3, kWhiteFill = 4, kWhite = 6, kBlack = 9, kClear = 10 };
enum { kCx = 60, kCy = 36 };                 // the maneuver point of every factory near view

struct El {
    uint8_t kind;      // kPolygon (fill colour) or kPolyline (line colour; one point = a dot of the line width)
    uint8_t colour;
    uint8_t width;     // lines only
    std::vector<Point> pts;
};
typedef std::vector<El> Pic;

inline Point pt(int x, int y) { Point p = {(int16_t)x, (int16_t)y}; return p; }

inline void poly(Pic& out, uint8_t colour, const int* xy, int n) {
    El e; e.kind = kPolygon; e.colour = colour; e.width = 0;
    for (int i = 0; i < n; ++i) e.pts.push_back(pt(xy[2 * i], xy[2 * i + 1]));
    out.push_back(e);
}
inline void line(Pic& out, uint8_t colour, uint8_t width, const std::vector<Point>& pts) {
    El e; e.kind = kPolyline; e.colour = colour; e.width = width; e.pts = pts;
    out.push_back(e);
}
inline void dot(Pic& out, uint8_t colour, uint8_t width, int x, int y) {
    std::vector<Point> p(1, pt(x, y));
    line(out, colour, width, p);
}
inline void mirror(Pic& p) {                 // left <-> right about x = 60, as the factory's own left/right icons are
    for (size_t i = 0; i < p.size(); ++i)
        for (size_t k = 0; k < p[i].pts.size(); ++k) p[i].pts[k].x = (int16_t)(120 - p[i].pts[k].x);
}

// ---- far view: the straight hollow arrow (capture 09/12 t=264.583, buffer 5) and the maneuver's small icon on top ----
enum Icon { kIconNone, kIconSlightRight, kIconSlightLeft, kIconRight, kIconLeft, kIconRoundabout };

inline void farArrow(Pic& out) {
    static const int outer[] = {52, 68, 52, 40, 43, 40, 59, 24, 75, 40, 66, 40, 66, 68};
    static const int inner[] = {55, 70, 55, 37, 50, 37, 59, 28, 68, 37, 63, 37, 63, 70};
    poly(out, kWhiteFill, outer, 7);
    poly(out, kClear, inner, 7);
}

inline void icon(Pic& out, Icon i) {
    if (i == kIconSlightRight || i == kIconSlightLeft) {          // capture 09/12 t=264.6
        Pic p;
        static const int stem[] = {62, 11, 62, 19, 58, 19, 58, 11};
        static const int head[] = {58, 10, 63, 5, 60, 2, 70, 1, 69, 11, 66, 8, 62, 12};
        poly(p, kWhiteFill, stem, 4);
        dot(p, kWhiteFill, 3, 60, 11);
        poly(p, kWhiteFill, head, 7);
        if (i == kIconSlightLeft) mirror(p);
        out.insert(out.end(), p.begin(), p.end());
    } else if (i == kIconRight) {                                  // capture 09/12 return t=98.0
        static const int stem[] = {62, 7, 62, 19, 58, 19, 58, 7};
        static const int head[] = {60, 5, 68, 5, 68, 1, 76, 7, 68, 13, 68, 9, 60, 9};
        poly(out, kWhiteFill, stem, 4);
        poly(out, kWhiteFill, head, 7);
        dot(out, kWhiteFill, 3, 60, 7);
    } else if (i == kIconLeft) {                                   // capture 09/12 return t=60.9
        static const int stem[] = {58, 7, 58, 19, 62, 19, 62, 7};
        static const int head[] = {60, 5, 52, 5, 52, 1, 44, 7, 52, 13, 52, 9, 60, 9};
        poly(out, kWhiteFill, stem, 4);
        poly(out, kWhiteFill, head, 7);
        dot(out, kWhiteFill, 3, 60, 7);
    } else if (i == kIconRoundabout) {                             // capture 09/12 t=342.0
        static const int c1[] = {60, 11, 58, 17, 58, 19, 52, 16};
        static const int c2[] = {60, 11, 68, 16, 68, 11, 66, 11};
        static const int c3[] = {60, 11, 57, 6, 56, 5, 60, 1};
        static const int h1[] = {57, 4, 61, 7, 61, 1, 57, 4};
        static const int h2[] = {56, 18, 56, 13, 51, 16, 56, 18};
        static const int h3[] = {68, 12, 63, 14, 68, 17, 68, 12};
        dot(out, kWhite, 15, 60, 11);
        dot(out, kClear, 11, 60, 11);
        poly(out, kClear, c1, 4);
        poly(out, kClear, c2, 4);
        poly(out, kClear, c3, 4);
        poly(out, kWhiteFill, h1, 4);
        poly(out, kWhiteFill, h2, 4);
        poly(out, kWhiteFill, h3, 4);
    }
}

// The icon for a maneuver: the factory's own four; a sharp turn takes the plain turn's (no sharp icon was captured).
inline Icon iconFor(const ShapeSpec& s) {
    if (s.kind == kShapeRoundabout) return kIconRoundabout;
    if (s.kind != kShapeArrow || s.angle == 0) return kIconNone;
    const int a = s.angle < 0 ? -s.angle : s.angle;
    if (a < 70) return s.angle > 0 ? kIconSlightRight : kIconSlightLeft;
    return s.angle > 0 ? kIconRight : kIconLeft;
}

inline void farView(const ShapeSpec& s, Pic& out) {
    farArrow(out);
    icon(out, iconFor(s));
}

// ---- near view, a turn: roads green-edged (line width 10) and grey (6), the route white (capture 09/12 return
// t=222.9 and 249.6): roads into buffer 5/6, route into 7/8 ----
inline Point along(int deg, int r, int cx = kCx, int cy = kCy) {   // deg 0 straight on (up), + right
    return pt(cx + mulTrig(r, isin(deg)), cy - mulTrig(r, icos(deg)));
}

inline void nearTurn(int angle, Pic& roads, Pic& route) {
    std::vector<Point> in, out;
    in.push_back(pt(kCx, 82));
    in.push_back(pt(kCx, kCy));
    out.push_back(pt(kCx, kCy));
    out.push_back(along(angle, 90));
    const uint8_t colour[2] = {kGreen, kGrey}, width[2] = {10, 6};
    for (int k = 0; k < 2; ++k) {                       // all the green edges first, then the grey, as the factory
        dot(roads, colour[k], width[k], kCx, kCy);
        line(roads, colour[k], width[k], in);
        line(roads, colour[k], width[k], out);
    }
    std::vector<Point> r;
    r.push_back(pt(kCx, 82));
    r.push_back(pt(kCx, kCy));
    r.push_back(along(angle, 15));
    line(route, kWhite, 5, r);
    const Point b = along(angle, 16), apex = along(angle, 28);
    const Point b1 = along(angle + 90, 7, b.x, b.y), b2 = along(angle - 90, 7, b.x, b.y);
    const int head[] = {apex.x, apex.y, b1.x, b1.y, b2.x, b2.y, apex.x, apex.y};
    poly(route, kWhite, head, 4);
    dot(route, kWhite, 6, kCx, kCy - 1);                // the factory's ring dot: 6 white, then 4 transparent
    dot(route, kClear, 4, kCx, kCy - 1);
}

// ---- near view, a roundabout: the factory recipe (capture 03/11, car copy 09/12), the exit at Android Auto's angle.
// exitDeg: degrees from the entry (bottom) to the exit in the direction of travel; clockwise = left-hand traffic ----
inline Point ringAt(int deg, int r, bool clockwise) {   // 0 bottom, 90 right (anticlockwise travel), 180 top
    const int d = clockwise ? -deg : deg;
    return pt(kCx + mulTrig(r, isin(d)), kCy - 1 + mulTrig(r, icos(d)));
}

inline void nearRoundabout(int exitDeg, bool clockwise, Pic& roads, Pic& route) {
    if (exitDeg <= 0 || exitDeg > 360) exitDeg = 180;
    std::vector<Point> in, out;
    in.push_back(ringAt(0, 17, clockwise));
    in.push_back(ringAt(0, 36, clockwise));
    out.push_back(ringAt(exitDeg, 17, clockwise));
    out.push_back(ringAt(exitDeg, 36, clockwise));
    dot(roads, kGreen, 44, kCx, kCy - 1);
    line(roads, kGreen, 11, in);
    line(roads, kGrey, 7, in);
    line(roads, kGreen, 11, out);
    line(roads, kGrey, 7, out);
    dot(roads, kGrey, 40, kCx, kCy - 1);
    dot(roads, kGreen, 26, kCx, kCy - 1);
    dot(roads, kBlack, 22, kCx, kCy - 1);
    // route: head (apex r 33, base r 25, 12 wide), ring 38 white with 28 transparent, the part not driven masked
    const Point apex = ringAt(exitDeg, 33, clockwise), base = ringAt(exitDeg, 25, clockwise);
    const int d = clockwise ? -exitDeg : exitDeg;
    const Point b1 = pt(base.x + mulTrig(6, icos(d)), base.y + mulTrig(6, isin(d)));
    const Point b2 = pt(base.x - mulTrig(6, icos(d)), base.y - mulTrig(6, isin(d)));
    const int head[] = {apex.x, apex.y, b1.x, b1.y, b2.x, b2.y, apex.x, apex.y};
    poly(route, kWhite, head, 4);
    dot(route, kWhite, 38, kCx, kCy - 1);
    dot(route, kClear, 28, kCx, kCy - 1);
    El mask; mask.kind = kPolygon; mask.colour = kClear; mask.width = 0;
    mask.pts.push_back(pt(kCx, kCy - 1));
    for (int k = 0; k <= 8; ++k) mask.pts.push_back(ringAt(exitDeg + (360 - exitDeg) * k / 8, 22, clockwise));
    route.push_back(mask);
    dot(route, kWhite, 5, in[0].x, in[0].y);
    dot(route, kWhite, 5, out[0].x, out[0].y);
    std::vector<Point> ri, ro;
    ri.push_back(in[0]);
    ri.push_back(pt(kCx, 72));
    ro.push_back(out[0]);
    ro.push_back(ringAt(exitDeg, 27, clockwise));
    line(route, kWhite, 5, ri);
    line(route, kWhite, 5, ro);
}

// Which maneuvers have a near view: turns (arrows with an angle) and roundabouts. Straight on, u-turns, the
// destination and motorway ramps/forks keep the far view (no factory near view of ours for them yet).
inline bool hasNearView(const ShapeSpec& s) {
    if (s.kind == kShapeRoundabout) return true;
    if (s.kind != kShapeArrow || s.angle == 0) return false;
    if (s.stub != kNoStub) return false;              // off ramp / fork
    const int g = kombinav::kombiDirection(s.aa_type);
    if (g == 25 || g == 26 || g == 32 || g == 33) return false;   // on ramp, merge
    return true;
}

// The factory switches to the near view at 200 m before a turn and 400-450 m before a roundabout (captures 09/12).
inline double nearMetres(const ShapeSpec& s) { return s.kind == kShapeRoundabout ? 400.0 : 200.0; }

} // namespace minioem
} // namespace hudterm
} // namespace nbt

#endif
