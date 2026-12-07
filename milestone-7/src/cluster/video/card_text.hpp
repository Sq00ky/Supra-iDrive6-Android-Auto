// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Text beyond Latin-1 for the cluster media card (media_card.hpp): Japanese, Chinese, Korean, Arabic, Persian, Hebrew,
// Greek, Cyrillic, Thai, Devanagari... The built-in card font (card_font.hpp) only has Latin-1; every other character
// is drawn from the head unit's own TrueType fonts, opened read-only (mmap) the first time such a character shows up
// and rasterised with stb_truetype into a small glyph cache. Nothing is shipped or written: when a font is missing the
// characters it would have covered show as '?' like before.
//
// Arabic letters are joined (initial / medial / final forms from Unicode's presentation forms, lam-alef ligatures),
// and right-to-left text is put in display order with a small bidi pass: an RTL line is laid out right-aligned, its
// numbers and Latin words keep their own left-to-right order, and a cut line ends with "..." on its logical end.
// NBT_CARD_FONTS (':'-separated paths) is tried before the built-in list. Pure memory work after the open;
// tests/test_media_card.cpp covers shaping, ordering and drawing with the fonts from the 18-03 dump.
#pragma once
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "card_font.hpp"

#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-but-set-variable"
#pragma GCC diagnostic ignored "-Wcast-qual"
#endif
#include "../../../third_party/stb/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace aa_cluster {
namespace card {

enum { Ellipsis = 0x85 };   // our "..." marker inside a code point line (drawn as three built-in dots)

struct GlyphView { const uint8_t* alpha; int w, h, x, y, advance; };

// The head unit's fonts, in the order they are asked for a character. BMW's own face first (Arabic, Hebrew, Thai,
// Devanagari, Greek, Cyrillic in the iDrive look), then the connectivity stack's set (Arial for the same scripts,
// WenQuanYi Micro Hei for Chinese / Japanese / Korean, M+ for Japanese, Garuda for Thai, Lohit for Devanagari).
static const char* const kFallbackFonts[] = {
    "/opt/hmi/ID5/data/ro/common/font/BMWTARG.ttf",
    "/opt/conn/data/fonts/font_repository/Arial.ttf",
    "/opt/conn/data/fonts/font_repository/wqy-microhei.ttc",
    "/opt/conn/data/fonts/font_repository/mplus-1m-regular.ttf",
    "/opt/conn/data/fonts/font_repository/Garuda.ttf",
    "/opt/conn/data/fonts/font_repository/Lohit-Devanagari.ttf",
};

class Fallback {
    enum { MaxFaces = 10, CacheSize = 192 };
    struct Face { stbtt_fontinfo info; const uint8_t* data; size_t size; int ascent; char path[128]; };
    struct Entry { unsigned cp; uint8_t key; uint8_t* alpha; int w, h, x, y, advance; unsigned used; };
    Face faces_[MaxFaces];
    int nfaces_;
    bool opened_;
    Entry cache_[CacheSize];
    unsigned tick_;

    bool open_face(const char* path) {
        if (nfaces_ >= MaxFaces || !path || !*path) return false;
        for (int i = 0; i < nfaces_; ++i)
            if (!strcmp(faces_[i].path, path)) return false;
        const int fd = open(path, O_RDONLY);
        if (fd < 0) return false;
        struct stat st;
        void* p = MAP_FAILED;
        if (!fstat(fd, &st) && st.st_size > 64 && st.st_size < 64 * 1024 * 1024)
            p = mmap(0, size_t(st.st_size), PROT_READ, MAP_SHARED, fd, 0);
        close(fd);
        if (p == MAP_FAILED) return false;
        Face& f = faces_[nfaces_];
        f.data = (const uint8_t*)p;
        f.size = size_t(st.st_size);
        const int off = stbtt_GetFontOffsetForIndex(f.data, 0);
        if (off < 0 || size_t(off) >= f.size || !stbtt_InitFont(&f.info, f.data, off)) {
            munmap(p, f.size);
            return false;
        }
        int asc = 0, desc = 0, gap = 0;
        stbtt_GetFontVMetrics(&f.info, &asc, &desc, &gap);
        f.ascent = asc > 0 ? asc : 1;
        snprintf(f.path, sizeof(f.path), "%s", path);
        ++nfaces_;
        return true;
    }

