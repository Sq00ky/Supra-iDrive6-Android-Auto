// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// IDEmu only: publishes a key-ownership record (src/car/key_owner.hpp) as if a phone were connected, so the real iDrive
// app can be tested there. Kill nbt-aad and run this in its place as /opt/aa/nbt-aad (the app checks the path), then write
// /dev/shmem/nbt-aad-state: "connected <pid> <overlay> 0 0 0 10".
// usage: keyown_fake <mask hex> <flags> <seconds>; "<mask hex> <flags>" in /var/opt/keyown.set changes them while it runs
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include "../src/car/key_owner.hpp"

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    nbt::keyown::Owner o;
    o.mask = (uint32_t)strtoul(argv[1], NULL, 16);
    o.flags = (uint32_t)atoi(argv[2]);
    const int fd = open(nbt::keyown::kPath, O_RDWR | O_CREAT, 0644);
    if (fd < 0) { perror(nbt::keyown::kPath); return 1; }
    for (int n = atoi(argv[3]) * 4; n > 0; --n) {
        FILE* f = fopen("/var/opt/keyown.set", "r");
        if (f) {
            unsigned m = 0, fl = 0;
            if (fscanf(f, "%x %u", &m, &fl) == 2) { o.mask = m; o.flags = fl; }
            fclose(f);
        }
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        const nbt::keyown::Rec r = nbt::keyown::pack(o, (uint32_t)(t.tv_sec * 1000u + t.tv_nsec / 1000000));
        if (pwrite(fd, &r, sizeof(r), 0) != (ssize_t)sizeof(r)) return 1;
        usleep(250000);
    }
    return 0;
}
