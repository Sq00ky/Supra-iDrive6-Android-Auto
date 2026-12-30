// German highways / Дороги Германии
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {
inline bool deShield(const hudterm::TextUnits& text, bool, Shield& shield) {
    static const RouteRule rules[] = {
        {"A", "", 3, Autobahn, 0xff0055a2, false},
        {"B", "", 3, Rectangle, 0xffffd348, true},
    };
    return matchRoutes(text, rules, shield);
}
} }
