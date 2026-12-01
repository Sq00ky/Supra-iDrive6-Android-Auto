// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/hud6wa_display.hpp"
#include "cluster/nav_core.hpp"
#include "nbt_env.hpp"

namespace nbt {
namespace kombinav {

bool KombiNav::create6waDisplay(most::Client& most, bool f15) {
    hudterm::HudProfile p = f15 ? hudterm::k6waF15 : hudterm::k6wa;
    hudterm::applyHudEnv(p);
    printf("[KombiNav] HUD %s: start canvas %d,%d-%d,%d glyph %d,%d-%d,%d fill %u (fitted to the cluster's own "
           "picture buffer at start; NBT_HUD_CANVAS/GLYPH/FILL pin it)\n",
           p.name, p.canvas.x0, p.canvas.y0, p.canvas.x1, p.canvas.y1, p.glyph.x0, p.glyph.y0, p.glyph.x1, p.glyph.y1,
           (unsigned)p.fill);
    hudterm::Config config;
    config.handles = hudterm::handlesOf(p);
    config.navFrame = p.frame;
    config.logBatches = !shadow_;
    config.measureHandle = shadow_ ? 0 : (p.singlePicture ? p.bufB : p.bufA);
    if (p.panelBeforeText) {
        settings_.show_departure = true;
        settings_.clear_route_end = true;
    }
    settings_.hud_bar = p.distanceBar && envFlag("NBT_KOMBI_NAV_SHOW_BAR") != 0;
    if (!attachHudTerminal(most, config)) return false;
    display_ = new Hud6waDisplay(*terminal_, p, shadow_);
    target_ = "HUDTerminal 82/00 on MOST";
    stopHint_ = "a call failed, or this cluster is not laid out like the selected HUD profile: see the [HudTerm] lines";
    return true;
}

} // namespace kombinav
} // namespace nbt
