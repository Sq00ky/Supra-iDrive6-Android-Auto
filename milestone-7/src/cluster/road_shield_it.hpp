// Italian highways / Дороги Италии
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {
inline bool itShield(const hudterm::TextUnits& text, bool, Shield& shield) {
    static const RouteRule rules[] = {
        {"A", "A", 3, Autostrada, 0xff007643, false},
        {"SS", "SS", 3, Rectangle, 0xff0056a3, false},
    };
    return matchRoutes(text, rules, shield);
}
} }
