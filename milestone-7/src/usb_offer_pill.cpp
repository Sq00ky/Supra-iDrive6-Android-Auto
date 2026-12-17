// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "usb_offer_pill.hpp"

#include <math.h>
#include <string.h>

namespace nbt {

namespace {

// The volume pill's colours (volume_pill.cpp), so both popups look the same.
const uint32_t kPanel = pillRgba(18, 22, 27, 0xE6);
const uint32_t kTrack = pillRgba(0x0B, 0x0D, 0x0F, 0xFF);
const uint32_t kIcon = pillRgba(0xE6, 0xED, 0xF3, 0xFF);    // symbols, button and countdown
const uint32_t kInk = pillRgba(0x12, 0x16, 0x1B, 0xFF);     // symbols on the button
const uint32_t kBarFill = pillRgba(0xE6, 0xED, 0xF3, 0xBF);
const uint32_t kKnobSide = pillRgba(0x8E, 0x97, 0x9F, 0xFF);   // the raised knob's side, showing below it

// Reference design: 400x96 (the volume pill's box at scale 1).
const double kRefW = 400.0;
const double kRefH = 96.0;
const double kLight = 2.2;   // stroke of the light symbols
const double kDark = 2.4;    // stroke of the symbols on the button
const double kPi = 3.14159265358979323846;

// top over bottom, straight alpha (as volume_pill.cpp).
uint32_t over(uint32_t top, uint32_t bottom) {
    const int ta = top >> 24, ba = bottom >> 24;
    const int oa = ta + ba * (255 - ta) / 255;
    if (oa == 0) return 0;
    int c[3];
    for (int i = 0; i < 3; ++i) {
        const int t = (top >> (8 * i)) & 0xFF, b = (bottom >> (8 * i)) & 0xFF;
        c[i] = (t * ta + b * ba * (255 - ta) / 255) / oa;
    }
    return pillRgba(c[0], c[1], c[2], oa);
}

uint32_t withAlpha(uint32_t c, double cov) {
    const int a = (int)((c >> 24) * cov + 0.5);
    return (c & 0x00FFFFFFu) | ((uint32_t)a << 24);
}

// One shape in pill pixels; distance() < 0 inside. Strokes carry their half width.
struct Shape {
    enum Kind { kSegment, kArc, kDisc, kRing, kBox, kTriangle } kind;
    double a[8];

