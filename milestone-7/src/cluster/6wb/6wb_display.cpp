// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/6wb/6wb_display.hpp"
#include "cluster/6wb/6wb_hud.hpp"
#include "cluster/6wb/6wb_lanes.hpp"
#include "cluster/6wb/6wb_maneuvers.hpp"
#include "cluster/6wb/6wb_road_shield.hpp"
#include "cluster/6wb/6wb_settings.hpp"
#include "cluster/6wb/6wb_shield_bitmap.hpp"
#include "cluster/6wb/6wb_street.hpp"
#include "cluster/hud6wa_display.hpp"
#include "cluster/6wb/6wb_then.hpp"
#include <algorithm>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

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
const size_t kStreetUnits = 255;

// Keep a street name on one log line. / Сохраняем название улицы в одной строке журнала.
std::string quotedRoad(const std::string& road) {
    std::string out = "\"";
    if (road != " ") {
        for (size_t i = 0; i < road.size(); ++i) {
            const unsigned char c = (unsigned char)road[i];
            if (c == '"' || c == '\\') out += '\\';
            out += c < 0x20 || c == 0x7F ? '?' : (char)c;
        }
    }
    return out + '"';
}

bool hasNonAscii(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i)
        if ((unsigned char)s[i] >= 0x80) return true;
    return false;
}

bool waitingForPosition(const NavView& v, const NavView* shown) {
    return v.pos_seq == v.step_pos_seq &&
        (!shown || (v.pos_seq == shown->pos_seq && shown->dist_text == "-"));
}

void drawLayer(Batch& batch, int& visible, int a, int b, const Picture& picture, bool fresh,
               bool explicitVisibility = false) {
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
        if (explicitVisibility) {
            batch.add(kSetVisibility, setVisibility(hidden, true), true);
            batch.add(kSetVisibility, setVisibility(visible, false));
        }
    }
    visible = hidden;
}
}

Config Display6wb::config(Hud6wbMode mode, bool separate) {
    Config cfg;
    for (size_t i = 0; i < sizeof(kHandles)/sizeof(*kHandles); ++i)
        if (!separate || (kHandles[i] != LanesA && kHandles[i] != LanesB && kHandles[i] != Bar))
            cfg.handles.allow(kHandles[i]);
    if (!separate) {
        cfg.handles.allow(wb::ThenA);
        cfg.handles.allow(wb::ThenB);
        cfg.handles.allowBitmap(wb::ShieldA);
        cfg.handles.allowBitmap(wb::ShieldB);
    }
    cfg.navFrame = Frame;
    if (mode == k6wbHudF30 || separate) cfg.measureHandle = ArrowA;
    if (separate) cfg.instance = 2;
    cfg.traceProjection = mode == k6wbHudF30 || separate;
    // A roundabout and up to 64 lane directions can share a batch with the markings and text.
    // Кольцо и до 64 направлений полос могут идти в одном пакете с разметкой и текстом.
    cfg.maxBatch = 128;
    return cfg;
}

Display6wb::Display6wb(Port& port, bool shadow, bool (*readStreetScroll)(), Hud6wbMode mode,
                       Port* projection, bool separate)
    : scripts_(kTextAll), textRefusals_(0), port_(port), shadow_(shadow),
      readStreetScroll_(readStreetScroll ? readStreetScroll : streetScroll6wbEnabled),
      hudMode_(mode), separate_(separate),
      projection_(projection ? new Display6wb(*projection, shadow, readStreetScroll, mode, NULL, true) : NULL),
      projectionRetry_(0), streetWindow_(wb::NativeStreetWidth, 1.5, 0.5, wb::nativeStreetAdvance),
      hudStreetWindow_(24, 1.5, 0.5),
      log_(NULL), logUser_(NULL), loggedBitmapFailure_(false) { resetSurface(); }

Display6wb::~Display6wb() { delete projection_; }

void Display6wb::setSettings(const Settings& settings) {
    settings_ = settings;
    if (projection_) projection_->setSettings(settings);
}

void Display6wb::setLog(LogFn fn, void* user) {
    log_ = fn;
    logUser_ = user;
    if (projection_) projection_->setLog(fn, user);
}

size_t Display6wb::roadCharLimit(size_t) const { return kStreetUnits; }

