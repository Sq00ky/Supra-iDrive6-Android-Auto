// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_CDS_PARSE_HPP
#define NBT_CDS_PARSE_HPP

// Tiny readers for the CDS property texts the iDrive app subscribes to (JSON-like, ASCII after UTF-16 narrowing).
// Car-verified layout (2026-10-28): communication.callStatus0 = '{"callStatus":{"id":0,"state":3}}',
// callStatus1 = '{"callStatus":{"id":1,"state":0}}'. "id" is the phone line, "state" 0 = no call.

#include <stdlib.h>
#include <string.h>
#include <string>

namespace nbt {

// Integer after "<key>": anywhere in text; def when the key or a number is missing.
inline int cdsIntField(const char* text, const char* key, int def) {
    if (!text || !key) return def;
    char pat[48];
    size_t kl = strlen(key);
    if (kl + 3 > sizeof(pat)) return def;
    pat[0] = '"';
    memcpy(pat + 1, key, kl);
    pat[kl + 1] = '"';
    pat[kl + 2] = 0;
    const char* p = strstr(text, pat);
    if (!p) return def;
    p += kl + 2;
    while (*p == ' ' || *p == ':') ++p;
    if (!(*p == '-' || (*p >= '0' && *p <= '9'))) return def;
    return atoi(p);
}

// UTF-16 (BMP) to UTF-8; control characters become ' ', surrogate code units '?'.
inline std::string cdsUtf8(const unsigned short* text) {
    std::string out;
    if (!text) return out;
    for (; *text; ++text) {
        unsigned c = *text;
        if (c < 0x20) out += ' ';
        else if (c < 0x80) out += (char)c;
        else if (c < 0x800) {
            out += (char)(0xC0 | (c >> 6));
            out += (char)(0x80 | (c & 0x3F));
        } else if (c >= 0xD800 && c <= 0xDFFF) out += '?';
        else {
            out += (char)(0xE0 | (c >> 12));
            out += (char)(0x80 | ((c >> 6) & 0x3F));
            out += (char)(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// String value after "<key>":, with \" \\ and any other \x unescaped to x; "" when missing or not a string.
inline std::string cdsStrField(const char* text, const char* key) {
    std::string out;
    if (!text || !key) return out;
    std::string pat = std::string("\"") + key + "\"";
    const char* p = strstr(text, pat.c_str());
    if (!p) return out;
    p += pat.size();
    while (*p == ' ' || *p == ':') ++p;
    if (*p != '"') return out;
    for (++p; *p && *p != '"'; ++p) {
        if (*p == '\\' && p[1]) ++p;
        out += *p;
    }
    return out;
}

// A phone line is in a call when its "state" is not 0. Unknown text (no "state") counts as no call, so a
// layout change can never pin the screen hold in "call in progress".
inline bool cdsCallActive(const char* text) { return cdsIntField(text, "state", 0) != 0; }

} // namespace nbt

#endif