    void open_all() {
        opened_ = true;
        char list[512];
        if (const char* env = getenv("NBT_CARD_FONTS")) {
            snprintf(list, sizeof(list), "%s", env);
            for (char* s = strtok(list, ":"); s; s = strtok(0, ":")) open_face(s);
        }
        for (unsigned i = 0; i < sizeof(kFallbackFonts) / sizeof(kFallbackFonts[0]); ++i) open_face(kFallbackFonts[i]);
        printf("AA_CLUSTER_CARD_FONTS faces=%d", nfaces_);
        for (int i = 0; i < nfaces_; ++i) printf(" %s", faces_[i].path);
        printf("\n");
    }

    // The face and glyph that draw cp, or -1.
    int find(unsigned cp, int& glyph) {
        if (!opened_) open_all();
        // Arabic presentation forms: BMW's face maps the Persian ones to a small placeholder mark; only a glyph
        // with real height counts (a letter form reaches at least a fifth of the ascent).
        const bool form = (cp >= 0xFB50 && cp <= 0xFDFF) || (cp >= 0xFE70 && cp <= 0xFEFF);
        for (int i = 0; i < nfaces_; ++i) {
            glyph = stbtt_FindGlyphIndex(&faces_[i].info, int(cp));
            if (glyph <= 0) continue;
            if (form) {
                int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
                if (!stbtt_GetGlyphBox(&faces_[i].info, glyph, &x0, &y0, &x1, &y1) || (y1 - y0) * 5 < faces_[i].ascent)
                    continue;
            }
            return i;
        }
        return -1;
    }

public:
    Fallback() : nfaces_(0), opened_(false), tick_(0) { memset(cache_, 0, sizeof(cache_)); }

    bool has(unsigned cp) { int g; return find(cp, g) >= 0; }
    int faces() { if (!opened_) open_all(); return nfaces_; }

