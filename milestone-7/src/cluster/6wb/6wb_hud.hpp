// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/hud_bmw.hpp"
#include "cluster/hud_roundabout_exit.hpp"

namespace nbt { namespace hudterm { namespace wb {

// Reuse the 6WA HUD art, with a separate output box for the F10/F11 projection.
// Используем графику проекции 6WA с отдельной областью для F10/F11.
inline Rect hudBox(int width, int height, bool separate) {
    if (!separate) { const Rect box = {0, 0, 125, 76}; return box; }
    if (width <= 0 || height <= 0 || (width >= 221 && height >= 158)) {
        const Rect box = {88, 12, 144, 82};
        return box;
    }
    const int h = height - height/8, w = std::min(width - width/8, h*4/5);
    const int fittedHeight = std::min(h, w*5/4);
    const Rect box = {(int16_t)((width-w)/2), (int16_t)((height-fittedHeight)/2),
                      (int16_t)((width+w)/2-1), (int16_t)((height+fittedHeight)/2-1)};
    return box;
}

inline Picture hudPicture(const ShapeSpec& spec, int exitNumber, bool far, const Rect& box, bool separate) {
    const JunctionColours colours = {7, 3, 4};
    Picture picture;
    if (far) {
        bmwFarArrow(colours.route, picture);
        bmwSymbol(spec, colours.route, picture);
    } else if (spec.kind == kShapeRoundabout) {
        HudProfile profile = k6wa;
        profile.canvas = hudBox(126, 77, false);
        const Rect glyph = {37, 23, 82, 68};
        profile.glyph = glyph;
        // The 6WA's single-plane ring preserves the roads and route on one 6WB image.
        // Кольцо 6WA для одного слоя сохраняет дороги и маршрут в одном поле 6WB.
        if (isRoundaboutExit(spec)) roundaboutExitPicture(spec, profile, picture);
        else ring60::picture(spec, profile, picture, exitNumber);
    } else if (bmwNearRoads(spec.aa_type, spec.exit != 0, spec.exit, colours, picture)) {
        bmwNearRoute(spec.aa_type, spec.exit != 0, spec.exit, colours, picture);
    } else {
        const Rect glyph = {37, 23, 82, 68};
        shapePicture(spec, glyph, colours.route, picture, true);
    }

    const int boxWidth = box.x1-box.x0, boxHeight = box.y1-box.y0;
    const int fitWidth = std::min(boxWidth, boxHeight*90/76);
    const int fitHeight = fitWidth*76/90;
    for (size_t i = 0; i < picture.size(); ++i)
        for (size_t j = 0; j < picture[i].poly.pts.size(); ++j) {
            Point& p = picture[i].poly.pts[j];
            const int x = std::max(0, std::min(125, (int)p.x));
            const int y = std::max(0, std::min(76, (int)p.y));
            if (separate) {
                // Fit the painted area of the 6WA artwork into the narrower projection window.
                // Вписываем видимую часть рисунка 6WA в более узкое окно проекции.
                p.x = (int16_t)(box.x0 + (boxWidth-fitWidth)/2 + std::max(0, std::min(90, x-16))*fitWidth/90);
                p.y = (int16_t)(box.y0 + (boxHeight-fitHeight)/2 + y*fitHeight/76);
            } else {
                p = shapes::pt(x, y);
            }
        }
    return picture;
}

} } }
