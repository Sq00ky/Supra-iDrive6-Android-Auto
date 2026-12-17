// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The temperatures page renderer (cluster/video/temps_card.hpp): every value state draws inside the card and clear
// of the Supra's left fade, colours follow the thresholds, no value draws "--", F and negative figures fit. With an
// output directory argument each case is also written as a raw 522x313 BGRA file (to turn into PNGs and look at).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include "cluster/video/temps_card.hpp"

using namespace aa_cluster;
using namespace aa_cluster::temps;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
static uint8_t px[Width * Height * 4];

static unsigned lit(int x0, int y0, int x1, int y1) {
    unsigned n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const uint8_t* p = px + (y * Width + x) * 4;
            if (p[0] | p[1] | p[2]) ++n;
        }
    return n;
}
// pixels close to a colour (BGRA) in a box
static unsigned tinted(int x0, int y0, int x1, int y1, Rgb c) {
    unsigned n = 0;
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x) {
            const uint8_t* p = px + (y * Width + x) * 4;
            if (abs(p[2] - c.r) < 12 && abs(p[1] - c.g) < 12 && abs(p[0] - c.b) < 12) ++n;
        }
    return n;
}
static void save(const char* dir, const char* name) {
    if (!dir) return;
    std::string path = std::string(dir) + "/" + name + ".bgra";
    FILE* f = fopen(path.c_str(), "wb");
    if (f) { fwrite(px, 1, sizeof(px), f); fclose(f); }
}
static Info make(bool fahrenheit, int oil, int coolant, int outside) {
    Info i;
    i.fahrenheit = fahrenheit;
    i.oil = int16_t(oil);
    i.coolant = int16_t(coolant);
    i.outside = int16_t(outside);
    return i;
}
// the value column of row r (0 oil, 1 coolant, 2 outside)
static unsigned value_lit(int r) { return lit(330, FirstRow + r * RowHeight, ValueRight, FirstRow + (r + 1) * RowHeight - 10); }
static unsigned value_tint(int r, Tone t) {
    return tinted(330, FirstRow + r * RowHeight, ValueRight, FirstRow + (r + 1) * RowHeight - 10, value_colour(t));
}
static void common() {
    CHECK(lit(0, 0, MarginLeft - 2, Height) == 0);      // the faded left part stays black
    CHECK(lit(Width - MarginRight + 2, 0, Width, Height) == 0);   // nothing in the right margin
    CHECK(lit(0, Height - 6, Width, Height) == 0);      // nor at the bottom edge
    CHECK(tinted(MarginLeft, 0, Width, RuleY, Rgb{255, 90, 0}) > 20);   // the unit, orange, in the header
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : 0;

    CHECK(degrees(225, false) == 23 && degrees(880, true) == 190 && degrees(-400, true) == -40);
    CHECK(tone(kOil, 690, false) == Cold && tone(kOil, 700, false) == Normal && tone(kOil, 1300, false) == Hot &&
          tone(kOil, 1400, false) == Critical && tone(kOil, None, false) == Unknown);
    CHECK(tone(kCoolant, 1149, false) == Normal && tone(kCoolant, 1150, false) == Hot);
    CHECK(tone(kOutside, 30, true) == Cold && tone(kOutside, 31, true) == Normal && tone(kOutside, 450, true) == Normal);

    // warm engine, mild morning (the photo's car: 51 C coolant, 57 C oil, 20.5 C outside, still cold oil)
    render(make(false, 920, 880, 205), px, Width * 4);
    common();
    for (int r = 0; r < 3; ++r) CHECK(value_lit(r) > 300);
    CHECK(value_tint(0, Normal) > 150 && value_tint(1, Normal) > 150 && value_tint(2, Normal) > 150);
    save(dir, "temps_warm_c");

    render(make(false, 570, 510, 205), px, Width * 4);   // the photo's values: oil and coolant still cold
    common();
    CHECK(value_tint(0, Cold) > 150 && value_tint(1, Cold) > 150 && value_tint(2, Normal) > 150);
    save(dir, "temps_cold_c");

    render(make(false, 1350, 1180, 380), px, Width * 4); // track day
    common();
    CHECK(value_tint(0, Hot) > 150 && value_tint(1, Hot) > 150);
    save(dir, "temps_hot_c");

    render(make(false, 1460, 1230, 20), px, Width * 4);  // too hot, and ice possible outside
    common();
    CHECK(value_tint(0, Critical) > 150 && value_tint(1, Critical) > 150 && value_tint(2, Cold) > 150);
    save(dir, "temps_critical_c");

    render(make(true, 920, 880, -150), px, Width * 4);   // Fahrenheit: 198, 190, 5
    common();
    for (int r = 0; r < 3; ++r) CHECK(value_lit(r) > 200);
    save(dir, "temps_warm_f");

    render(make(true, 1500, 1300, -400), px, Width * 4); // the widest figures: 302 F, 266 F, -40 F
    common();
    for (int r = 0; r < 3; ++r) CHECK(value_lit(r) > 200);
    save(dir, "temps_wide_f");

    render(make(false, None, None, None), px, Width * 4);   // nothing from the car yet
    common();
    for (int r = 0; r < 3; ++r) CHECK(value_lit(r) > 40 && value_tint(r, Unknown) > 20 && value_tint(r, Normal) == 0);
    save(dir, "temps_none");

    if (fails) return 1;
    printf("[PASS] test_temps_card\n");
    return 0;
}