    double distance(double x, double y) const {
        switch (kind) {
        case kSegment: {   // a0,a1 -> a2,a3, half width a4
            const double dx = a[2] - a[0], dy = a[3] - a[1];
            const double len2 = dx * dx + dy * dy;
            double t = len2 > 0 ? ((x - a[0]) * dx + (y - a[1]) * dy) / len2 : 0;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            const double ex = x - (a[0] + t * dx), ey = y - (a[1] + t * dy);
            return sqrt(ex * ex + ey * ey) - a[4];
        }
        case kArc: {       // centre a0,a1, radius a2, angles a3..a4 (screen: y down), half width a5
            const double dx = x - a[0], dy = y - a[1];
            const double ang = atan2(dy, dx);
            if (ang >= a[3] && ang <= a[4]) return fabs(sqrt(dx * dx + dy * dy) - a[2]) - a[5];
            double best = 1e9;
            for (int i = 0; i < 2; ++i) {
                const double t = i ? a[4] : a[3];
                const double ex = x - (a[0] + a[2] * cos(t)), ey = y - (a[1] + a[2] * sin(t));
                const double d = sqrt(ex * ex + ey * ey);
                if (d < best) best = d;
            }
            return best - a[5];
        }
        case kDisc: {      // centre a0,a1, radius a2
            const double dx = x - a[0], dy = y - a[1];
            return sqrt(dx * dx + dy * dy) - a[2];
        }
        case kRing: {      // centre a0,a1, radius a2, half width a3
            const double dx = x - a[0], dy = y - a[1];
            return fabs(sqrt(dx * dx + dy * dy) - a[2]) - a[3];
        }
        case kBox: {       // a0,a1 .. a2,a3, corner radius a4
            const double cx = (a[0] + a[2]) / 2, cy = (a[1] + a[3]) / 2;
            const double qx = fabs(x - cx) - ((a[2] - a[0]) / 2 - a[4]);
            const double qy = fabs(y - cy) - ((a[3] - a[1]) / 2 - a[4]);
            const double mx = qx > 0 ? qx : 0, my = qy > 0 ? qy : 0;
            const double inside = qx > qy ? qx : qy;
            return sqrt(mx * mx + my * my) + (inside < 0 ? inside : 0) - a[4];
        }
        case kTriangle: {  // a0..a5: three corners; the largest edge distance is near enough at a 1 px edge
            const double gx = (a[0] + a[2] + a[4]) / 3, gy = (a[1] + a[3] + a[5]) / 3;
            double d = -1e9;
            for (int i = 0; i < 3; ++i) {
                const double x0 = a[2 * i], y0 = a[2 * i + 1];
                const double x1 = a[(2 * i + 2) % 6], y1 = a[(2 * i + 3) % 6];
                double nx = y1 - y0, ny = -(x1 - x0);
                const double n = sqrt(nx * nx + ny * ny);
                if (n <= 0) continue;
                nx /= n;
                ny /= n;
                if ((gx - x0) * nx + (gy - y0) * ny > 0) {   // point the normal away from the middle
                    nx = -nx;
                    ny = -ny;
                }
                const double e = (x - x0) * nx + (y - y0) * ny;
                if (e > d) d = e;
            }
            return d;
        }
        }
        return 1e9;
    }
};

// Shapes from the reference design, scaled into pill pixels.
class Pen {
public:
    Pen(double sx, double sy, double s) : sx_(sx), sy_(sy), s_(s) {}

    Shape segment(double x0, double y0, double x1, double y1, double w) const {
        Shape p;
        p.kind = Shape::kSegment;
        set(p, x(x0), y(y0), x(x1), y(y1), w * s_ / 2);
        return p;
    }
    Shape arc(double cx, double cy, double r, double deg0, double deg1, double w) const {
        Shape p;
        p.kind = Shape::kArc;
        set(p, x(cx), y(cy), r * s_, deg0 * kPi / 180, deg1 * kPi / 180, w * s_ / 2);
        return p;
    }
    Shape disc(double cx, double cy, double r) const {
        Shape p;
        p.kind = Shape::kDisc;
        set(p, x(cx), y(cy), r * s_);
        return p;
    }
    Shape ring(double cx, double cy, double r, double w) const {
        Shape p;
        p.kind = Shape::kRing;
        set(p, x(cx), y(cy), r * s_, w * s_ / 2);
        return p;
    }
    Shape box(double x0, double y0, double x1, double y1, double r) const {
        Shape p;
        p.kind = Shape::kBox;
        set(p, x(x0), y(y0), x(x1), y(y1), r * s_);
        return p;
    }
    Shape triangle(double x0, double y0, double x1, double y1, double x2, double y2) const {
        Shape p;
        p.kind = Shape::kTriangle;
        set(p, x(x0), y(y0), x(x1), y(y1), x(x2), y(y2));
        return p;
    }

private:
    double x(double v) const { return v * sx_; }
    double y(double v) const { return v * sy_; }
    static void set(Shape& p, double v0, double v1 = 0, double v2 = 0, double v3 = 0, double v4 = 0, double v5 = 0) {
        memset(p.a, 0, sizeof(p.a));
        p.a[0] = v0; p.a[1] = v1; p.a[2] = v2; p.a[3] = v3; p.a[4] = v4; p.a[5] = v5;
    }

