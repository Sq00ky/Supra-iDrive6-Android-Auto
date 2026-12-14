// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/mini_oem_display.hpp"

#include <stdarg.h>
#include <stdio.h>

#include <vector>

namespace nbt {
namespace kombinav {

using namespace hudterm;

namespace {

const HudProfile& P() { return kMiniOem; }

// A filled polygon whose first point lies on a straight edge (collinear with the points before and after it) stops
// the MINI digital cluster's display for good (st1ng/clusterhud-service docs/FAMILIES.md, mini-digital, seen in
// emulation). The roundabout's mask with the exit straight on (180) starts at the ring's centre, on the line from the
// entry to the exit. The outline is rotated to start at the first point that is a corner: same points, same order,
// same pixels. A polygon given closed (last point = first) is closed again on its new first point.
std::vector<Point> cornerFirst(const std::vector<Point>& in) {
    std::vector<Point> q(in);
    const bool closed = q.size() > 1 && q.back().x == q.front().x && q.back().y == q.front().y;
    if (closed) q.pop_back();
    const size_t n = q.size();
    if (n < 3) return in;
    for (size_t i = 0; i < n; ++i) {
        const Point& a = q[(i + n - 1) % n];
        const Point& c = q[i];
        const Point& d = q[(i + 1) % n];
        const long cross = (long)(d.x - c.x) * (a.y - c.y) - (long)(d.y - c.y) * (a.x - c.x);
        if (cross == 0) continue;
        if (i == 0) return in;
        std::vector<Point> r;
        for (size_t k = 0; k < n; ++k) r.push_back(q[(i + k) % n]);
        if (closed) r.push_back(r.front());
        return r;
    }
    return in;                                        // all on one line: nothing to fill, left as it is
}

// Elements into handle h the factory's way: SetLineColor for lines, SetFillColor for polygons, SetLineWidth whenever
// a line's width changes; the width back to 0 at the end so the next polygon has no outline.
void addEls(Batch& b, uint16_t h, const minioem::Pic& pic) {
    int fill = -1, lineC = -1, width = -1;
    for (size_t i = 0; i < pic.size(); ++i) {
        const minioem::El& e = pic[i];
        if (e.kind == kPolygon) {
            if (e.colour != fill) { fill = e.colour; b.add(kSetFillColor, setFillColor(h, e.colour)); }
            if (width > 0) { width = 0; b.add(kSetLineWidth, setLineWidth(h, 0)); }
        } else {
            if (e.colour != lineC) { lineC = e.colour; b.add(kSetLineColor, setLineColor(h, e.colour)); }
            if (e.width != width) { width = e.width; b.add(kSetLineWidth, setLineWidth(h, e.width)); }
        }
        b.add(kAddPolygon, addPolygon(h, (uint16_t)i, e.kind == kPolygon ? kPolygon : kPolyline,
                                      e.kind == kPolygon ? cornerFirst(e.pts) : e.pts));
    }
    if (width > 0) b.add(kSetLineWidth, setLineWidth(h, 0));
}

} // namespace

MiniOemDisplay::MiniOemDisplay(Port& port, bool shadow)
    : port_(port), shadow_(shadow), log_fn_(NULL), log_user_(NULL), sent_any_(false), panel_on_(false), near_(false),
      bar_on_(false), route_up_(false), redraw_(false), visible_(6), route_visible_(8), bar_level_(-1), epoch_(0) {}

void MiniOemDisplay::log(const char* fmt, ...) {
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (log_fn_) log_fn_(line, log_user_);
    else printf("[MiniOem] %s\n", line);
}

bool MiniOemDisplay::nearFor(const NavView& v, double* metres) const {
    const ShapeSpec s = shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle);
    double m = 0;
    const bool has = distanceMetres(v, m) && m >= 0;
    if (metres) *metres = has ? m : -1;
    return has && minioem::hasNearView(s) && m <= minioem::nearMetres(s);
}

Batch MiniOemDisplay::viewBatch(const NavView& v, bool fresh) const {
    const ShapeSpec s = shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle);
    double m = -1;
    const bool nearNow = nearFor(v, &m);
    const uint16_t pic = visible_ == 5 ? 6 : 5, route = route_visible_ == 7 ? 8 : 7;
    Batch b(nearNow ? "mini near view" : "mini far view", true, kSlotMain);
    minioem::Pic roads, path;
    if (nearNow) {
        if (s.kind == kShapeRoundabout) minioem::nearRoundabout(s.exit, s.clockwise, roads, path);
        else minioem::nearTurn(s.angle, roads, path);
    } else {
        minioem::farView(s, roads);
    }
    if (fresh || !panel_on_) {
        b.add(kSetVisibility, setVisibility(P().frame, true));
        b.add(kSetVisibility, setVisibility(P().street, true));
        b.add(kSetVisibility, setVisibility(P().distance, true));
        b.add(kSetVisibility, setVisibility(P().unit, true));
    }
    b.add(kRemoveAllItems, removeAllItems(pic));
    addEls(b, pic, roads);
    if (nearNow) {
        b.add(kRemoveAllItems, removeAllItems(route));
        addEls(b, route, path);
    }
    b.add(kSwitchVisibility, switchVisibility(visible_, pic));
    if (nearNow) b.add(kSwitchVisibility, switchVisibility(route_visible_, route));
    b.add(kRemoveAllItems, removeAllItems(visible_));
    if (nearNow) b.add(kRemoveAllItems, removeAllItems(route_visible_));
    else if (route_up_ || fresh) {
        b.add(kSetVisibility, setVisibility(route_visible_, false));
        b.add(kRemoveAllItems, removeAllItems(7));
        b.add(kRemoveAllItems, removeAllItems(8));
    }
    const HudTexts t = hudTexts(v, P());
    b.add(kTextareaSetText, setText(P().street, t.street.c_str()));
    b.add(kTextareaSetText, setText(P().distance, t.distance.c_str()));
    b.add(kTextareaSetText, setText(P().unit, t.unit.c_str()));
    if (nearNow) {
        const double range = minioem::nearMetres(s);
        int level = (int)(255.0 * (m / range) + 0.5);
        if (level > 255) level = 255;
        if (level < 0) level = 0;
        b.add(kPotentiometerSetValue, setBarValue(P().distanceBar, (uint8_t)level));
        if (!bar_on_ || fresh) b.add(kSetVisibility, setVisibility(P().distanceBar, true));
    } else if (bar_on_ || fresh) {
        b.add(kSetVisibility, setVisibility(P().distanceBar, false));
    }
    return b;
}

