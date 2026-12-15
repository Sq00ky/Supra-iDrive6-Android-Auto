// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Who gets the cluster's picture area (the map window kombi-player draws into), highest first:
//   1 OEM          the car's own navigation: an iDrive route (system log, cluster/nav_core.hpp FactoryRouteWatch) or the
//                  factory navigation drawing on a 6WA's terminal. nbt-aad steps back: kombi-player is stopped, which
//                  releases the Guidance graph and the picture, and nothing of ours is drawn until it is over.
//   2 Third party  a program that is not nbt-aad drawing on the cluster: a Screen window on the cluster's display
//                  (dpy-2) that is neither ours, nor our decoder's, nor the factory navigation's window 1056. nbt-aad
//                  steps back the same way.
//   3 Diagnostics  the temperatures page (car/engine_temps.hpp, temps_card.hpp), while its box is ticked.
//   4 Navigation   the phone's map while Android Auto has a route up.
//   5 Media        the media card (media_card.hpp) while music plays. "Media card before navigation" swaps 4 and 5.
// With none of them, the phone's map as before (no route, no music, or the media card off).
// A step back starts at once and ends 3 s after the last sign of the other party, so a flickering signal does not
// make the map flash. Pure apart from scanClusterWindows (reads /dev/screen): tests/test_picture_priority.cpp.
#pragma once
#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace aa_cluster {
namespace priority {

enum Owner { StepBack = 0, Diagnostics, Navigation, Media, Map };

inline const char* owner_name(Owner o) {
    static const char* const n[] = {"step back", "diagnostics", "navigation", "media", "map"};
    return n[o];
}

struct Inputs {
    bool oem;           // 1
    bool third_party;   // 2
    bool diagnostics;   // 3: the temperatures page is switched on
    bool route;         // 4: Android Auto has a route up
    bool media;         // 5: the media card is switched on and music plays
    bool media_first;   // "Media card before navigation": 5 above 4
};

inline Owner pick(const Inputs& in) {
    if (in.oem || in.third_party) return StepBack;
    if (in.diagnostics) return Diagnostics;
    if (in.media && (in.media_first || !in.route)) return Media;
    return in.route ? Navigation : Map;
}
// Navigation and Map are both the phone's own stream; the other three are not.
inline bool phone_map(Owner o) { return o == Navigation || o == Map; }

// On at once, off only after `hold_ms` without the signal. Wrap-safe millisecond clock.
struct Hold {
    bool on;
    uint32_t last;
    Hold() : on(false), last(0) {}
    bool update(bool signal, uint32_t now, uint32_t hold_ms = 3000) {
        if (signal) { on = true; last = now; }
        else if (on && int32_t(now - last) >= int32_t(hold_ms)) on = false;
        return on;
    }
};

// ---- third party: foreign windows on the cluster's Screen display ------------------------------------------------
// /dev/screen/<pid>/dpy-2 lists the display's windows ("windows = win-88 win-90", "(none)" when empty), and each
// /dev/screen/<pid>/win-N/win-N has "id string = ...". Ours: the map window (VideoProfile::windowId(), 268444456) and
// the decoder's renderer windows (5xxxx, hardware_session.hpp). The factory navigation's window 1056 belongs to tier 1
// and is left alone (supervisor.cpp keeps it too). NBT_KOMBI_IGNORE_WINDOWS (ids, comma separated) adds ids to ignore,
// in case a car carries a harmless window of its own there.
inline std::string line_after(const std::string& text, const char* key) {
    size_t at = text.find(key);
    if (at == std::string::npos) return std::string();
    at += strlen(key);
    size_t end = text.find('\n', at);
    return text.substr(at, end == std::string::npos ? std::string::npos : end - at);
}
inline void window_names(const std::string& dpy, std::vector<std::string>& out) {
    out.clear();
    const std::string list = line_after(dpy, "windows = ");
    size_t i = 0;
    while (i < list.size()) {
        while (i < list.size() && (list[i] == ' ' || list[i] == ',' || list[i] == '\t' || list[i] == '\r')) ++i;
        size_t j = i;
        while (j < list.size() && list[j] != ' ' && list[j] != ',' && list[j] != '\t' && list[j] != '\r') ++j;
        if (j > i && list.compare(i, 4, "win-") == 0) out.push_back(list.substr(i, j - i));
        i = j;
    }
}
inline bool listed(const char* list, const std::string& id) {
    if (!list || !*list || id.empty()) return false;
    const char* p = list;
    while (*p) {
        while (*p == ',' || *p == ' ') ++p;
        const char* e = p;
        while (*e && *e != ',' && *e != ' ') ++e;
        if (e > p && id.size() == size_t(e - p) && !id.compare(0, id.size(), p, size_t(e - p))) return true;
        p = e;
    }
    return false;
}
// True for windows nbt-aad or the factory navigation put there.
inline bool known_window(const std::string& id, const char* own_id, const char* factory_id, const char* ignore) {
    if (id == own_id || id == factory_id || listed(ignore, id)) return true;
    if (id.size() == 5 && id[0] == '5') {   // our decoder's renderer window: 50000 + pid % 10000
        for (size_t i = 1; i < 5; ++i) if (id[i] < '0' || id[i] > '9') return false;
        return true;
    }
    return false;
}
inline bool read_text(const std::string& path, std::string& out) {
    out.clear();
    FILE* f = fopen(path.c_str(), "r");
    if (!f) return false;
    char buf[1024];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0 && out.size() < 65536) out.append(buf, n);
    fclose(f);
    return true;
}
// The first foreign window on display `dpy` under `root` (/dev/screen on the car): its id string into `who` and true.
// The display's file sits in one client's folder and each window's file in its own client's folder, so both are
// looked for in every client folder (as supervisor.cpp's "/*/" does).
inline bool scan_cluster_windows(const char* root, unsigned dpy, const char* own_id, const char* factory_id,
                                 const char* ignore, std::string& who) {
    who.clear();
    std::vector<std::string> clients;
    if (DIR* d = opendir(root)) {
        while (struct dirent* e = readdir(d))
            if (e->d_name[0] != '.') clients.push_back(e->d_name);
        closedir(d);
    }
    if (clients.empty()) return false;
    char name[32];
    snprintf(name, sizeof(name), "/dpy-%u", dpy);
    std::vector<std::string> wins, all;
    std::string text;
    for (size_t c = 0; c < clients.size(); ++c) {
        if (!read_text(std::string(root) + "/" + clients[c] + name, text)) continue;
        window_names(text, wins);
        all.insert(all.end(), wins.begin(), wins.end());
    }
    for (size_t i = 0; i < all.size(); ++i)
        for (size_t c = 0; c < clients.size(); ++c) {
            if (!read_text(std::string(root) + "/" + clients[c] + "/" + all[i] + "/" + all[i], text)) continue;
            const std::string id = line_after(text, "id string = ");
            if (known_window(id, own_id, factory_id, ignore)) break;
            who = (id.empty() ? std::string("(no id)") : id) + " (" + all[i] + ", screen client " + clients[c] + ")";
            return true;
        }
    return false;
}

} // namespace priority
} // namespace aa_cluster
