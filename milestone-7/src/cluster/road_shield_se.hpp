// Swedish highways / Дороги Швеции
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {
inline bool seShield(const hudterm::TextUnits& text, bool, Shield& shield) {
    static const RouteRule rules[] = {
        {"RIKSV\xC4G", "", 3, Rectangle, 0xff0056a3, false},
        {"RV", "", 3, Rectangle, 0xff0056a3, false},
    };
    return matchRoutes(text, rules, shield);
}
} }
