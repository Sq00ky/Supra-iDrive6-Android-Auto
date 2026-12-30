// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Russian route markings and sign colours. / Обозначения и цвета российских дорожных щитков.
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {

inline bool russianShield(const hudterm::TextUnits& text, bool knownCountry, Shield& shield) {
    for (size_t i = 0; i < text.size(); ++i) {
        if (i && !routeDelimiter(text[i - 1])) continue;
        char family;
        switch (text[i]) {
            case 'M': case 'm': case 0x041C: case 0x043C: family = 'M'; break;
            case 'A': case 'a': case 0x0410: case 0x0430: family = 'A'; break;
            case 'R': case 'r': case 'P': case 'p': case 0x0420: case 0x0440: family = 'P'; break;
            case 'E': case 'e': case 0x0415: case 0x0435: family = 'E'; break;
            default: continue;
        }
        // Latin A1 alone does not identify a country. / Латинское A1 не определяет страну.
        if (!knownCountry && ((text[i] < 128 && family == 'A') || family == 'E')) continue;
        size_t j = i + 1;
        if (j < text.size() && (text[j] == '-' || text[j] == ' ' || text[j] == 0x2011 || text[j] == 0x2013)) ++j;
        std::string number;
        while (j < text.size() && text[j] >= '0' && text[j] <= '9') number += (char)text[j++];
        if (number.empty() || number.size() > 3 || (j < text.size() && !routeDelimiter(text[j]))) continue;
        const char* prefix = family == 'M' ? "М" : family == 'A' ? "А" : family == 'P' ? "Р" : "E";
        shield.label = std::string(prefix) + (family == 'E' ? "" : "-") + number;
        shield.background = (family == 'E' || (family == 'M' && number == "11")) ? 0xff00793c : 0xff0055aa;
        shield.routeBegin = i;
        shield.routeEnd = j;
        return true;
    }
    return false;
}
} }
