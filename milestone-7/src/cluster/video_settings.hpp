// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <string>

#include "../nbt_paths.hpp"   // relative: rhmiapp includes this header with only -I./plugin
#include "profiles/video.hpp"

namespace aa_cluster {
// Generic names take precedence; legacy names keep existing installations and
// private benches working through the source-layout migration.
inline const char* video_environment(const char* name, const char* legacy) {
    const char* value = getenv(name);
    return value ? value : getenv(legacy);
}

static const char* const ActiveMarker = "/dev/shmem/nbt-aad-kombi-video.active";
// The saved map choice takes precedence over legacy on/off environment defaults.
inline const char* setting_path() {
    const char* override_value =
        video_environment("NBT_CLUSTER_SETTING", "NBT_G30_CLUSTER_SETTING");
    return override_value && *override_value ? override_value : "/var/opt/aa/kombi-video";
}
using nbt::cluster::MapProfile;
using nbt::cluster::MapOff;
using nbt::cluster::MapAutomatic;
using nbt::cluster::MapJ29;
using nbt::cluster::MapG30;
using nbt::cluster::MapRollsHud;
using nbt::cluster::MapSixwb;
using nbt::cluster::MapSixwbNbt;
inline MapProfile map_setting() {
    FILE* preference = fopen(setting_path(), "rb");
    if (preference) {
        char value[16];
        const size_t size = fread(value, 1, sizeof(value), preference);
        const bool complete = feof(preference) && !ferror(preference);
        fclose(preference);
        if (!complete || size == sizeof(value) || memchr(value, 0, size)) return MapOff;
        size_t end = size;
        while (end && (value[end - 1] == '\n' || value[end - 1] == '\r')) --end;
        value[end] = 0;
        if (!strcmp(value, "1") || !strcmp(value, "auto")) return MapAutomatic;
        if (!strcmp(value, "j29")) return MapJ29;
        if (!strcmp(value, "g30")) return MapG30;
        if (!strcmp(value, "rr-hud")) return MapRollsHud;
        if (!strcmp(value, "6wb-hud")) return MapSixwb;
        if (!strcmp(value, "6wb-nbt-hud")) return MapSixwbNbt;
        return MapOff;
    }
    const char* value = video_environment("NBT_CLUSTER_VIDEO", "NBT_G30_CLUSTER_VIDEO");
    return value && !strcmp(value, "1") ? MapAutomatic : MapOff;
}
inline bool setting_enabled() { return map_setting() != MapOff; }

// The cluster map player, under the same three names bridge.cpp spawns it with: a legacy service script
// (NBT_CLUSTER_SERVICE), an explicit player (NBT_CLUSTER_PLAYER), else kombi-player next to the daemon.
inline std::string mapPlayerPath() {
    const char* legacy = video_environment("NBT_CLUSTER_SERVICE", "NBT_G30_CLUSTER_SERVICE");
    if (legacy && *legacy) return std::string(legacy);
    const char* player = video_environment("NBT_CLUSTER_PLAYER", "NBT_G30_CLUSTER_PLAYER");
    if (player && *player) return std::string(player);
    return std::string(nbt::appFile("kombi-player").c_str());
}
// False when the map can never run on this install: no player file there, or it is not executable. A selected map
// profile in that state draws nothing (a hand install that copied only nbt-aad, or an installer that ships no player),
// so it must not keep the Guidance graph away from the arrows: cluster/guidance_owner.hpp, #448 and #452.
inline bool mapPlayerUsable() { return access(mapPlayerPath().c_str(), X_OK) == 0; }

// Keep the saved choice intact while the phone has no active route.
inline MapProfile requested_map(bool navigating) {
    const char* only = getenv("NBT_CLUSTER_ROUTE_ONLY");
    if (!navigating && only && !strcmp(only, "1")) return MapOff;
    return map_setting();
}

inline bool setting_write(MapProfile profile) {
    const char* value;
    switch (profile) {
    case MapOff: value = "0\n"; break;
    case MapAutomatic: value = "1\n"; break; // Readable by previous releases.
    case MapJ29: value = "j29\n"; break;
    case MapG30: value = "g30\n"; break;
    case MapRollsHud: value = "rr-hud\n"; break;
    case MapSixwb: value = "6wb-hud\n"; break;
    case MapSixwbNbt: value = "6wb-nbt-hud\n"; break;
    default: return false;
    }
    const char* path = setting_path();
    if (!video_environment("NBT_CLUSTER_SETTING", "NBT_G30_CLUSTER_SETTING")) {
        mkdir("/var/opt/aa", 0755);
    }
    // Publish by rename so a reader sees either the old or new preference,
    // never a partially written file. The temporary name is exclusive per PID.
    char temporary_path[512];
    int path_length =
        snprintf(temporary_path, sizeof(temporary_path), "%s.new.%ld", path, (long)getpid());
    if (path_length <= 0 || unsigned(path_length) >= sizeof(temporary_path)) {
        return false;
    }
    int temporary_fd = open(temporary_path, O_WRONLY | O_CREAT | O_EXCL, 0644);
    if (temporary_fd < 0) {
        return false;
    }
    const size_t length = strlen(value);
    bool saved = write(temporary_fd, value, length) == ssize_t(length);
    if (close(temporary_fd)) {
        saved = false;
    }
    if (saved) {
        saved = rename(temporary_path, path) == 0;
    }
    if (!saved) {
        unlink(temporary_path);
    }
    return saved;
}
} // namespace aa_cluster
