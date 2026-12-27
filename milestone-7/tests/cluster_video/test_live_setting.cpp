// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/video_settings.hpp"
#include <assert.h>
#include <stdio.h>
#include <initializer_list>
int main() {
    using namespace aa_cluster;
    char temporary_directory[] = "/tmp/aa-map-setting-XXXXXX";
    assert(mkdtemp(temporary_directory));
    char setting_path[256];
    snprintf(setting_path, sizeof(setting_path), "%s/setting", temporary_directory);
    setenv("NBT_G30_CLUSTER_SETTING", setting_path, 1);
    unsetenv("NBT_G30_CLUSTER_VIDEO");
    unsetenv("NBT_CLUSTER_SETTING");
    unsetenv("NBT_CLUSTER_VIDEO");
    // With neither a persisted setting nor an environment override, default off.
    assert(!aa_cluster::setting_enabled());
    assert(aa_cluster::setting_write(MapAutomatic));
    assert(aa_cluster::setting_enabled());
    assert(aa_cluster::setting_write(MapOff));

    // An explicit persisted off value wins over the legacy environment flag.
    setenv("NBT_G30_CLUSTER_VIDEO", "1", 1);
    assert(!aa_cluster::setting_enabled());
    unlink(setting_path);
    assert(aa_cluster::setting_enabled());

    // New generic overrides win over legacy names, including an explicit off.
    setenv("NBT_CLUSTER_VIDEO", "0", 1);
    assert(!aa_cluster::setting_enabled());
    setenv("NBT_CLUSTER_VIDEO", "1", 1);
    assert(aa_cluster::setting_enabled());
    setenv("NBT_G30_CLUSTER_SETTING", "/unavailable/legacy-setting", 1);
    setenv("NBT_CLUSTER_SETTING", setting_path, 1);
    assert(aa_cluster::setting_write(MapOff));
    assert(!aa_cluster::setting_enabled());

    // The map selection works even on installations with a different arrow driver.
    setenv("NBT_CLUSTER", "6wa-f15", 1);
    unsetenv("NBT_CLUSTER_ROUTE_ONLY");
    for (MapProfile profile : {MapJ29, MapG30, MapRollsHud, MapSixwb, MapSixwbNbt, MapAutomatic, MapOff}) {
        assert(setting_write(profile));
        assert(map_setting() == profile && setting_enabled() == (profile != MapOff));
        assert(requested_map(false) == profile);
        setenv("NBT_CLUSTER_ROUTE_ONLY", "1", 1);
        assert(requested_map(false) == MapOff);
        assert(requested_map(true) == profile);
        assert(requested_map(false) == MapOff && map_setting() == profile);
        unsetenv("NBT_CLUSTER_ROUTE_ONLY");
    }
    // An upgrade preserves the legacy checkbox without rewriting it.
    FILE* legacy = fopen(setting_path, "wb");
    assert(legacy && fputs("1\n", legacy) >= 0 && !fclose(legacy));
    assert(map_setting() == MapAutomatic);

    // An invalid existing file fails closed; a missing directory fails writes.
    FILE *setting_file = fopen(setting_path, "wb");
    assert(setting_file);
    fputs("invalid", setting_file);
    fclose(setting_file);
    assert(!aa_cluster::setting_enabled());
    unlink(setting_path);
    rmdir(temporary_directory);
    assert(!aa_cluster::setting_write(MapAutomatic));
    puts("AA_LIVE_SETTING_OK default off, persisted on/off, explicit off wins, malformed/write "
         "failure");
}
