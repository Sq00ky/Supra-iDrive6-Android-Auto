// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The cluster media card: what the phone plays, drawn by kombi-player into the map's picture area while no Android
// Auto route is up (iDrive: Settings > Cluster panel > "Media card instead of map", style from Settings > Media card
// style). nbt-aad sends the track data and the album art bytes (the phone's own JPEG/PNG) in a Card packet
// (protocol.hpp); decoding and drawing happen here, in the player process, so a bad image can only take the
// supervised player down, never nbt-aad.
//
// The card fills the map's active area (FittedWidth x ContentHeight, 522 x 313, the same 5:3 the phone's map has):
// the Supra shows it as the map, scaled to 395 x 237 in the middle of its 460 x 237 inset.
//   Style 1 "Minimal": title, artist, album, an orange progress bar and the times.
//   Style 2 "Square art": the album art on the left (a note symbol without art), the same text on the right.
// Latin-1 comes from the built-in font (card_font.hpp); Japanese, Chinese, Korean, Arabic, Hebrew, Cyrillic, Greek,
// Thai... from the head unit's own fonts (card_text.hpp, with Arabic joining and right-to-left order). Characters
// no font has show as '?', emoji as nothing. Drawing only, plus a read-only font open: tests/test_media_card.cpp.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "card_font.hpp"
#include "card_text.hpp"

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_SIMD
#define STBI_NO_THREAD_LOCALS
#define STBI_MAX_DIMENSIONS 2048
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#endif
#include "../../../third_party/stb/stb_image.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace aa_cluster {
namespace card {

// The Supra cluster darkens the left part of the map area towards its tachometer ring (a fade that reaches about
// 90 px into this canvas; HMIEmu IC_MID 006_001_002), and leaves the right, top and bottom alone: the content starts
// at MarginLeft and runs to MarginRight from the right edge.
enum { Width = 522, Height = 313, Margin = 26, MarginLeft = 60, MarginRight = 14, ArtSize = 264, MaxText = 160,
       MaxArtBytes = 600 * 1024 };
enum Style { Minimal = 1, SquareArt = 2 };

struct Info {
    unsigned style;
    unsigned position_ms, duration_ms;
    char title[MaxText], artist[MaxText], album[MaxText];
};

// A canvas over the caller's BGRA rows.
struct Canvas {
    uint8_t* px;
    unsigned stride;   // bytes per row
    void fill(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > Width) x1 = Width;
        if (y1 > Height) y1 = Height;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                uint8_t* p = px + y * stride + x * 4;
                p[0] = b; p[1] = g; p[2] = r; p[3] = 255;
            }
    }
    void blend(int x, int y, unsigned a, uint8_t r, uint8_t g, uint8_t b) {
        if (x < 0 || y < 0 || x >= Width || y >= Height || !a) return;
        uint8_t* p = px + y * stride + x * 4;
        p[0] = uint8_t((p[0] * (255 - a) + b * a) / 255);
        p[1] = uint8_t((p[1] * (255 - a) + g * a) / 255);
        p[2] = uint8_t((p[2] * (255 - a) + r * a) / 255);
        p[3] = 255;
    }
    // A filled rectangle with rounded ends (radius = half the height), anti-aliased at the ends.
    void bar(int x0, int y0, int x1, int y1, uint8_t r, uint8_t g, uint8_t b) {
        const int h = y1 - y0;
        if (x1 - x0 < h) x1 = x0 + h;
        const float rad = h / 2.0f;
        for (int y = y0; y < y1; ++y)
            for (int x = x0; x < x1; ++x) {
                float cx = x + 0.5f, cy = y + 0.5f - y0 - rad, d = 0;
                if (cx < x0 + rad) d = (x0 + rad - cx);
                else if (cx > x1 - rad) d = (cx - (x1 - rad));
                float dist2 = d * d + cy * cy;
                float cov = rad + 0.5f - (dist2 > 0 ? __builtin_sqrtf(dist2) : 0);
                if (cov <= 0) continue;
                blend(x, y, cov >= 1 ? 255 : unsigned(cov * 255), r, g, b);
            }
    }
    void disc(float cx, float cy, float rad, uint8_t r, uint8_t g, uint8_t b) {
        for (int y = int(cy - rad - 1); y <= int(cy + rad + 1); ++y)
            for (int x = int(cx - rad - 1); x <= int(cx + rad + 1); ++x) {
                float dx = x + 0.5f - cx, dy = y + 0.5f - cy;
                float cov = rad + 0.5f - __builtin_sqrtf(dx * dx + dy * dy);
                if (cov > 0) blend(x, y, cov >= 1 ? 255 : unsigned(cov * 255), r, g, b);
            }
    }
};

