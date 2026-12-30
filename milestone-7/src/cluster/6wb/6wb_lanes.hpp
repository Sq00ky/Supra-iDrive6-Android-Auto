// Perspective lane guidance for 6WB. / Полосы движения в перспективе для 6WB.
#pragma once
#include "cluster/hudterm_junction.hpp"
#include <cmath>

namespace nbt { namespace hudterm { namespace wb {
namespace wblanes {
inline int project(double offset, int y, int width, int height) {
    const double pitch = 30.0 + 2.0 * (y - 1) / (height - 2);
    return (int)std::floor((width - 1) / 2.0 + pitch * offset + 0.5);
}
inline void strip(Picture& out, int colour, double left, double right, int top, int bottom, int w, int h) {
    Item item;
    item.colour = colour;
    item.poly.type = kPolygon;
    item.poly.pts.push_back(shapes::pt(project(left, top, w, h), top));
    item.poly.pts.push_back(shapes::pt(project(right, top, w, h), top));
    item.poly.pts.push_back(shapes::pt(project(right, bottom, w, h), bottom));
    item.poly.pts.push_back(shapes::pt(project(left, bottom, w, h), bottom));
    out.push_back(item);
}
}

inline Picture lanePicture(const std::vector<kombinav::AaLane>& lanes, uint8_t other, uint8_t bright) {
    const int width = 283, height = 40;
    const size_t maxLanes = 8, maxArrows = 64;
    size_t arrowCount = 0;
    for (size_t i = 0; i < lanes.size(); ++i) arrowCount += lanes[i].size();
    if (!arrowCount || arrowCount > maxArrows) return Picture();

    const Rect box = {3, 3, (int16_t)(width-4), (int16_t)(height-4)};
    const int n = (int)lanes.size(), bottom = height-1;
    const int room = box.x1 - box.x0 - 2*kLaneMargin;
    const int pitch = n > 1 ? std::min(32, room/(n-1)) : 32;
    const int first = (box.x0 + box.x1)/2 - pitch*(n-1)/2;
    Picture arrows;
    arrows.reserve(arrowCount);
    for (int pass = 0; pass <= 1; ++pass)
        for (int i = 0; i < n; ++i)
            for (size_t j = 0; j < lanes[i].size(); ++j) {
                const kombinav::LaneDirection& direction = lanes[i][j];
                if (direction.highlighted != (pass == 1)) continue;
                const Path path = laneArrow(direction.shape, first + i*pitch, box.y1, box.y1 - box.y0);
                Item item;
                item.colour = pass ? bright : other;
                item.poly = thickPath(path, kLaneStroke, kLaneHeadL, kLaneHeadW);
                arrows.push_back(item);
            }
    if (lanes.size() > maxLanes) return arrows;

    Picture out;
    const double edge = n/2.0, halfLine = 1.0/32;
    wblanes::strip(out, 2, -edge, edge, 1, bottom, width, height);
    for (int i = 0; i <= n; ++i) {
        const double x = i-edge;
        if (i == 0 || i == n)
            wblanes::strip(out, other, x-halfLine, x+halfLine, 1, bottom, width, height);
        else for (int y = 2; y+7 <= bottom; y += 12)
            wblanes::strip(out, other, x-halfLine, x+halfLine, y, y+7, width, height);
    }
    // Keep multi-direction arrows joined at the stem. / Сохраняем общее основание стрелок одной полосы.
    int left[maxLanes], right[maxLanes];
    std::fill(left,left+n,width);
    std::fill(right,right+n,0);
    for (size_t i = 0; i < arrows.size(); ++i) {
        const Poly& poly = arrows[i].poly;
        const int lane = (poly.pts.front().x + kLaneStroke/2 - first)/pitch;
        for (size_t j = 0; j < poly.pts.size(); ++j) {
            left[lane] = std::min<int>(left[lane],poly.pts[j].x);
            right[lane] = std::max<int>(right[lane],poly.pts[j].x);
        }
    }
    for (size_t i = 0; i < arrows.size(); ++i) {
        Poly& poly = arrows[i].poly;
        const int lane = (poly.pts.front().x + kLaneStroke/2 - first)/pitch;
        const double middle = (left[lane]+right[lane])/2.0;
        for (size_t j = 0; j < poly.pts.size(); ++j) {
            Point& p = poly.pts[j];
            p.y = bottom - (int)std::floor((box.y1-p.y)*0.85 + 0.5);
            p.y = std::min<int>(p.y,bottom);
            p.x = wblanes::project(lane+0.5-edge+(p.x-middle)/pitch,p.y,width,height);
        }
        out.push_back(arrows[i]);
    }
    return out;
}
} } }
