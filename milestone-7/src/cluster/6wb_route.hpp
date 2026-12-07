// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// A continuous route with a road underneath. / Непрерывная стрелка с дорогой под ней.
#pragma once
#include "cluster/hudterm_junction.hpp"

namespace nbt { namespace hudterm { namespace wbroute {

// Adjacent polygons share their exact cross-section. / Соседние полигоны имеют общий поперечный срез.
inline void stroke(const Path& path, int width, bool arrow, Shape& out) {
    const size_t last = path.pts.size() - 1;
    const size_t maxLegs = (kMaxPoints - 3) / 2 - 1;
    for (size_t first = 0; first < last;) {
        const size_t end = std::min(first + maxLegs, last);
        Poly p;
        p.type = kPolygon;
        for (size_t i = first; i <= end; ++i)
            p.pts.push_back(junction::offsetAt(path, i, -width/2));
        if (arrow && end == last) {
            const Point tip = path.pts.back();
            const int heading = path.heads.back();
            p.pts.push_back(shapes::along(tip.x, tip.y, heading, 0, -73));
            p.pts.push_back(shapes::along(tip.x, tip.y, heading, 103, 0));
            p.pts.push_back(shapes::along(tip.x, tip.y, heading, 0, 73));
        }
        for (size_t i = end + 1; i-- > first;)
            p.pts.push_back(junction::offsetAt(path, i, width/2));
        out.push_back(p);
        first = end;
    }
}

inline size_t draw(const Path& route, int white, int grey, Shape& design) {
    Path road = route;
    road.line(route.heads.back(), 103);
    stroke(road, grey, false, design);
    const size_t background = design.size();
    stroke(route, white, true, design);
    return background;
}
} } }
