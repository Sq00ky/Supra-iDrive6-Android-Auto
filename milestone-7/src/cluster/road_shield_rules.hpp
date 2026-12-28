// Shared route-token parsing and shield styles. / Общий разбор обозначений трасс и оформление щитков.
#pragma once
#include "cluster/road_shield.hpp"

namespace nbt { namespace signs {
inline bool routeSpace(uint16_t c) { return c == ' ' || c == '\t' || c == 0xa0 || c == 0x202f; }
inline bool routeDelimiter(uint16_t c) {
    return routeSpace(c) || c == '/' || c == ',' || c == ';' || c == '(' || c == ')' ||
           c == 0xab || c == 0xbb;
}
inline uint16_t routeLetter(uint16_t c) {
    if (c >= 'a' && c <= 'z') return c - 32;
    if (c == 0xe4) return 0xc4;
    if (c == 0xf3) return 0xd3;
    return c;
}
struct RouteRule {
    const char* prefix;
    const char* printed;
    unsigned digits;
    Silhouette shape;
    uint32_t face;
    bool dark;
};
inline bool matchRoutes(const hudterm::TextUnits& text, const RouteRule* rules, size_t count, Shield& shield) {
    for (size_t i = 0; i < text.size(); ++i) {
        if (i && !routeDelimiter(text[i-1])) continue;
        for (size_t r = 0; r < count; ++r) {
            const RouteRule& rule = rules[r];
            // Prefixes use Latin-1, including Swedish Ä and Polish Ó. / Префиксы записаны в Latin-1, включая шведскую Ä и польскую Ó.
            const unsigned char* p = (const unsigned char*)rule.prefix;
            size_t j = i;
            while (*p && j < text.size() && routeLetter(text[j]) == *p) { ++j; ++p; }
            if (*p) continue;
            while (j < text.size() && routeSpace(text[j])) ++j;
            if (j < text.size() && (text[j] == '-' || text[j] == 0x2010 || text[j] == 0x2011 || text[j] == 0x2013)) ++j;
            while (j < text.size() && routeSpace(text[j])) ++j;
            size_t start = j;
            while (j < text.size() && text[j] >= '0' && text[j] <= '9') ++j;
            if (j == start || j-start > rule.digits || (j < text.size() && !routeDelimiter(text[j]))) continue;
            shield.label = rule.printed;
            while (start < j) shield.label += (char)text[start++];
            shield.shape = rule.shape;
            shield.background = rule.face;
            shield.ink = shield.border = rule.dark ? 0xff000000 : 0xffffffff;
            shield.routeBegin = i;
            shield.routeEnd = j;
            return true;
        }
    }
    return false;
}
template<size_t N>
inline bool matchRoutes(const hudterm::TextUnits& text, const RouteRule (&rules)[N], Shield& shield) {
    return matchRoutes(text, rules, N, shield);
}
} }
