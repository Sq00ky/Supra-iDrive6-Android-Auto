// US highways / Дороги США
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {
inline bool usShield(const hudterm::TextUnits& text, bool, Shield& shield) {
    static const RouteRule rules[] = {
        {"I", "", 3, Interstate, 0xff164598, false},
        {"INTERSTATE", "", 3, Interstate, 0xff164598, false},
        {"US", "", 3, USHighway, 0xffffffff, true},
        {"U.S.", "", 3, USHighway, 0xffffffff, true},
        {"US ROUTE", "", 3, USHighway, 0xffffffff, true},
        {"US HIGHWAY", "", 3, USHighway, 0xffffffff, true},
    };
    return matchRoutes(text, rules, shield);
}
} }
