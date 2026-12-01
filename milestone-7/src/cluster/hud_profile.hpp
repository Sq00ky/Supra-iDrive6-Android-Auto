// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_HUD_PROFILE_HPP
#define CLUSTER_HUD_PROFILE_HPP

#include "cluster/hudterm.hpp"
#include "cluster/hudterm_shapes.hpp"

namespace nbt {
namespace hudterm {

struct HudProfile {
    const char* name;
    uint16_t frame;            // the panel: on while we show guidance
    uint16_t street, distance, unit;   // texts
    uint16_t bufA, bufB;       // the double-buffered picture; bufB is the one the navigation leaves visible
    uint16_t routeA, routeB;   // the route overlay over the picture, same coordinates; routeB is visible at rest
                               // (0: no overlay, a junction view's route is drawn into the picture with its roads)
    uint16_t laneA, laneB;     // the lanes; laneB visible at rest (0: no lanes)
    uint8_t fill;              // fill colour index for the picture (a role: the cluster's colour scheme picks the RGB)
    uint8_t edge, road, route; // a junction view's colours: dark road edges, grey roads, the route (and the lanes to
                               // take; the others are drawn in `road`)
    Rect canvas;               // the drawable area, as far as it is known
    Rect glyph;                // where the picture goes, inside the canvas (a junction view is centred on it)
    Rect lanes;                // where the lanes go
    size_t streetChars;        // longest street text
    size_t distanceChars;      // longest distance text
    const char* streetPunct;   // punctuation kept in a street name (toClusterText); anything else becomes a space
    uint16_t hide[8];          // handles the cluster draws itself over the panel during guidance (e.g. 0x15/0x16, the
    int nHide;                 // narrow strips by the distance): SetVisibility-off'd on every picture and distance
                               // update. 0 = none; set by NBT_HUD_HIDE "21 22". Same idea as carplay-advanced hud_hide.
    bool singlePicture;        // draw on bufB until the other buffer is visually verified
    bool panelBeforeText;      // the panel must be visible while writing or clearing text
    uint16_t distanceBar;      // factory potentiometer, 0 when this layout has no known handle
};

// The handles a profile lets the driver use: nothing else can be sent (cluster/hudterm.hpp buildCall).
inline HandleSet handlesOf(const HudProfile& p) {
    HandleSet h;
    h.allow(p.frame);
    h.allow(p.street);
    h.allow(p.distance);
    h.allow(p.unit);
    h.allow(p.bufA);
    h.allow(p.bufB);
    if (p.distanceBar) h.allow(p.distanceBar);
    if (p.routeA && p.routeB) {
        h.allow(p.routeA);
        h.allow(p.routeB);
    }
    if (p.laneA && p.laneB) {
        h.allow(p.laneA);
        h.allow(p.laneB);
    }
    for (int i = 0; i < p.nHide; i++) h.allow(p.hide[i]);   // the surfaces we SetVisibility-off (NBT_HUD_HIDE)
    return h;
}

} // namespace hudterm
} // namespace nbt

#endif
