// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The lanes in the phone's step message as log lines: counts only, no road names. Pure, no I/O.
#ifndef CLUSTER_LANES_LOG_HPP
#define CLUSTER_LANES_LOG_HPP

#include "cluster/nav_msg.hpp"

namespace nbt {
namespace kombinav {

class LanesInLog {
public:
    LanesInLog() : old_pos_(0) {}

    // The lines due for m's 0x8006: the first step always, a later one (never drawn) only with lanes. Empty unless
    // the maneuver types, the lane counts or, with lanes, factory changed since the last lines. v = m's view,
    // up = uptime in seconds, factory = the factory navigation has the display.
    std::vector<std::string> lines(const NavMessages& m, const NavView& v, double up, bool factory) {
        std::vector<std::string> out;
        const PbSpan state = NavMessages::span(m.state);
        std::vector<PbSpan> steps;
        PbReader r(state.data, state.len);
        PbField f;
        while (m.has_state && r.next(f))
            if (f.num == 1 && f.wire == 2) steps.push_back(PbSpan(f.data, f.len));
        // A new maneuver comes before its position: until then the one stored is the last maneuver's.
        if (!v.sameManeuver(last_)) {
            last_ = v;
            old_pos_ = v.step_pos_seq;
        }
        const bool metres = v.has_step_m && v.pos_seq != old_pos_;
        std::string key;
        for (size_t i = 0; i < steps.size() && i < kMaxSteps; ++i) {
            const std::vector<AaLane> lanes = stepLanes(steps[i]);
            if (i && lanes.empty()) continue;
            int64_t type = 0;
            pbInt(pbMsg(steps[i], 1), 1, type);
            const unsigned n = (unsigned)lanes.size(), take = (unsigned)recommendedLanes(lanes);
            const bool directions = lanesHaveDirections(lanes);
            char b[96];
            snprintf(b, sizeof(b), "%u:%d:%u:%u:%d ", (unsigned)i, (int)type, n, take, directions);
            key += b;
            snprintf(b, sizeof(b), "[%9.3f] LANES IN step %u/%u, type %d", up, (unsigned)i + 1, (unsigned)steps.size(),
                     (int)type);
            std::string line = b;
            if (i == 0 && metres) line += ", " + fmtInt(v.step_m) + " m";
            if (!n) snprintf(b, sizeof(b), ": no lanes");
            else if (!directions) snprintf(b, sizeof(b), ": %u lanes, no directions", n);
            else snprintf(b, sizeof(b), ": %u lanes, %u recommended", n, take);
            line += b;
            if (n && factory) {
                line += " (the factory navigation has the display: not drawn)";
                key += "factory ";
            }
            out.push_back(line);
        }
        if (key == key_) out.clear();
        key_ = key;
        return out;
    }
    void reset() { *this = LanesInLog(); }

private:
    enum { kMaxSteps = 4 };   // a phone may send the whole route
    std::string key_;         // what the last lines said
    NavView last_;            // the maneuver at the last call
    uint32_t old_pos_;        // NavView::pos_seq when it came
};

} // namespace kombinav
} // namespace nbt

#endif
