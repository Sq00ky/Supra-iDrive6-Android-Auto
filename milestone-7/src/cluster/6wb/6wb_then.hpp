#pragma once
#include "cluster/6wb/6wb_maneuvers.hpp"

namespace nbt { namespace hudterm { namespace wb {

// TF11's separate maneuver layer. / Отдельный слой манёвра TF11.
enum { ThenA = 0x1D, ThenB = 0x1E };
inline Picture thenPicture(const kombinav::FollowingManeuver& step) {
    Picture picture;
    const Rect arrow = {53, 3, 91, 40};
    if (step.type)
        maneuverPicture(shapeFor(step.type, step.angle != 0, step.angle), step.number, arrow, 4, 4, picture);
    return picture;
}

} } }
