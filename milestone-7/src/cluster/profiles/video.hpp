// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once

#include "g30.hpp"

namespace nbt {
namespace cluster {
typedef G30Video VideoProfile;

// Active choices also travel in the loopback Reset header. Zero is the
// automatic behavior of earlier senders whose Reset timestamp was unused.
enum MapProfile {
    MapAutomatic = 0, MapJ29 = 1, MapG30 = 2, MapOff = 3,
    MapRollsHud = 4, MapSixwb = 5, MapSixwbNbt = 6
};
inline bool mostMap(MapProfile p) { return p == MapSixwb || p == MapSixwbNbt; }
inline bool activeMapProfile(uint64_t value) {
    return value <= MapSixwbNbt && value != MapOff;
}
} // namespace cluster
} // namespace nbt