// UTF-8 to code points (curly quotes and dashes folded to the built-in font's ASCII, broken bytes '?').
inline unsigned next_char(const char*& s) {
    const unsigned char* u = (const unsigned char*)s;
    unsigned c = *u, n = 0;
    if (c < 0x80) { s += 1; return c; }
    if ((c & 0xE0) == 0xC0) { c &= 0x1F; n = 1; }
    else if ((c & 0xF0) == 0xE0) { c &= 0x0F; n = 2; }
    else if ((c & 0xF8) == 0xF0) { c &= 0x07; n = 3; }
    else { s += 1; return '?'; }
    for (unsigned i = 1; i <= n; ++i) {
        if ((u[i] & 0xC0) != 0x80) { s += i; return '?'; }
        c = (c << 6) | (u[i] & 0x3F);
    }
    s += n + 1;
    if (c == 0x2018 || c == 0x2019 || c == 0x2032) return '\'';
    if (c == 0x201C || c == 0x201D) return '"';
    if (c == 0x2013 || c == 0x2014 || c == 0x2212) return '-';
    if (c == 0x2026) return Ellipsis;
    if (c == 0x85 || c > 0x10FFFF) return '?';
    return c;
}

// Zero-width and formatting characters (bidi marks, joiners, variation selectors, BOM): never drawn.
inline bool invisible(unsigned c) {
    return (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) ||
           (c >= 0xFE00 && c <= 0xFE0F) || c == 0xFEFF || c >= 0xE0000;
}
// Emoji and pictographs: no head unit font has them; drawn as nothing rather than '?'.
inline bool pictograph(unsigned c) {
    return (c >= 0x2600 && c <= 0x27BF) || (c >= 0x1F000 && c <= 0x1FAFF) || (c >= 0x2B00 && c <= 0x2BFF);
}

// One line of text as code points: logical order, Arabic joined.
struct Line { unsigned cp[MaxText + 1]; int n; };
inline void decode(const char* s, Line& l) {
    l.n = 0;
    while (*s && l.n < MaxText) {
        const unsigned c = next_char(s);
        if (!invisible(c)) l.cp[l.n++] = c;
    }
    for (int i = 0; i < l.n; ++i)
        if (l.cp[i] >= 0x0600 && l.cp[i] <= 0x06FF) { l.n = shape_arabic(l.cp, l.n); break; }
}

inline bool bold_font(const Font& f) { return &f == &kBold34 || &f == &kBold28; }

inline GlyphView glyph_for(const Font& f, unsigned c) {
    GlyphView g;
    int i = glyph_index(c);
    if (i < 0 && c >= 0x100 && fallback().glyph(f, bold_font(f), c, g)) return g;
    if (i < 0 && pictograph(c)) { memset(&g, 0, sizeof(g)); return g; }
    if (i < 0) i = glyph_index('?');
    const Glyph& gl = f.glyphs[i];
    g.alpha = f.alpha + gl.offset; g.w = gl.w; g.h = gl.h; g.x = gl.x; g.y = gl.y; g.advance = gl.advance;
    return g;
}

