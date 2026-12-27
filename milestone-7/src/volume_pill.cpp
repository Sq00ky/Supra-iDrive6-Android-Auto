// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "volume_pill.hpp"
#include "volume.hpp"
#include "volume_glyphs.hpp"
#include "volume_classic_glyphs.hpp"

#include <math.h>
#include <stdio.h>

#include <stdlib.h>
#include <string.h>

namespace nbt {

namespace {

// Reference design on a 1280x480 panel; the bitmaps' reference sizes are kVolIconRef / kVolLabelRef.
const int kRefPanelW = 1280;
const int kRefPanelH = 480;
const int kRefW = 400;
const int kRefH = 96;
const int kRefMargin = 26;
const int kRefRadius = 4;
const int kRefIconX = 24;
const int kRefIconTop = 20;
const int kRefBarX0 = 70;
const int kRefBarTop = 31;
const int kRefBarH = 9;
const int kRefLabelTop = 54;
const int kClassicRefW = 372;
const int kClassicRefH = 58;
const int kClassicRefPad = 24;
const int kClassicRefGap = 16;
const int kClassicRefNumberW = 46;
const int kClassicRefIcon = 22;
const int kClassicRefDigit = 17;

const uint32_t kPanel = pillRgba(18, 22, 27, 0xE6);
const uint32_t kTrack = pillRgba(0x0B, 0x0D, 0x0F, 0xFF);
const uint32_t kSpeaker = pillRgba(0xE6, 0xED, 0xF3, 0xFF);
const uint32_t kLabel = pillRgba(0xD3, 0xE4, 0xF2, 0xFF);
const int kFillTop[3] = { 0xF4, 0xF6, 0xF8 };
const int kFillBottom[3] = { 0xC7, 0xCD, 0xD2 };

int scaled(int v, double s) { return (int)(v * s + 0.5); }

// top over bottom, straight alpha.
uint32_t over(uint32_t top, uint32_t bottom);

const uint32_t kRim = over(pillRgba(255, 255, 255, 0x29), kPanel);
const uint32_t kTrackLine = over(pillRgba(214, 224, 233, 0x99), kTrack);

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

void rect(PillCanvas& cv, int x0, int y0, int x1, int y1, uint32_t c) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > cv.w) x1 = cv.w;
    if (y1 > cv.h) y1 = cv.h;
    for (int y = y0; y < y1; ++y) {
        uint32_t* row = cv.px + (size_t)y * cv.stride;
        for (int x = x0; x < x1; ++x) row[x] = c;
    }
}

// Body plus a corner cut of radius r.
void roundRect(PillCanvas& cv, int x0, int y0, int x1, int y1, int r, uint32_t c) {
    if (r < 1) r = 1;
    rect(cv, x0 + r, y0, x1 - r, y1, c);
    rect(cv, x0, y0 + r, x0 + r, y1 - r, c);
    rect(cv, x1 - r, y0 + r, x1, y1 - r, c);
    for (int dy = 0; dy < r; ++dy) {
        for (int dx = 0; dx < r; ++dx) {
            if ((r - dx) * (r - dx) + (r - dy) * (r - dy) > r * r) continue;
            rect(cv, x0 + dx, y0 + dy, x0 + dx + 1, y0 + dy + 1, c);
            rect(cv, x1 - 1 - dx, y0 + dy, x1 - dx, y0 + dy + 1, c);
            rect(cv, x0 + dx, y1 - 1 - dy, x0 + dx + 1, y1 - dy, c);
            rect(cv, x1 - 1 - dx, y1 - 1 - dy, x1 - dx, y1 - dy, c);
        }
    }
}

// One 8-bit coverage bitmap in colour c.
void drawAlpha(PillCanvas& cv, int x, int y, int w, int h, const unsigned char* a, uint32_t c) {
    for (int gy = 0; gy < h; ++gy) {
        const int py = y + gy;
        if (py < 0 || py >= cv.h) continue;
        for (int gx = 0; gx < w; ++gx) {
            const int px = x + gx;
            const unsigned char v = a[(size_t)gy * w + gx];
            if (!v || px < 0 || px >= cv.w) continue;
            uint32_t* d = cv.px + (size_t)py * cv.stride + px;
            *d = over((c & 0x00FFFFFFu) | ((uint32_t)((c >> 24) * v / 255) << 24), *d);
        }
    }
}

