// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// iDrive's speller (RHMI <input>) on our Display density page: pure helpers, host-tested (tests/test_speller_input.cpp).
//
// Each speller press reaches the app as an raAction whose bmw::Parcel is a plain byte buffer (libCoreFramework:
// data pointer, size, read position; bounds-checked reads; a string is a big-endian u16 length then its chars). What
// exactly the speller puts there is not known yet (car / bench probe: the app logs the bytes), so the decoder takes a
// whole-buffer string first and otherwise the longest printable run, and the edit accepts the delete words remote
// RHMI apps see ("del", "delall") besides digits.
#ifndef NBT_SPELLER_INPUT_HPP
#define NBT_SPELLER_INPUT_HPP

#include <stddef.h>
#include <string>

namespace nbt {

inline bool spellerPrintable(unsigned char c) { return c >= 0x20 && c < 0x7f; }

// The key a speller press carries, "" when none is found.
inline std::string spellerText(const unsigned char* b, size_t n) {
    if (!b || !n) return std::string();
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

// "Smaller ##........ Larger" style bar for a DPI between lo and hi: `cells` cells, `on` / `off` per cell.
inline std::string spellerBar(int v, int lo, int hi, int cells, const char* on, const char* off) {
    if (hi <= lo || cells <= 0) return std::string();
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    const int n = ((v - lo) * cells + (hi - lo) / 2) / (hi - lo);
    std::string s;
    for (int i = 0; i < cells; ++i) s += i < n ? on : off;
    return s;
}

}  // namespace nbt

#endif
