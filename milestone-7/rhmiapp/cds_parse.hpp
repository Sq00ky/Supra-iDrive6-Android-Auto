// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_CDS_PARSE_HPP
#define NBT_CDS_PARSE_HPP

// Tiny readers for the CDS property texts the iDrive app subscribes to (JSON-like, UTF-8).
// Car-verified layout (2026-10-28): communication.callStatus0 = '{"callStatus":{"id":0,"state":3}}',
// callStatus1 = '{"callStatus":{"id":1,"state":0}}'. "id" is the phone line, "state" 0 = no call.

#include <stdlib.h>
#include <string.h>
#include <string>

#include "../src/radio/cds_tuner.hpp"

namespace nbt {

// Cap on the text read out of one CDS value, so a record whose string is not NUL-terminated cannot walk away (the car
// sends it NUL-terminated - existing code relies on that too - so this is defence in depth). Matches the bound the
// handlers in nbt_aad_app.cpp already apply to themselves (`while (p && p[n] && n < sizeof(text)-1)`).
static const size_t kCdsMaxChars = 192;

// Start of the value after "<key>": (a "<key>" not followed by ':' is a value, skipped); NULL when missing.
inline const char* cdsValueAt(const char* text, const char* key) {
    if (!text || !key) return NULL;
    char pat[48];
    const size_t kl = strlen(key);
    if (kl + 3 > sizeof(pat)) return NULL;
    pat[0] = '"';
    memcpy(pat + 1, key, kl);
    pat[kl + 1] = '"';
    pat[kl + 2] = 0;
    for (const char* p = strstr(text, pat); p; p = strstr(p + 1, pat)) {
        const char* v = p + kl + 2;
        while (*v == ' ') ++v;
        if (*v != ':') continue;
        for (++v; *v == ' '; ++v) {}
        return v;
    }
    return NULL;
}

// Integer after "<key>": anywhere in text; def when the key or a number is missing.
inline int cdsIntField(const char* text, const char* key, int def) {
    const char* p = cdsValueAt(text, key);
    if (!p || !(*p == '-' || (*p >= '0' && *p <= '9'))) return def;
    return atoi(p);
}

// UTF-16 (BMP) to UTF-8; control characters become ' ', surrogate code units '?'. Reads at most maxChars code units
// (0 = kCdsMaxChars), so a string that is not NUL-terminated stops at the cap.
inline std::string cdsUtf8(const unsigned short* text, size_t maxChars = 0) {
    std::string out;
    if (!text) return out;
    const size_t cap = maxChars ? maxChars : kCdsMaxChars;
    for (size_t i = 0; i < cap && text[i]; ++i) {
        unsigned c = text[i];
        if (c < 0x20) out += ' ';
        else if (c >= 0xD800 && c <= 0xDFFF) out += '?';
        else if (c < 0x80) out += (char)c;
        else if (c < 0x800) {
            out += (char)(0xC0 | (c >> 6));
            out += (char)(0x80 | (c & 0x3F));
        } else {
            out += (char)(0xE0 | (c >> 12));
            out += (char)(0x80 | ((c >> 6) & 0x3F));
            out += (char)(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// String value after "<key>":, with \" \\ and any other \x unescaped to x; "" when missing or not a string. At most
// kCdsMaxChars bytes, so a missing closing quote cannot run to the end of an unterminated record.
inline std::string cdsStrField(const char* text, const char* key) {
    std::string out;
    const char* p = cdsValueAt(text, key);
    if (!p || *p != '"') return out;
    for (++p; *p && *p != '"' && out.size() < kCdsMaxChars; ++p) {
        if (*p == '\\' && p[1]) ++p;
        out += *p;
    }
    return out;
}

// entertainment.tuner.statusCurrentSource / statusMetaInfo (UTF-8) into the merge.
inline void cdsTunerSource(CdsTunerMerge& m, const char* json) {
    m.source(cdsStrField(json, "sourceName"), cdsStrField(json, "playBackState"), cdsStrField(json, "objID"));
}

inline void cdsTunerMeta(CdsTunerMerge& m, const char* json) {
    m.meta(cdsStrField(json, "sourceName"), cdsStrField(json, "stationName"), cdsStrField(json, "title"),
           cdsStrField(json, "artist"));
}

// A phone line's "state": 0 idle, 1 ringing, 2 connected, 3 dialing, 9 a second call waiting. Unknown text (no "state")
// counts as no call, so a layout change can never pin the screen hold in "call in progress".
inline int cdsCallState(const char* text) { return cdsIntField(text, "state", 0); }
inline bool cdsCallActive(const char* text) { return cdsCallState(text) != 0; }

} // namespace nbt

#endif
