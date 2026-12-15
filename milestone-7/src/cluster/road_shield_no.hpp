// Norwegian highways / Дороги Норвегии
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {
inline bool noShield(const hudterm::TextUnits& text, bool, Shield& shield) {
    static const RouteRule rules[] = {
        {"RV", "", 2, Rectangle, 0xff007641, false},
        {"RIKSVEI", "", 2, Rectangle, 0xff007641, false},
        {"RIKSVEG", "", 2, Rectangle, 0xff007641, false},
        {"FV", "", 4, Rectangle, 0xffffffff, true},
        {"FYLKESVEI", "", 4, Rectangle, 0xffffffff, true},
        {"FYLKESVEG", "", 4, Rectangle, 0xffffffff, true},
    };
    return matchRoutes(text, rules, shield);
}
} }
