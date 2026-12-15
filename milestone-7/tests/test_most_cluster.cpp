// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: car/most_cluster.hpp, the cluster detection from the MOST registry, with the F30 LCI / 6WA registry of
// 2026-12-07 and the cases that must stay off.
#include "car/most_cluster.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt;

static std::vector<most::RegistryEntry> reg(const uint16_t* pairs, size_t n) {
    std::vector<most::RegistryEntry> r;
    for (size_t i = 0; i < n; ++i) {
        most::RegistryEntry e;
        e.address = pairs[2 * i];
        e.key = pairs[2 * i + 1];
        r.push_back(e);
    }
    return r;
}

int main() {
    // F30 LCI / 6WA (car log 2026-12-07, the entries that matter plus neighbours).
    const uint16_t f30[] = {0x0101, 0x0660, 0x0101, 0x8200, 0x0101, 0xE000, 0x0102, 0x2202, 0x201B, 0x1001,
                            0x201B, 0xCA00, 0x2023, 0x240E, 0x5000, 0x1502};
    car::MostCluster c = car::mostCluster(reg(f30, 8));
    assert(c.kombi == 0x0101 && c.mediaList == 0x201B && c.hasMediaList());

    // Nothing: no cluster.
    c = car::mostCluster(std::vector<most::RegistryEntry>());
    assert(c.kombi == 0 && c.mediaList == 0 && !c.hasMediaList());

    // A cluster on Ethernet (J29, G30): iDrive may host CA/00, but no 82/00 on the ring.
    const uint16_t eth[] = {0x201B, 0xCA00, 0x5000, 0x1502};
    c = car::mostCluster(reg(eth, 2));
    assert(c.kombi == 0 && c.mediaList == 0x201B && !c.hasMediaList());

    // 82/00 on the ring without iDrive's list: HUD arrows yes, media list no.
    const uint16_t hudOnly[] = {0x0101, 0x8200};
    c = car::mostCluster(reg(hudOnly, 1));
    assert(c.kombi == 0x0101 && !c.hasMediaList());

    // Wrong kinds of address are never taken: 82/00 hosted by a head-unit app, CA/00 by a ring node, another instance.
    const uint16_t odd[] = {0x2033, 0x8200, 0x0140, 0xCA00, 0x0101, 0x8201};
    c = car::mostCluster(reg(odd, 3));
    assert(c.kombi == 0 && c.mediaList == 0);

    printf("test_most_cluster OK\n");
    return 0;
}
