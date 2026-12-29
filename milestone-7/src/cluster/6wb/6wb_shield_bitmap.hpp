// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/6wb/6wb_shield_face.hpp"
#include "cluster/6wb/6wb_shield_text.hpp"
#include "cluster/6wb/6wb_street.hpp"
#include "cluster/hud_terminal.hpp"

namespace nbt { namespace hudterm { namespace wb {
enum { ShieldA = 0x18, ShieldB = 0x19 };

inline Raster paintShield(const signs::Shield& shield) {
    Raster image(ShieldWidth, ShieldHeight);
    shieldface::draw(image, shield);
    if (shield.shape == signs::SouthAfricaPrimary || shield.shape == signs::SouthAfricaGreen) {
        const shieldface::Box box = shieldface::southAfricaTextBox(shield);
        shieldtext::drawFit(image, shield.label, shield.ink, box.left, box.top, box.right, box.bottom);
    } else {
        shieldtext::draw(image, shield.label, shield.ink, shield.shape == signs::Interstate ? 2 : 0);
    }
    return image;
}

// RLE32 carries ABGR bytes, with a 7-bit count and a repeat flag.
// RLE32 передаёт байты ABGR, счётчик из 7 бит и флаг повтора.
inline void bitmapColor(std::vector<uint8_t>& data, uint32_t argb) {
    data.push_back(argb >> 24);
    data.push_back(argb);
    data.push_back(argb >> 8);
    data.push_back(argb >> 16);
}

inline void addShieldBitmap(Batch& batch, int handle, const Raster& image,
                            int left, int right, uint8_t& id) {
    std::vector<uint8_t> payload;
    putBe16(payload, handle);
    putBe16(payload, left);
    putBe16(payload, (ShieldPlaneHeight-image.height)/2);
    payload.push_back(0x81); payload.push_back(1); payload.push_back(1); payload.push_back(id);
    putBe16(payload, right - left); putBe16(payload, image.height);
    for (int y = 0; y < image.height; ++y) {
        const uint32_t* pixels = &image.pixels[y*image.width];
        for (int x = left; x < right;) {
            int run = 1;
            while (run < 127 && x + run < right && pixels[x + run] == pixels[x]) ++run;
            if (run > 1) {
                payload.push_back(0x80 | run);
                bitmapColor(payload, pixels[x]);
            } else {
                while (run < 127 && x + run < right &&
                       (x + run + 1 == right || pixels[x + run] != pixels[x + run + 1])) ++run;
                payload.push_back(run);
                for (int i = 0; i < run; ++i) bitmapColor(payload, pixels[x + i]);
            }
            x += run;
        }
    }
    while ((payload.size() - 14) % 8) payload.push_back(0);
    if (payload.size() <= 10 + kBitmapDataLimit) {
        batch.add(kAddBitmap, payload, true, true);
        ++id;
        return;
    }
    // Send independent tiles so each bitmap fits in one command.
    // Передаём независимые фрагменты, каждый из которых вмещается в одну команду.
    const int mid = (left + right) / 2;
    addShieldBitmap(batch, handle, image, left, mid, id);
    addShieldBitmap(batch, handle, image, mid, right, id);
}

inline void hideRoadShield(Batch& batch) {
    batch.add(kSetVisibility, setVisibility(ShieldA, false), false, true);
    batch.add(kSetVisibility, setVisibility(ShieldB, false), false, true);
}

inline int drawRoadShield(Batch& batch, int previous, const signs::Shield& shield) {
    const int target = previous == ShieldA ? ShieldB : ShieldA;
    if (!previous) hideRoadShield(batch);
    batch.add(kRemoveAllItems, removeAllItems(target), true, true);
    const Raster image = paintShield(shield);
    uint8_t id = 0;
    addShieldBitmap(batch, target, image, 0, image.width, id);
    batch.add(kSetVisibility, setVisibility(target, true), true, true);
    if (previous) batch.add(kSetVisibility, setVisibility(previous, false), false, true);
    return target;
}
} } }