    double sx_, sy_, s_;
};

// One colour over everything drawn so far, where any of the shapes covers the pixel.
void layer(std::vector<uint32_t>& img, int w, int h, const std::vector<Shape>& shapes, uint32_t colour) {
    for (int py = 0; py < h; ++py) {
        for (int px = 0; px < w; ++px) {
            const double x = px + 0.5, y = py + 0.5;
            double d = 1e9;
            for (size_t i = 0; i < shapes.size(); ++i) {
                const double e = shapes[i].distance(x, y);
                if (e < d) d = e;
            }
            double cov = 0.5 - d;   // a 1 px soft edge
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            uint32_t& dst = img[(size_t)py * w + px];
            dst = over(withAlpha(colour, cov), dst);
        }
    }
}

void rect(PillCanvas& cv, int x0, int y0, int x1, int y1, uint32_t c) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > cv.w) x1 = cv.w;
    if (y1 > cv.h) y1 = cv.h;
    for (int y = y0; y < y1; ++y) {
        uint32_t* row = cv.px + (size_t)y * cv.stride;
        for (int x = x0; x < x1; ++x) row[x] = over(c, row[x]);
    }
}

} // namespace

void UsbOfferArt::build(const PillLayout& L) {
    L_ = L;
    const int w = L.w, h = L.h;
    img_.assign((size_t)w * h, 0);
    const Pen p(w / kRefW, h / kRefH, L.s);
    std::vector<Shape> s;

    // The pill: a 1 px rim, then the panel (volume_pill.cpp's look).
    const double px = 1.0 / L.s;   // one pixel in reference units
    s.push_back(p.box(0, 0, kRefW, kRefH, L.radius / L.s));
    layer(img_, w, h, s, over(pillRgba(255, 255, 255, 0x29), kPanel));
    s.clear();
    s.push_back(p.box(px, px, kRefW - px, kRefH - px, (L.radius - 1) / L.s));
    layer(img_, w, h, s, kPanel);
    s.clear();

    // Wi-Fi: dot and three arcs opening upwards.
    s.push_back(p.disc(80, 61, 2.6));
    s.push_back(p.arc(80, 61, 9, -135, -45, kLight));
    s.push_back(p.arc(80, 61, 18, -135, -45, kLight));
    s.push_back(p.arc(80, 61, 27, -135, -45, kLight));
    // Chevrons, brighter towards USB: the last one with the Wi-Fi symbol, the others fainter.
    s.push_back(p.segment(170, 40, 178, 48, kLight));
    s.push_back(p.segment(178, 48, 170, 56, kLight));
    layer(img_, w, h, s, kIcon);
    s.clear();
    s.push_back(p.segment(154, 40, 162, 48, kLight));
    s.push_back(p.segment(162, 48, 154, 56, kLight));
    layer(img_, w, h, s, withAlpha(kIcon, 0.65));
    s.clear();
    s.push_back(p.segment(138, 40, 146, 48, kLight));
    s.push_back(p.segment(146, 48, 138, 56, kLight));
    layer(img_, w, h, s, withAlpha(kIcon, 0.35));
    s.clear();

    // The button.
    s.push_back(p.box(212, 16, 376, 78, 8));
    layer(img_, w, h, s, kIcon);
    s.clear();

    // On it: the USB symbol (stem, arrow head, round foot, left branch to a disc, right branch to a square) ...
    s.push_back(p.segment(262, 36, 262, 61, kDark));
    s.push_back(p.triangle(262, 29, 267.5, 37.5, 256.5, 37.5));
    s.push_back(p.disc(262, 64, 3.3));
    s.push_back(p.segment(262, 56, 252, 48, kDark));
    s.push_back(p.segment(252, 48, 252, 43.5, kDark));
    s.push_back(p.disc(252, 41, 2.7));
    s.push_back(p.segment(262, 51, 272, 43, kDark));
    s.push_back(p.segment(272, 43, 272, 40, kDark));
    s.push_back(p.box(269.4, 35, 274.6, 40.2, 0));
    layer(img_, w, h, s, kInk);
    s.clear();

    // ... and the iDrive controller from above, level with the USB symbol, in two versions that swap every second so it
    // looks pressed again and again: raised, then pushed in.
    inv_ = img_;
    knob(img_, false);
    knob(inv_, true);

    built_ = true;
}

