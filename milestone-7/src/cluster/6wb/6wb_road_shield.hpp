// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/road_shield_de.hpp"
#include "cluster/road_shield_it.hpp"
#include "cluster/road_shield_no.hpp"
#include "cluster/road_shield_pl.hpp"
#include "cluster/road_shield_ru.hpp"
#include "cluster/road_shield_se.hpp"
#include "cluster/road_shield_us.hpp"
#include "cluster/road_shield_za.hpp"

namespace nbt { namespace hudterm { namespace wb {
inline signs::Shield streetShield(const std::string& road, const char* country) {
    using namespace signs;
    static const CountryProfile profiles[] = {
        {"RU", russianShield}, {"US", usShield}, {"DE", deShield},
        {"IT", itShield}, {"NO", noShield}, {"SE", seShield}, {"PL", plShield},
        {"ZA", zaShield}
    };
    Shield shield = recognize(road, country, profiles, sizeof(profiles)/sizeof(*profiles));
    if (shield.label.empty() && (!country || (strcmp(country, "US") != 0 && strcmp(country, "ZA") != 0))) {
        static const RouteRule european[] = {{"E", "E", 3, Rectangle, 0xff007541, false}};
        TextUnits text = textUnits(road, 255);
        for (size_t i = 0; i < text.size(); ++i)
            if (text[i] == 0x0415 || text[i] == 0x0435) text[i] = 'E';
        matchRoutes(text, european, shield);
    }
    return shield;
}

inline bool sameShield(const signs::Shield& a, const signs::Shield& b) {
    return a.label == b.label && a.shape == b.shape && a.background == b.background &&
           a.ink == b.ink && a.border == b.border && a.outline == b.outline;
}

inline std::string streetWithoutShield(const std::string& road, const signs::Shield& shield) {
    if (shield.label.empty()) return road;
    size_t first = 0, last = 0, units = 0;
    while (last < road.size() && units < shield.routeEnd) {
        if (units == shield.routeBegin) first = last;
        const unsigned char lead = (unsigned char)road[last];
        const size_t bytes = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        last += std::min(bytes, road.size()-last);
        units += bytes == 4 ? 2 : 1;
    }
    // Drop separators adjoining the reference. / Убираем разделители рядом с номером трассы.
    while (first && strchr(" ,;/(", road[first - 1])) --first;
    while (last < road.size() && strchr(" ,;/)", road[last])) ++last;
    return road.substr(0, first) + (first && last < road.size() ? " " : "") + road.substr(last);
}
} } }
