// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Controller buttons page (iDrive menu: Settings > Screen & controls > Controller buttons, issue #474): which Android
// Auto key each iDrive controller hard key sends, chosen by pressing the button itself. The driver picks a function
// (Call, Media, ...), the app asks nbt-aad to listen, the next hard key pressed gets that function. iDrive receives
// the same press and opens that button's own screen first (we only observe the controller); the app then brings its
// page back and says so up front.
//
// Shared by nbt-aad (car/ccs_input.cpp: sees the press, saves it, applies it at once) and the iDrive app
// (rhmiapp/nbt_aad_app.cpp: the pages). Pure logic, host-tested in tests/test_key_assign.cpp. The app compiles with
// only -I./plugin, so sibling headers are included by relative path.
#ifndef CAR_KEY_ASSIGN_HPP
#define CAR_KEY_ASSIGN_HPP

#include "../aa_keys.hpp"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

namespace nbt {
namespace keys {

// Hard-key slots, same order and defaults as CcsDecoder (test_key_assign checks it).
enum { kSlots = 7 };
inline const char* slotName(int s) {
    static const char* const n[kSlots] = { "MENU", "BACK", "OPTIONS", "COM", "MEDIA", "NAV", "MAP" };
    return (s >= 0 && s < kSlots) ? n[s] : "?";
}
inline uint32_t defaultKey(int s) {
    static const uint32_t k[kSlots] = { AAK_HOME, AAK_BACK, 0, AAK_CALL, AAK_MEDIA, AAK_NAVIGATION, AAK_NAVIGATION };
    return (s >= 0 && s < kSlots) ? k[s] : 0;
}
inline int slotByName(const char* n) {
    for (int s = 0; n && s < kSlots; ++s) if (!strcmp(n, slotName(s))) return s;
    return -1;
}
// The name printed on the key, for the pages ("OPTION" on the controller, OPTIONS in NBT_KEY_OPTIONS).
inline const char* buttonLabel(int s) { return s == 2 ? "OPTION" : slotName(s); }
// MENU and BACK keep their keys: on the capture page they cancel, and Android Auto always keeps Home and Back.
inline bool assignable(int s) { return s >= 2 && s < kSlots; }

// The functions the page offers, in page order (hmiState 31 + index). 0 = iDrive only: the key is not sent to the phone.
enum { kFunctions = 8 };
inline uint32_t functionKey(int f) {
    static const uint32_t k[kFunctions] = { AAK_CALL, AAK_MEDIA, AAK_NAVIGATION, AAK_MEDIA_PLAY_PAUSE, AAK_MEDIA_NEXT,
                                            AAK_MEDIA_PREVIOUS, AAK_SEARCH, 0 };
    return (f >= 0 && f < kFunctions) ? k[f] : 0;
}
inline int functionOf(uint32_t key) {
    for (int f = 0; f < kFunctions; ++f) if (functionKey(f) == key) return f;
    return -1;
}

static const char* const kKeyFileName = "keys";   // data dir: "SLOT=keycode" lines, only the buttons that differ
// app -> nbt-aad: the keycode the next pressed button gets. The app rewrites it every second while a capture page is up,
// so it goes stale by itself once the page is left (kLearnFreshS) - the press that leaves the page still finds it.
static const char* const kLearnPath = "/dev/shmem/nbt-aad-keylearn";
// nbt-aad -> app: "assign COM 65537", "env COM 65537" (nbt-aad.env sets that button), "cancel BACK".
static const char* const kLearnDonePath = "/dev/shmem/nbt-aad-keylearn.done";
static const unsigned kLearnFreshS = 3;

struct Map {
    bool set[kSlots];
    uint32_t key[kSlots];
    Map() { clear(); }
    void clear() { for (int s = 0; s < kSlots; ++s) { set[s] = false; key[s] = 0; } }
    bool empty() const { for (int s = 0; s < kSlots; ++s) if (set[s]) return false; return true; }
};

// "COM=65537\nMAP=5\n" (any line ending). Unknown names, MENU / BACK and keys that are not a page function are skipped.
inline void parse(const char* text, Map& m) {
    m.clear();
    while (text && *text) {
        const char* end = text;
        while (*end && *end != '\n' && *end != '\r') ++end;
        char line[48];
        size_t l = (size_t)(end - text);
        if (l >= sizeof(line)) l = sizeof(line) - 1;
        memcpy(line, text, l);
        line[l] = 0;
        char* eq = strchr(line, '=');
        if (eq) {
            *eq = 0;
            const int s = slotByName(line);
            char* stop = NULL;
            const unsigned long k = strtoul(eq + 1, &stop, 0);
            if (s >= 0 && assignable(s) && stop != eq + 1 && functionOf((uint32_t)k) >= 0) { m.set[s] = true; m.key[s] = (uint32_t)k; }
        }
        text = end;
        while (*text == '\n' || *text == '\r') ++text;
    }
}
inline std::string format(const Map& m) {
    std::string out;
    for (int s = 0; s < kSlots; ++s) {
        if (!m.set[s]) continue;
        char l[48];
        snprintf(l, sizeof(l), "%s=%u\n", slotName(s), (unsigned)m.key[s]);
        out += l;
    }
    return out;
}
// One button to one key; the default key is no entry at all, so the file only lists what differs.
inline void put(Map& m, int s, uint32_t key) {
    if (s < 0 || s >= kSlots) return;
    m.set[s] = key != defaultKey(s);
    m.key[s] = m.set[s] ? key : 0;
}
// What every button sends: nbt-aad.env (NBT_KEY_<SLOT>) > the page's file > the default.
inline void effective(const Map& file, const Map& env, uint32_t out[kSlots]) {
    for (int s = 0; s < kSlots; ++s) out[s] = env.set[s] ? env.key[s] : file.set[s] ? file.key[s] : defaultKey(s);
}
// The buttons that send `key`, e.g. "COM, MAP"; "-" when none does.
inline std::string buttonsFor(uint32_t key, const uint32_t eff[kSlots]) {
    std::string out;
    for (int s = 0; s < kSlots; ++s) {
        if (eff[s] != key) continue;
        if (!out.empty()) out += ", ";
        out += buttonLabel(s);
    }
    return out.empty() ? std::string("-") : out;
}

// One-tap layouts on the page. ID4 (#474): the top-right MAP button makes calls, the bottom-left COM button opens media.
enum { kCustom = -1, kStandard = 0, kId4 = 1 };
inline void presetMap(int p, Map& m) {
    m.clear();
    if (p == kId4) { put(m, slotByName("MAP"), AAK_CALL); put(m, slotByName("COM"), AAK_MEDIA); }
}
inline int presetOf(const uint32_t eff[kSlots]) {
    for (int p = kStandard; p <= kId4; ++p) {
        Map pm, none;
        presetMap(p, pm);
        uint32_t e[kSlots];
        effective(pm, none, e);
        bool same = true;
        for (int s = 0; s < kSlots; ++s) same = same && e[s] == eff[s];
        if (same) return p;
    }
    return kCustom;
}

// The request file: the keycode in decimal. False for anything that is not a page function.
inline bool parseRequest(const char* text, uint32_t& key) {
    if (!text) return false;
    char* stop = NULL;
    const unsigned long k = strtoul(text, &stop, 10);
    if (stop == text || functionOf((uint32_t)k) < 0) return false;
    key = (uint32_t)k;
    return true;
}

// What a hard-key press does while the page listens.
enum Learn { kLearnNone = 0, kLearnCancel, kLearnEnv, kLearnAssign };
inline Learn decide(bool requestFresh, int slot, bool envSetsSlot) {
    if (!requestFresh || slot < 0 || slot >= kSlots) return kLearnNone;
    if (!assignable(slot)) return kLearnCancel;
    return envSetsSlot ? kLearnEnv : kLearnAssign;
}
inline bool fresh(long fileTime, long now) {
    const long d = now >= fileTime ? now - fileTime : fileTime - now;
    return d <= (long)kLearnFreshS;
}

struct Done {
    Learn what;
    int slot;
    uint32_t key;
    Done() : what(kLearnNone), slot(-1), key(0) {}
};
inline std::string doneText(Learn l, int slot, uint32_t key) {
    char b[48];
    snprintf(b, sizeof(b), "%s %s %u\n", l == kLearnAssign ? "assign" : l == kLearnEnv ? "env" : "cancel", slotName(slot),
             (unsigned)key);
    return b;
}
inline bool parseDone(const char* text, Done& d) {
    char w[12] = "", n[12] = "";
    unsigned k = 0;
    if (!text || sscanf(text, "%11s %11s %u", w, n, &k) < 2) return false;
    d.what = !strcmp(w, "assign") ? kLearnAssign : !strcmp(w, "env") ? kLearnEnv : !strcmp(w, "cancel") ? kLearnCancel
                                                                                                          : kLearnNone;
    d.slot = slotByName(n);
    d.key = k;
    return d.what != kLearnNone && d.slot >= 0;
}

} // namespace keys
} // namespace nbt

#endif
