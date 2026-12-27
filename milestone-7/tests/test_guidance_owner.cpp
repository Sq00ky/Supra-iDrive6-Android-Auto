// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: who owns the shared Guidance graph (#448, #452). The cluster map player and KombiNav both write it; a map
// profile whose player is missing must not silence the arrows, because then nothing at all is shown.
#include "cluster/guidance_owner.hpp"
#include "cluster/video_settings.hpp"   // mapPlayerPath / mapPlayerUsable (aa_cluster)
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <unistd.h>
#include <sys/stat.h>

using nbt::cluster::guidanceOwnerReason;
using nbt::cluster::mapOwnsGuidance;
using aa_cluster::mapPlayerPath;
using aa_cluster::mapPlayerUsable;

static void mapOffLeavesTheGraphToNav() {
    assert(!mapOwnsGuidance(false, false));
    assert(mapOwnsGuidance(false, true));   // player still cleaning up
}

static void mapOnWithItsPlayerRunsTheMap() {
    assert(!mapOwnsGuidance(false, false)); // installed, no output yet
    assert(mapOwnsGuidance(true, false));   // first transfer, before marker
    assert(mapOwnsGuidance(true, true));
    assert(!strcmp(guidanceOwnerReason(true, true, false), "waiting for map picture"));
}

// The reported installs: the profile is on, kombi-player was never copied (a hand install of nbt-aad only, TurboCode).
// Before this rule the arrows, the song title and the day/time line stayed off and the map could not draw either.
static void mapOnWithoutItsPlayerLeavesTheGraphToNav() {
    assert(!mapOwnsGuidance(false, false));
    assert(!strcmp(guidanceOwnerReason(true, false, false), "map player missing"));
}

static void reasonsNameTheOwner() {
    assert(!strcmp(guidanceOwnerReason(true, true, true), "the Cluster map profile owns it"));
    assert(!strcmp(guidanceOwnerReason(false, true, false), "iDrive menu / flag file"));
}

// The path the daemon spawns, in bridge.cpp's order: a legacy service script, an explicit player, else kombi-player
// next to the daemon.
static void playerPathHonoursTheOverrides() {
    setenv("NBT_CLUSTER_PLAYER", "/nonexistent/kombi-player", 1);
    unsetenv("NBT_CLUSTER_SERVICE");
    assert(!strcmp(mapPlayerPath().c_str(), "/nonexistent/kombi-player"));
    assert(!mapPlayerUsable());
    setenv("NBT_CLUSTER_SERVICE", "/nonexistent/legacy-service", 1);
    assert(!strcmp(mapPlayerPath().c_str(), "/nonexistent/legacy-service"));
    unsetenv("NBT_CLUSTER_SERVICE");
    unsetenv("NBT_CLUSTER_PLAYER");
    assert(strstr(mapPlayerPath().c_str(), "kombi-player") != NULL);   // the default: next to the daemon
}

// An explicit player that does not run is not "usable", so the arrows keep the graph: the map would never draw.
static void usableMeansExecutable() {
    char dir[] = "/tmp/guidance_owner_XXXXXX";
    assert(mkdtemp(dir) != NULL);
    std::string path = std::string(dir) + "/kombi-player";
    FILE* f = fopen(path.c_str(), "wb");
    assert(f != NULL);
    fputs("#!/bin/sh\nexit 0\n", f);
    fclose(f);
    assert(chmod(path.c_str(), 0644) == 0);
    setenv("NBT_CLUSTER_PLAYER", path.c_str(), 1);
    assert(!mapPlayerUsable());                       // present, not executable
    assert(chmod(path.c_str(), 0755) == 0);
    assert(mapPlayerUsable());
    unlink(path.c_str());
    rmdir(dir);
    unsetenv("NBT_CLUSTER_PLAYER");
}

int main() {
    mapOffLeavesTheGraphToNav();
    mapOnWithItsPlayerRunsTheMap();
    mapOnWithoutItsPlayerLeavesTheGraphToNav();
    reasonsNameTheOwner();
    playerPathHonoursTheOverrides();
    usableMeansExecutable();
    printf("test_guidance_owner: all passed\n");
    return 0;
}
