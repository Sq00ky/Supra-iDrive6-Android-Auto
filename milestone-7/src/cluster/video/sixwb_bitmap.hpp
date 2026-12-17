// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD
// (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "../profiles/video.hpp"
#include <stdint.h>
#include <string.h>

namespace aa_cluster {
namespace sixwb {

struct Layout {
    unsigned width, height, instance, frame, first;
};
inline Layout layout(nbt::cluster::MapProfile p) {
    const Layout classic = {250, 116, 0, 0x10, 0x13};
    const Layout nbtLayout = {184, 89, 2, 0x26, 0x2c};
    return p == nbt::cluster::MapSixwbNbt ? nbtLayout : classic;
}

struct Bitmap {
    enum { Segment = 200, Capacity = 255 * Segment };
    uint8_t bytes[Capacity];
    unsigned size;

    // Input is the fitted BGRA hardware readback. Box-filter into every native HUD scanline.
    static uint32_t sample(const uint8_t *bgra, unsigned x, unsigned y, unsigned width, unsigned height) {
        typedef nbt::cluster::VideoProfile P;
        const unsigned x0 = x * P::FittedWidth / width, x1 = (x + 1) * P::FittedWidth / width;
        const unsigned y0 = y * P::ContentHeight / height, y1 = (y + 1) * P::ContentHeight / height;
        unsigned b = 0, g = 0, r = 0, n = (x1 - x0) * (y1 - y0);
        for (unsigned sy = y0; sy < y1; ++sy) {
            const uint8_t *pixel = bgra + 4 * (sy * P::ContentWidth + P::PaddingX + x0);
            for (unsigned sx = x0; sx < x1; ++sx, pixel += 4) {
                b += pixel[0];
                g += pixel[1];
                r += pixel[2];
            }
        }
        return 0xff000000u | ((b + n / 2) / n) << 16 | ((g + n / 2) / n) << 8 | (r + n / 2) / n;
    }
    void color(uint32_t c) {
        bytes[size++] = c >> 24;
        bytes[size++] = c >> 16;
        bytes[size++] = c >> 8;
        bytes[size++] = c;
    }
    bool row(const uint32_t *p, unsigned w) {
        for (unsigned i = 0; i < w;) {
            unsigned n = 1;
            while (n < 127 && i + n < w && p[i + n] == p[i])
                ++n;
            if (n > 1) {
                if (size + 5 > Capacity - 7)
                    return false;
                bytes[size++] = 0x80 | n;
                color(p[i]);
            } else {
                while (n < 127 && i + n < w && (i + n + 1 == w || p[i + n] != p[i + n + 1]))
                    ++n;
                if (size + 1 + 4 * n > Capacity - 7)
                    return false;
                bytes[size++] = n;
                for (unsigned j = 0; j < n; ++j)
                    color(p[i + j]);
            }
            i += n;
        }
        return true;
    }
    bool encode(const uint8_t *bgra, Layout l) {
        if (!bgra || !((l.width == 250 && l.height == 116) || (l.width == 184 && l.height == 89)))
            return false;
        const unsigned fitted = (800 * l.height + 240) / 480, left = (l.width - fitted) / 2;
        // First try full colour. Coarser colour and, for high-entropy images only, runs of
        // three adjacent samples keep the result within the terminal's one-byte segment count.
        for (unsigned pass = 0; pass < 3; ++pass) {
            size = 4;
            bytes[0] = l.width >> 8;
            bytes[1] = l.width;
            bytes[2] = l.height >> 8;
            bytes[3] = l.height;
            bool fits = true;
            for (unsigned y = 0; y < l.height && fits; ++y) {
                uint32_t samples[250];
                for (unsigned x = 0; x < l.width; ++x) {
                    if (x < left || x >= left + fitted)
                        samples[x] = 0xff000000u;
                    else if (pass == 2 && (x - left) % 3 != 0)
                        samples[x] = samples[x - 1];
                    else {
                        samples[x] = sample(bgra, x - left, y, fitted, l.height);
                        if (pass)
                            samples[x] = (samples[x] & 0xfff8f8f8u) | 0x00030303u;
                    }
                }
                fits = row(samples, l.width);
            }
            if (fits) {
                while ((size - 4) % 8)
                    bytes[size++] = 0;
                return true;
            }
        }
        size = 0;
        return false;
    }
};
} // namespace sixwb
} // namespace aa_cluster
