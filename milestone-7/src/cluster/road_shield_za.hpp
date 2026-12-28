// South African numbered routes / Южноафриканские нумерованные трассы
#pragma once
#include "cluster/road_shield_rules.hpp"

namespace nbt { namespace signs {
inline bool zaShield(const hudterm::TextUnits& text, bool knownCountry, Shield& shield) {
    // R routes also collide with the Russian P family, so require NBT_ROAD_COUNTRY=ZA.
    if (!knownCountry) return false;
    for (size_t i = 0; i < text.size(); ++i) {
        if (i && !routeDelimiter(text[i - 1])) continue;

        const uint16_t letter = routeLetter(text[i]);
        if (letter != 'N' && letter != 'R') continue;

        size_t j = i + 1;
        while (j < text.size() && routeSpace(text[j])) ++j;
        if (j < text.size() && (text[j] == '-' || text[j] == 0x2010 ||
                               text[j] == 0x2011 || text[j] == 0x2013)) ++j;
        while (j < text.size() && routeSpace(text[j])) ++j;

        const size_t start = j;
        while (j < text.size() && text[j] >= '0' && text[j] <= '9') ++j;
        const size_t digits = j - start;
        if (!digits || digits > 3 || (j < text.size() && !routeDelimiter(text[j]))) continue;

        unsigned number = 0;
        for (size_t k = start; k < j; ++k) number = number * 10 + (text[k] - '0');

        // National N1-N21; provincial R21-R99; regional R101-R799.
        if (letter == 'N') {
            if (digits > 2 || number < 1 || number > 21) continue;
        } else if (digits == 2) {
            if (number < 21 || number > 99) continue;
        } else if (digits == 3) {
            if (number < 101 || number > 799) continue;
        } else {
            continue;
        }

        shield.label = std::string(1, (char)letter);
        for (size_t k = start; k < j; ++k) shield.label += (char)text[k];
        shield.routeBegin = i;
        shield.routeEnd = j;

        // Colours follow common SA practice: blue national, green provincial/regional,
        // with a white border and yellow legend (SADC RTSM Vol 4 allows blue or green).
        shield.border = 0xffffffff;
        if (letter == 'N') {
            shield.shape = SouthAfricaPrimary;
            shield.background = 0xff005eb8;
            shield.ink = 0xffffcd00;
        } else if (digits == 2) {
            shield.shape = SouthAfricaSecondary;
            shield.background = 0xff007b30;
            shield.ink = 0xffffe200;
        } else {
            shield.shape = SouthAfricaTertiary;
            shield.background = 0xff007b30;
            shield.ink = 0xffffe200;
        }
        return true;
    }
    return false;
}
} }
