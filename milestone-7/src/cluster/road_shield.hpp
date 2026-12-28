// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Road recognition and artwork are independent of terminal handles. / Выбор щитка не зависит от адресов приборки.
#pragma once
#include "cluster/utf16.hpp"
#include <algorithm>
#include <string.h>

namespace nbt { namespace hudterm {
typedef std::vector<uint16_t> TextUnits;
inline TextUnits textUnits(const std::string& value, size_t limit) {
    const std::vector<uint8_t> bytes = unicode::utf16be(value);
    TextUnits units;
    for (size_t i = 0; i + 1 < bytes.size() && units.size() < limit; i += 2)
        units.push_back(uint16_t(bytes[i] << 8 | bytes[i + 1]));
    if (!units.empty() && units.back() >= 0xD800 && units.back() <= 0xDBFF) units.pop_back();
    return units;
}
} }

namespace nbt { namespace signs {

enum Pixel { Outside, Border, Face };
enum Silhouette { Russian, Rectangle, Interstate, USHighway, Autobahn, Autostrada,
                  SouthAfricaPrimary, SouthAfricaSecondary, SouthAfricaTertiary };
typedef Pixel (*ShieldOutline)(int x, int y, int width, int height);

inline Pixel roundedOutline(int x, int y, int w, int h) {
    int corner = std::min(x, w-1-x) + std::min(y, h-1-y);
    if (corner < 3) return Outside;
    return x == 0 || y == 0 || x == w-1 || y == h-1 || corner == 3 ? Border : Face;
}

struct Shield {
    std::string label;
    uint32_t background, ink, border;
    ShieldOutline outline;
    Silhouette shape;
    size_t routeBegin, routeEnd; // UTF-16 indices in the street name. / Позиции номера в строке UTF-16.
    Shield() : background(0), ink(0xffffffff), border(0xffffffff), outline(roundedOutline), shape(Russian),
               routeBegin(0), routeEnd(0) {}
};

struct CountryProfile {
    const char* country;
    bool (*match)(const hudterm::TextUnits&, bool knownCountry, Shield&);
};

inline Shield recognize(const std::string& road, const char* country, const CountryProfile* profiles, size_t count) {
    const hudterm::TextUnits text = hudterm::textUnits(road, 255);
    Shield result;
    for (size_t i = 0; i < count; ++i) {
        bool known = country && *country;
        if (known && strcmp(country, profiles[i].country)) continue;
        Shield candidate;
        if (!profiles[i].match(text, known, candidate)) continue;
        if (!result.label.empty()) return Shield();
        result = candidate;
    }
    return result;
}
} }
