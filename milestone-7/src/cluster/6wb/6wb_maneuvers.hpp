// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Fit maneuver artwork to the supplied viewport. / Компоновка манёвра в заданной области.
#pragma once
#include "cluster/6wb/6wb_roundabout.hpp"

namespace nbt { namespace hudterm { namespace wb {

// Use the same route weight as the roundabout and a wider secondary road.
// Толщина маршрута как у кольца, второстепенная дорога чуть шире.
inline size_t drawGuidanceArrow(const ShapeSpec& spec, Shape& design, int route, int road) {
    const int side = spec.angle < 0 ? -1 : 1;
    const int bend = abs(spec.angle);
    Path path;
    if (spec.kind == kShapeUTurn) {
        const int radius = 175, x = 500 - side * radius;
        design.push_back(shapes::bar(x, 455, 0, 330, road));
        path.start(x, 925);
        path.line(0, 470);
        path.arc(500, 455, radius, -side * 90, side * 90, 5);
        path.line(180, 218);
    } else if ((spec.aa_type >= 13 && spec.aa_type <= 20) ||
               spec.aa_type == 27 || spec.aa_type == 28) {
        const bool ramp = spec.aa_type <= 20;
        const int angle = ramp ? 32 : 28;
        const int x = 500 + side * (ramp ? 125 : 85);
        const int length = ramp ? 495 : 360;
        const int y = ramp ? 460 : 520;
        const Point start = shapes::along(x, y, 180 + side * angle, length, 0);
        design.push_back(shapes::bar(x, 925, 0, 925 - y, road));
        path.start(start.x, start.y);
        // Tangent arc between ramp and main road. / Касательная дуга между съездом и основной дорогой.
        const int radius = 240;
        const int trim = radius * isin(angle/2) / icos(angle/2);
        path.line(side * angle, length - trim);
        const Point join = path.pts.back();
        const int bearing = side * (angle + 90);
        const Point centre = shapes::along(join.x, join.y, bearing + 180, radius, 0);
        path.arc(centre.x, centre.y, radius, bearing, side * 90, 5);
        path.line(0, path.pts.back().y - 215);
    } else {
        const int stemX = 500 - side * (bend >= 90 ? 170 : bend ? 80 : 0);
        const int bendY = bend > 90 ? 415 : 540;
        path.start(stemX, 925);
        if (bend) {
            const int branch = spec.stub == kNoStub ? 0 : spec.stub;
            design.push_back(shapes::bar(stemX, bendY, branch, 310, road));
            const int radius = 155;
            path.line(0, 925 - bendY);
            path.arc(stemX + side * radius, bendY, radius, -side * 90, -side * 90 + spec.angle, 5);
            path.line(spec.angle, bend >= 90 ? 250 : 210);
        } else {
            path.line(0, 670);
        }
    }
    return wbroute::draw(path, route, road, design);
}

inline void maneuverPicture(const ShapeSpec& spec, int exitNumber, const Rect& box,
                            uint8_t bright, uint8_t other, Picture& picture) {
    // At 158 px, the white shaft is 9 px and the grey road is 17 px, up from 15.
    // В поле 158 px белая стрелка имеет ширину 9 px, серая дорога расширена с 15 до 17 px.
    const int routeWidth = 56, roadWidth = 108;
    Shape design, fitted;
    size_t backgroundCount = 0;
    if (spec.kind == kShapeArrow || spec.kind == kShapeUTurn) backgroundCount = drawGuidanceArrow(spec, design, routeWidth, roadWidth);
    else if (spec.kind == kShapeRoundabout) backgroundCount = roundabout::draw(spec, exitNumber, design, routeWidth, roadWidth);
    else drawShape(spec, design);
    fitShape(design, box, fitted);
    for (size_t i = 0; i < fitted.size(); ++i) {
        Item item;
        item.colour = i < backgroundCount ? other : bright;
        item.poly = fitted[i];
        picture.push_back(item);
    }
}

inline void farPicture(const ShapeSpec& spec, int exitNumber, uint8_t bright, uint8_t other, Picture& picture) {
    // The 6WA-inspired outline in 6WB pixels, with room for a symbol over the right shoulder.
    // Контур на основе 6WA в пикселях 6WB, с местом под значок над правым плечом.
    static const Point rim[] = {
        {84,146}, {84,90}, {66,90}, {98,58}, {130,90}, {112,90}, {112,146},
        {106,146}, {106,84}, {116,84}, {98,66}, {80,84}, {90,84}, {90,146}
    };
    Item arrow;
    arrow.colour = bright;
    arrow.poly.type = kPolygon;
    arrow.poly.pts.assign(rim, rim + sizeof(rim)/sizeof(*rim));
    picture.push_back(arrow);
    const Rect symbol = {124, 9, 189, 74};
    maneuverPicture(spec, exitNumber, symbol, bright, other, picture);
}

} } }
