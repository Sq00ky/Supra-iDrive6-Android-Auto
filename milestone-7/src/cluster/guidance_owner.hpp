// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_GUIDANCE_OWNER_HPP
#define CLUSTER_GUIDANCE_OWNER_HPP

// Who writes the shared Guidance graph in this run: KombiNav (our arrows, the now-playing line, the day/time line) or
// the cluster map player (kombi-player's captured route replay for the PiP map). Both write it, so exactly one may.
//
// The daemon reserves the graph just before it sends its first picture.
// The player marker retains ownership through cleanup, including profile changes.
namespace nbt {
namespace cluster {

inline bool mapOwnsGuidance(bool reserved, bool player_running) {
    return reserved || player_running;
}

inline const char* guidanceOwnerReason(bool map_selected, bool player_usable, bool owns_graph) {
    if (owns_graph) return "the Cluster map profile owns it";
    if (map_selected && !player_usable) return "map player missing";
    if (map_selected) return "waiting for map picture";
    return "iDrive menu / flag file";
}

} // namespace cluster
} // namespace nbt
#endif