void Display6wb::log(const char* fmt, ...) const {
    if (!log_) return;
    char line[2400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    log_(line, logUser_);
}

void Display6wb::forget() {
    resetSurface();
    projectionRetry_ = 0;
    if (projection_) projection_->resetSurface();
}

void Display6wb::resetSurface() {
    sent_ = false;
    far_ = false;
    projected_ = false;
    thenStep_ = FollowingManeuver();
    thenHandle_ = 0;
    measuredW_ = measuredH_ = 0;
    epoch_ = port_.epoch();
    arrow_ = ArrowB;
    lanes_ = LanesB;
    bar_ = -1;
    last_ = NavView();
    streetWindow_.reset();
    shieldBuffer_ = 0;
    shield_ = signs::Shield();
    hudStreetWindow_.reset();
    scrollStreet_ = true;
    nextScrollCheck_ = 0;
    loggedInput_ = loggedWaiting_ = false;
    loggedStep_ = 0;
    street_.clear();
    distance_.clear();
    unit_.clear();
}

void Display6wb::prepareStep(NavView& v, const NavView* shown) {
    const bool waiting = waitingForPosition(v, shown);
    if (log_ && (!loggedInput_ || loggedStep_ != v.step_seq || loggedWaiting_ != waiting)) {
        log("6WB street input step_seq=%u pos_seq=%u step_pos_seq=%u type=%d waiting_pos=%d "
            "received_m=%lld road=%s",
            (unsigned)v.step_seq, (unsigned)v.pos_seq, (unsigned)v.step_pos_seq, v.aa_type, (int)waiting,
            v.has_step_m ? (long long)v.step_m : -1LL, quotedRoad(v.road).c_str());
        loggedInput_ = true;
        loggedWaiting_ = waiting;
        loggedStep_ = v.step_seq;
    }
    if (waiting) {
        v.has_step_m = false;
        v.has_step_s = false;
    }
    // An explicit blank bypasses the fallback to the previous maneuver's distance.
    // Явная пустая индикация исключает подстановку расстояния предыдущего манёвра.
    if (waiting || (!shown && v.dist_text.empty())) v.dist_text = "-";
}

Display6wb::Result Display6wb::stepHeld(const NavView& v, const NavView* shown, double now) {
    if (!sent_ || epoch_ != port_.epoch()) {
        if (projection_) projection_->stepHeld(v, shown, now);
        return kOk;
    }
    NavView pending = last_;
    pending.following = v.following;
    if (waitingForPosition(v, shown)) {
        pending.road = v.road;
        pending.dist_text.clear();
        pending.has_step_m = false;
        pending.has_step_s = false;
        return render(pending, now, &v);
    }
    return render(pending, now);
}

void Display6wb::renderProjection(const NavView& v, double now, const NavView* pendingStep) {
    if (!projection_ || now < projectionRetry_) return;
    if (projection_->port_.status() == kFailed) projection_->port_.reset();
    if (projection_->port_.status() != kReady && !shadow_) return;
    const Result result = projection_->render(v, now, pendingStep);
    if (result != kOk) {
        projectionRetry_ = now + 5;
        projection_->resetSurface();
        log("6WB HUD 82/02 draw failed result=%d step_seq=%u; will retry", result, (unsigned)v.step_seq);
    }
}

Display6wb::Result Display6wb::render(const NavView& v, double now, const NavView* pendingStep) {
    uint16_t refusedHandle = 0;
    const uint32_t refusals = port_.textRefusals(&refusedHandle);
    if (refusals != textRefusals_) {
        textRefusals_ = refusals;
        if (scripts_ != kTextLatin && refusedHandle == Street && hasNonAscii(street_)) {
            scripts_ = kTextLatin;
            log("the cluster refused a street text with non-ASCII letters: Latin letters only from now on");
            resetSurface();
        }
    }
    renderProjection(v, now, pendingStep);
    if (!shadow_) {
        if (port_.status() == kFailed) return kRejected;
        if (port_.status() == kOffline) return kLink;
        if (factoryActive() || port_.waiting(kSlotMain)) return kOk;
    }
    const uint32_t epoch = port_.epoch();
    if (epoch != epoch_) resetSurface();
    int w = 0, h = 0;
    if (hudMode_ != k6wbHudOff) port_.measuredSize(w, h);
    const bool projected = separate_ || (hudMode_ == k6wbHudF30 && w == 126 && h == 77);
    const Rect box = projected ? wb::hudBox(w, h, separate_) : kArrowBox;
    const bool geometryChanged = projected != projected_ || (projected && (w != measuredW_ || h != measuredH_));
    const bool fresh = !sent_ || geometryChanged;
    if (geometryChanged) {
        streetWindow_.reset();
        hudStreetWindow_.reset();
    }
    if (hudMode_ != k6wbHudOff && (fresh || w != measuredW_ || h != measuredH_))
        log("6WB HUD layout terminal=82/%02X surface=%s size=%dx%d box=%d,%d-%d,%d epoch=%u",
            separate_ ? 2 : 0, projected ? "projection" : "cluster", w, h,
            box.x0, box.y0, box.x1, box.y1, (unsigned)epoch);
    int arrow = arrow_, lanes = lanes_;
    const bool roadChanged = fresh || v.road != last_.road;
    if (now >= nextScrollCheck_) {
        scrollStreet_ = readStreetScroll_();
        nextScrollCheck_ = now + 1;
    }
    const bool bitmapFailed = !projected && port_.bitmapFailures() != 0;
    if (bitmapFailed && !loggedBitmapFailure_) {
        log("6WB road shield unavailable: keeping the route number in native field=0x1A");
        loggedBitmapFailure_ = true;
    }
    signs::Shield shield;
    if (!projected && !bitmapFailed)
        shield = roadChanged ? wb::streetShield(v.road, getenv("NBT_ROAD_COUNTRY")) : shield_;
    const bool hasShield = !shield.label.empty();
    const std::string streetText = toClusterText(wb::streetWithoutShield(v.road, shield), ".,-/'()",
                                                kStreetUnits, false, scripts_);
    const size_t streetLimit = projected ? 0 : wb::nativeStreetLimit(hasShield);
    if (!projected) streetWindow_.setWidth(streetLimit);
    size_t streetWidth = 0;
    const std::string frame = projected ? hudStreetWindow_.view(streetText, scrollStreet_, now)
                                        : streetWindow_.view(streetText, scrollStreet_, now, &streetWidth);
    const size_t padding = wb::nativeStreetPadding(streetWidth, hasShield);
    const std::string street = frame + std::string(padding, ' ');
    const bool writeStreet = fresh || street != street_;
    const char* batchLabel = roadChanged
        ? (streetText.empty() ? "6wb street clear" : "6wb street set") : "6wb guidance";
    Batch batch(batchLabel);
    if (fresh) {
        batch.add(kSetVisibility, setVisibility(Frame, true));
        batch.add(kSetVisibility, setVisibility(Distance, true));
        batch.add(kSetVisibility, setVisibility(Unit, true));
    }

    int shieldBuffer = projected || fresh ? 0 : shieldBuffer_;
    if (!projected && !hasShield && (shieldBuffer_ || (fresh && !bitmapFailed))) {
        wb::hideRoadShield(batch);
        shieldBuffer = 0;
    }
    if (writeStreet) batch.add(kTextareaSetText, setText(Street, street.c_str()));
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
    if (!projected) {
        if (bar >= 0 && (fresh || bar != bar_)) batch.add(kPotentiometerSetValue, setBarValue(Bar, (uint8_t)bar));
        if (fresh || (bar >= 0) != (bar_ >= 0)) batch.add(kSetVisibility, setVisibility(Bar, bar >= 0));
    }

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
        if (projected) picture = wb::hudPicture(spec, number, far, box, separate_);
        else if (far) wb::farPicture(spec, number, kWhite, kGrey, picture);
        else wb::maneuverPicture(spec, number, kArrowBox, kWhite, kGrey, picture);
        drawLayer(batch, arrow, ArrowA, ArrowB, picture, fresh, projected);
    }
    const std::vector<AaLane> empty;
    const std::vector<AaLane>& currentLanes = settings_.lanes ? v.lanes : empty;
    if (!projected && (fresh || !sameLanes(currentLanes, last_.lanes))) {
        drawLayer(batch, lanes, LanesA, LanesB, wb::lanePicture(currentLanes, kGrey, kWhite), fresh);
    }

    if (hasShield && (!shieldBuffer || !wb::sameShield(shield, shield_))) {
        shieldBuffer = wb::drawRoadShield(batch, shieldBuffer, shield);
    }

    const bool submit = !shadow_ && !batch.calls.empty();
    const SubmitResult result = submit ? port_.submit(batch) : kQueued;
    // Trace street changes once, without printing each scroll frame.
    // Пишем смену улицы один раз, без записи каждого кадра прокрутки.
    if (log_ && (roadChanged || !wb::sameShield(shield, shield_))) {
        const NavView& step = pendingStep ? *pendingStep : v;
        log("6WB street %s field=0x%02X step_seq=%u pos_seq=%u step_pos_seq=%u type=%d "
            "stage=%s epoch=%u result=%s terminal=82/%02X previous=%s road=%s window=%s shield=%s "
            "estimated_text_px=%u estimated_view_px=%u pad_spaces=%u scroll=%d",
            streetText.empty() ? "clear" : "set", Street,
            (unsigned)step.step_seq, (unsigned)step.pos_seq, (unsigned)step.step_pos_seq, step.aa_type,
            pendingStep ? "waiting_pos" : "active", (unsigned)epoch,
            batch.calls.empty() ? "unchanged" : shadow_ ? "shadow" : submitResultName(result),
            separate_ ? 2 : 0,
            quotedRoad(last_.road).c_str(), quotedRoad(step.road).c_str(), quotedRoad(frame).c_str(),
            quotedRoad(shield.label).c_str(), (unsigned)streetWidth, (unsigned)streetLimit,
            (unsigned)padding, (int)scrollStreet_);
    }
    if (!projected && result != kRefused && result != kNotReady) updateFollowing(v.following);
    if (batch.calls.empty()) {
        last_.road = v.road;
        shield_ = shield;
        measuredW_ = w;
        measuredH_ = h;
        return kOk;
    }
    if (result == kRefused) return kInternal;
    if (result == kNotReady) return factoryActive() ? kOk : kLink;
    sent_ = true;
    projected_ = projected;
    measuredW_ = w;
    measuredH_ = h;
    far_ = far;
    arrow_ = arrow;
    lanes_ = lanes;
    street_ = street;
    shield_ = shield;
    shieldBuffer_ = shieldBuffer;
    distance_ = distance;
    unit_ = unit;
    bar_ = bar;
    last_ = v;
    if (!settings_.lanes) last_.lanes.clear();
    return kOk;
}

