// Swis721 route numbers for 6WB raster shields. / Номера трасс шрифтом Swis721 для растровых щитков 6WB.
#pragma once
#include "cluster/raster.hpp"
#include "cluster/road_shield.hpp"

namespace nbt { namespace hudterm { namespace shieldtext {
struct Mask { uint16_t offset; int8_t x, y, width, height; };
#include "cluster/6wb/6wb_shield_glyphs.inc"

inline int index(uint16_t c) {
    switch (c) {
        case 0x0410: c = 'A'; break;
        case 0x0415: c = 'E'; break;
        case 0x041C: c = 'M'; break;
        case 0x0420: c = 'P'; break;
    }
    if (c == '-') return 0;
    if (c >= '0' && c <= '9') return 1 + c - '0';
    if (c >= 'A' && c <= 'Z') return 11 + c - 'A';
    return -1;
}

inline uint32_t blend(uint32_t background, uint32_t ink, unsigned alpha) {
    uint32_t pixel = 0xff000000;
    for (unsigned shift = 0; shift < 24; shift += 8) {
        unsigned b = (background >> shift) & 255, f = (ink >> shift) & 255;
        pixel |= ((b * (255-alpha) + f * alpha + 127) / 255) << shift;
    }
    return pixel;
}

struct Placed { const Mask* mask; int x; };

inline void draw(Raster& image, const std::string& label, uint32_t ink, int verticalOffset = 0) {

    std::vector<Placed> run;
    int pen = 0, left = image.width, top = image.height, right = 0, bottom = 0;
    const TextUnits text = textUnits(label, 255);
    for (size_t i = 0; i < text.size(); ++i) {
        const int id = index(text[i]);
        if (id < 0) return;
        // Position on the nearest eighth of a pixel. / Выбираем ближайшую восьмую долю пикселя.
        const int eighth = (pen + 64) / 128;
        const Mask& m = masks[id * 8 + eighth % 8];
        const Placed glyph = {&m, eighth / 8 + m.x};
        run.push_back(glyph);
        left = std::min(left, glyph.x);
        right = std::max(right, glyph.x + m.width);
        top = std::min<int>(top, m.y);
        bottom = std::max(bottom, m.y + m.height);
        pen += advances[id];
    }
    const int dx = (image.width - (right-left))/2 - left;
    const int dy = (image.height - (bottom-top))/2 - top + verticalOffset;
    if (right-left > image.width-2 || dy+top < 0 || dy+bottom > image.height) return;
    for (size_t i = 0; i < run.size(); ++i) {
        const Mask& m = *run[i].mask;
        for (int y = 0; y < m.height; ++y)
            for (int x = 0; x < m.width; ++x) {
                const unsigned alpha = coverage[m.offset + y*m.width + x];
                if (alpha) {
                    uint32_t& pixel = image.pixels[(dy+m.y+y)*image.width + dx+run[i].x+x];
                    pixel = blend(pixel, ink, alpha);
                }
            }
    }
}
} } }
