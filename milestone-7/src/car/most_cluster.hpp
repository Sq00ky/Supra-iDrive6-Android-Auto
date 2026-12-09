// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// What the MOST registry says about the car's instrument cluster. One place for the detection, so every feature that
// talks to a cluster on MOST decides the same way.
//
// The registry (most/registry.hpp) lists which device hosts each function block. The KOMBI of a BMW F-series car is a
// node on the MOST ring and hosts HUDTerminal (82/00) - that is how the HUD arrows (cluster/hud_terminal.cpp) find it.
// A car whose cluster is on Ethernet instead (Toyota Supra J29, BMW G30: SOME/IP, cluster/nav_core.hpp) has no 82/00
// host on the ring, so nothing here turns on for it.
//
// F30 LCI / 6WA registry (car log 2026-12-07): 0101 hosts 82/00, E0/00, 06/60; iDrive's entertainment app (201B
// that boot) hosts CA/00, the cluster's media list.
//
// Pure, host-tested (tests/test_most_cluster.cpp). Plain C++98 (GCC 4.4.2 on the car).
#ifndef CAR_MOST_CLUSTER_HPP
#define CAR_MOST_CLUSTER_HPP

#include "most/registry.hpp"
#include <stdint.h>
#include <vector>

namespace nbt {
namespace car {

inline bool isRingNode(uint16_t a) { return a >= 0x0100 && a <= 0x0FFF; }      // a device on the ring
inline bool isAppAddress(uint16_t a) { return a >= 0x2000 && a <= 0x2FFF; }    // an application on the head unit

struct MostCluster {
    uint16_t kombi;       // the ring node hosting HUDTerminal 82/00 (the KOMBI), 0 = no cluster on MOST
    uint16_t mediaList;   // the head-unit app hosting the cluster media list CA/00, 0 = none
    MostCluster() : kombi(0), mediaList(0) {}
    // The thumb-wheel media list can be sent (cluster/f_kombi_list.hpp): the KOMBI is on the ring and iDrive has
    // the list function block it sends from.
    bool hasMediaList() const { return kombi != 0 && mediaList != 0; }
};

inline MostCluster mostCluster(const std::vector<most::RegistryEntry>& reg) {
    MostCluster c;
    const most::RegistryEntry* e = most::findRegistryEntry(reg, most::registryKey(0x82, 0x00));
    if (e && isRingNode(e->address)) c.kombi = e->address;
    e = most::findRegistryEntry(reg, most::registryKey(0xCA, 0x00));
    if (e && isAppAddress(e->address)) c.mediaList = e->address;
    return c;
}

} // namespace car
} // namespace nbt

#endif
