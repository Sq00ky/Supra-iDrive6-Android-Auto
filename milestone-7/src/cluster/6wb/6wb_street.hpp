// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/hudterm.hpp"
#include "cluster/text_window.hpp"

namespace nbt { namespace hudterm { namespace wb {

enum { ShieldPlaneWidth = 305, ShieldPlaneHeight = 44, ShieldWidth = 62, ShieldHeight = 26, ShieldGap = 6 };

// Model the native field as centred in the upper row. Its bounds and font metrics are estimated.
// Штатное поле считаем расположенным по центру верхней строки. Его границы и метрики шрифта оценочные.
enum {
    NativeStreetWidth = 192, NativeSpaceWidth = 6,
    NativeStreetRight = (ShieldPlaneWidth + NativeStreetWidth)/2,
    NativeStreetWidthWithShield = NativeStreetRight - ShieldWidth - ShieldGap
};

inline size_t nativeStreetLimit(bool hasShield) {
    return hasShield ? NativeStreetWidthWithShield : NativeStreetWidth;
}

// Whether a Latin-1 / Latin Extended-A code point is an uppercase letter (for the width estimate below).
inline bool latinUpper(unsigned code) {
    if (code >= 0x00C0 && code <= 0x00DE) return code != 0x00D7;
    if (code >= 0x0100 && code <= 0x0137) return (code & 1u) == 0;
    if (code >= 0x0139 && code <= 0x0148) return (code & 1u) == 1;
    if (code == 0x0149) return false;
    if (code >= 0x014A && code <= 0x0177) return (code & 1u) == 0;
    if (code == 0x0178) return true;
    if (code >= 0x0179 && code <= 0x017E) return (code & 1u) == 1;
    return false;
}

inline size_t nativeStreetAdvance(unsigned code, size_t units) {
    if (code < 0x80) {
        if (strchr(" .,'!Iijl", (int)code)) return NativeSpaceWidth;
        if (strchr("MWmw", (int)code)) return 18;
        return code >= 'A' && code <= 'Z' ? 14 : 11;
    }
    // Latin letters with diacritics (Polish ą ć ę ł ń ó ś ź ż etc.) use the plain Latin width estimate.
    if (code >= 0x00C0 && code <= 0x017F && code != 0x00D7 && code != 0x00F7)
        return latinUpper(code) ? 14 : 11;
    if (code >= 0x0400 && code <= 0x04FF) {
        if (code == 0x0406 || code == 0x0456) return NativeSpaceWidth; // Cyrillic І/і / Кириллические І/і
        if (code == 0x0416 || code == 0x0428 || code == 0x0429 ||
            code == 0x0436 || code == 0x0448 || code == 0x0449) return 18;
        return code < 0x0430 ? 14 : 12;
    }
    return 24*units;
}

// Trailing spaces position the string beside the shield or centre it in the full field.
// Пробелы в конце располагают строку рядом со щитком или по центру полного поля.
inline size_t nativeStreetPadding(size_t used, bool hasShield) {
    const size_t limit = nativeStreetLimit(hasShield);
    if (!used || used >= limit) return 0;
    const size_t free = limit - used;
    return hasShield ? free/NativeSpaceWidth : (free + NativeSpaceWidth)/(2*NativeSpaceWidth);
}
} } }
