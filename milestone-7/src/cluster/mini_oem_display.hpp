// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// MINI digital cluster (6WB, F60), NBT_CLUSTER=6wb-mini: Android Auto guidance drawn the way the MINI factory
// navigation draws it (cluster/mini_oem.hpp), over the same HUDTerminal transport as the 6WA driver.
//
// What the factory navigation does on this cluster (drive captures 2026-12-09), and so what this driver does:
//   route start   SetVisibility(1 panel, on), texts 2 street, 3 distance, 4 unit on
//   far view      the hollow straight arrow and the maneuver's small icon into the hidden picture buffer (5 or 6),
//                 SwitchVisibility(shown -> hidden), RemoveAllItems(old); the route overlay hidden and emptied;
//                 distance bar 0x16 off
//   near view     (200 m before a turn, 400 m before a roundabout) the roads into the hidden picture buffer, the route
//                 into the hidden route buffer (7 or 8), both switched, the old ones emptied; distance bar 0x16 on,
//                 PotentiometerSetValue 255 at the start of the near view down to 0 at the maneuver
//   distance      texts 3/4, and in the near view the bar's value
//   end           picture and route buffers emptied and switched back to 6 / 8, bar off, texts emptied, panel 1 off
//                 (the factory switches it on when a route starts: left on, the speedometer ring stays open below)
// Every event is one batch (64 calls at most).
#ifndef CLUSTER_MINI_OEM_DISPLAY_HPP
#define CLUSTER_MINI_OEM_DISPLAY_HPP

#include "cluster/display.hpp"
#include "cluster/hud6wa_display.hpp"   // HudTexts, hudTexts
#include "cluster/hud6wa_profile.hpp"
#include "cluster/hud_terminal.hpp"
#include "cluster/mini_oem.hpp"

#include <string>

namespace nbt {
namespace hudterm {

// The MINI 6WB layout as the factory navigation uses it (captures 2026-12-09; same handles as the 6WA's panel 1).
const HudProfile kMiniOem = {
    "6wb-mini",
    1,
    2, 3, 4,
    5, 6,
    7, 8,
    0, 0,
    4,
    2, 3, 6,
    0, 0,
    { 0, 0, 119, 71 },
    { 0, 0, 119, 71 },
    { 0, 0, 0, 0 },
    32,
    8,
    "-./",
    {0}, 0, false, false,
    0x16,
    0, 0, 0, 0, 0,
    false,
};

} // namespace hudterm

namespace kombinav {

class MiniOemDisplay : public ClusterDisplay {
public:
    enum { kClearWaitMs = 3000 };
    MiniOemDisplay(hudterm::Port& port, bool shadow);

    const char* name() const { return "6wb-mini"; }
    void setSettings(const Settings& s) { s_ = s; }
    void setLog(LogFn log, void* user) { log_fn_ = log; log_user_ = user; }

    bool sameManeuver(const NavView& v, double now);
    Result showManeuver(const NavView& v, double now, bool isNew, bool first);
    Result updateDistance(const NavView& v, double now);
    Result keepUp(const NavView& v, double now);
    void guidanceGap() {}
    bool clear(std::string* detail);
    void forget();
    bool sentAny() const { return sent_any_; }
    bool factoryActive() { return port_.status() == hudterm::kNavActive; }
    bool ready() { return port_.status() == hudterm::kReady; }
    bool farView() { return true; }

    // For the host test and the preview: the batch a view would produce, without sending it.
    hudterm::Batch viewBatch(const NavView& v, bool fresh) const;
    hudterm::Batch clearBatch() const;

private:
    bool nearFor(const NavView& v, double* metres) const;
    Result health();
    Result draw(const NavView& v, bool fresh);
    bool submit(const hudterm::Batch& b);
    void log(const char* fmt, ...);

    hudterm::Port& port_;
    bool shadow_;
    Settings s_;
    LogFn log_fn_;
    void* log_user_;
    bool sent_any_, panel_on_, near_, bar_on_, route_up_, redraw_;
    uint16_t visible_, route_visible_;
    int bar_level_;
    uint32_t epoch_;
    NavView shown_;
};

} // namespace kombinav
} // namespace nbt

#endif
