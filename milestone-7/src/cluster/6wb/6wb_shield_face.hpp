// Shield silhouettes on a 62 × 26 design grid. / Контуры щитков в сетке 62 × 26.
#pragma once
#include "cluster/raster.hpp"
#include "cluster/road_shield.hpp"

namespace nbt { namespace hudterm { namespace shieldface {
struct Box { int left, top, right, bottom; };

// South African shields keep their real aspect ratio inside the 62x26 bitmap.
// N routes: compact pentagon. R/M routes: compact rounded rectangle sized to the label.
inline Box southAfricaBox(const signs::Shield& sign) {
    if (sign.shape == signs::SouthAfricaPrimary) return Box{16, 1, 46, 25};
    const size_t len = sign.label.size();
    const int width = len <= 2 ? 29 : len == 3 ? 36 : 43;
    const int left = (62 - width) / 2;
    return Box{left, 2, left + width, 24};
}
inline Box southAfricaTextBox(const signs::Shield& sign) {
    const Box b = southAfricaBox(sign);
    if (sign.shape == signs::SouthAfricaPrimary)
        return Box{b.left + 5, b.top + 7, b.right - 5, b.bottom - 3};
    return Box{b.left + 4, b.top + 4, b.right - 4, b.bottom - 4};
}

inline void paintPoly(Raster& image, const signs::Shield& sign, const Point* outline, size_t count) {
    // Supersample the outline and its one-pixel rim. / Сглаживаем контур и однопиксельную рамку.
    const int scale = 4;
    Raster mask(image.width*scale, image.height*scale);
    Poly polygon;
    for (size_t i = 0; i < count; ++i)
        polygon.pts.push_back(shapes::pt(outline[i].x*mask.width/62, outline[i].y*mask.height/26));
    mask.polygon(polygon, 1);
    const int stride = mask.width;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            unsigned red = 0, green = 0, blue = 0, samples = 0;
            for (int v = y*scale; v < (y+1)*scale; ++v) {
                for (int u = x*scale; u < (x+1)*scale; ++u) {
                    const int index = v*stride + u;
                    if (!mask.pixels[index]) continue;
                    const bool edge = u < scale || u+scale >= stride || v < scale || v+scale >= mask.height ||
                        !mask.pixels[index-scale] || !mask.pixels[index+scale] ||
                        !mask.pixels[index-scale*stride] || !mask.pixels[index+scale*stride];
                    uint32_t colour = edge ? sign.border : sign.background;
                    if (!edge && sign.shape == signs::Interstate) {
                        if (v*26 < 7*mask.height) colour = 0xffb22222;
                        else if (v*26 < 8*mask.height) colour = sign.border;
                    }
                    red += (colour >> 16) & 255;
                    green += (colour >> 8) & 255;
                    blue += colour & 255;
                    ++samples;
                }
            }
            if (samples)
                image.dot(x, y, ((samples*255/16) << 24) | ((red/samples) << 16) |
                          ((green/samples) << 8) | blue/samples);
        }
    }
}
template<size_t N>
inline void paint(Raster& image, const signs::Shield& sign, const Point (&outline)[N]) {
    paintPoly(image, sign, outline, N);
}

inline void draw(Raster& image, const signs::Shield& sign) {
    static const Point rectangle[] = {{3,1},{58,1},{60,3},{60,22},{58,25},{3,25},{1,22},{1,3}};
    static const Point interstate[] = {{9,2},{16,4},{23,3},{31,1},{39,3},{46,4},{53,2},
        {54,8},{53,13},{50,17},{46,20},{40,23},{31,25},{22,23},{16,20},{12,17},{9,13},{8,8}};
    static const Point usHighway[] = {{8,5},{12,4},{16,1},{21,3},{26,3},{31,1},{36,3},{41,3},
        {46,1},{50,4},{54,5},{51,10},{51,14},{52,18},{50,20},{47,21},{41,21},{36,23},
        {31,25},{26,23},{21,21},{15,21},{12,20},{10,18},{11,14},{11,10}};
    static const Point autobahn[] = {{5,5},{31,1},{57,5},{57,21},{31,25},{5,21}};
    static const Point autostrada[] = {{12,1},{49,1},{56,7},{56,19},{49,25},{12,25},{5,19},{5,7}};
    // South African markers, kept compact instead of stretched across 62x26.
    // Primary pentagon normalized from the SADC RTSM 720x600 outline.
    static const Point southAfricaPrimary[] = {{31,1},{46,11},{41,24},{21,24},{16,11}};
    switch (sign.shape) {
        case signs::Rectangle: paint(image, sign, rectangle); break;
        case signs::Interstate: paint(image, sign, interstate); break;
        case signs::USHighway: paint(image, sign, usHighway); break;
        case signs::Autobahn: paint(image, sign, autobahn); break;
        case signs::Autostrada: paint(image, sign, autostrada); break;
        case signs::SouthAfricaPrimary: paint(image, sign, southAfricaPrimary); break;
        case signs::SouthAfricaGreen: {
            const Box b = southAfricaBox(sign);
            const Point rounded[] = {
                shapes::pt(b.left + 4, b.top), shapes::pt(b.right - 4, b.top),
                shapes::pt(b.right - 2, b.top + 1), shapes::pt(b.right - 1, b.top + 2),
                shapes::pt(b.right, b.top + 4), shapes::pt(b.right, b.bottom - 4),
                shapes::pt(b.right - 1, b.bottom - 2), shapes::pt(b.right - 2, b.bottom - 1),
                shapes::pt(b.right - 4, b.bottom), shapes::pt(b.left + 4, b.bottom),
                shapes::pt(b.left + 2, b.bottom - 1), shapes::pt(b.left + 1, b.bottom - 2),
                shapes::pt(b.left, b.bottom - 4), shapes::pt(b.left, b.top + 4),
                shapes::pt(b.left + 1, b.top + 2), shapes::pt(b.left + 2, b.top + 1)
            };
            paintPoly(image, sign, rounded, sizeof(rounded)/sizeof(*rounded));
            break;
        }
        case signs::Russian:
            for (int y = 0; y < image.height; ++y)
                for (int x = 0; x < image.width; ++x) {
                    const signs::Pixel role = sign.outline(x, y, image.width, image.height);
                    if (role != signs::Outside) image.dot(x, y, role == signs::Border ? sign.border : sign.background);
                }
            break;
    }
}
} } }
