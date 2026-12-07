// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// ARGB pixel storage and basic drawing. / Буфер пикселей ARGB и операции рисования.
#pragma once
#include "cluster/hudterm_shapes.hpp"
#include <algorithm>

namespace nbt { namespace hudterm {
struct Raster {
    int width, height;
    std::vector<uint32_t> pixels;
    Raster(int w, int h) : width(w), height(h), pixels(w*h, 0) {}
    void dot(int x, int y, uint32_t c) {
        if (x >= 0 && x < width && y >= 0 && y < height) pixels[y * width + x] = c;
    }
    void polygon(const Poly& poly, uint32_t c) {
        const std::vector<Point>& points = poly.pts;
        for (int y = 0; y < height && !points.empty(); ++y) {
            std::vector<int> hits;
            for (size_t i = 0, j = points.size()-1; i < points.size(); j = i++) {
                Point a = points[j], b = points[i];
                if ((a.y > y) != (b.y > y))
                    hits.push_back(a.x + (y-a.y)*(b.x-a.x)/(b.y-a.y));
            }
            std::sort(hits.begin(), hits.end());
            for (size_t i = 1; i < hits.size(); i += 2)
                for (int x = hits[i-1]; x <= hits[i]; ++x) dot(x, y, c);
        }
    }
};
} }
