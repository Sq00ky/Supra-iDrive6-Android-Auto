// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Roundabout geometry and exit numerals. / Геометрия кольца и цифр номера съезда.
#pragma once
#include "cluster/6wb/6wb_route.hpp"

namespace nbt { namespace hudterm { namespace roundabout {

// Optical centrelines in an 80 × 128 design box. / Осевая линия цифр в сетке 80 × 128.
inline void numeral(int digit, int left, int top, Shape& out) {
    static const Point glyphs[10][24] = {
        {{40,0},{56,3},{68,14},{76,34},{78,64},{76,94},{68,114},{56,125},{40,128},{24,125},{12,114},{4,94},{2,64},{4,34},{12,14},{24,3},{40,0}},
        {{12,26},{42,3},{42,128}},
        {{4,27},{12,12},{25,3},{42,1},{58,4},{70,14},{75,28},{74,42},{67,56},{55,70},{5,125},{77,125}},
        {{6,15},{20,5},{38,1},{56,3},{69,12},{73,26},{70,42},{59,54},{42,61},{28,62}},
        {{59,128},{59,3},{3,86},{80,86}},
        {{72,3},{15,3},{10,59},{25,52},{43,51},{60,56},{71,67},{75,84},{73,101},{65,116},{51,125},{34,128},{17,124},{4,115}},
        {{66,2},{48,6},{31,16},{17,33},{8,53},{5,79},{7,100},{16,116},{30,126},{48,128},{63,121},{73,107},{76,90},{72,73},{61,61},{45,55},{28,57},{14,65},{5,79}},
        {{3,3},{77,3},{29,128}},
        {{40,61},{23,57},{11,46},{7,32},{10,17},{21,5},{40,1},{58,5},{70,17},{73,32},{69,47},{56,57},{40,61}},
        {{14,127},{34,121},{51,108},{65,89},{73,66},{75,43},{72,25},{62,9},{47,2},{30,2},{15,10},{6,25},{4,42},{9,59},{21,70},{37,74},{54,71},{67,60},{74,46}}
    };
    static const unsigned counts[] = {17,3,12,10,4,14,19,3,13,19};
    static const Point three[] = {{38,62},{55,65},{68,74},{74,88},{73,103},{65,116},{51,125},{33,128},{17,124},{4,115}};
    static const Point eight[] = {{40,61},{59,66},{72,77},{77,93},{74,109},{62,122},{45,128},{29,127},{14,120},{5,106},{3,92},{8,77},{21,66},{40,61}};
    for (int part = 0; part < ((digit == 3 || digit == 8) ? 2 : 1); ++part) {
        const Point* points = !part ? glyphs[digit] : digit == 3 ? three : eight;
        unsigned n = !part ? counts[digit] : digit == 3 ? sizeof(three)/sizeof(*three) : sizeof(eight)/sizeof(*eight);
        Path path;
        for (unsigned i = 0; i < n; ++i) {
            path.pts.push_back(shapes::pt(left + points[i].x, top + points[i].y));
            if (!i) continue;
            int dx = points[i].x - points[i-1].x, dy = points[i].y - points[i-1].y;
            int best = 0, score = -dy * icos(0);
            for (int a = 10; a < 360; a += 10) {
                int projection = dx * isin(a) - dy * icos(a);
                if (projection > score) { best = a; score = projection; }
            }
            path.heads.push_back(best);
        }
        out.push_back(thickPath(path, 18));
    }
}

inline size_t draw(const ShapeSpec& spec, int number, Shape& out, int routeWidth, int roadWidth) {
    const int cx = 500, cy = 458, radius = 218;
    out.push_back(shapes::band(cx, cy, radius-roadWidth/2, radius+roadWidth/2, 0, 180, 28));
    out.push_back(shapes::band(cx, cy, radius-roadWidth/2, radius+roadWidth/2, 180, 360, 28));
    if (number > 0 && number < 100) {
        if (number >= 10) numeral(number / 10, cx - 93, cy - 64, out);
        numeral(number % 10, number >= 10 ? cx + 13 : cx - 40, cy - 64, out);
    }
    const int dir = spec.clockwise ? 1 : -1;
    if (!spec.exit) {
        // Show the direction around the ring while the exit angle is unknown.
        // Показываем направление движения по кольцу, пока угол съезда неизвестен.
        Path entry;
        entry.start(cx, 924);
        entry.line(0, 924 - cy - radius);
        wbroute::stroke(entry, roadWidth, false, out);
        const size_t background = out.size();
        wbroute::stroke(entry, routeWidth, false, out);
        for (int bearing = 0; bearing < 360; bearing += 120) {
            const int start = bearing + dir * 20;
            const Point first = shapes::along(cx, cy, start, radius, 0);
            Path arc;
            arc.start(first.x, first.y);
            arc.arc(cx, cy, radius, start, start + dir * 66, 6);
            wbroute::stroke(arc, routeWidth, true, out);
        }
        return background;
    }

    // Two tangent fillets join the radial roads to the ring.
    // Касательные дуги плавно соединяют въезд и съезд с кольцом.
    const int heading = 180 + dir * spec.exit;
    const int trim = std::min(16, spec.exit / 3);
    const int first = 180 + dir * trim;
    const int last = heading - dir * trim;
    const int sine = isin(trim);
    const int fillet = radius * sine / (4096 - sine);
    const int join = mulTrig(radius + fillet, icos(trim));
    Path path;
    path.start(cx, 924);
    path.line(0, 924 - cy - join);
    if (fillet) {
        const Point centre = shapes::along(cx, cy, first, radius + fillet, 0);
        path.arc(centre.x, centre.y, fillet, 180 - dir * 90, first - dir * 180, 6);
    }
    path.arc(cx, cy, radius, first, last, 5);
    if (fillet) {
        const Point centre = shapes::along(cx, cy, last, radius + fillet, 0);
        path.arc(centre.x, centre.y, fillet, last - dir * 180, heading - dir * 270, 6);
    }
    path.line(heading, radius + 112 - join);
    return wbroute::draw(path, routeWidth, roadWidth, out);
}
} } }