void Display6wb::updateFollowing(const FollowingManeuver& step) {
    if (shadow_ || separate_ || port_.waiting(kSlotThen) || step == thenStep_) return;
    const bool show = step.type != 0;

    const int target = thenHandle_ == wb::ThenA ? wb::ThenB : wb::ThenA;
    const int other = target == wb::ThenA ? wb::ThenB : wb::ThenA;
    Batch batch("6wb next maneuver", true, kSlotThen);
    if (show) {
        const Picture picture = wb::thenPicture(step);
        batch.add(kSetVisibility, setVisibility(target, false), false, true);
        batch.add(kRemoveAllItems, removeAllItems(target), true, true);
        int color = -1;
        for (size_t i = 0; i < picture.size(); ++i) {
            const Item& item = picture[i];
            if (item.colour != color) {
                color = item.colour;
                batch.add(kSetFillColor, setFillColor(target, color), true, true);
            }
            batch.add(kAddPolygon, addPolygon(target, (uint16_t)i, item.poly.type, item.poly.pts),
                      batch.calls.back().fkt == kSetFillColor, true);
        }
        batch.add(kSetVisibility, setVisibility(other, false), true, true);
        batch.add(kSetVisibility, setVisibility(target, true), true, true);
    } else {
        batch.add(kSetVisibility, setVisibility(wb::ThenA, false), false, true);
        batch.add(kSetVisibility, setVisibility(wb::ThenB, false), false, true);
    }
    const SubmitResult result = port_.submit(batch);
    if (result == kNotReady || result == kRefused) return;
    // Keep the last handle so a route clear can replace a queued hide.
    // Запоминаем буфер на случай, если очистка маршрута заменит отложенное скрытие.
    if (show) thenHandle_ = target;
    thenStep_ = step;
    log("6WB next maneuver type=%d handle=0x%02X visible=%d result=%s",
        step.type, thenHandle_, (int)show, submitResultName(result));
}

