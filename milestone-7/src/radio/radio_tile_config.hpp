// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "nbt_env.hpp"

namespace nbt {

// The iDrive radio (DAB and FM) in the Android Auto media tile (Car Local Media, channel 18). Opt-in, off by default:
// it has only been run on one car (F30 NBT Evo with DAB, SA 654) and it adds a channel to every ServiceDiscovery.
// On with the iDrive Settings checkbox "Show iDrive radio in Android Auto" (flag file "radio-tile" in the data dir; a
// hand-made one in the app dir also counts, nbt_paths.hpp) or NBT_RADIO_TILE=1 / on / yes / true; any other
// NBT_RADIO_TILE value (0, off, no, false) forces it off whatever the checkbox says. Read once at daemon start: a
// change applies at the next Start / Restart (leaving the Settings page restarts nbt-aad by itself).
inline bool radioTileEnabled() { return usbSettingOn(getenv("NBT_RADIO_TILE"), flagSet("radio-tile")); }

} // namespace nbt