void drawBar(PillCanvas& cv, int x0, int x1, int y, int h, int pct) {
    rect(cv, x0, y, x1, y + h, kTrackLine);   // 1 px outline; the fill covers it, as in the design
    rect(cv, x0 + 1, y + 1, x1 - 1, y + h - 1, kTrack);
    const int fw = (x1 - x0) * volumeClampPct(pct) / 100;
    for (int i = 0; i < h; ++i) {
        const int t = h > 1 ? i * 255 / (h - 1) : 0;
        int c[3];
        for (int k = 0; k < 3; ++k) c[k] = kFillTop[k] + (kFillBottom[k] - kFillTop[k]) * t / 255;
        rect(cv, x0, y + i, x0 + fw, y + i + 1, pillRgba(c[0], c[1], c[2], 0xFF));
    }
}

// Classic fill from upstream 4328560: dark gray track, green through amber to red, with a lighter tip.
void drawClassicBar(PillCanvas& cv, const PillLayout& L, int pct) {
    const int r = L.barH / 2;
    roundRect(cv, L.barX0, L.barY, L.barX1, L.barY + L.barH, r, pillRgba(85, 85, 85, 255));
    const int fillW = (L.barX1 - L.barX0) * pct / 100;
    if (fillW < 2) return;

    static const int stops[4][4] = {
        {0, 0x2F, 0xA8, 0x4F}, {35, 0x7B, 0xC0, 0x43},
        {70, 0xF2, 0xA2, 0x1E}, {100, 0xE0, 0x3B, 0x30},
    };
    int stop = 0;
    while (stop < 2 && pct > stops[stop + 1][0]) ++stop;
    const int* from = stops[stop];
    const int* to = stops[stop + 1];
    const int t = (pct - from[0]) * 255 / (to[0] - from[0]);
    int low[3], tip[3];
    for (int c = 0; c < 3; ++c) {
        low[c] = from[c + 1] + (to[c + 1] - from[c + 1]) * t / 255;
        tip[c] = (255 - low[c]) * 26 / 100;
    }
    for (int x = 0; x < fillW; ++x) {
        const int edge = x < fillW - 1 - x ? x : fillW - 1 - x;
        int inset = 0;
        if (edge < r) {
            const int d = r - edge;
            inset = r - (int)(sqrtf((float)(r * r - d * d)) + 0.5f);
        }
        if (2 * inset >= L.barH) continue;
        const int colorT = x * 255 / (fillW - 1);
        // Keep the old fill's channel packing, matching the car-tested classic renderer.
        const uint32_t color = pillRgba(low[2] + tip[2] * colorT / 255,
                                        low[1] + tip[1] * colorT / 255,
                                        low[0] + tip[0] * colorT / 255, 255);
        rect(cv, L.barX0 + x, L.barY + inset, L.barX0 + x + 1, L.barY + L.barH - inset, color);
    }
}

void paintClassic(PillCanvas& cv, const PillLayout& L, int pct) {
    roundRect(cv, L.x, L.y, L.x + L.w, L.y + L.h, L.radius, pillRgba(255, 255, 255, 0x17));
    roundRect(cv, L.x + 1, L.y + 1, L.x + L.w - 1, L.y + L.h - 1, L.radius - 1,
              pillRgba(0x08, 0x0A, 0x0D, 0xD1));
    drawAlpha(cv, L.iconX, L.iconY, L.icon->px, L.icon->px, L.icon->alpha, pillRgba(0xCF, 0xDA, 0xE6, 255));
    drawClassicBar(cv, L, pct);

    const int target = scaled(kClassicRefDigit, L.s);
    const classic_volume::VolGlyphSet* digits = &classic_volume::kVolSets[0];
    for (int i = 1; i < classic_volume::kVolSetCount; ++i)
        if (abs(classic_volume::kVolSets[i].px - target) < abs(digits->px - target))
            digits = &classic_volume::kVolSets[i];
    char value[4];
    snprintf(value, sizeof(value), "%d", pct);
    int x = L.x + L.w - scaled(kClassicRefPad, L.s) - (int)strlen(value) * digits->adv;
    for (const char* c = value; *c; ++c) {
        const classic_volume::VolGlyph& g = digits->g[*c - '0'];
        drawAlpha(cv, x + g.xoff, L.y + L.h / 2 - g.h / 2, g.w, g.h, g.alpha, pillRgba(0xE8, 0xEE, 0xF4, 255));
        x += digits->adv;
    }
}

} // namespace