inline int char_width(const Font& f, unsigned c) {
    if (c == Ellipsis) return 3 * char_width(f, '.');
    return glyph_for(f, c).advance;
}

inline int draw_char(Canvas& cv, const Font& f, int x, int baseline, unsigned c, uint8_t r, uint8_t g, uint8_t b) {
    if (c == Ellipsis) {
        int w = 0;
        for (int k = 0; k < 3; ++k) w += draw_char(cv, f, x + w, baseline, '.', r, g, b);
        return w;
    }
    const GlyphView gl = glyph_for(f, c);
    if (gl.alpha)
        for (int yy = 0; yy < gl.h; ++yy)
            for (int xx = 0; xx < gl.w; ++xx)
                cv.blend(x + gl.x + xx, baseline + gl.y + yy, gl.alpha[yy * gl.w + xx], r, g, b);
    return gl.advance;
}

inline int line_width(const Font& f, const unsigned* cp, int n) {
    int w = 0;
    for (int i = 0; i < n; ++i) w += char_width(f, cp[i]);
    return w;
}

inline int text_width(const Font& f, const char* s) {
    Line l;
    decode(s, l);
    return line_width(f, l.cp, l.n);
}

// One line of code points (logical order), cut with "..." to fit max_w, then drawn in display order: left-aligned,
// or right-aligned when it is a right-to-left line. Returns the drawn width.
inline int draw_points(Canvas& cv, const Font& f, int x, int top, int max_w, Line& l, uint8_t r, uint8_t g, uint8_t b) {
    const bool rtl = rtl_line(l.cp, l.n);
    if (line_width(f, l.cp, l.n) > max_w) {
        const int dots = char_width(f, Ellipsis);
        int w = 0, k = 0;
        while (k < l.n && w + char_width(f, l.cp[k]) + dots <= max_w) w += char_width(f, l.cp[k++]);
        while (k > 0 && l.cp[k - 1] == ' ') --k;
        l.n = k;
        l.cp[l.n++] = Ellipsis;
    }
    visual_order(l.cp, l.n);
    const int width = line_width(f, l.cp, l.n);
    const int baseline = top + f.ascent;
    int cx = rtl && width < max_w ? x + max_w - width : x;
    for (int i = 0; i < l.n; ++i) cx += draw_char(cv, f, cx, baseline, l.cp[i], r, g, b);
    return width;
}

// One line, cut with "..." to fit max_w. Returns the drawn width.
inline int draw_line(Canvas& cv, const Font& f, int x, int top, int max_w, const char* s, uint8_t r, uint8_t g,
                     uint8_t b) {
    Line l;
    decode(s, l);
    return draw_points(cv, f, x, top, max_w, l, r, g, b);
}

// Up to two lines, broken at a space where possible (anywhere in text without spaces, e.g. Japanese); the second
// is cut with "...". Returns the lines used.
inline int draw_two_lines(Canvas& cv, const Font& f, int x, int top, int max_w, const char* s, uint8_t r, uint8_t g,
                          uint8_t b) {
    Line l;
    decode(s, l);
    if (line_width(f, l.cp, l.n) <= max_w) { draw_points(cv, f, x, top, max_w, l, r, g, b); return 1; }
    int brk = -1, w = 0, i = 0;
    for (; i < l.n; ++i) {
        if (l.cp[i] == ' ') brk = i;
        w += char_width(f, l.cp[i]);
        if (w > max_w) { if (brk <= 0) brk = i > 0 ? i : 1; break; }
    }
    Line a, b2;
    a.n = brk;
    memcpy(a.cp, l.cp, sizeof(unsigned) * size_t(a.n));
    int k = brk;
    while (k < l.n && l.cp[k] == ' ') ++k;
    b2.n = l.n - k;
    memcpy(b2.cp, l.cp + k, sizeof(unsigned) * size_t(b2.n));
    draw_points(cv, f, x, top, max_w, a, r, g, b);
    draw_points(cv, f, x, top + f.line, max_w, b2, r, g, b);
    return 2;
}

