// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// iDrive's speller (RHMI <input>) on our Display density page: pure helpers, host-tested (tests/test_speller_input.cpp).
//
// Each speller press reaches the app as an raAction whose bmw::Parcel is a plain byte buffer (libCoreFramework:
// data pointer, size, read position; bounds-checked reads). On the car (J29, NBTevo_T21424I) it is
//   [u16 BE raAction id][u16 BE length][length UTF-16BE chars]
// e.g. key "1" = 06 73 00 01 00 31 (action 1651), "delall" = 06 73 00 06 00 64 00 65 00 6c 00 61 00 6c 00 6c, and
// OK = 06 74 00 03 00 31 00 34 00 30 (action 1652) carrying the speller's whole text, "140". The decoder takes that
// layout first (also without the id), then an 8-bit string, then the longest printable run. Keys are digits or the
// delete words ("del", "delall"); OK's own text is the value (spellerOkValue).
#ifndef NBT_SPELLER_INPUT_HPP
#define NBT_SPELLER_INPUT_HPP

#include <stddef.h>
#include <string>

namespace nbt {

inline bool spellerPrintable(unsigned char c) { return c >= 0x20 && c < 0x7f; }

// [u16 BE length][length UTF-16BE chars] filling the buffer from `at` to its end. A char outside ASCII becomes '?'.
inline bool spellerUtf16At(const unsigned char* b, size_t n, size_t at, std::string& out) {
    if (at + 2 > n) return false;
    const size_t l = ((size_t)b[at] << 8) | b[at + 1];
    if (at + 2 + 2 * l != n) return false;
    out.clear();
    for (size_t i = 0; i < l; ++i) {
        const unsigned char hi = b[at + 2 + 2 * i], lo = b[at + 3 + 2 * i];
        out.push_back(hi == 0 && spellerPrintable(lo) ? (char)lo : '?');
    }
    return true;
}

// The key a speller press carries, "" when none is found.
inline std::string spellerText(const unsigned char* b, size_t n) {
    if (!b || !n) return std::string();
    std::string s;
    if (spellerUtf16At(b, n, 2, s) || spellerUtf16At(b, n, 0, s)) return s;   // the car: [id] length UTF-16BE
    if (n >= 3) {                                        // [u16 BE length][chars], the whole buffer
        const size_t l = ((size_t)b[0] << 8) | b[1];
        if (l > 0 && 2 + l == n) {
            bool ok = true;
            for (size_t i = 0; i < l; ++i) if (!spellerPrintable(b[2 + i])) { ok = false; break; }
            if (ok) return std::string((const char*)b + 2, l);
        }
    }
    size_t bestAt = 0, bestLen = 0;                      // else the longest printable run
    for (size_t i = 0; i < n;) {
        if (!spellerPrintable(b[i])) { ++i; continue; }
        size_t j = i;
        while (j < n && spellerPrintable(b[j])) ++j;
        if (j - i > bestLen) { bestAt = i; bestLen = j - i; }
        i = j;
    }
    return std::string((const char*)b + bestAt, bestLen);
}

enum SpellerEdit { SE_IGNORED, SE_APPENDED, SE_DELETED, SE_CLEARED, SE_FULL };

// Apply one key to the typed value: digits only, at most maxLen of them.
inline SpellerEdit spellerApply(std::string& value, const std::string& key, size_t maxLen) {
    std::string k;
    for (size_t i = 0; i < key.size(); ++i) {
        char c = key[i];
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c != ' ' && c != '_' && c != '-') k.push_back(c);
    }
    if (k == "delall" || k == "deleteall" || k == "clear" || k == "clearall") { value.clear(); return SE_CLEARED; }
    if (k == "del" || k == "delete" || k == "delsingle" || k == "backspace") {
        if (!value.empty()) value.erase(value.size() - 1);
        return SE_DELETED;
    }
    if (k.empty()) return SE_IGNORED;
    for (size_t i = 0; i < k.size(); ++i) if (k[i] < '0' || k[i] > '9') return SE_IGNORED;
    if (value.size() + k.size() > maxLen) return SE_FULL;
    value += k;
    return SE_APPENDED;
}

// The value OK sets: the speller's own text, which OK carries on the car, when it is a number of at most maxLen
// digits; else what the key presses built.
inline std::string spellerOkValue(const std::string& okText, const std::string& typed, size_t maxLen) {
    std::string v;
    if (spellerApply(v, okText, maxLen) == SE_APPENDED) return v;
    return typed;
}

}  // namespace nbt

#endif