// The knob: a black disc inside a thin dark ring (the button showing between the two reads as its silver ring), with
// its four tilt chevrons near the edge, light as on the real one.
//   raised:  centred at 330,47 with its grey side showing below it, as a knob standing up from the console;
//   pressed: 3 units lower and 8 % smaller, no side, four short impact lines at its corners.
void UsbOfferArt::knob(std::vector<uint32_t>& img, bool pressed) const {
    const int w = L_.w, h = L_.h;
    const Pen p(w / kRefW, h / kRefH, L_.s);
    const double cx = 330, cy = pressed ? 50 : 47, k = pressed ? 0.92 : 1.0;
    std::vector<Shape> s;
    if (!pressed) {
        s.push_back(p.disc(330, 51.5, 20));
        layer(img, w, h, s, kKnobSide);
        s.clear();
    }
    s.push_back(p.ring(cx, cy, 19 * k, 2.0 * k));
    s.push_back(p.disc(cx, cy, 16.5 * k));
    if (pressed) {
        s.push_back(p.segment(305, 36, 301, 33, 1.8));
        s.push_back(p.segment(355, 36, 359, 33, 1.8));
        s.push_back(p.segment(305, 64, 301, 67, 1.8));
        s.push_back(p.segment(355, 64, 359, 67, 1.8));
    }
    layer(img, w, h, s, kInk);
    s.clear();

    // Chevron corners relative to the centre: up, down, left, right (each tip in the middle).
    static const double kChevron[4][6] = {
        { -3.5, -10, 0, -13.5, 3.5, -10 }, { -3.5, 10, 0, 13.5, 3.5, 10 },
        { -10, -3.5, -13.5, 0, -10, 3.5 }, { 10, -3.5, 13.5, 0, 10, 3.5 } };
    for (int i = 0; i < 4; ++i) {
        const double* c = kChevron[i];
        s.push_back(p.segment(cx + c[0] * k, cy + c[1] * k, cx + c[2] * k, cy + c[3] * k, 1.5 * k));
        s.push_back(p.segment(cx + c[2] * k, cy + c[3] * k, cx + c[4] * k, cy + c[5] * k, 1.5 * k));
    }
    layer(img, w, h, s, kIcon);
}

void UsbOfferArt::paint(PillCanvas& cv, int secondsLeft, int totalSeconds) const {
    pillClear(cv);
    if (!built_) return;
    const PillLayout& L = L_;
    // The knob swaps between its two versions every second: raised on even seconds left (the first, 10), pressed on odd
    // ones. The popup is redrawn once a second anyway, for the countdown.
    const std::vector<uint32_t>& img = (secondsLeft % 2 == 0) ? img_ : inv_;
    for (int y = 0; y < L.h; ++y) {
        const int cy = L.y + y;
        if (cy < 0 || cy >= cv.h) continue;
        for (int x = 0; x < L.w; ++x) {
            const int cx = L.x + x;
            if (cx >= 0 && cx < cv.w) cv.px[(size_t)cy * cv.stride + cx] = img[(size_t)y * L.w + x];
        }
    }

    // Countdown along the bottom: one step per second, empty at the end.
    const double sx = L.w / kRefW, sy = L.h / kRefH;
    const int x0 = L.x + (int)(12 * sx + 0.5), x1 = L.x + (int)(388 * sx + 0.5);
    const int y0 = L.y + (int)(86 * sy + 0.5);
    int bh = (int)(3 * L.s + 0.5);
    if (bh < 2) bh = 2;
    rect(cv, x0, y0, x1, y0 + bh, kTrack);
    if (totalSeconds > 0 && secondsLeft > 0) {
        if (secondsLeft > totalSeconds) secondsLeft = totalSeconds;
        rect(cv, x0, y0, x0 + (x1 - x0) * secondsLeft / totalSeconds, y0 + bh, kBarFill);
    }
}

} // namespace nbt