Batch MiniOemDisplay::clearBatch() const {
    Batch b("mini clear", true, kSlotAll);
    b.add(kSetVisibility, setVisibility(P().distanceBar, false));
    b.add(kRemoveAllItems, removeAllItems(5));
    b.add(kRemoveAllItems, removeAllItems(6));
    b.add(kSwitchVisibility, switchVisibility(5, 6));
    b.add(kRemoveAllItems, removeAllItems(7));
    b.add(kRemoveAllItems, removeAllItems(8));
    b.add(kSwitchVisibility, switchVisibility(7, 8));
    b.add(kTextareaSetText, setText(P().street, ""));
    b.add(kTextareaSetText, setText(P().distance, ""));
    b.add(kTextareaSetText, setText(P().unit, ""));
    b.add(kSetVisibility, setVisibility(P().street, false));
    b.add(kSetVisibility, setVisibility(P().frame, false));
    return b;
}

bool MiniOemDisplay::submit(const Batch& b) {
    if (shadow_) {
        for (size_t i = 0; i < b.calls.size(); ++i) log("  [shadow] %s", describeCall(b.calls[i]).c_str());
        return true;
    }
    const SubmitResult r = port_.submit(b);
    if (r == kRefused) log("internal error: the terminal refused the %s batch", b.label.c_str());
    return r == kQueued || r == kReplaced || r == kMerged;
}