    // The glyph for cp sized like f (its ascent), emboldened for the bold card fonts. False when no face has it.
    bool glyph(const Font& f, bool bold, unsigned cp, GlyphView& out) {
        const uint8_t key = uint8_t(f.ascent | (bold ? 0x80 : 0));
        Entry* victim = &cache_[0];
        for (int i = 0; i < CacheSize; ++i) {
            Entry& e = cache_[i];
            if (e.used && e.cp == cp && e.key == key) {
                e.used = ++tick_;
                out.alpha = e.alpha; out.w = e.w; out.h = e.h; out.x = e.x; out.y = e.y; out.advance = e.advance;
                return true;
            }
            if (e.used < victim->used) victim = &e;
        }
        int g = 0;
        const int fi = find(cp, g);
        if (fi < 0) return false;
        const Face& face = faces_[fi];
        const float scale = float(f.ascent) / float(face.ascent);
        int w = 0, h = 0, xo = 0, yo = 0, adv = 0, lsb = 0;
        unsigned char* bm = stbtt_GetGlyphBitmap(&face.info, scale, scale, g, &w, &h, &xo, &yo);
        stbtt_GetGlyphHMetrics(&face.info, g, &adv, &lsb);
        if (bm && bold && w > 0) {
            // one pixel wider, each pixel the max of itself and its left neighbour
            unsigned char* wide = (unsigned char*)malloc(size_t((w + 1) * h));
            if (wide) {
                for (int y = 0; y < h; ++y)
                    for (int x = 0; x <= w; ++x) {
                        const unsigned a = x < w ? bm[y * w + x] : 0, b = x ? bm[y * w + x - 1] : 0;
                        wide[y * (w + 1) + x] = (unsigned char)(a > b ? a : b);
                    }
                stbtt_FreeBitmap(bm, 0);
                bm = wide;
                ++w;
            }
        }
        if (victim->used) free(victim->alpha);
        victim->cp = cp;
        victim->key = key;
        victim->alpha = bm;
        victim->w = bm ? w : 0;
        victim->h = bm ? h : 0;
        victim->x = xo;
        victim->y = yo;
        int advance = int(adv * scale + 0.5f) + (bold ? 1 : 0);
        // WenQuanYi reports a tiny advance for its Hangul syllables (not for joining scripts, whose strokes overhang)
        if (bm && advance < xo + w && ((cp >= 0xAC00 && cp <= 0xD7AF) || (cp >= 0x1100 && cp <= 0x11FF))) advance = xo + w + 1;
        victim->advance = advance;
        victim->used = ++tick_;
        out.alpha = victim->alpha; out.w = victim->w; out.h = victim->h; out.x = victim->x; out.y = victim->y;
        out.advance = victim->advance;
        return true;
    }
};

inline Fallback& fallback() {
    static Fallback fb;
    return fb;
}

// ---- Arabic joining --------------------------------------------------------------------------------------------

struct ArabicForms { uint16_t base, isolated, final_, initial, medial; };
// Dual-joining letters have all four forms; right-joining ones (alef, dal, reh, waw...) only isolated and final.
static const ArabicForms kArabic[] = {
    {0x0621, 0xFE80, 0, 0, 0},           {0x0622, 0xFE81, 0xFE82, 0, 0},      {0x0623, 0xFE83, 0xFE84, 0, 0},
    {0x0624, 0xFE85, 0xFE86, 0, 0},      {0x0625, 0xFE87, 0xFE88, 0, 0},      {0x0626, 0xFE89, 0xFE8A, 0xFE8B, 0xFE8C},
    {0x0627, 0xFE8D, 0xFE8E, 0, 0},      {0x0628, 0xFE8F, 0xFE90, 0xFE91, 0xFE92}, {0x0629, 0xFE93, 0xFE94, 0, 0},
    {0x062A, 0xFE95, 0xFE96, 0xFE97, 0xFE98}, {0x062B, 0xFE99, 0xFE9A, 0xFE9B, 0xFE9C},
    {0x062C, 0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0}, {0x062D, 0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4},
    {0x062E, 0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, {0x062F, 0xFEA9, 0xFEAA, 0, 0}, {0x0630, 0xFEAB, 0xFEAC, 0, 0},
    {0x0631, 0xFEAD, 0xFEAE, 0, 0},      {0x0632, 0xFEAF, 0xFEB0, 0, 0},      {0x0633, 0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4},
    {0x0634, 0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, {0x0635, 0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC},
    {0x0636, 0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, {0x0637, 0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4},
    {0x0638, 0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8}, {0x0639, 0xFEC9, 0xFECA, 0xFECB, 0xFECC},
    {0x063A, 0xFECD, 0xFECE, 0xFECF, 0xFED0}, {0x0640, 0x0640, 0x0640, 0x0640, 0x0640},
    {0x0641, 0xFED1, 0xFED2, 0xFED3, 0xFED4}, {0x0642, 0xFED5, 0xFED6, 0xFED7, 0xFED8},
    {0x0643, 0xFED9, 0xFEDA, 0xFEDB, 0xFEDC}, {0x0644, 0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0},
    {0x0645, 0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, {0x0646, 0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8},
    {0x0647, 0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC}, {0x0648, 0xFEED, 0xFEEE, 0, 0}, {0x0649, 0xFEEF, 0xFEF0, 0, 0},
    {0x064A, 0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4},
    // Persian / Urdu
    {0x067E, 0xFB56, 0xFB57, 0xFB58, 0xFB59}, {0x0686, 0xFB7A, 0xFB7B, 0xFB7C, 0xFB7D},
    {0x0698, 0xFB8A, 0xFB8B, 0, 0},      {0x06A9, 0xFB8E, 0xFB8F, 0xFB90, 0xFB91},
    {0x06AF, 0xFB92, 0xFB93, 0xFB94, 0xFB95}, {0x06CC, 0xFBFC, 0xFBFD, 0xFBFE, 0xFBFF},
};

inline const ArabicForms* arabic(unsigned cp) {
    if (cp < 0x0621 || cp > 0x06CC) return 0;
    for (unsigned i = 0; i < sizeof(kArabic) / sizeof(kArabic[0]); ++i)
        if (kArabic[i].base == cp) return &kArabic[i];
    return 0;
}
inline unsigned pick(const ArabicForms* a, int which) {   // 0 isolated, 1 final, 2 initial, 3 medial
    return which == 0 ? a->isolated : which == 1 ? a->final_ : which == 2 ? a->initial : a->medial;
}
inline bool arabic_mark(unsigned cp) { return (cp >= 0x064B && cp <= 0x065F) || cp == 0x0670; }

// Code points in logical order, Arabic letters replaced by their joined forms (when a font has that form).
// Combining marks (harakat) are dropped: the card has no mark positioning.
inline int shape_arabic(unsigned* cp, int n) {
    int m = 0;
    for (int i = 0; i < n; ++i)
        if (!arabic_mark(cp[i])) cp[m++] = cp[i];
    n = m;
    unsigned out[256];
    if (n > 256) n = 256;
    int o = 0;
    for (int i = 0; i < n; ++i) {
        const ArabicForms* a = arabic(cp[i]);
        if (!a) { out[o++] = cp[i]; continue; }
        const ArabicForms* prev = i > 0 ? arabic(cp[i - 1]) : 0;
        const bool joins_prev = prev && prev->initial && a->final_;
        // lam + alef: one ligature glyph
        if (cp[i] == 0x0644 && i + 1 < n) {
            unsigned lig = 0;
            switch (cp[i + 1]) {
            case 0x0622: lig = 0xFEF5; break;
            case 0x0623: lig = 0xFEF7; break;
            case 0x0625: lig = 0xFEF9; break;
            case 0x0627: lig = 0xFEFB; break;
            }
            if (lig) {
                const unsigned form = joins_prev ? lig + 1 : lig;
                if (fallback().has(form)) { out[o++] = form; ++i; continue; }
            }
        }
        const ArabicForms* next = i + 1 < n ? arabic(cp[i + 1]) : 0;
        const bool joins_next = a->initial && next && next->final_;
        const int which = joins_prev ? (joins_next ? 3 : 1) : (joins_next ? 2 : 0);
        unsigned form = pick(a, which);
        if (!form || !fallback().has(form)) {
            // Persian letters many fonts lack in joined form: Farsi yeh joins like yeh (dots only when joined
            // forward) and ends like alef maksura, keheh joins like kaf.
            const ArabicForms* alt = 0;
            if (cp[i] == 0x06CC) alt = arabic(which >= 2 ? 0x064A : 0x0649);
            else if (cp[i] == 0x06A9) alt = arabic(0x0643);
            const unsigned f2 = alt ? pick(alt, which) : 0;
            form = f2 && fallback().has(f2) ? f2 : cp[i];
        }
        out[o++] = form;
    }
    memcpy(cp, out, sizeof(unsigned) * size_t(o));
    return o;
}

// ---- bidi --------------------------------------------------------------------------------------------------------

inline bool is_rtl(unsigned c) {
    return (c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF);
}
inline bool is_neutral(unsigned c) {
    if (c == Ellipsis) return true;
    if (c < 0x80) return !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'));
    return (c >= 0x2000 && c <= 0x206F) || (c >= 0x3000 && c <= 0x3003) || (c >= 0xA0 && c <= 0xBF) || c == 0xD7 ||
           c == 0xF7;
}
inline unsigned mirror(unsigned c) {
    switch (c) {
    case '(': return ')'; case ')': return '(';
    case '[': return ']'; case ']': return '[';
    case '{': return '}'; case '}': return '{';
    case '<': return '>'; case '>': return '<';
    case 0xAB: return 0xBB; case 0xBB: return 0xAB;
    }
    return c;
}
// True when the line's first strong character is right-to-left.
inline bool rtl_line(const unsigned* cp, int n) {
    for (int i = 0; i < n; ++i)
        if (!is_neutral(cp[i])) return is_rtl(cp[i]);
    return false;
}
inline void reverse(unsigned* cp, int a, int b) {   // [a, b)
    for (--b; a < b; ++a, --b) { unsigned t = cp[a]; cp[a] = cp[b]; cp[b] = t; }
}
// Logical to display order (left to right on screen).
inline void visual_order(unsigned* cp, int n) {
    if (n > 256) n = 256;
    const bool base = rtl_line(cp, n);
    bool dir[256];   // resolved: true = right-to-left
    for (int i = 0; i < n; ++i) dir[i] = is_rtl(cp[i]);
    for (int i = 0; i < n; ++i) {
        if (!is_neutral(cp[i])) continue;
        int a = i - 1, b = i + 1;
        while (a >= 0 && is_neutral(cp[a])) --a;
        while (b < n && is_neutral(cp[b])) ++b;
        const bool da = a >= 0 ? is_rtl(cp[a]) : base, db = b < n ? is_rtl(cp[b]) : base;
        dir[i] = da == db ? da : base;
    }
    for (int i = 0; i < n; ++i)
        if (dir[i]) cp[i] = mirror(cp[i]);
    if (!base) {
        for (int i = 0; i < n;) {
            if (!dir[i]) { ++i; continue; }
            int j = i;
            while (j < n && dir[j]) ++j;
            reverse(cp, i, j);
            i = j;
        }
        return;
    }
    reverse(cp, 0, n);
    for (int i = 0, k = n - 1; i < k; ++i, --k) { bool t = dir[i]; dir[i] = dir[k]; dir[k] = t; }
    for (int i = 0; i < n;) {
        if (dir[i]) { ++i; continue; }
        int j = i;
        while (j < n && !dir[j]) ++j;
        reverse(cp, i, j);
        i = j;
    }
}

} // namespace card
} // namespace aa_cluster
