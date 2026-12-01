// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/hud6wb_config.hpp"
#include "cluster/hud6wb_display.hpp"
#include "cluster/nav_core.hpp"
#include "nbt_env.hpp"

namespace nbt {
namespace kombinav {

bool KombiNav::create6wbDisplay(most::Client& most) {
    hudterm::Bmw6wbProfile p;
    hudterm::configure6wb(p);
    p.roadShields = envFlag("NBT_6WB_ROAD_SHIELDS") == 1;
    if (!hudterm::validProfile(p)) {
        printf("[KombiNav] 6wb: invalid HUDTerminal surfaces\n");
        return false;
    }
    hudterm::Config config;
    config.sixwb = true;
    config.graphicsTxType = p.vectorTx;
    config.handles = hudterm::handlesOf(p);
    config.navFrame = p.base.frame;
    config.maxBatch = Hud6wbDisplay::kMaxBatch;
    config.logBatches = !shadow_;
    if (!attachHudTerminal(most, config)) return false;
    display_ = new Hud6wbDisplay(*terminal_, p, shadow_);
    settings_.approach = kApproachOff;
    settings_.hud_bar = envFlag("NBT_KOMBI_NAV_SHOW_BAR") != 0;
    settings_.show_departure = true;
    settings_.clear_route_end = true;
    target_ = "6WB HUDTerminal 82/00 on MOST";
    stopHint_ = "see the [HudTerm] lines for the 6WB terminal";
    return true;
}

} // namespace kombinav
} // namespace nbt