ClusterDisplay::Result MiniOemDisplay::health() {
    const Status st = port_.status();
    if (shadow_) return kOk;
    if (st == kFailed) return kRejected;
    if (st == kOffline) return kLink;
    const uint32_t e = port_.epoch();
    if (st == kReady && sent_any_ && e != epoch_) {
        log("the cluster may have lost what we drew: drawing it again");
        redraw_ = true;
    }
    epoch_ = e;
    return kOk;
}

ClusterDisplay::Result MiniOemDisplay::draw(const NavView& v, bool fresh) {
    const Batch b = viewBatch(v, fresh);
    sent_any_ = true;
    if (!submit(b)) return port_.status() == kReady ? kInternal : kOk;
    const bool nearNow = nearFor(v, NULL);
    visible_ = visible_ == 5 ? 6 : 5;
    if (nearNow) route_visible_ = route_visible_ == 7 ? 8 : 7;
    route_up_ = nearNow;
    bar_on_ = nearNow;
    near_ = nearNow;
    panel_on_ = true;
    redraw_ = false;
    shown_ = v;
    log("%s: %s", b.label.c_str(), describeSpec(shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle)).c_str());
    return kOk;
}

bool MiniOemDisplay::sameManeuver(const NavView& v, double now) {
    (void)now;
    return redraw_ || nearFor(v, NULL) != near_;
}

ClusterDisplay::Result MiniOemDisplay::showManeuver(const NavView& v, double now, bool isNew, bool first) {
    (void)now;
    (void)isNew;
    const Result h = health();
    if (h != kOk) return h;
    if (!shadow_ && port_.status() != kReady) {
        redraw_ = true;
        return kOk;
    }
    return draw(v, first || !panel_on_ || redraw_);
}

ClusterDisplay::Result MiniOemDisplay::updateDistance(const NavView& v, double now) {
    (void)now;
    const Result h = health();
    if (h != kOk) return h;
    if (!shadow_ && port_.status() != kReady) {
        redraw_ = true;
        return kOk;
    }
    if (redraw_ || nearFor(v, NULL) != near_) return draw(v, redraw_);
    Batch b("mini distance", false, kSlotMain);
    const HudTexts t = hudTexts(v, P());
    b.add(kTextareaSetText, setText(P().distance, t.distance.c_str()));
    b.add(kTextareaSetText, setText(P().unit, t.unit.c_str()));
    double m = -1;
    if (near_ && nearFor(v, &m)) {
        const ShapeSpec s = shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle);
        int level = (int)(255.0 * (m / minioem::nearMetres(s)) + 0.5);
        if (level > 255) level = 255;
        if (level < 0) level = 0;
        if (level != bar_level_) b.add(kPotentiometerSetValue, setBarValue(P().distanceBar, (uint8_t)level));
        bar_level_ = level;
    }
    if (!submit(b)) return port_.status() == kReady ? kInternal : kOk;
    shown_ = v;
    return kOk;
}

ClusterDisplay::Result MiniOemDisplay::keepUp(const NavView& v, double now) {
    (void)now;
    if (redraw_) return showManeuver(v, now, false, false);
    return kOk;
}

bool MiniOemDisplay::clear(std::string* detail) {
    Status st = port_.status();
    if (st == kNavActive) {
        log("the factory navigation has the panel: it clears it itself");
        forget();
        return true;
    }
    if (st == kFailed && !shadow_) {
        port_.reset();
        st = port_.status();
    }
    if (st != kReady && !shadow_) {
        if (detail) *detail = std::string("HUDTerminal ") + statusName(st);
        return false;
    }
    const bool ok = submit(clearBatch());
    if (!ok) {
        if (detail) *detail = "HUDTerminal refused the clear";
        return false;
    }
    forget();
    if (shadow_) return true;
    if (!port_.waitIdle(kClearWaitMs)) {
        if (detail) *detail = "HUDTerminal did not confirm the clear";
        return false;
    }
    return true;
}

void MiniOemDisplay::forget() {
    sent_any_ = false;
    panel_on_ = false;
    near_ = false;
    bar_on_ = false;
    route_up_ = false;
    redraw_ = false;
    visible_ = 6;
    route_visible_ = 8;
    bar_level_ = -1;
}

} // namespace kombinav
} // namespace nbt