inline void format_time(char* out, unsigned ms) {
    unsigned s = ms / 1000;
    if (s >= 3600) {
        out[0] = 0;
        unsigned h = s / 3600, m = (s / 60) % 60, sec = s % 60;
        // h:mm:ss
        char* p = out;
        if (h >= 10) *p++ = char('0' + (h / 10) % 10);
        *p++ = char('0' + h % 10); *p++ = ':';
        *p++ = char('0' + m / 10); *p++ = char('0' + m % 10); *p++ = ':';
        *p++ = char('0' + sec / 10); *p++ = char('0' + sec % 10); *p = 0;
        return;
    }
    unsigned m = s / 60, sec = s % 60;
    char* p = out;
    if (m >= 10) *p++ = char('0' + m / 10);
    *p++ = char('0' + m % 10); *p++ = ':';
    *p++ = char('0' + sec / 10); *p++ = char('0' + sec % 10); *p = 0;
}

// The album art, decoded and cut to an ArtSize square (centre crop, area-averaged), RGB.
struct Art {
    bool valid;
    uint32_t id;
    uint8_t rgb[ArtSize * ArtSize * 3];
    Art() : valid(false), id(0) {}

    // False (and no art) when the bytes are not a JPEG/PNG the decoder takes.
    bool load(const uint8_t* bytes, unsigned size, uint32_t art_id) {
        valid = false;
        id = art_id;
        if (!bytes || size < 8 || size > MaxArtBytes) return false;
        int w = 0, h = 0, comp = 0;
        unsigned char* img = stbi_load_from_memory(bytes, int(size), &w, &h, &comp, 3);
        if (!img) return false;
        const int side = w < h ? w : h;
        const int ox = (w - side) / 2, oy = (h - side) / 2;
        for (int ty = 0; ty < ArtSize; ++ty) {
            int sy0 = oy + ty * side / ArtSize, sy1 = oy + (ty + 1) * side / ArtSize;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            for (int tx = 0; tx < ArtSize; ++tx) {
                int sx0 = ox + tx * side / ArtSize, sx1 = ox + (tx + 1) * side / ArtSize;
                if (sx1 <= sx0) sx1 = sx0 + 1;
                unsigned sum[3] = {0, 0, 0}, n = 0;
                for (int y = sy0; y < sy1; ++y)
                    for (int x = sx0; x < sx1; ++x) {
                        const unsigned char* p = img + (y * w + x) * 3;
                        sum[0] += p[0]; sum[1] += p[1]; sum[2] += p[2]; ++n;
                    }
                uint8_t* d = rgb + (ty * ArtSize + tx) * 3;
                d[0] = uint8_t(sum[0] / n); d[1] = uint8_t(sum[1] / n); d[2] = uint8_t(sum[2] / n);
            }
        }
        stbi_image_free(img);
        valid = true;
        return true;
    }
    void clear() { valid = false; id = 0; }
};

