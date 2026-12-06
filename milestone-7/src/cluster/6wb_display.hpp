// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "cluster/display.hpp"
#include "cluster/hud_terminal.hpp"
#include "cluster/text_window.hpp"

namespace nbt { namespace kombinav {
class Display6wb : public ClusterDisplay {
public:
    static hudterm::Config config();
    Display6wb(hudterm::Port& port, bool shadow, bool (*readStreetScroll)() = NULL);
    const char* name() const { return "6wb"; }
    void setSettings(const Settings& settings) { settings_ = settings; }
    void setLog(LogFn, void*) {}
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
    Result render(const NavView& v, double now);
    hudterm::Port& port_;
    const bool shadow_;
    bool (*const readStreetScroll_)();
    TextWindow streetWindow_;
    bool scrollStreet_;
    double nextScrollCheck_;
    Settings settings_;
    bool sent_, far_;
    uint32_t epoch_;
    int arrow_, lanes_, bar_;
    NavView last_;
    std::string street_, distance_, unit_;
};
} }
