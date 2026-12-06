// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/6wb_display.hpp"
#include "cluster/6wb_lanes.hpp"
#include "cluster/6wb_maneuvers.hpp"
#include "cluster/6wb_settings.hpp"
#include <algorithm>

namespace nbt { namespace kombinav {
using namespace hudterm;

namespace {
// 6WB instance handles from new-6wb. / Адреса областей 6WB из new-6wb.
enum {
    Frame = 0x17, Street = 0x1A, Distance = 0x1B, Unit = 0x1C,
    ArrowA = 0x1F, ArrowB = 0x20, LanesA = 0x23, LanesB = 0x24, Bar = 0x35
};
const int kHandles[] = {Frame, Street, Distance, Unit, ArrowA, ArrowB, LanesA, LanesB, Bar};
const Rect kArrowBox = {31, 0, 188, 157};   // 158 px square in the 221 × 158 buffer
const uint8_t kGrey = 3, kWhite = 4;
const int kRangeM = 500;
const size_t kDistanceChars = 5;
const size_t kStreetUnits = 255, kStreetWindowUnits = 24;

bool waitingForPosition(const NavView& v, const NavView* shown) {
    return v.pos_seq == v.step_pos_seq &&
        (!shown || (v.pos_seq == shown->pos_seq && shown->dist_text == "-"));
}

void drawLayer(Batch& batch, int& visible, int a, int b, const Picture& picture, bool fresh) {
    const int hidden = visible == a ? b : a;
    if (fresh) batch.add(kSetVisibility, setVisibility(hidden, false));
    batch.add(kRemoveAllItems, removeAllItems(hidden));
    int color = -1;
    for (size_t i = 0; i < picture.size(); ++i) {
        const Item& item = picture[i];
        if (item.colour != color) {
            color = item.colour;
            batch.add(kSetFillColor, setFillColor(hidden, color), i == 0);
        }
        batch.add(kAddPolygon, addPolygon(hidden, (uint16_t)i, item.poly.type, item.poly.pts));
    }
    if (fresh) {
        batch.add(kSetVisibility, setVisibility(visible, false), true);
        batch.add(kSetVisibility, setVisibility(hidden, true));
    } else {
        batch.add(kSwitchVisibility, switchVisibility(visible, hidden), true);
    }
    visible = hidden;
}
}

Config Display6wb::config() {
    Config cfg;
    for (size_t i = 0; i < sizeof(kHandles)/sizeof(*kHandles); ++i) cfg.handles.allow(kHandles[i]);
    cfg.navFrame = Frame;
    // A roundabout and up to 64 lane directions can share a batch with the markings and text.
    // Кольцо и до 64 направлений полос могут идти в одном пакете с разметкой и текстом.
    cfg.maxBatch = 128;
    return cfg;
}

Display6wb::Display6wb(Port& port, bool shadow, bool (*readStreetScroll)())
    : port_(port), shadow_(shadow), readStreetScroll_(readStreetScroll ? readStreetScroll : streetScroll6wbEnabled),
      streetWindow_(kStreetWindowUnits, 1.5, 0.5) { forget(); }

size_t Display6wb::roadCharLimit(size_t) const { return kStreetUnits; }

void Display6wb::forget() {
    sent_ = false;
    far_ = false;
    epoch_ = port_.epoch();
    arrow_ = ArrowB;
    lanes_ = LanesB;
    bar_ = -1;
    last_ = NavView();
    streetWindow_.reset();
    scrollStreet_ = true;
    nextScrollCheck_ = 0;
    street_.clear();
    distance_.clear();
    unit_.clear();
}

void Display6wb::prepareStep(NavView& v, const NavView* shown) {
    const bool waiting = waitingForPosition(v, shown);
    if (waiting) {
        v.has_step_m = false;
        v.has_step_s = false;
    }
    // An explicit blank bypasses the fallback to the previous maneuver's distance.
    // Явная пустая индикация исключает подстановку расстояния предыдущего манёвра.
    if (waiting || (!shown && v.dist_text.empty())) v.dist_text = "-";
}

Display6wb::Result Display6wb::stepHeld(const NavView& v, const NavView* shown, double now) {
    if (!sent_ || epoch_ != port_.epoch()) return kOk;
    NavView pending = last_;
    if (waitingForPosition(v, shown)) {
        pending.road = v.road;
        pending.dist_text.clear();
        pending.has_step_m = false;
        pending.has_step_s = false;
    }
    return render(pending, now);
}

Display6wb::Result Display6wb::render(const NavView& v, double now) {
    if (!shadow_) {
        if (port_.status() == kFailed) return kRejected;
        if (port_.status() == kOffline) return kLink;
        if (factoryActive() || port_.waiting(kSlotMain)) return kOk;
    }
    const uint32_t epoch = port_.epoch();
    if (epoch != epoch_) forget();
    const bool fresh = !sent_;
    int arrow = arrow_, lanes = lanes_;
    Batch batch("6wb guidance");
    if (fresh) {
        batch.add(kSetVisibility, setVisibility(Frame, true));
        batch.add(kSetVisibility, setVisibility(Distance, true));
        batch.add(kSetVisibility, setVisibility(Unit, true));
    }

    if (now >= nextScrollCheck_) {
        scrollStreet_ = readStreetScroll_();
        nextScrollCheck_ = now + 1;
    }
    const std::string streetText = toClusterText(v.road, ".,-/'()", kStreetUnits, false, kTextAll);
    const std::string street = streetWindow_.view(streetText, scrollStreet_, now);
    if (fresh || street != street_) batch.add(kTextareaSetText, setText(Street, street.c_str()));
    if (fresh || street.empty() != street_.empty())
        batch.add(kSetVisibility, setVisibility(Street, !street.empty()), true);

    std::string distance, unit;
    int aa = v.aa_unit;
    if (v.dist_text.empty() || v.dist_text == "-") {
        int64_t metres = v.step_m;
        if (v.has_step_m && metres >= 0 && metres < 100000000) {
            unitDisplay((double)metres, kombiUnit(aa) >= 0 ? aa : 1, distance, aa);
        }
    } else {
        shortDistance(v, kDistanceChars, distance, aa);
    }
    std::replace(distance.begin(), distance.end(), ',', '.');
    if (distance.size() > kDistanceChars || distance.find_first_not_of("0123456789.") != std::string::npos)
        distance.clear();
    if (!distance.empty() && kombiUnit(aa) >= 0) unit = kombiUnitName(kombiUnit(aa));
    if (fresh || distance != distance_) batch.add(kTextareaSetText, setText(Distance, distance.c_str()));
    if (fresh || unit != unit_) batch.add(kTextareaSetText, setText(Unit, unit.c_str()));
    double metres = 0;
    const bool hasMetres = distanceMetres(v, metres) && metres >= 0;
    const int bar = settings_.hud_bar && hasMetres && metres <= kRangeM
        ? (int)(metres * 255 / kRangeM + 0.5) : -1;
    if (bar >= 0 && (fresh || bar != bar_)) batch.add(kPotentiometerSetValue, setBarValue(Bar, (uint8_t)bar));
    if (fresh || (bar >= 0) != (bar_ >= 0)) batch.add(kSetVisibility, setVisibility(Bar, bar >= 0));

    // Keep the current view until an incomplete position has a distance or time.
    // Сохраняем текущий вид, пока в обновлении позиции нет расстояния или времени.
    const bool hasSeconds = v.has_step_s && v.step_s >= 0;
    const bool close = (hasMetres && metres <= kJunctionM) || (hasSeconds && v.step_s <= kJunctionS);
    const bool far = farView() && !close && (hasMetres || hasSeconds || fresh || far_);
    if (fresh || far != far_ || v.aa_type != last_.aa_type ||
        v.has_exit_angle != last_.has_exit_angle || v.exit_angle != last_.exit_angle ||
        v.has_exit_number != last_.has_exit_number || v.exit_number != last_.exit_number) {
        const ShapeSpec spec = shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle);
        const int number = v.has_exit_number && v.exit_number >= 1 && v.exit_number <= 99 ? (int)v.exit_number : 0;
        Picture picture;
        if (far) wb::farPicture(spec, number, kWhite, kGrey, picture);
        else wb::maneuverPicture(spec, number, kArrowBox, kWhite, kGrey, picture);
        drawLayer(batch, arrow, ArrowA, ArrowB, picture, fresh);
    }
    const std::vector<AaLane> empty;
    const std::vector<AaLane>& currentLanes = settings_.lanes ? v.lanes : empty;
    if (fresh || !sameLanes(currentLanes, last_.lanes)) {
        drawLayer(batch, lanes, LanesA, LanesB, wb::lanePicture(currentLanes, kGrey, kWhite), fresh);
    }