// The card into Width x Height BGRA rows at px (stride bytes per row).
inline void render(const Info& info, const Art* art, uint8_t* px, unsigned stride) {
    Canvas cv = {px, stride};
    cv.fill(0, 0, Width, Height, 0, 0, 0);
    const uint8_t orange[3] = {255, 90, 0};
    char now[16], total[16];
    unsigned pos = info.position_ms, dur = info.duration_ms;
    if (dur && pos > dur) pos = dur;
    format_time(now, pos);
    format_time(total, dur);
    const char* title = info.title[0] ? info.title : "Unknown title";
    if (info.style == SquareArt) {
        const int n = ArtSize, ax = MarginLeft, ay = (Height - n) / 2;
        const int radius = 10;
        if (art && art->valid) {
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x) {
                    // rounded corners: skip pixels outside the corner circles (soft edge)
                    int cx = x < radius ? radius - x : x >= n - radius ? x - (n - radius - 1) : 0;
                    int cy = y < radius ? radius - y : y >= n - radius ? y - (n - radius - 1) : 0;
                    unsigned a = 255;
                    if (cx && cy) {
                        float d = __builtin_sqrtf(float(cx * cx + cy * cy)) - radius;
                        if (d >= 0.5f) continue;
                        if (d > -0.5f) a = unsigned((0.5f - d) * 255);
                    }
                    const uint8_t* s = art->rgb + (y * ArtSize + x) * 3;
                    cv.blend(ax + x, ay + y, a, s[0], s[1], s[2]);
                }
        } else {
            cv.fill(ax, ay, ax + n, ay + n, 48, 48, 52);
            // a simple note: two heads, two stems, a beam
            cv.disc(ax + n * 0.36f, ay + n * 0.68f, n * 0.085f, 150, 150, 155);
            cv.disc(ax + n * 0.66f, ay + n * 0.62f, n * 0.085f, 150, 150, 155);
            cv.fill(int(ax + n * 0.42f), int(ay + n * 0.30f), int(ax + n * 0.445f), int(ay + n * 0.68f), 150, 150, 155);
            cv.fill(int(ax + n * 0.72f), int(ay + n * 0.24f), int(ax + n * 0.745f), int(ay + n * 0.62f), 150, 150, 155);
            // the beam, rising from the left stem to the right one
            for (int bx = int(ax + n * 0.42f); bx < int(ax + n * 0.745f); ++bx) {
                const float t = (bx - (ax + n * 0.42f)) / (n * 0.325f);
                const int top = int(ay + n * 0.30f - t * n * 0.06f);
                cv.fill(bx, top, bx + 1, top + int(n * 0.06f), 150, 150, 155);
            }
        }
        const int tx = ax + n + 16, tw = Width - MarginRight - tx;
        int y = ay + 6;
        const int lines = draw_two_lines(cv, kBold28, tx, y, tw, title, 255, 255, 255);
        y += lines * kBold28.line + 6;
        if (info.artist[0]) { draw_line(cv, kRegular22, tx, y, tw, info.artist, 205, 205, 205); y += kRegular22.line + 4; }
        if (info.album[0]) draw_line(cv, kRegular17, tx, y, tw, info.album, 145, 145, 145);
        const int by = ay + n - 30;
        cv.bar(tx, by, tx + tw, by + 6, 80, 80, 80);
        if (dur) cv.bar(tx, by, tx + int((long long)tw * pos / dur), by + 6, orange[0], orange[1], orange[2]);
        draw_line(cv, kRegular17, tx, by + 12, tw, now, 175, 175, 175);
        if (dur) draw_line(cv, kRegular17, tx + tw - text_width(kRegular17, total), by + 12, tw, total, 175, 175, 175);
        return;
    }
    // Minimal
    const int x = MarginLeft, w = Width - MarginLeft - MarginRight;
    int y = Margin + 22;
    const int lines = draw_two_lines(cv, kBold34, x, y, w, title, 255, 255, 255);
    y += lines * kBold34.line + 8;
    if (info.artist[0]) { draw_line(cv, kRegular22, x, y, w, info.artist, 205, 205, 205); y += kRegular22.line + 6; }
    if (info.album[0] && lines == 1) draw_line(cv, kRegular17, x, y, w, info.album, 145, 145, 145);
    const int by = Height - Margin - 34;
    cv.bar(x, by, x + w, by + 6, 80, 80, 80);
    if (dur) cv.bar(x, by, x + int((long long)w * pos / dur), by + 6, orange[0], orange[1], orange[2]);
    draw_line(cv, kRegular17, x, by + 12, w, now, 175, 175, 175);
    if (dur) draw_line(cv, kRegular17, x + w - text_width(kRegular17, total), by + 12, w, total, 175, 175, 175);
}

} // namespace card
} // namespace aa_cluster
