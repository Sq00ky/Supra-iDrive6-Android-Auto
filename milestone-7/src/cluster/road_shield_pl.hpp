// Polish highways / Дороги Польши
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {
inline bool plShield(const hudterm::TextUnits& text, bool knownCountry, Shield& shield) {
    static const RouteRule rules[] = {
        // A and S numbers are also used abroad (S in Austria), so they need the country.
        // Номера A и S есть и в других странах (S в Австрии), поэтому нужна явная страна.
        {"A", "A", 2, Rectangle, 0xffc1121c, false},
        {"S", "S", 2, Rectangle, 0xffc1121c, false},
        // National and voivodeship signs show the bare number, as on the road.
        // На щитках национальных и воеводских дорог указан только номер.
        {"DK", "", 2, Rectangle, 0xffc1121c, false},
        {"DROGA KRAJOWA", "", 2, Rectangle, 0xffc1121c, false},
        {"DW", "", 3, Rectangle, 0xffffd348, true},
        {"DROGA WOJEW\xD3" "DZKA", "", 3, Rectangle, 0xffffd348, true},
    };
    const size_t first = knownCountry ? 0 : 2, count = sizeof(rules)/sizeof(*rules);
    return matchRoutes(text, rules + first, count - first, shield);
}
} }