PillLayout pillLayoutFor(int pw, int ph, DisplayLanguage language, bool classic) {
    if (pw <= 0 || ph <= 0) { pw = kRefPanelW; ph = kRefPanelH; }
    // Height drives the scale; width caps it at 40 % of the panel; clamped against a daft EDID.
    double s = (double)ph / kRefPanelH;
    const int refW = classic ? kClassicRefW : kRefW;
    const double wCap = (double)pw * 0.40 / (double)refW;
    if (s > wCap) s = wCap;
    if (s < 0.80) s = 0.80;
    if (s > 1.60) s = 1.60;

    PillLayout L;
    L.pw = pw;
    L.ph = ph;
    L.s = s;
    L.classic = classic;
    L.w = scaled(refW, s);
    L.h = scaled(classic ? kClassicRefH : kRefH, s);
    L.x = (pw - L.w) / 2;
    L.y = ph - L.h - scaled(kRefMargin, s);
    L.radius = scaled(kRefRadius, s);
    L.iconX = L.x + scaled(kRefIconX, s);
    L.iconY = L.y + scaled(kRefIconTop, s);
    L.barX0 = L.x + scaled(kRefBarX0, s);
    L.barX1 = L.x + L.w - (L.barX0 - L.x);   // centred, so 50 % sits over the label's middle
    L.barY = L.y + scaled(kRefBarTop, s);
    L.barH = scaled(kRefBarH, s);
    L.labelY = L.y + scaled(kRefLabelTop, s);

    // The bitmaps come in fixed sizes: take the nearest.
    const int icon = scaled(classic ? kClassicRefIcon : kVolIconRef, s);
    const VolIcon* icons = classic ? classic_volume::kVolIcons : kVolIcons;
    const int iconCount = classic ? classic_volume::kVolIconCount : kVolIconCount;
    L.icon = &icons[0];
    for (int i = 1; i < iconCount; ++i)
        if (abs(icons[i].px - icon) < abs(L.icon->px - icon)) L.icon = &icons[i];

    if (classic) {
        const int pad = scaled(kClassicRefPad, s), gap = scaled(kClassicRefGap, s);
        L.radius = L.h / 2;
        L.iconX = L.x + pad;
        L.iconY = L.y + L.h / 2 - L.icon->px / 2;
        L.barX0 = L.iconX + L.icon->px + gap;
        L.barX1 = L.x + L.w - pad - scaled(kClassicRefNumberW, s) - gap;
        L.barH = scaled(6, s);
        L.barY = L.y + L.h / 2 - L.barH / 2;
    }
    const int label = scaled(kVolLabelRef, s);
    static const VolLabelSet* const labelsByLanguage[kDisplayLanguageCount] = {
        kVolLabels, kVolLabelsDe, kVolLabelsEs, kVolLabelsFr, kVolLabelsIt,
        kVolLabelsPt, kVolLabelsRu, kVolLabelsPl, kVolLabelsHu, kVolLabelsTr,
    };
    const VolLabelSet* labels = labelsByLanguage[language];
    L.labels = &labels[0];
    for (int i = 1; i < kVolLabelCount; ++i)
        if (abs(labels[i].px - label) < abs(L.labels->px - label)) L.labels = &labels[i];
    return L;
}

void pillClear(PillCanvas& cv) {
    for (int y = 0; y < cv.h; ++y) memset(cv.px + (size_t)y * cv.stride, 0, (size_t)cv.w * 4);
}

void pillPaint(PillCanvas& cv, const PillLayout& L, int pct, PillLabel label) {
    pillClear(cv);   // transparent: Android Auto shows through
    if (L.classic) {
        paintClassic(cv, L, volumeClampPct(pct));
        return;
    }

    roundRect(cv, L.x, L.y, L.x + L.w, L.y + L.h, L.radius, kRim);   // 1 px rim
    roundRect(cv, L.x + 1, L.y + 1, L.x + L.w - 1, L.y + L.h - 1, L.radius - 1, kPanel);

    drawAlpha(cv, L.iconX, L.iconY, L.icon->px, L.icon->px, L.icon->alpha, kSpeaker);
    drawBar(cv, L.barX0, L.barX1, L.barY, L.barH, pct);
    const VolBitmap& b = L.labels->word[label];
    drawAlpha(cv, L.x + (L.w - b.w) / 2, L.labelY, b.w, b.h, b.alpha, kLabel);
}

} // namespace nbt
