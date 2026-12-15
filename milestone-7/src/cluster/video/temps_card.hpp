// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The temperatures page: engine oil, coolant and outside temperature, drawn by kombi-player into the map's picture
// area (the media card's 522 x 313 canvas, media_card.hpp) while iDrive: Settings > Cluster panel > "Temperatures
// instead of map" is ticked. It takes the picture from the map and from the media card, route or not. nbt-aad sends
// the values (car/engine_temps.hpp) in a Temps packet (protocol.hpp), about once a second.
//
// One row per value: the name, a bar over the value's usual range, and the value in large figures on the right.
// Colour says where it stands: blue = cold (oil under 70 C, coolant under 60 C, outside 3 C or less: ice possible),
// white = normal, orange = hot (oil from 130 C, coolant from 115 C), red = very hot (oil from 140 C, coolant from
// 120 C). "--" = no value from the car (not yet, or none for 15 s). Thresholds work in C whatever unit is shown.
// Drawing only: tests/test_temps_card.cpp.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "media_card.hpp"

namespace aa_cluster {
namespace temps {

using card::Canvas;
using card::Width;
using card::Height;
using card::MarginLeft;
using card::MarginRight;

const int16_t None = -32768;   // = nbt::car::kTempNone

struct Info {
    bool fahrenheit;
    int16_t oil, coolant, outside;   // tenths of C, None = no value
};

// Whole degrees, half away from zero (same as nbt::car::displayDegrees; the player does not link daemon headers).
inline int degrees(int tenths_c, bool fahrenheit) {
    long t = tenths_c;
    if (fahrenheit) {
        const long x = t * 18;
        t = (x >= 0 ? (x + 5) / 10 : -((-x + 5) / 10)) + 320;
    }
    return int(t >= 0 ? (t + 5) / 10 : -((-t + 5) / 10));
}

struct Scale { int lo, hi, cold, hot, critical; };   // tenths of C; cold: below (outside: at or below)
const Scale kOil = {400, 1500, 700, 1300, 1400};
const Scale kCoolant = {400, 1300, 600, 1150, 1200};
const Scale kOutside = {-200, 450, 30, 32767, 32767};

enum Tone { Unknown, Cold, Normal, Hot, Critical };
inline Tone tone(const Scale& s, int v, bool outside) {
    if (v == None) return Unknown;
    if (outside ? v <= s.cold : v < s.cold) return Cold;
    if (v >= s.critical) return Critical;
    if (v >= s.hot) return Hot;
    return Normal;
}
struct Rgb { uint8_t r, g, b; };
inline Rgb value_colour(Tone t) {
    static const Rgb c[] = {{105, 105, 112}, {90, 170, 255}, {242, 242, 245}, {255, 90, 0}, {235, 45, 45}};
    return c[t];
}
inline Rgb bar_colour(Tone t) {
    static const Rgb c[] = {{105, 105, 112}, {90, 170, 255}, {185, 190, 200}, {255, 90, 0}, {235, 45, 45}};
    return c[t];
}

// A glyph of a built-in font drawn larger (bilinear over its alpha). Returns the advance in pixels.
inline float draw_char_scaled(Canvas& cv, const card::Font& f, float x, int baseline, unsigned c, float s, Rgb col) {
    const card::GlyphView gl = card::glyph_for(f, c);
    if (gl.alpha && gl.w > 0 && gl.h > 0) {
        const int ox = int(x + gl.x * s + 0.5f), oy = int(baseline + gl.y * s + 0.5f);
        const int w = int(gl.w * s) + 1, h = int(gl.h * s) + 1;
        for (int dy = 0; dy < h; ++dy)
            for (int dx = 0; dx < w; ++dx) {
                const float sx = (dx + 0.5f) / s - 0.5f, sy = (dy + 0.5f) / s - 0.5f;
                const int x0 = int(sx + 1.0f) - 1, y0 = int(sy + 1.0f) - 1;
                const float fx = sx - x0, fy = sy - y0;
                float a = 0;
                for (int k = 0; k < 4; ++k) {
                    const int xx = x0 + (k & 1), yy = y0 + (k >> 1);
                    if (xx < 0 || yy < 0 || xx >= gl.w || yy >= gl.h) continue;
                    const float wgt = ((k & 1) ? fx : 1 - fx) * ((k >> 1) ? fy : 1 - fy);
                    a += wgt * gl.alpha[yy * gl.w + xx];
                }
                if (a >= 1) cv.blend(ox + dx, oy + dy, a > 255 ? 255u : unsigned(a), col.r, col.g, col.b);
            }
    }
    return gl.advance * s;
}

// The value as code points: "-12" + degree sign, or "--".
inline int value_points(int v, bool fahrenheit, unsigned* cp) {
    if (v == None) { cp[0] = '-'; cp[1] = '-'; return 2; }
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", degrees(v, fahrenheit));
    int n = 0;
    for (const char* p = buf; *p && n < 12; ++p) cp[n++] = (unsigned char)*p;
    cp[n++] = 0xB0;
    return n;
}

const float ValueScale = 1.5f;
inline float value_width(const unsigned* cp, int n) {
    float w = 0;
    for (int i = 0; i < n; ++i) w += card::glyph_for(card::kBold34, cp[i]).advance * ValueScale;
    return w;
}

// Layout (canvas pixels): header line, a rule, then three rows of RowHeight.
enum { HeaderTop = 22, RuleY = 54, FirstRow = 70, RowHeight = 80, BarLeft = MarginLeft, BarRight = 318, BarTop = 40,
       BarHeight = 8, ValueRight = Width - MarginRight };

inline void draw_row(Canvas& cv, int top, const char* label, int v, const Scale& s, bool outside, bool fahrenheit) {
    const Tone t = tone(s, v, outside);
    card::draw_line(cv, card::kRegular22, MarginLeft, top + 2, BarRight - MarginLeft, label, 200, 200, 206);
    // the bar: its usual range, a notch where "hot" starts, the value filled in
    const int by = top + BarTop;
    cv.bar(BarLeft, by, BarRight, by + BarHeight, 46, 46, 52);
    if (s.hot < s.hi) {
        const int nx = BarLeft + (BarRight - BarLeft) * (s.hot - s.lo) / (s.hi - s.lo);
        cv.fill(nx - 1, by - 4, nx + 1, by + BarHeight + 4, 92, 92, 100);
    }
    if (v != None) {
        int fill = v <= s.lo ? 0 : v >= s.hi ? 1000 : (v - s.lo) * 1000 / (s.hi - s.lo);
        const int x1 = BarLeft + (BarRight - BarLeft) * fill / 1000;
        const Rgb c = bar_colour(t);
        cv.bar(BarLeft, by, x1 < BarLeft + BarHeight ? BarLeft + BarHeight : x1, by + BarHeight, c.r, c.g, c.b);
    }
    // the value, right-aligned, its baseline level with the bar's bottom
    unsigned cp[16];
    const int n = value_points(v, fahrenheit, cp);
    float x = ValueRight - value_width(cp, n);
    const Rgb vc = value_colour(t);
    for (int i = 0; i < n; ++i) x += draw_char_scaled(cv, card::kBold34, x, by + BarHeight, cp[i], ValueScale, vc);
}

// The page into Width x Height BGRA rows at px (stride bytes per row).
inline void render(const Info& info, uint8_t* px, unsigned stride) {
    Canvas cv = {px, stride};
    cv.fill(0, 0, Width, Height, 0, 0, 0);
    // header: TEMPERATURES, spaced out, and the unit on the right in orange
    int x = MarginLeft;
    for (const char* p = "TEMPERATURES"; *p; ++p)
        x += card::draw_char(cv, card::kRegular17, x, HeaderTop + card::kRegular17.ascent, (unsigned char)*p, 150, 150,
                             158) + 2;
    const char* unit = info.fahrenheit ? "\xC2\xB0" "F" : "\xC2\xB0" "C";
    card::draw_line(cv, card::kBold28, ValueRight - card::text_width(card::kBold28, unit), HeaderTop - 6, 80, unit, 255,
                    90, 0);
    cv.fill(MarginLeft, RuleY, ValueRight, RuleY + 1, 58, 58, 66);
    draw_row(cv, FirstRow, "Oil", info.oil, kOil, false, info.fahrenheit);
    draw_row(cv, FirstRow + RowHeight, "Coolant", info.coolant, kCoolant, false, info.fahrenheit);
    draw_row(cv, FirstRow + 2 * RowHeight, "Outside", info.outside, kOutside, true, info.fahrenheit);
}

} // namespace temps
} // namespace aa_cluster
