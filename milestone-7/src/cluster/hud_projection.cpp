// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/hud_projection.hpp"
#include "cluster/hud_terminal.hpp"

#include <stdlib.h>
#include <string.h>

namespace nbt {
namespace hudterm {

// Fit the measured buffer, keeping the F20 fallback unless its box is cut off or the measured field is the F30
// cluster's 176x126. sabifa's factory captures (#264) put the HUD arrow at 37,23..82,68 on 126x77, and the cluster
// arrow near 50,36..121,113: the same proportional box fits both. Round to the nearest pixel when scaling it.
// Env pins win; no answer keeps the original F20 profile.
void fitMeasured(int w, int h, HudProfile& p) {
    if (w <= 0 || h <= 0) return;
    if (!getenv("NBT_HUD_CANVAS")) {
        p.canvas.x0 = 0; p.canvas.y0 = 0;
        p.canvas.x1 = (int16_t)(w - 1); p.canvas.y1 = (int16_t)(h - 1);
    }
    bool cut = p.glyph.x0 < 0 || p.glyph.y0 < 0 || p.glyph.x1 >= w || p.glyph.y1 >= h;
    if ((cut || (!p.singlePicture && w == 176 && h == 126)) && !getenv("NBT_HUD_GLYPH")) {
        p.glyph.x0 = (int16_t)((w * 37 + 63) / 126); p.glyph.x1 = (int16_t)((w * 82 + 63) / 126);
        p.glyph.y0 = (int16_t)((h * 23 + 38) / 77);  p.glyph.y1 = (int16_t)((h * 68 + 38) / 77);
    }
}

bool ProjectionLayout::resize(int width, int height, HudProfile& profile) {
    if (width == width_ && height == height_) return false;
    profile.canvas = canvas_;
    profile.glyph = glyph_;
    fitMeasured(width, height, profile);
    width_ = width;
    height_ = height;
    return true;
}

// The guidance moved between the HUD and the cluster, whose picture buffers differ: ask ImageGetSize again, ahead of
// the next drawing. The last size stands until the answer (a driver refits only on a change).
// Only the cluster's own message counts (an answer from the navigation would be on the same function), and only a
// place other than the last one: with the factory navigation coded in but not licensed, the function arrived many times
// a second from the start on (F30, #264), and asking on each one sent ImageGetSize at bus speed. The first one after a
// start asks once.
void Core::guidanceMoved(const most::View& m) {
    if (!cfg_.measureHandle || !host_ || m.src != host_) return;
    if (haveMovedTo_ && m.len == movedTo_.size() && (m.len == 0 || memcmp(m.data, &movedTo_[0], m.len) == 0)) return;
    movedTo_.assign(m.data, m.data + m.len);
    haveMovedTo_ = true;
    measureInFlight_ = measureLate_ = false;
    measureDue_ = true;
    ++stats_.remeasures;
}

} // namespace hudterm
} // namespace nbt
