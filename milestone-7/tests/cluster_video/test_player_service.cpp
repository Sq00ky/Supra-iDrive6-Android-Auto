// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Real process spawning/reaping and log relay with a tiny isolated helper.
#include "cluster/video/player_service.hpp"
#include "cluster/video/guidance_owner.hpp"
#include <assert.h>
#include <stdlib.h>
#include <sys/stat.h>
using namespace aa_cluster;
static void script(const char* path, const char* body) {
    FILE* file = fopen(path, "w");
    assert(file);
    fprintf(file, "#!/bin/sh\n%s\n", body);
    fclose(file);
    assert(!chmod(path, 0700));
}
static void wait_for_exit(PlayerService& service, uint32_t now) {
    for (unsigned i = 0; i < 100; ++i) {
        service.tick(true, true, now);
        if (!service.running()) return;
        usleep(10000);
    }
    assert(false && "helper not reaped");
}
int main() {
    char folder[] = "/tmp/cluster-recovery-XXXXXX";
    assert(mkdtemp(folder));
    char path[256];
    snprintf(path, sizeof(path), "%s/kombi-player", folder);
    {
        PlayerService missing(path);
        assert(!missing.tick(true, true, 0));
        script(path, "exit 0");
        assert(!chmod(path, 0600));
        assert(!missing.tick(true, true, 1000));
        assert(!guidance_owner().claimed());
        assert(!chmod(path, 0700));
        assert(missing.tick(true, true, 3000));
        wait_for_exit(missing, 3001);
        assert(!guidance_owner().claimed()); // even a successful spawn is not a map
        guidance_owner().claim();
        assert(guidance_owner().claimed());
        guidance_owner().release();
    }
    script(path, "exit 1");
    PlayerService service(path);
    assert(service.tick(true, true, 0));
    wait_for_exit(service, 10);
    assert(!service.tick(true, true, 1009));
    assert(service.tick(true, true, 1010));
    wait_for_exit(service, 1020);
    assert(!service.tick(true, true, 3019));
    // User disables the preference while waiting: no delayed restart.
    assert(!service.tick(true, false, 10000));
    script(path, "exit 96");
    assert(service.tick(true, true, 10001));
    wait_for_exit(service, 10002);
    assert(!service.tick(true, true, 999999)); // Cleanup failure stays latched.
    assert(!service.tick(true, false, 1000000));
    script(path, "trap 'exit 0' TERM\nwhile :; do sleep 0.1; done");
    assert(service.tick(true, true, 1000001));
    usleep(100000);
    service.disconnected();
    wait_for_exit(service, 1000002);
    assert(!service.tick(true, true, 1001001));
    assert(service.tick(true, true, 1001002));
    assert(!service.tick(false, true, 1001003));
    unlink(path);
    rmdir(folder);
    puts("AA_PLAYER_SERVICE_OK runtime recovery, cleanup latch, off, session end");
}
