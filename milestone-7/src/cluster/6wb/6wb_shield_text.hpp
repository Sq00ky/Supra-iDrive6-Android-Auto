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

// Draw a label scaled down (never up) and centred inside [x0,x1) x [y0,y1).
// Used by the compact South African shield shapes so the text stays legible inside them.
inline unsigned maskAt(const Mask& m, int x, int y) {
    if (x < 0 || y < 0 || x >= m.width || y >= m.height) return 0;
    return coverage[m.offset + y*m.width + x];
}
// Bilinear sample at a fixed-point position (1/256 px units) without libm.
inline unsigned sampleMaskFixed(const Mask& m, int xf, int yf) {
    if (xf < -256 || yf < -256 || xf > m.width*256 || yf > m.height*256) return 0;
    const int x0 = xf >> 8, y0 = yf >> 8;
    const int fx = xf & 255, fy = yf & 255;
    const unsigned a00 = maskAt(m, x0, y0), a10 = maskAt(m, x0+1, y0);
    const unsigned a01 = maskAt(m, x0, y0+1), a11 = maskAt(m, x0+1, y0+1);
    const unsigned a = a00*(256-fx)*(256-fy) + a10*fx*(256-fy) +
                       a01*(256-fx)*fy + a11*fx*fy;
    return (a + 32768u) >> 16;
}
inline void drawFit(Raster& image, const std::string& label, uint32_t ink,
                    int x0, int y0, int x1, int y1) {
    std::vector<Placed> run;
    int pen = 0, left = image.width, top = image.height, right = 0, bottom = 0;
    const TextUnits text = textUnits(label, 255);
    for (size_t i = 0; i < text.size(); ++i) {
        const int id = index(text[i]);
        if (id < 0) return;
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
    if (run.empty() || right <= left || bottom <= top) return;
    const int nativeW = right - left, nativeH = bottom - top;
    const int availW = x1 - x0, availH = y1 - y0;
    if (availW <= 0 || availH <= 0) return;
    int scale = 256;
    if (nativeW > availW) scale = std::min(scale, availW*256/nativeW);
    if (nativeH > availH) scale = std::min(scale, availH*256/nativeH);
    if (scale <= 0) return;
    const int scaledW = (nativeW*scale + 128)/256;
    const int scaledH = (nativeH*scale + 128)/256;
    const int originX = x0 + (availW - scaledW)/2;
    const int originY = y0 + (availH - scaledH)/2;
    for (size_t i = 0; i < run.size(); ++i) {
        const Mask& m = *run[i].mask;
        const int dw = (m.width*scale + 128)/256, dh = (m.height*scale + 128)/256;
        if (dw <= 0 || dh <= 0) continue;
        const int gx = originX + ((run[i].x - left)*scale + 128)/256;
        const int gy = originY + ((m.y - top)*scale + 128)/256;
        for (int y = 0; y < dh; ++y) {
            for (int x = 0; x < dw; ++x) {
                const int sxf = (2*x + 1)*m.width*256/(2*dw) - 128;
                const int syf = (2*y + 1)*m.height*256/(2*dh) - 128;
                const unsigned alpha = sampleMaskFixed(m, sxf, syf);
                if (!alpha) continue;
                const int tx = gx + x, ty = gy + y;
                if (tx < 0 || ty < 0 || tx >= image.width || ty >= image.height) continue;
                uint32_t& pixel = image.pixels[ty*image.width + tx];
                pixel = blend(pixel, ink, alpha);
            }
        }
    }
}
} } }
