// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_HUD_PROJECTION_HPP
#define CLUSTER_HUD_PROJECTION_HPP

#include "cluster/hud_profile.hpp"

namespace nbt {
namespace hudterm {

void fitMeasured(int w, int h, HudProfile& profile);

// iDrive can move guidance between displays with different buffer sizes. Refit each
// new size from the configured geometry, so moving back restores the original bounds.
class ProjectionLayout {
public:
    explicit ProjectionLayout(const HudProfile& profile)
        : canvas_(profile.canvas), glyph_(profile.glyph), width_(0), height_(0) {}

    bool resize(int width, int height, HudProfile& profile);

private:
    Rect canvas_, glyph_;
    int width_, height_;
};

} // namespace hudterm
} // namespace nbt

#endif
