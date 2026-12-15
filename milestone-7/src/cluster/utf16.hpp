// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Common cluster string encoding. / Общая кодировка строк приборных панелей.
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

namespace nbt { namespace unicode {
// UTF-8 to UTF-16BE with replacement. / UTF-8 в UTF-16BE с заменой ошибочных символов.
inline std::vector<uint8_t> utf16be(const std::string& s) {
    std::vector<uint8_t> o;
    size_t i = 0;
    while (i < s.size()) {
        uint8_t c = (uint8_t)s[i];
        uint32_t cp = 0xFFFD;
        size_t n = 1;
        if (c < 0x80) cp = c;
        else if ((c & 0xE0) == 0xC0) { n = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { n = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { n = 4; cp = c & 0x07; }
        if (n > 1) {
            if (i + n > s.size()) { cp = 0xFFFD; n = 1; }
            else for (size_t k = 1; k < n; ++k) {
                uint8_t d = (uint8_t)s[i + k];
                if ((d & 0xC0) != 0x80) { cp = 0xFFFD; n = 1; break; }
                cp = (cp << 6) | (d & 0x3F);
            }
        }
        if ((n == 2 && cp < 0x80) || (n == 3 && cp < 0x800) || (n == 4 && cp < 0x10000) ||
            cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = 0xFFFD;
        i += n;
        if (cp >= 0x10000) {
            cp -= 0x10000;
            uint16_t hi = (uint16_t)(0xD800 | (cp >> 10)), lo = (uint16_t)(0xDC00 | (cp & 0x3FF));
            o.push_back((uint8_t)(hi >> 8)); o.push_back((uint8_t)hi);
            o.push_back((uint8_t)(lo >> 8)); o.push_back((uint8_t)lo);
        } else {
            o.push_back((uint8_t)(cp >> 8)); o.push_back((uint8_t)cp);
        }
    }
    return o;
}

} }
