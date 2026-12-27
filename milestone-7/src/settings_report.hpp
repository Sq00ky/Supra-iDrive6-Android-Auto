// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// The [Settings] lines at the top of every nbt-aad log (main.cpp logSettingsAtStart): what this run was configured
// with, so a log attached to an issue answers "which settings?" by itself. Two sources:
//   - the NBT_ variables nbt-aad started with (nbt-aad.env, plus whatever the starter added), passwords masked and
//     the VIN shortened, since these logs get posted publicly;
//   - every file in the settings dir: an empty file is a ticked box, a short one a menu choice (vehicle=bmw,
//     vid-dpi=150, keys=COM=65537;MAP=5), anything longer only its size. Listing the dir instead of a list of names
//     keeps every new menu page covered without touching this file.
// Pure formatting, host-tested in tests/test_settings_report.cpp.
#ifndef NBT_SETTINGS_REPORT_HPP
#define NBT_SETTINGS_REPORT_HPP

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <string>

namespace nbt {
namespace report {

// A value nobody should paste into a public issue (any case: NBT_WFD_PASS, a settings file named wfd-pass).
inline bool secretName(const char* name) {
    if (!name) return false;
    std::string up(name);
    for (size_t i = 0; i < up.size(); ++i) if (up[i] >= 'a' && up[i] <= 'z') up[i] = (char)(up[i] - 'a' + 'A');
    static const char* const k[] = { "PASS", "PSK", "SECRET", "TOKEN", "PRIVATE" };
    for (size_t i = 0; i < sizeof(k) / sizeof(k[0]); ++i) if (up.find(k[i]) != std::string::npos) return true;
    return false;
}
// NBT_VIN (not NBT_DRIVING_...: "VIN" must end the name).
inline bool vinName(const char* name) {
    const size_t n = name ? strlen(name) : 0;
    return n >= 3 && !strcmp(name + n - 3, "VIN");
}

// The value as the log shows it.
inline std::string envValue(const char* name, const char* value) {
    const std::string v = value ? value : "";
    char b[64];
    if (secretName(name)) {
        snprintf(b, sizeof(b), v.empty() ? "(empty)" : "(set, %u characters, not shown)", (unsigned)v.size());
        return b;
    }
    if (vinName(name) && v.size() > 7) {                 // WBA...2345: enough to tell two cars apart in a thread
        snprintf(b, sizeof(b), "%s...%s", v.substr(0, 3).c_str(), v.substr(v.size() - 4).c_str());
        return b;
    }
    return v;
}

// Files the settings dir holds that are not settings: half-written saves and backups.
inline bool skipFile(const char* name) {
    if (!name || name[0] == '.' || !name[0]) return true;
    const size_t n = strlen(name);
    static const char* const tails[] = { ".next", ".tmp", ".bak", "~" };
    for (size_t i = 0; i < sizeof(tails) / sizeof(tails[0]); ++i) {
        const size_t t = strlen(tails[i]);
        if (n >= t && !strcmp(name + n - t, tails[i])) return true;
    }
    return false;
}

enum { kShowMax = 64 };   // longer files: only their size

// One settings file: "autostart" (empty = ticked), "vehicle=bmw", "keys=COM=65537;MAP=5", "spp-model (120 bytes)".
// `content` holds up to `got` bytes of the file (size = its whole size).
inline std::string fileEntry(const char* name, const char* content, size_t got, size_t size) {
    std::string out = name ? name : "?";
    char b[48];
    if (size == 0) return out;
    bool text = size <= kShowMax && got == size && !secretName(out.c_str()) && !strstr(out.c_str(), "cert") &&
                !strstr(out.c_str(), "pem");
    for (size_t i = 0; text && i < got; ++i) {
        const unsigned char c = (unsigned char)content[i];
        if (c < 32 && c != '\n' && c != '\r' && c != '\t') text = false;
        if (c == 127) text = false;
    }
    if (!text) {
        snprintf(b, sizeof(b), " (%u bytes)", (unsigned)size);
        return out + b;
    }
    std::string v;
    for (size_t i = 0; i < got; ++i) {
        const char c = content[i];
        if (c == '\r') continue;
        if (c == '\n') { if (!v.empty() && v[v.size() - 1] != ';') v += ';'; continue; }
        v += c == '\t' ? ' ' : c;
    }
    while (!v.empty() && (v[v.size() - 1] == ';' || v[v.size() - 1] == ' ')) v.erase(v.size() - 1);
    return v.empty() ? out : out + "=" + v;
}

} // namespace report
} // namespace nbt

#endif
