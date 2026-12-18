// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_VOLUME_STYLE_HPP
#define NBT_VOLUME_STYLE_HPP

#include "nbt_paths.hpp"

namespace nbt {

// The menu stores a mode. Language changes only the bitmap set of BMW mode.
enum VolumeMode { kVolumeBmwMode, kVolumeClassicMode, kVolumeModeCount };
static const char* const kVolumeStyleFile = "volume-style";
static const char* const kVolumeModeValues[kVolumeModeCount] = { "bmw", "classic" };

inline VolumeMode readVolumeMode(bool* legacyPolish = 0) {
    char value[12];
    flagText(kVolumeStyleFile, value, sizeof(value));
    if (legacyPolish) *legacyPolish = strcmp(value, "pl") == 0;
    return strcmp(value, kVolumeModeValues[kVolumeClassicMode]) == 0 ? kVolumeClassicMode : kVolumeBmwMode;
}

} // namespace nbt
#endif
