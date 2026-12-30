// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/display.hpp"
#include "cluster/6wb/6wb_settings.hpp"
#include "cluster/hud_terminal.hpp"
#include "cluster/road_shield.hpp"
#include "cluster/text_window.hpp"

namespace nbt { namespace kombinav {
class Display6wb : public ClusterDisplay {
public:
    static hudterm::Config config(Hud6wbMode mode = k6wbHudOff, bool separate = false);
    Display6wb(hudterm::Port& port, bool shadow, bool (*readStreetScroll)() = NULL,
               Hud6wbMode mode = k6wbHudOff, hudterm::Port* projection = NULL, bool separate = false);
    ~Display6wb();
    const char* name() const { return "6wb"; }
    void setSettings(const Settings& settings);
    void setLog(LogFn log, void* user);
    bool sameManeuver(const NavView&, double) { return false; }
    Result showManeuver(const NavView& v, double now, bool, bool) { return render(v, now); }
    Result updateDistance(const NavView& v, double now) { return render(v, now); }
    Result keepUp(const NavView& v, double now) { return render(v, now); }
    size_t roadCharLimit(size_t) const;
    void prepareStep(NavView& v, const NavView* shown);
    Result stepHeld(const NavView& v, const NavView* shown, double now);
    bool farView() { return settings_.approach == kApproachIdrive; }
    void guidanceGap() {}
    bool clear(std::string* detail);
    void forget();
    bool factoryActive() { return port_.status() == hudterm::kNavActive; }
    bool ready() { return port_.status() == hudterm::kReady; }
    bool sentAny() const { return sent_; }

private:
    int scripts_;
    uint32_t textRefusals_;
    FollowingManeuver thenStep_;
    int thenHandle_;
    void updateFollowing(const FollowingManeuver& step);
    void resetSurface();
    void renderProjection(const NavView& v, double now, const NavView* pendingStep);
    Result render(const NavView& v, double now, const NavView* pendingStep = NULL);
    void log(const char* fmt, ...) const;
    hudterm::Port& port_;
    const bool shadow_;
    bool (*const readStreetScroll_)();
    const Hud6wbMode hudMode_;
    const bool separate_;
    Display6wb* const projection_;
    double projectionRetry_;
    TextWindow streetWindow_, hudStreetWindow_;
    bool scrollStreet_;
    double nextScrollCheck_;
    LogFn log_;
    void* logUser_;
    bool loggedInput_, loggedWaiting_;
    uint32_t loggedStep_;
    Settings settings_;
    bool sent_, far_, projected_;
    int measuredW_, measuredH_;
    uint32_t epoch_;
    int arrow_, lanes_, bar_, shieldBuffer_;
    NavView last_;
    std::string street_, distance_, unit_;
    signs::Shield shield_;
    bool loggedBitmapFailure_;
};
} }
