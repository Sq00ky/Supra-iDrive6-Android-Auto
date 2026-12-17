// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Who gets the cluster picture (cluster/video/picture_priority.hpp): the five tiers, the "media before navigation"
// swap, the 3 s release of a step back, and the third-party window scan over a fake /dev/screen.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
#include "cluster/video/picture_priority.hpp"

using namespace aa_cluster::priority;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static Inputs in(bool oem, bool third, bool diag, bool route, bool media, bool media_first) {
    Inputs i = {oem, third, diag, route, media, media_first};
    return i;
}
static void put(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "w");
    if (f) { fputs(text, f); fclose(f); }
}

int main() {
    // 1 OEM and 2 third party: step back over everything
    CHECK(pick(in(true, false, true, true, true, true)) == StepBack);
    CHECK(pick(in(false, true, true, true, true, false)) == StepBack);
    // 3 diagnostics over navigation and media
    CHECK(pick(in(false, false, true, true, true, false)) == Diagnostics);
    CHECK(pick(in(false, false, true, true, true, true)) == Diagnostics);
    CHECK(pick(in(false, false, true, false, false, false)) == Diagnostics);
    // 4 navigation over 5 media, unless media first
    CHECK(pick(in(false, false, false, true, true, false)) == Navigation);
    CHECK(pick(in(false, false, false, true, true, true)) == Media);
    CHECK(pick(in(false, false, false, false, true, false)) == Media);
    CHECK(pick(in(false, false, false, true, false, true)) == Navigation);   // media first, but nothing plays
    // nothing: the phone's map as before
    CHECK(pick(in(false, false, false, false, false, false)) == Map);
    CHECK(pick(in(false, false, false, false, false, true)) == Map);
    CHECK(phone_map(Navigation) && phone_map(Map) && !phone_map(Media) && !phone_map(Diagnostics) && !phone_map(StepBack));
    CHECK(!strcmp(owner_name(Diagnostics), "diagnostics"));

    // a step back starts at once and ends 3 s after the last signal, across the millisecond wrap
    Hold h;
    CHECK(!h.update(false, 100));
    CHECK(h.update(true, 0xFFFFFF00u));
    CHECK(h.update(false, 0xFFFFFF00u + 2999));
    CHECK(!h.update(false, 0xFFFFFF00u + 3000));
    CHECK(h.update(true, 5000) && h.update(false, 7000) && h.update(true, 7500) && h.update(false, 10499));
    CHECK(!h.update(false, 10500));

    // window lists
    std::vector<std::string> w;
    window_names("window manager = 42\nscene = win-88\nwindows = win-88 win-90,win-91\n", w);
    CHECK(w.size() == 3 && w[0] == "win-88" && w[2] == "win-91");
    window_names("window manager = 42\nscene = (empty)\nwindows = (none)\n", w);
    CHECK(w.empty());
    CHECK(known_window("268444456", "268444456", "1056", NULL));
    CHECK(known_window("1056", "268444456", "1056", NULL));
    CHECK(known_window("51234", "268444456", "1056", NULL));       // our decoder's renderer window
    CHECK(!known_window("5123x", "268444456", "1056", NULL));
    CHECK(!known_window("4242", "268444456", "1056", NULL));
    CHECK(known_window("4242", "268444456", "1056", "77, 4242"));
    CHECK(!known_window("424", "268444456", "1056", "4242"));
    CHECK(!known_window("", "268444456", "1056", NULL));

    // a fake /dev/screen: the display file in one client's folder, the windows in their own clients' folders
    char tmpl[] = "/tmp/nbt_screen_XXXXXX";
    const char* root = mkdtemp(tmpl);
    CHECK(root != NULL);
    if (root) {
        const std::string r = root;
        mkdir((r + "/7").c_str(), 0700);
        mkdir((r + "/7/win-88").c_str(), 0700);
        mkdir((r + "/9").c_str(), 0700);
        mkdir((r + "/9/win-90").c_str(), 0700);
        put(r + "/7/dpy-1", "window manager = 42\nscene = win-5\nwindows = win-5\n");   // the main display: not looked at
        put(r + "/7/dpy-2", "window manager = 42\nscene = win-88\nwindows = win-88 win-90\n");
        put(r + "/7/win-88/win-88", "id string = 268444456\ndisplay id = 2\n");
        put(r + "/9/win-90/win-90", "id string = 1056\ndisplay id = 2\n");
        std::string who;
        CHECK(!scan_cluster_windows(root, 2, "268444456", "1056", NULL, who) && who.empty());
        mkdir((r + "/12").c_str(), 0700);
        mkdir((r + "/12/win-93").c_str(), 0700);
        put(r + "/12/win-93/win-93", "id string = 4242\ndisplay id = 2\n");
        put(r + "/7/dpy-2", "window manager = 42\nscene = win-88\nwindows = win-88 win-90 win-93\n");
        CHECK(scan_cluster_windows(root, 2, "268444456", "1056", NULL, who) && who.find("4242") == 0 &&
              who.find("screen client 12") != std::string::npos);
        CHECK(!scan_cluster_windows(root, 2, "268444456", "1056", "4242", who));
        CHECK(!scan_cluster_windows("/nonexistent/screen", 2, "268444456", "1056", NULL, who));
        system(("rm -rf " + r).c_str());
    }

    if (fails) return 1;
    printf("[PASS] test_picture_priority\n");
    return 0;
}