    if (batch.calls.empty()) {
        last_.road = v.road;
        return kOk;
    }
    if (!shadow_) {
        const SubmitResult result = port_.submit(batch);
        if (result == kRefused) return kInternal;
        if (result == kNotReady) return factoryActive() ? kOk : kLink;
    }
    sent_ = true;
    far_ = far;
    arrow_ = arrow;
    lanes_ = lanes;
    street_ = street;
    distance_ = distance;
    unit_ = unit;
    bar_ = bar;
    last_ = v;
    if (!settings_.lanes) last_.lanes.clear();
    return kOk;
}

bool Display6wb::clear(std::string* detail) {
    if (shadow_ || factoryActive()) { forget(); return true; }
    if (port_.status() == kFailed) port_.reset();
    Batch batch("6wb clear", true, kSlotAll);
    batch.add(kSetVisibility, setVisibility(Frame, false));
    batch.add(kSetVisibility, setVisibility(Street, false));
    batch.add(kTextareaSetText, setText(Street, ""));
    batch.add(kTextareaSetText, setText(Distance, ""));
    batch.add(kTextareaSetText, setText(Unit, ""));
    batch.add(kSetVisibility, setVisibility(Bar, false));
    const int pictures[] = {ArrowA, ArrowB, LanesA, LanesB};
    for (size_t i = 0; i < sizeof(pictures)/sizeof(*pictures); ++i)
        batch.add(kRemoveAllItems, removeAllItems(pictures[i]));
    const SubmitResult result = port_.submit(batch);
    const bool ok = result != kRefused && result != kNotReady && port_.waitIdle(3000);
    if (ok) forget();
    else if (detail) *detail = "6WB clear was not acknowledged";
    return ok;
}
} }
