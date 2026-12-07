// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The cluster media card renderer (cluster/video/media_card.hpp): both styles draw, art decodes from PNG and JPEG,
// garbage art is refused without a crash, long and non-Latin text stay inside the card. With an output directory
// argument, each case is also written as a raw 522x313 BGRA file (tools turn them into PNGs to look at).
#include <stdio.h>
#include <string.h>
#include <string>
#include "cluster/video/media_card.hpp"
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

    char t[16];
    format_time(t, 243000); CHECK(!strcmp(t, "4:03"));
    format_time(t, 3725000); CHECK(!strcmp(t, "1:02:05"));
    format_time(t, 0); CHECK(!strcmp(t, "0:00"));
    if (!fails) printf("[PASS] test_media_card\n");
    return fails ? 1 : 0;
}
