// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The cluster media card renderer (cluster/video/media_card.hpp): both styles draw, art decodes from PNG and JPEG,
// garbage art is refused without a crash, long and non-Latin text stay inside the card. With an output directory
// argument, each case is also written as a raw 522x313 BGRA file (tools turn them into PNGs to look at).
#include <stdio.h>
#include <string.h>
#include <string>
#include <stdlib.h>
#include <unistd.h>
#include "cluster/video/media_card.hpp"
#include "cluster/video/protocol.hpp"
using namespace aa_cluster::card;

#include "test_media_card_images.inc"

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static uint8_t px[Width * Height * 4];

static Info make(unsigned style, const char* t, const char* a, const char* al, unsigned pos, unsigned dur) {
    Info i;
    memset(&i, 0, sizeof(i));
    i.style = style;
    snprintf(i.title, sizeof(i.title), "%s", t);
    snprintf(i.artist, sizeof(i.artist), "%s", a);
    snprintf(i.album, sizeof(i.album), "%s", al);
    i.position_ms = pos;
    i.duration_ms = dur;
    return i;
}
static unsigned lit(int x0, int y0, int x1, int y1) {   // pixels that are not black in a box
    unsigned n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const uint8_t* p = px + (y * Width + x) * 4;
            if (p[0] | p[1] | p[2]) ++n;
        }
    return n;
}
static void save(const char* dir, const char* name) {
    if (!dir) return;
    std::string path = std::string(dir) + "/" + name + ".bgra";
    FILE* f = fopen(path.c_str(), "wb");
    if (f) { fwrite(px, 1, sizeof(px), f); fclose(f); }
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : 0;
    // The head unit's fonts (copied from the 18-03 dump; not in the repository): set before anything draws, the
    // fallback opens its fonts once.
    const char* fdir = getenv("NBT_TEST_FONT_DIR");
    const std::string font_dir = fdir ? fdir : "/root/work/fonts";
    const std::string list = font_dir + "/BMWTARG.ttf:" + font_dir + "/Arial.ttf:" + font_dir + "/wqy-microhei.ttc:" +
                             font_dir + "/mplus-1m-regular.ttf";
    setenv("NBT_CARD_FONTS", list.c_str(), 1);
    static Art art;
    CHECK(art.load(kPng, sizeof(kPng), 7) && art.valid && art.id == 7);
    CHECK(art.rgb[0] > 150 && art.rgb[2] < 160);          // the gradient's red top-left corner survived
    static Art jpg;
    CHECK(jpg.load(kJpeg, sizeof(kJpeg), 8) && jpg.valid);
    static Art bad;
    const unsigned char junk[64] = {0x89, 'P', 'N', 'G', 1, 2, 3};
    CHECK(!bad.load(junk, sizeof(junk), 9) && !bad.valid);
    CHECK(!bad.load(kJpeg, 20, 9));                      // a cut-off JPEG

    Info m = make(Minimal, "Midnight City", "M83", "Hurry Up, We\xE2\x80\x99re Dreaming", 104000, 243000);
    render(m, 0, px, Width * 4);
    CHECK(lit(MarginLeft, Margin, Width - MarginRight, Height / 2) > 500);   // the title
    CHECK(lit(0, 0, Width, 3) == 0 && lit(0, 0, MarginLeft - 2, Height) == 0);   // the faded left part stays black
    unsigned orange = 0;
    for (int x = 0; x < Width; ++x) {
        const uint8_t* p = px + ((Height - Margin - 31) * Width + x) * 4;
        if (p[2] == 255 && p[1] == 90 && p[0] == 0) ++orange;
    }
    CHECK(orange > 140 && orange < 210);                  // 104 of 243 s of a 412 px bar
    save(dir, "minimal");

    Info d = make(SquareArt, "Midnight City", "M83", "Hurry Up, We're Dreaming", 104000, 243000);
    render(d, &art, px, Width * 4);
    const uint8_t* c = px + ((Height / 2) * Width + MarginLeft + 5) * 4;
    CHECK(lit(0, 0, MarginLeft - 2, Height) == 0);       // art clear of the fade too
    CHECK(c[2] > 100);                                     // art pixels on the left
    save(dir, "square_art");
    render(d, 0, px, Width * 4);                          // no art: the note placeholder
    CHECK(lit(MarginLeft, (Height - ArtSize) / 2, MarginLeft + ArtSize, (Height + ArtSize) / 2) > ArtSize * ArtSize / 2);
    save(dir, "square_noart");

    Info l = make(SquareArt, "A Really Quite Extraordinarily Long Song Title (Extended Club Remix Version)",
                  "\xD0\x9C\xD1\x83\xD0\xB7\xD1\x8B\xD0\xBA\xD0\xB0 Somebody Feat. Someone Else And Friends",
                  "Album", 5000000, 3600000);
    render(l, &jpg, px, Width * 4);
    CHECK(lit(Width - 3, 0, Width, Height) == 0);         // nothing drawn into the right margin
    save(dir, "square_long");
    Info e = make(Minimal, "", "", "", 0, 0);              // no data at all: no crash, "Unknown title"
    render(e, 0, px, Width * 4);
    CHECK(lit(MarginLeft, Margin, Width - MarginRight, Height / 2) > 200);
    save(dir, "minimal_empty");

    // ---- beyond Latin-1 ----
    {   // Arabic joining: seen = initial, lam-alef = final ligature, meem = isolated (alef does not join forward)
        // (needs a font with the presentation forms; without one the letters stay as they are)
        unsigned cp[8] = {0x0633, 0x0644, 0x0627, 0x0645};
        unsigned rtl[8] = {0x0633, 0x0644, 0x0627, 0x0645, ' ', '2', '0', '2'};
        (void)rtl;
        // bidi on plain code points (no fonts involved)
        unsigned v1[] = {'a', 'b', ' ', 0x05D0, 0x05D1, 0x05D2, ' ', '1', '2'};
        visual_order(v1, 9);
        const unsigned e1[] = {'a', 'b', ' ', 0x05D2, 0x05D1, 0x05D0, ' ', '1', '2'};
        CHECK(!memcmp(v1, e1, sizeof(e1)));
        unsigned v2[] = {0x05E9, 0x05DC, ' ', '2', '0', '2', '4', ' ', 'x', 'y', '!'};
        CHECK(rtl_line(v2, 11));
        visual_order(v2, 11);
        const unsigned e2[] = {'!', '2', '0', '2', '4', ' ', 'x', 'y', ' ', 0x05DC, 0x05E9};   // LTR run keeps its order, the
        // trailing '!' takes the line's direction (it ends up at the far left)
        CHECK(!memcmp(v2, e2, sizeof(e2)));
        unsigned v3[] = {0x05D0, '(', 0x05D1, ')'};          // brackets inside RTL text are mirrored
        visual_order(v3, 4);
        const unsigned e3[] = {'(', 0x05D1, ')', 0x05D0};
        CHECK(!memcmp(v3, e3, sizeof(e3)));

        const std::string d = font_dir;
        if (access((d + "/wqy-microhei.ttc").c_str(), R_OK) != 0) {
            printf("[SKIP] head unit fonts not in %s: script drawing checks skipped\n", d.c_str());
        } else {
            CHECK(fallback().faces() >= 3);
            int n = shape_arabic(cp, 4);
            CHECK(n == 3 && cp[0] == 0xFEB3 && cp[1] == 0xFEFC && cp[2] == 0xFEE1);
            unsigned fa[4] = {0x062F, 0x06CC, 0x0627, 0x0628};   // دیاب: Farsi yeh between dal and alef = medial? no:
            // dal does not join forward, so yeh is initial (yeh dots form FEF3), alef final, beh isolated
            n = shape_arabic(fa, 4);
            CHECK(n == 4 && fa[0] == 0xFEA9 && (fa[1] == 0xFBFE || fa[1] == 0xFEF3) && fa[2] == 0xFE8E && fa[3] == 0xFE8F);
            const GlyphView q = glyph_for(kBold28, '?');
            const unsigned scripts[] = {0x591C /*夜*/, 0x3042 /*あ*/, 0x30A2 /*ア*/, 0xD55C /*한*/, 0x0416 /*Ж*/,
                                        0x03A9 /*Ω*/, 0x05E9 /*ש*/, 0xFEB3 /*سـ*/, 0x0E01 /*ก*/, 0x0915 /*क*/, 0x0141 /*Ł*/};
            for (unsigned i = 0; i < sizeof(scripts) / sizeof(scripts[0]); ++i) {
                const GlyphView g = glyph_for(kBold28, scripts[i]);
                if (!(g.alpha && g.alpha != q.alpha && g.w > 2 && g.advance > 4)) printf("  no glyph U+%04X\n", scripts[i]);
                CHECK(g.alpha && g.alpha != q.alpha && g.w > 2 && g.advance > 4);
            }
            CHECK(glyph_for(kRegular22, 0x1F3B5).advance == 0);   // emoji: nothing, not '?'

            Info jp = make(SquareArt, "\xE5\xA4\x9C\xE3\x81\xAB\xE9\xA7\x86\xE3\x81\x91\xE3\x82\x8B",   // 夜に駆ける
                           "YOASOBI", "THE BOOK", 61000, 261000);
            render(jp, &art, px, Width * 4);
            const int tx = MarginLeft + ArtSize + 16;
            CHECK(lit(tx, (Height - ArtSize) / 2, tx + 120, (Height - ArtSize) / 2 + 40) > 300);
            save(dir, "square_jp");
            Info lng = make(SquareArt,   // a long Japanese title, no spaces: breaks anywhere, second line cut
                "\xE3\x81\x82\xE3\x81\x84\xE3\x81\x86\xE3\x81\x88\xE3\x81\x8A\xE3\x81\x8B\xE3\x81\x8D\xE3\x81\x8F"
                "\xE3\x81\x91\xE3\x81\x93\xE3\x81\x95\xE3\x81\x97\xE3\x81\x99\xE3\x81\x9B\xE3\x81\x9D\xE3\x81\x9F"
                "\xE3\x81\xA1\xE3\x81\xA4\xE3\x81\xA6\xE3\x81\xA8",
                "\xE7\xB1\xB3\xE6\xB4\xA5\xE7\x8E\x84\xE5\xB8\xAB", "", 0, 0);   // 米津玄師
            render(lng, 0, px, Width * 4);
            CHECK(lit(Width - 3, 0, Width, Height) == 0);
            save(dir, "square_jp_long");
            Info ar = make(SquareArt, "\xD8\xB3\xD9\x84\xD8\xA7\xD9\x85 2024",      // سلام 2024
                           "\xD8\xB9\xD9\x85\xD8\xB1\xD9\x88 \xD8\xAF\xDB\x8C\xD8\xA7\xD8\xA8", // عمرو دیاب
                           "\xD7\xA9\xD7\x9C\xD7\x95\xD7\x9D", 30000, 200000);        // שלום
            render(ar, &jpg, px, Width * 4);
            // right-aligned: ink near the right edge of the text column, none at its far left
            CHECK(lit(Width - MarginRight - 60, (Height - ArtSize) / 2, Width - MarginRight, (Height - ArtSize) / 2 + 40) > 200);
            CHECK(lit(tx, (Height - ArtSize) / 2 + 4, tx + 12, (Height - ArtSize) / 2 + 34) == 0);
            save(dir, "square_ar");
            Info mix = make(Minimal, "\xD0\x9A\xD0\xB8\xD0\xBD\xD0\xBE \xE2\x80\x94 \xD0\x93\xD1\x80\xD1\x83\xD0\xBF\xD0\xBF\xD0\xB0 \xD0\xBA\xD1\x80\xD0\xBE\xD0\xB2\xD0\xB8",  // Кино — Группа крови
                            "\xEB\xB0\xA9\xED\x83\x84\xEC\x86\x8C\xEB\x85\x84\xEB\x8B\xA8 \xF0\x9F\x8E\xB5",   // 방탄소년단 🎵
                            "\xCE\x9F\xCE\xBC\xCE\xAD\xCF\x81\xCE\xBF\xCF\x82 \xC2\xB7 \xE0\xB8\xAA\xE0\xB8\xA7\xE0\xB8\xB1\xE0\xB8\xAA\xE0\xB8\x94\xE0\xB8\xB5",  // Όμηρος · สวัสดี
                            90000, 240000);
            render(mix, 0, px, Width * 4);
            CHECK(lit(MarginLeft, Margin, Width - MarginRight, Height / 2) > 500);
            save(dir, "minimal_mixed");
        }
    }

    {   // the 2 s grace period for "stopped" between tracks, at even and odd clocks and across the wrap
        const uint32_t starts[] = {1000, 1001, 0, 0xFFFFFFFEu, 0xFFFFF000u};
        for (unsigned i = 0; i < sizeof(starts) / sizeof(starts[0]); ++i) {
            uint32_t since = 0;
            const uint32_t t0 = starts[i];
            CHECK(aa_cluster::card_gap_holds(t0, since, 2000));          // the gap's first look: kept
            CHECK(since != 0);
            CHECK(aa_cluster::card_gap_holds(t0 + 150, since, 2000));    // a skip's 150 ms: kept
            CHECK(aa_cluster::card_gap_holds(t0 + 1999, since, 2000));
            CHECK(!aa_cluster::card_gap_holds(t0 + 2001, since, 2000));  // a real stop: card off
        }
    }

    {   // the card text limit never splits a UTF-8 character
        std::string jp;
        for (int i = 0; i < 60; ++i) jp += "\xE5\xA4\x9C";   // 180 bytes of 夜
        const unsigned n = aa_cluster::card_text_len(jp.c_str());
        CHECK(n == 159 && n % 3 == 0);
        std::string mix = "a" + jp;                       // 1 + 3k: the cut backs off to 157
        CHECK(aa_cluster::card_text_len(mix.c_str()) == 157);
    }

    char t[16];
    format_time(t, 243000); CHECK(!strcmp(t, "4:03"));
    format_time(t, 3725000); CHECK(!strcmp(t, "1:02:05"));
    format_time(t, 0); CHECK(!strcmp(t, "0:00"));
    if (!fails) printf("[PASS] test_media_card\n");
    return fails ? 1 : 0;
}