bool Display6wb::clear(std::string* detail) {
    if (projection_ && projection_->sentAny()) projection_->clear(NULL);
    if (shadow_ || factoryActive()) { forget(); return true; }
    if (port_.status() == kFailed) port_.reset();
    Batch batch("6wb clear", true, kSlotAll);
    batch.add(kSetVisibility, setVisibility(Frame, false));
    batch.add(kSetVisibility, setVisibility(Street, false));
    batch.add(kTextareaSetText, setText(Street, ""));
    batch.add(kTextareaSetText, setText(Distance, ""));
    batch.add(kTextareaSetText, setText(Unit, ""));
    if (!projected_ && !separate_) {
        batch.add(kSetVisibility, setVisibility(Bar, false));
        if (thenHandle_) {
            batch.add(kSetVisibility, setVisibility(wb::ThenA, false), false, true);
            batch.add(kSetVisibility, setVisibility(wb::ThenB, false), false, true);
        }
        if (shieldBuffer_ || !port_.bitmapFailures()) wb::hideRoadShield(batch);
    }
    const int pictures[] = {ArrowA, ArrowB, LanesA, LanesB};
    for (size_t i = 0; i < (projected_ || separate_ ? 2 : sizeof(pictures)/sizeof(*pictures)); ++i)
        batch.add(kRemoveAllItems, removeAllItems(pictures[i]));
    const SubmitResult result = port_.submit(batch);
    const bool accepted = result != kRefused && result != kNotReady;
    const bool ok = accepted && (separate_ || port_.waitIdle(3000));
    if (log_) {
        log("6WB street clear field=0x1A stage=panel_clear epoch=%u result=%s idle=%d terminal=82/%02X previous=%s",
            (unsigned)port_.epoch(), submitResultName(result), (int)(ok && !separate_),
            separate_ ? 2 : 0, quotedRoad(last_.road).c_str());
    }
    if (ok) forget();
    else if (detail) *detail = "6WB clear was not acknowledged";
    return ok;
}
} }
