// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_GUIDANCE_OWNER_HPP
#define CLUSTER_GUIDANCE_OWNER_HPP

// Who writes the shared Guidance graph in this run: KombiNav (our arrows, the now-playing line, the day/time line) or
// the cluster map player (kombi-player's captured route replay for the PiP map). Both write it, so exactly one may.
//
// A selected Cluster map profile takes the graph away from the arrows - but only while its player can actually run it.
// On an install without kombi-player (a hand install that copied nbt-aad only, or an installer that does not ship it)
// the profile draws nothing, and stepping aside then leaves the driver with no cluster or HUD guidance at all: no map,
// no arrows, no song title (#448, #452). Report the hand-me-down reason from here rather than from nav_core, so the rule
// is host-tested on its own.
//
// player_usable: the player binary exists and is executable (it may still be starting: its ownership starts before it
// writes the marker, which keeps the arrows from flickering on every boot). player_running: the player's own marker file
// exists, which covers the run where the profile was turned off after the map had started.
namespace nbt {
namespace cluster {

inline bool mapOwnsGuidance(bool map_selected, bool player_usable, bool player_running) {
    if (player_running) return true;
    return map_selected && player_usable;
}

// Why the arrows are off, for the one start-up line the user will be asked to read back: a name short enough for the log
// line it goes into.
inline const char* guidanceOwnerReason(bool map_selected, bool player_usable, bool player_running) {
    if (mapOwnsGuidance(map_selected, player_usable, player_running)) return "the Cluster map profile owns it";
    if (map_selected && !player_usable) return "map player missing";
    return "iDrive menu / flag file";
}

} // namespace cluster
} // namespace nbt
#endif
