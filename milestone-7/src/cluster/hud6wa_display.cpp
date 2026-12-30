// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/hud6wa_display.hpp"
#include "cluster/hud_bmw.hpp"
#include "cluster/hudterm_digits.hpp"
#include "cluster/hudterm_ring.hpp"
#include "cluster/hud_ring60.hpp"
#include "cluster/hud_roundabout_exit.hpp"
#include "cluster/hud_unified.hpp"
#include "cluster/mapbox_hud.hpp"   // Mapbox maneuver glyphs (NBT_HUD_GLYPHS); falls back to the parametric shapes

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>   // getenv (NBT_HUD_UNICODE, NBT_HUD_CYRILLIC)
#include <string.h>   // strcmp

#include "nbt_paths.hpp"

namespace nbt {
namespace kombinav {

using namespace hudterm;

// Which letters the street and idle texts keep (cluster/hudterm.hpp TextScripts). By default the extended set: every
// script with no ASCII form (Hangul, CJK, Cyrillic, Greek, ...), as the factory navigation shows the market's own names
// in the same HUD; a text the font refuses falls back to Latin by itself (health()). ASCII only when the Settings box
// "Extended character set in HUD" is unticked (flag hud-ascii) or NBT_HUD_UNICODE=0 (the env wins: =1 keeps the
// extended set even with the box unticked). With ASCII only, NBT_HUD_CYRILLIC=1 still lets Cyrillic through.
static bool envOff(const char* e) {
    return e && *e && (strcmp(e, "0") == 0 || strcmp(e, "off") == 0 || strcmp(e, "no") == 0 || strcmp(e, "false") == 0);
}

int hudTextScripts() {
    const char* u = getenv("NBT_HUD_UNICODE");
    const bool extended = (u && *u) ? !envOff(u) : !nbt::flagSet(nbt::kHudAsciiFlagName);
    if (extended) return kTextAll;
    const char* c = getenv("NBT_HUD_CYRILLIC");
    return (c && *c && !envOff(c)) ? kTextCyrillic : kTextLatin;
}

static bool hasNonAscii(const std::string& s) {
    for (size_t i = 0; i < s.size(); ++i)
        if ((unsigned char)s[i] >= 0x80) return true;
    return false;
}

const char* hudUnitText(int aa_unit) {
    switch (aa_unit) {
        case 1: return "m";
        case 2: case 3: return "km";
        case 4: case 5: return "mi";
        case 6: return "ft";
        case 7: return "yd";
        default: return "";
    }
}

// The state machine has already shortened the distance and put "-" where there is none yet: the 6WA shows nothing
// then, rather than a character its font may not have.
HudTexts hudTexts(const NavView& v, const HudProfile& p) { return hudTexts(v, p, hudTextScripts()); }

HudTexts hudTexts(const NavView& v, const HudProfile& p, int scripts) {
    HudTexts t;
    t.street = toClusterText(v.road, p.streetPunct, p.streetChars, false, scripts);
    if (v.dist_text != "-") t.distance = toClusterText(v.dist_text, ".", p.distanceChars, true);
    if (!t.distance.empty()) t.unit = hudUnitText(v.aa_unit);
    return t;
}

bool sameLanes(const std::vector<AaLane>& a, const std::vector<AaLane>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].size() != b[i].size()) return false;
        for (size_t k = 0; k < a[i].size(); ++k)
            if (a[i][k].shape != b[i][k].shape || a[i][k].highlighted != b[i][k].highlighted) return false;
    }
    return true;
}

namespace {
// A picture's items into handle h: fill colour and line width sent whenever they change.
void addItems(Batch& b, uint16_t h, const Picture& pic, bool resetWidth = false) {
    int fill = -1, width = -1;
    for (size_t i = 0; i < pic.size(); ++i) {
        if (pic[i].colour != fill) {
            fill = pic[i].colour;
            b.add(kSetFillColor, setFillColor(h, pic[i].colour));
        }
        if (pic[i].width != kNoWidth && pic[i].width != width) {
            width = pic[i].width;
            b.add(kSetLineWidth, setLineWidth(h, pic[i].width));
        }
        b.add(kAddPolygon, addPolygon(h, (uint16_t)i, pic[i].poly.type, pic[i].poly.pts));
    }
    if (resetWidth && width > 0) b.add(kSetLineWidth, setLineWidth(h, 0));
}
// Hide the surfaces the cluster draws over the panel itself during guidance (NBT_HUD_HIDE, e.g. 0x15/0x16): on every
// picture (after frame-on) and every distance update, so the strip never shows back through our drawing.
void addHides(Batch& b, const HudProfile& p) {
    for (int i = 0; i < p.nHide; i++) b.add(kSetVisibility, setVisibility(p.hide[i], false));
}
}

Hud6waDisplay::Hud6waDisplay(Port& port, const HudProfile& p, bool shadow, unsigned maxBatch)
    : port_(port), p_(p), base_(p), shadow_(shadow), limit_(maxBatch), look_off_(false), far_unfit_(false),
      log_fn_(NULL), log_user_(NULL), sent_any_(false), fresh_(true),
      redraw_(false), held_(false), claim_(true), visible_(p.bufB), epoch_(0), measured_w_(0), measured_h_(0),
      far_field_(NULL), barRange_(0), barLevel_(-1), laid_out_(false), layout_type_(0), has_layout_(false),
      close_(false), far_shown_(false), far_lanes_(false), far_panel_(false), far_left_(false), far_visible_(p.farB),
      near_(false), near_shown_(false), bmw_rb_(false), bmw_rb_has_angle_(false), bmw_rb_angle_(0), bmw_rb_cw_(false),
      bmw_turn_(false), bmw_turn_type_(0), bmw_turn_has_angle_(false), bmw_turn_angle_(0), near_m_(0),
      stage_(0), stage_shown_(0), route_visible_(p.routeB), route_dirty_(false), lane_visible_(p.laneB),
      lanes_dirty_(false), idle_(false), idle_t_(0), scripts_(hudTextScripts()), refusals_seen_(0) {}

void Hud6waDisplay::log(const char* fmt, ...) {
    char buf[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (log_fn_) log_fn_(buf, log_user_);
}

// The terminal's state as a draw result. The epoch is read first, so work dropped after this read shows next time.
// A guidance session that has drawn nothing yet takes the HUD from a navigation gone quiet with its route still on
// screen (Port::claim: what CarPlay Advanced leaves when its session ends mid-route), and draws everything afresh:
// the step it missed while yielding may already count as shown.
ClusterDisplay::Result Hud6waDisplay::health(uint32_t* epoch) {
    if (claim_ && !shadow_ && port_.status() == kNavActive && port_.claim()) {
        log("a quiet navigation still held the HUD: taken for our new guidance, drawn afresh");
        redraw_ = true;
        fresh_ = true;
        if (far_panel_) far_left_ = true;
        far_panel_ = false;
        far_lanes_ = false;
    }
    uint32_t e = port_.epoch();
    if (epoch) *epoch = e;
    Status st = port_.status();
    if (st == kFailed) return kRejected;
    if (st == kOffline) return kLink;
    takeMeasure();
    // The cluster refused a street or idle text: when it carried letters beyond ASCII, its font lacks them. Send the
    // texts again in Latin letters, for the rest of this run (the font does not change).
    uint16_t refusedHandle = 0;
    uint32_t refusals = port_.textRefusals(&refusedHandle);
    if (refusals != refusals_seen_) {
        refusals_seen_ = refusals;
        if (scripts_ != kTextLatin && refusedHandle == p_.street && hasNonAscii(shown_.street)) {   // maneuver or idle
            scripts_ = kTextLatin;
            log("the cluster refused a street text with non-Latin letters: Latin letters only from now on");
            if (sent_any_ && !shadow_) {
                redraw_ = true;
                fresh_ = true;
            }
        }
    }
    if (st == kReady && sent_any_ && !shadow_ && e != epoch_ && !redraw_) {
        log("the cluster may have lost what we drew: drawing it again");
        redraw_ = true;
        fresh_ = true;
        if (far_panel_) far_left_ = true;
        far_panel_ = false;
        far_lanes_ = false;
        stage_shown_ = 0;                    // the route and the lanes too, once the picture is back
        if (lanes_dirty_ || !lanes_shown_.empty()) {
            lanes_shown_.clear();
            lanes_dirty_ = true;
        }
    }
    return kOk;
}

bool Hud6waDisplay::factoryActive() { return port_.status() == kNavActive; }

bool Hud6waDisplay::ready() { return port_.status() == kReady; }

// The cluster's own picture-buffer size, once the terminal has it: the canvas becomes it, and the glyph box moves
// where the profile's would be cut off (fitMeasured; env pins still win). On the F30's 126x77 HUD that moves the
// F20-sized defaults to the factory arrow's place; on a buffer they fit, nothing moves.
void Hud6waDisplay::takeMeasure() {
    int mw, mh;
    if (!port_.measuredSize(mw, mh) || (mw == measured_w_ && mh == measured_h_)) return;
    p_.canvas = base_.canvas;   // from the profile as given: the HUD's box must not stay in the cluster's field
    p_.glyph = base_.glyph;
    fitMeasured(mw, mh, p_);
    measured_w_ = mw;
    measured_h_ = mh;
    // The look is the profile's as well as the field's: only the car it was driven on takes it (bmwFarLook); a 6wa-f15
    // or 6wa-f30 with a HUD's 126x77 buffer keeps the cluster's look. The batch limit's verdict was for one size.
    far_field_ = base_.bmwFarLook ? hudFarField(mw, mh) : NULL;
    far_unfit_ = false;
    log("HUD picture buffer measured %dx%d: canvas %d,%d-%d,%d glyph %d,%d-%d,%d", mw, mh, p_.canvas.x0, p_.canvas.y0,
        p_.canvas.x1, p_.canvas.y1, p_.glyph.x0, p_.glyph.y0, p_.glyph.x1, p_.glyph.y1);
    fitLayout();
    if (sent_any_ && !shadow_ && !redraw_) {   // something is up at the old geometry: draw it again, fitted
        redraw_ = true;
        fresh_ = true;
        stage_shown_ = 0;
        if (lanes_dirty_ || !lanes_shown_.empty()) { lanes_shown_.clear(); lanes_dirty_ = true; }
    }
}

bool Hud6waDisplay::farView() {
    takeMeasure();
    return farNow();
}

JunctionColours Hud6waDisplay::colours() const {
    JunctionColours c = { p_.edge, p_.road, p_.route };
    return c;
}

void Hud6waDisplay::appendFarLeave(Batch& b) const {
    b.add(kSwitchVisibility, switchVisibility(p_.farFrame, p_.frame));
    b.add(kRemoveAllItems, removeAllItems(p_.farA));
    b.add(kRemoveAllItems, removeAllItems(p_.farB));
    b.add(kTextareaSetText, setText(p_.farDistance, ""));
    b.add(kTextareaSetText, setText(p_.farUnit, ""));
}

Batch Hud6waDisplay::pictureBatch(const char* label, const Picture& pic, const HudTexts& t, bool emptyRoute,
                                  const Picture* route, bool resetWidth, bool routeAhead, LanesMode lanes) const {
    Batch b(label, true, kSlotMain);
    const uint16_t target = p_.singlePicture || visible_ == p_.bufA ? p_.bufB : p_.bufA;
    const uint16_t routeHidden = hiddenRoute();
    b.add(kRemoveAllItems, removeAllItems(target));
    addItems(b, target, pic, resetWidth);
    if (route && !routeAhead) {
        b.add(kRemoveAllItems, removeAllItems(routeHidden));
        // F30 route items are filled polygons; clearing items does not initialize the native image pen (#318).
        if (unifiedArt() && p_.routeA == 7 && p_.routeB == 8 && !route->empty())
            b.add(kSetLineWidth, setLineWidth(routeHidden, 0));
        addItems(b, routeHidden, *route, resetWidth);
    }
    if (p_.singlePicture) {
        if (fresh_) {
            b.add(kSetVisibility, setVisibility(p_.bufA, false));
            b.add(kSetVisibility, setVisibility(target, true));
        }
    } else {
        b.add(kSwitchVisibility, switchVisibility(visible_, target));
    }
    if (route) b.add(kSwitchVisibility, switchVisibility(route_visible_, routeHidden));   // the next call: together
    if (lanes == kLanesSwitch) b.add(kSwitchVisibility, switchVisibility(lane_visible_, hiddenLane()));
    if (emptyRoute && routeInOverlay()) {   // the old route off right after its roads
        b.add(kRemoveAllItems, removeAllItems(route_visible_));
        b.add(kRemoveAllItems, removeAllItems(routeHidden));
    }
    if (lanes == kLanesOff) appendLanesOff(b);
    if (!p_.singlePicture) b.add(kRemoveAllItems, removeAllItems(visible_));
    if (route) b.add(kRemoveAllItems, removeAllItems(route_visible_));
    if (lanes == kLanesSwitch) b.add(kRemoveAllItems, removeAllItems(lane_visible_));
    const bool leaveFar = (far_panel_ || far_left_) && hasFarPanel();
    if (p_.panelBeforeText) {
        if (leaveFar) b.add(kSwitchVisibility, switchVisibility(p_.farFrame, p_.frame));
        else b.add(kSetVisibility, setVisibility(p_.frame, true));
    }
    if (fresh_) {
        b.add(kSetVisibility, setVisibility(p_.street, true));
        b.add(kSetVisibility, setVisibility(p_.distance, true));
        b.add(kSetVisibility, setVisibility(p_.unit, true));
    }
    b.add(kTextareaSetText, setText(p_.street, t.street.c_str()), p_.panelBeforeText);
    b.add(kTextareaSetText, setText(p_.distance, t.distance.c_str()));
    b.add(kTextareaSetText, setText(p_.unit, t.unit.c_str()));
    if (!p_.panelBeforeText) {
        if (leaveFar) appendFarLeave(b);
        else b.add(kSetVisibility, setVisibility(p_.frame, true));
    } else if (leaveFar) {
        b.add(kRemoveAllItems, removeAllItems(p_.farA));
        b.add(kRemoveAllItems, removeAllItems(p_.farB));
        b.add(kTextareaSetText, setText(p_.farDistance, ""));
        b.add(kTextareaSetText, setText(p_.farUnit, ""));
    }
    addHides(b, p_);                                    // kill the cluster's own strips (0x15/0x16) after frame-on
    return b;
}

Batch Hud6waDisplay::farEnterBatch(const char* label, const Picture& pic, const HudTexts& t, bool compact) const {
    Batch b(label, true, kSlotMain);
    const uint16_t target = far_visible_ == p_.farA ? p_.farB : p_.farA;
    b.add(kSetVisibility, setVisibility(p_.farDistance, true));
    b.add(kSetVisibility, setVisibility(p_.farUnit, true));
    b.add(kRemoveAllItems, removeAllItems(target));
    addItems(b, target, pic);
    b.add(kTextareaSetText, setText(p_.farDistance, t.distance.c_str()));
    b.add(kTextareaSetText, setText(p_.farUnit, t.unit.c_str()));
    b.add(kSwitchVisibility, switchVisibility(far_visible_, target));
    b.add(kRemoveAllItems, removeAllItems(far_visible_));
    b.add(kSwitchVisibility, switchVisibility(p_.frame, p_.farFrame));
    if (compact)   // no room: the cluster's panel 1 keeps its buffers, route and texts, hidden behind 11
        return b;
    if (!p_.singlePicture) b.add(kRemoveAllItems, removeAllItems(p_.bufA));
    b.add(kRemoveAllItems, removeAllItems(p_.bufB));
    if (routeInOverlay()) {
        b.add(kRemoveAllItems, removeAllItems(p_.routeA));
        b.add(kRemoveAllItems, removeAllItems(p_.routeB));
    }
    if (s_.hud_bar && p_.distanceBar) b.add(kSetVisibility, setVisibility(p_.distanceBar, false));
    b.add(kTextareaSetText, setText(p_.street, ""));
    b.add(kTextareaSetText, setText(p_.distance, ""));
    b.add(kTextareaSetText, setText(p_.unit, ""));
    return b;
}

Batch Hud6waDisplay::farBatch(const char* label, const Picture& pic, const HudTexts& t) const {
    Batch b(label, true, kSlotMain);
    const uint16_t target = far_visible_ == p_.farA ? p_.farB : p_.farA;
    b.add(kRemoveAllItems, removeAllItems(target));
    addItems(b, target, pic);
    b.add(kTextareaSetText, setText(p_.farDistance, t.distance.c_str()));
    b.add(kTextareaSetText, setText(p_.farUnit, t.unit.c_str()));
    b.add(kSwitchVisibility, switchVisibility(far_visible_, target));
    b.add(kRemoveAllItems, removeAllItems(far_visible_));
    return b;
}

namespace {
// --- #318's unified artwork (the F30 HUD's own drawing), used wherever #420's iDrive look is not drawing ------------
// The F30 HUD was checked at this size; other buffers and hand-tuned boxes keep their own geometry.
bool readableHud(const HudProfile& p) {
    return !getenv("NBT_HUD_CANVAS") && !getenv("NBT_HUD_GLYPH") && p.canvas.x0 == 0 && p.canvas.y0 == 0
        && p.canvas.x1 == 125 && p.canvas.y1 == 76 && p.glyph.x0 == 37 && p.glyph.y0 == 23
        && p.glyph.x1 == 82 && p.glyph.y1 == 68;
}

// #318's art replaces main's glyph drawing on that measured HUD, and it is on there without any setting. An explicit
// NBT_HUD_GLYPHS=0 is main's documented kill switch and has to bring main's whole picture back (arrow, roads, route,
// lanes), so the art is off when the flag says 0; unset or 1 keeps it (review of #318: the kill switch must not be
// swallowed by the new renderer). Where #420's look draws the field, its picture wins (Hud6waDisplay::unifiedArt).
bool unifiedHud(const HudProfile& p) {
    return readableHud(p) && nbt::envFlag("NBT_HUD_GLYPHS") != 0;
}

bool explicitF30Near(const HudProfile& p) {
    return readableHud(p) && !getenv("NBT_HUD_FILL") && p.bufA == 5 && p.bufB == 6 && p.routeA == 7 && p.routeB == 8;
}

HudProfile nearPaintProfile(const HudProfile& p, bool night) {
    HudProfile paint = p;
    // F30 swatches: 7 stays white and 5 stays orange; index4's automatic night colour is not relied on here.
    if (explicitF30Near(p)) paint.route = night ? 5 : 7;
    return paint;
}

void drawHudRoute(const Layout& layout, int tail, const HudProfile&, const JunctionColours& colours,
                  Picture& picture) {
    drawRoute(layout, tail, colours, kJunctionStyle, picture, -1, mbxEnabled());
}

// look: #420's iDrive look is drawing this field (unchanged at 4b9484d). art: #318's unified art applies (unifiedHud
// and the look not drawing). Neither: main's picture.
bool arrowPicture(const ShapeSpec& spec, const HudProfile& p, Picture& pic, int exitNumber, bool night,
                  bool art, bool look) {
    if (!look && spec.kind == kShapeRoundabout) {
        if (isRoundaboutExit(spec)) return roundaboutExitPicture(spec, p, pic);
        if (art) return ring60::picture(spec, p, pic, exitNumber);
        return roundaboutPicture(spec, p, pic, exitNumber);   // #317's ring, main's fallback shapes
    }
    if (art) return unified::far(spec.aa_type, p, pic, night);
    if (mbxManeuver(spec, p, pic)) return true;   // Mapbox glyph/roundabout (NBT_HUD_GLYPHS); else the parametric shape
    shapePicture(spec, p.glyph, p.fill, pic);
    return true;
}
}

// #318's unified art where #420's look is not drawing the picture: the 126x77 field of another profile (6wa-f30), or
// the 6wa after the look's own fallbacks (a refused batch, a far view its batch limit cannot carry).
bool Hud6waDisplay::unifiedArt() const { return unifiedHud(p_) && !lookOn(); }

void farPicture(const ShapeSpec& next, const HudProfile& p, const Rect& icon, Picture& pic) {
    if (p.farFrame) {
        bmwFarArrow(p.fill, pic);
        bmwSymbol(next, p.fill, pic);
        return;
    }
    shapePicture(shapeFor(36, false, 0), p.glyph, p.fill, pic, true);   // AA STRAIGHT, parametric with any glyph set
    shapePicture(next, icon, p.fill, pic, true);                         // likewise: few pieces, one batch
}

bool hudLanes(const std::vector<AaLane>& lanes, const HudFarField& f, Picture& pic) {
    if (!bmwLanes(lanes, pic)) return false;
    if (f.laneDy)
        for (size_t i = 0; i < pic.size(); ++i)
            for (size_t k = 0; k < pic[i].poly.pts.size(); ++k)
                pic[i].poly.pts[k].y = (int16_t)(pic[i].poly.pts[k].y + f.laneDy);
    return true;
}

void Hud6waDisplay::setSettings(const Settings& s) {
    if (s_.hud_night != s.hud_night && unifiedArt() && sent_any_) {
        redraw_ = true;
        fresh_ = true;
        stage_shown_ = 0;
    }
    s_ = s;
}

Batch Hud6waDisplay::showBatch(bool isNew, const HudTexts& t, const ShapeSpec& spec) const {
    Picture pic;
    arrowPicture(spec, p_, pic, 0, s_.hud_night, unifiedArt(), lookOn());
    return pictureBatch(isNew ? "maneuver" : "redraw", pic, t, false);
}

Batch Hud6waDisplay::routeAheadBatch(const Picture& pic, bool resetWidth) const {
    Batch b("route ahead", true, kSlotRoute);
    b.add(kRemoveAllItems, removeAllItems(hiddenRoute()));
    // F30 route items are filled polygons; clearing items does not initialize the native image pen (#318).
    if (unifiedArt() && p_.routeA == 7 && p_.routeB == 8 && !pic.empty())
        b.add(kSetLineWidth, setLineWidth(hiddenRoute(), 0));
    addItems(b, hiddenRoute(), pic, resetWidth);
    return b;
}

Batch Hud6waDisplay::routeBatch(const Picture& pic, bool resetWidth) const {
    Batch b = routeAheadBatch(pic, resetWidth);
    b.label = "route";
    b.add(kSwitchVisibility, switchVisibility(route_visible_, hiddenRoute()));
    b.add(kRemoveAllItems, removeAllItems(route_visible_));
    return b;
}

Batch Hud6waDisplay::lanesAheadBatch(const Picture& pic) const {
    Batch b("lanes ahead", true, kSlotLanes);
    b.add(kRemoveAllItems, removeAllItems(hiddenLane()));
    addItems(b, hiddenLane(), pic);
    return b;
}

void Hud6waDisplay::appendLanesOff(Batch& b) const {
    b.add(kRemoveAllItems, removeAllItems(p_.laneA));
    b.add(kRemoveAllItems, removeAllItems(p_.laneB));
}

Batch Hud6waDisplay::lanesBatch(const Picture& pic) const {
    if (pic.empty()) {
        Batch b("lanes off", true, kSlotLanes);
        appendLanesOff(b);
        return b;
    }
    Batch b = lanesAheadBatch(pic);
    b.label = "lanes";
    b.add(kSwitchVisibility, switchVisibility(lane_visible_, hiddenLane()));
    b.add(kRemoveAllItems, removeAllItems(lane_visible_));
    return b;
}

Batch Hud6waDisplay::clearBatch() const {
    Batch b("clear", true, kSlotAll);
    if (hasFarPanel()) b.add(kSwitchVisibility, switchVisibility(p_.farFrame, p_.frame));
    if (!p_.panelBeforeText) b.add(kSetVisibility, setVisibility(p_.frame, false));
    if (!p_.singlePicture) b.add(kRemoveAllItems, removeAllItems(p_.bufA));
    b.add(kRemoveAllItems, removeAllItems(p_.bufB));
    if (!p_.singlePicture) b.add(kSwitchVisibility, switchVisibility(p_.bufA, p_.bufB));
    if (s_.hud_bar && p_.distanceBar) b.add(kSetVisibility, setVisibility(p_.distanceBar, false));
    if (s_.junction && routeInOverlay()) {
        b.add(kRemoveAllItems, removeAllItems(p_.routeA));
        b.add(kRemoveAllItems, removeAllItems(p_.routeB));
        b.add(kSwitchVisibility, switchVisibility(p_.routeA, p_.routeB));
    }
    if (laneLayer()) {                                // whatever the setting: a crashed run's lanes may be up
        b.add(kRemoveAllItems, removeAllItems(p_.laneA));
        b.add(kRemoveAllItems, removeAllItems(p_.laneB));
        b.add(kSwitchVisibility, switchVisibility(p_.laneA, p_.laneB));
    }
    if (hasFarPanel()) {
        b.add(kRemoveAllItems, removeAllItems(p_.farA));
        b.add(kRemoveAllItems, removeAllItems(p_.farB));
        b.add(kSwitchVisibility, switchVisibility(p_.farA, p_.farB));
    }
    if (p_.panelBeforeText) {
        // This terminal can drop empty text writes during cleanup. Each fresh draw restores and replaces its fields.
        b.add(kSetVisibility, setVisibility(p_.street, false));
        b.add(kSetVisibility, setVisibility(p_.distance, false));
        b.add(kSetVisibility, setVisibility(p_.unit, false));
        b.add(kSetVisibility, setVisibility(p_.frame, false), true);
    } else {
        b.add(kTextareaSetText, setText(p_.street, ""));
        b.add(kTextareaSetText, setText(p_.distance, ""));
        b.add(kTextareaSetText, setText(p_.unit, ""));
        if (hasFarPanel()) {
            b.add(kTextareaSetText, setText(p_.farDistance, ""));
            b.add(kTextareaSetText, setText(p_.farUnit, ""));
        }
        b.add(kSetVisibility, setVisibility(p_.street, false));
    }
    return b;
}

// Shadow: every call logged, nothing submitted. Live: submitted; false when the terminal refused it (a call breaks a
// limit: our own data is wrong) or was no longer ready.
bool Hud6waDisplay::submit(const Batch& b, SubmitResult* r) {
    if (shadow_) {
        for (size_t i = 0; i < b.calls.size(); ++i) log("  [shadow] %s", describeCall(b.calls[i]).c_str());
        *r = kQueued;
        return true;
    }
    *r = port_.submit(b);
    // A refusal of the look's own handles is contained (refused()): no error line, its fallback line says it once.
    if (*r == kRefused && !(look_off_ && lookHandles(b)))
        log("internal error: the terminal refused the %s batch", b.label.c_str());
    return *r == kQueued || *r == kReplaced || *r == kMerged;
}

// The look's own handles: the far view's (11..15 on the 6WA) and the HUD field's lanes. A refusal of one of them is
// contained instead of stopping the guidance (refused()).
bool Hud6waDisplay::lookHandles(const Batch& b) const {
    if (far_field_ == NULL) return false;
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& c = b.calls[i];
        uint16_t h[2];
        h[0] = c.handle();
        h[1] = c.fkt == kSwitchVisibility && c.payload.size() >= 4 ? rdBe16(&c.payload[2]) : (uint16_t)0;
        for (int k = 0; k < 2; ++k) {
            if (h[k] == 0) continue;
            if (h[k] == p_.farFrame || h[k] == p_.farA || h[k] == p_.farB || h[k] == p_.farDistance ||
                h[k] == p_.farUnit || h[k] == p_.laneA || h[k] == p_.laneB)
                return true;
        }
    }
    return false;
}

// A refused batch as the caller's result (see the header). Nothing of a refused batch was sent, so only the look's
// flags change here: the cluster's look is what the next step draws (redraw_), and the guidance goes on.
ClusterDisplay::Result Hud6waDisplay::refused(const Batch& b, SubmitResult sr) {
    if (sr != kRefused) return health(NULL);
    if (!lookHandles(b)) return kInternal;   // a handle the cluster's look already used: our own data is wrong
    const bool first = !look_off_;
    look_off_ = true;
    far_shown_ = false;
    far_lanes_ = false;
    s_.hud_lanes = kHudLanesOff;             // the lane handles too: nothing more of ours goes to them this run
    lanes_shown_.clear();
    lanes_dirty_ = false;
    if (first)
        log("the terminal refused the %s batch: the far view and the HUD's lanes are off for this run, the cluster's "
            "look from here", b.label.c_str());
    else {                                   // leaving panel 11 was refused too: draw over it
        far_panel_ = false;
        far_left_ = false;
    }
    redraw_ = true;
    fresh_ = true;
    stage_shown_ = 0;
    return kOk;
}

// ---- the junction view --------------------------------------------------------------------------------------------

// Due from the main prompt, as the state machine times it (the phone's seconds, or an off-ramp's or a fork's distance),
// or within near_m whatever the approach rule. Under the far view: with the last prompt (kJunctionS, kJunctionM),
// roundabouts as before. A position stored before the step changed may be the last step's.
bool Hud6waDisplay::closeDue(const NavView& v, double* m) const {
    if (m) *m = 0;
    bool stale = v.pos_seq != 0 && v.pos_seq == v.step_pos_seq;
    double d = 0;
    bool has_m = !stale && distanceMetres(v, d);
    if (m && has_m) *m = d;
    const bool far = farNow();
    const bool ring = far && shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle).kind == kShapeRoundabout;
    if (far && !ring) return (has_m && d <= kJunctionM) || (!stale && v.has_step_s && v.step_s <= kJunctionS);
    if (has_m && d <= s_.near_m) return true;
    if (stale || !timedApproach(s_.approach) || s_.main_s <= 0) return false;
    if (v.has_step_s && v.step_s <= s_.main_s) return true;
    return !far && has_m && motorwayTurn(v.aa_type) && d <= s_.mway_main_m;
}

void Hud6waDisplay::startManeuver(const NavView& v) {
    laid_out_ = s_.junction && junctionLayout(v.aa_type, v.has_exit_angle, v.exit_angle, v.has_exit_number,
                                              v.exit_number, k6wa.glyph, k6wa.canvas.y1, layout_);
    layout_type_ = v.aa_type;
    layout_roundabout_ = shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle).kind == kShapeRoundabout;
    // #420's field draws BMW's roundabout view with or without an exit angle (as at 4b9484d); #318's junctionLayout
    // refuses a roundabout without one, which keeps its plain ring wherever its own art draws.
    if (!laid_out_ && layout_roundabout_ && lookOn()) laid_out_ = true;
    close_ = false;
    near_m_ = 0;
    stage_ = 0;
    stage_shown_ = 0;
    double m;
    if (closeDue(v, &m)) {
        close_ = true;
        near_m_ = m;
    }
    fitLayout();
    updateStage(v);
}

// Scaled onto each buffer (fitJunction), or the plain arrow where its way is cut off; BMW's views fit the HUD field.
void Hud6waDisplay::fitLayout() {
    // A roundabout keeps one picture through the approach, but only where #318's unified ring is what draws it. Every
    // other profile -- 6wa/F20, 6wa-f15, an env-pinned box -- keeps main's roundabout junction view; the 6wa's HUD
    // field keeps #420's BMW roundabout view. Checked here, not in startManeuver, so the buffer measured after the
    // maneuver was laid out still lands on the right picture.
    const bool ringOnly = layout_roundabout_ && unifiedArt();
    has_layout_ = laid_out_ && (lookOn() || (junctionShows() && !ringOnly));
    if (laid_out_ && !has_layout_) {
        if (ringOnly) log("type %d: a roundabout keeps the unified ring picture: no junction view", layout_type_);
        else log("type %d: junction view would leave the %dx%d picture buffer: the plain arrow", layout_type_,
                 p_.canvas.x1 - p_.canvas.x0 + 1, p_.canvas.y1 - p_.canvas.y0 + 1);
    }
    near_ = close_ && has_layout_;
}

// The stage only ever goes down on one maneuver: traffic or a detour doesn't grow the route back. BMW's route on the
// HUD's own field has no stages: it keeps the longest.
void Hud6waDisplay::updateStage(const NavView& v) {
    if (!near_) {
        stage_ = 0;
        return;
    }
    if (lookOn()) {
        stage_ = kStages;
        return;
    }
    bool stale = v.pos_seq != 0 && v.pos_seq == v.step_pos_seq;
    double m = 0;
    bool has_m = !stale && distanceMetres(v, m);
    if (has_m && near_m_ <= 0) near_m_ = m;
    int q = kStages;
    if (has_m && near_m_ > 0) {
        double x = kStages * m / near_m_;
        q = (int)x;
        if (q < x) ++q;
        if (q < 1) q = 1;
        if (q > kStages) q = kStages;
    }
    stage_ = stage_ == 0 || q < stage_ ? q : stage_;
}

void Hud6waDisplay::routePicture(int tail, Picture& pic) const {
    if (bmw_rb_) {
        bmwRoundaboutRoute(true, bmw_rb_angle_, bmw_rb_cw_, p_.fill, pic);
        return;
    }
    if (bmw_turn_) {
        bmwNearRoute(bmw_turn_type_, bmw_turn_has_angle_, bmw_turn_angle_, colours(), pic);
        return;
    }
    drawRoute(layout_, tail, colours(), kJunctionStyle, pic);
    fitJunction(pic);
}

ClusterDisplay::Result Hud6waDisplay::sendRoute(int type) {
    if (!near_ || !near_shown_ || !routeInOverlay() || redraw_ || held_ || stage_ == 0 || stage_ == stage_shown_)
        return kOk;
    if (bmw_rb_ && !bmw_rb_has_angle_) {
        stage_shown_ = stage_;
        return kOk;
    }
    if (!shadow_ && port_.waiting(kSlotRoute)) return kOk;   // drawn on a later step, from the newest stage
    Picture pic;
    int tail = tailFor(layout_, stage_, kStages);
    const bool art = unifiedArt();
    const HudProfile paint = nearPaintProfile(p_, s_.hud_night);
    if (art) unified::route(type, paint, stage_, pic, explicitF30Near(p_) || s_.hud_night);
    else routePicture(tail, pic);
    Batch b = routeBatch(pic);
    log("ROUTE stage %d/%d, tail %d%s | %u calls%s", stage_, (int)kStages, tail,
        (!art && (bmw_rb_ || bmw_turn_)) ? " (bmw)" : "", (unsigned)b.calls.size(),
        shadow_ ? " (shadow: not sent)" : "");
    if (art)
        log("PAINT path=near-route mode=%s renderer=%s buffer=%u ink=%u road=%u explicit=%d fill-pin=%d pen0=%d",
            s_.hud_night ? "night" : "day", "unified", b.calls.empty() ? 0u : (unsigned)b.calls.front().handle(),
            (unsigned)paint.route, (unsigned)paint.road, explicitF30Near(p_) ? 1 : 0, getenv("NBT_HUD_FILL") ? 1 : 0,
            p_.routeA == 7 && p_.routeB == 8 && !pic.empty() ? 1 : 0);
    SubmitResult sr;
    bool ok = submit(b, &sr);
    sent_any_ = true;
    if (!ok) return refused(b, sr);
    route_visible_ = hiddenRoute();
    route_dirty_ = true;
    stage_shown_ = stage_;
    return kOk;
}

const char* Hud6waDisplay::lanesRefused(const NavView& v, Picture& pic) const {
    pic.clear();
    if (!laneLayer()) return "no lane layer on this profile";
    if (!lanesOn()) return look_off_ ? "off for this run (a batch was refused)" : "off here (NBT_HUD_LANES)";
    if (!lanesHaveDirections(v.lanes)) return "no directions";
    if (lookOn()) {
        // BMW's flat road (hud_bmw.hpp) or nothing: the arrows' box lies outside the rows this field shows.
        if (hudLanes(v.lanes, *far_field_, pic)) return NULL;
        return recommendedLanes(v.lanes) ? "more than 6" : "none recommended";
    }
    // #318's unified lane layer: its own box, so it only draws where that box is the measured one.
    const bool unifiedBox = !getenv("NBT_HUD_LANES_BOX") && p_.lanes.x0 == 0 && p_.lanes.y0 == 0
                            && p_.lanes.x1 == 183 && p_.lanes.y1 == 16;
    if (unifiedArt() && unifiedBox ? unified::lanes(v.lanes, p_.lanes, p_.road, p_.route, pic)
                                   : drawLanes(v.lanes, p_.lanes, p_.laneOther, p_.laneTake, pic))
        return NULL;
    return "not drawable here";
}

void Hud6waDisplay::noteLanes(const NavView& v) {
    char note[80] = "";
    if (!v.lanes.empty()) {
        Picture pic;
        const char* why = lanesRefused(v, pic);
        if (!why && farPlainShown()) why = "too long for the far view";
        if (why) snprintf(note, sizeof(note), "LANES not drawn | %u lanes, %s", (unsigned)v.lanes.size(), why);
    }
    if (note[0] && lanes_note_ != note) log("%s", note);
    lanes_note_ = note;
}

Hud6waDisplay::LanesMode Hud6waDisplay::lanesDue(const NavView& v, bool far, Picture& pic) const {
    if (lanesOn() && !far && !v.lanes.empty()) {
        if (lanes_dirty_ && sameLanes(v.lanes, lanes_shown_)) return kLanesNone;   // drawn already
        if (!lanesRefused(v, pic)) return kLanesSwitch;
    }
    pic.clear();
    return lanes_dirty_ ? kLanesOff : kLanesNone;
}

void Hud6waDisplay::lanesQueued(LanesMode due, const std::vector<AaLane>& lanes) {
    if (due == kLanesSwitch) {
        lane_visible_ = hiddenLane();
        lanes_dirty_ = true;
        lanes_shown_ = lanes;
    } else {
        lanes_dirty_ = false;
        lanes_shown_.clear();
    }
}

void Hud6waDisplay::logLanes(LanesMode due, const NavView& v, const char* fmt, ...) {
    char what[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(what, sizeof(what), fmt, ap);
    va_end(ap);
    const bool draw = due == kLanesSwitch;
    log("LANES %u%s | %s", draw ? (unsigned)v.lanes.size() : 0u, draw ? (hudField() ? " (bmw)" : "") : " (off)", what);
}

ClusterDisplay::Result Hud6waDisplay::sendLanes(const NavView& v) {
    if (redraw_ || held_) return kOk;
    noteLanes(v);
    if (!lanesTouched()) return kOk;
    Picture pic;
    const LanesMode due = lanesDue(v, farPlainShown(), pic);
    if (due == kLanesNone || !lanesFree()) return kOk;
    Batch b = lanesBatch(pic);
    logLanes(due, v, "%u calls%s", (unsigned)b.calls.size(), shadow_ ? " (shadow: not sent)" : "");
    SubmitResult sr;
    bool ok = submit(b, &sr);
    sent_any_ = true;
    if (!ok) return refused(b, sr);
    lanesQueued(due, v.lanes);
    return kOk;
}

// ---- the driver -----------------------------------------------------------------------------------------------------

// Measured with every call the batch can carry: the lanes switched, the bar at level 0; the texts' calls do not depend
// on what they say.
bool Hud6waDisplay::farLanesDue(const NavView& v, Picture& pic) const {
    Picture lanes;
    if (v.lanes.empty() || !farNow() || close_ || lanesRefused(v, lanes)) return false;
    bmwApproachPicture(shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle), p_.fill, pic);
    return pictureWithBar("", pic, HudTexts(), route_dirty_, NULL, false, kLanesSwitch, 0).calls.size() <=
           Config().maxBatch;
}

bool Hud6waDisplay::sameManeuver(const NavView& v, double) {
    health(NULL);
    double m;
    if (!close_ && closeDue(v, &m)) {
        close_ = true;
        near_ = s_.junction && has_layout_;
        near_m_ = m;
        if (near_ || farNow())
            log("NEAR type %d: %lld s, %.0f m: %s", v.aa_type, (long long)(v.has_step_s ? v.step_s : -1), m,
                near_ ? "junction view" : "near view");
    }
    updateStage(v);
    bool junction = near_ && !near_shown_;
    bool stageInPicture = near_ && near_shown_ && !routeInOverlay() && stage_ != stage_shown_;
    bool far = farNow() && !close_;
    Picture farLanesPic;
    return redraw_ || held_ || junction || stageInPicture || far != far_shown_ ||
           farLanesDue(v, farLanesPic) != far_lanes_;
}

ClusterDisplay::Result Hud6waDisplay::showManeuver(const NavView& v, double, bool isNew, bool) {
    uint32_t e;
    Result r = health(&e);
    if (r != kOk) return r;
    if (port_.status() == kNavActive) return kOk;   // the state machine yields on its next tick
    if (isNew) {
        startManeuver(v);
        if (near_ || (close_ && farNow()))
            log("NEAR type %d: %lld s, %.0f m: %s at once", v.aa_type, (long long)(v.has_step_s ? v.step_s : -1),
                near_m_, near_ ? "junction view" : "near view");
    } else {
        updateStage(v);
    }
    if (!shadow_ && port_.measuring()) {   // the guidance may have moved: drawn on the new buffer's size
        if (!held_) log("HOLD type %d: the picture buffer is being measured, drawn once its size is in", v.aa_type);
        held_ = true;
        return kOk;
    }
    if (!shadow_ && port_.waiting(kSlotMain)) {
        // Only we add batches and the transport only takes them away, so once nothing of the slot waits, every batch
        // before this one runs (or is dropped, which changes the epoch and redraws everything).
        if (!held_) log("HOLD type %d: a batch is still waiting, drawn once it goes out", v.aa_type);
        held_ = true;
        return kOk;
    }
    HudTexts t = hudTexts(v, p_, scripts_);
    ShapeSpec spec = shapeFor(v.aa_type, v.has_exit_angle, v.exit_angle);
    bool far = farNow() && !close_;
    Picture farLanesPic;
    const bool farWithLanes = farLanesDue(v, farLanesPic);
    bool farPlain = far && !farWithLanes;
    bool junction = near_ && has_layout_;
    const bool art = unifiedArt();
    const bool look = lookOn();
    Picture pic;
    std::string what;
    if (farPlain && hasFarPanel()) {
        farPicture(spec, p_, far_field_->icon, pic);
        t.street.clear();
        what = "far view, next " + describeSpec(spec) + " (panel 11)";
        const char* flabel = isNew ? "maneuver" : "redraw";
        const unsigned limit = batchLimit();
        Batch b = far_panel_ ? farBatch(flabel, pic, t) : farEnterBatch(flabel, pic, t, false);
        // The whole batch against the limit, not only the lanes' two calls: a symbol with a few pieces more must not be
        // refused. First the lanes go (they follow on their own), then the entry's cleanups of panel 1.
        if (b.calls.size() > limit && !far_panel_) b = farEnterBatch(flabel, pic, t, true);
        Picture none;                                 // the lanes of the picture left go with it
        const LanesMode lanes = lanesFree() ? lanesDue(v, true, none) : kLanesNone;
        const bool lanesOff = lanes == kLanesOff && b.calls.size() + 2 <= limit;   // its two calls
        if (lanesOff) appendLanesOff(b);
        if (b.calls.size() > limit) {   // not even the short entry fits: the cluster's look from here on this field
            far_unfit_ = true;
            farPlain = false;
            far = false;
            pic.clear();                // the far picture was built into it: the arrow below starts afresh
            log("the far view needs %u calls, more than the %u a batch may carry: the cluster's look from here",
                (unsigned)b.calls.size(), limit);
        } else {
            if (isNew) barRange_ = 0;
            log("%s type %d -> %s | '%s' '%s' | road '%s' -> '' | %u calls%s", isNew ? "SHOW" : "REDRAW", v.aa_type,
                what.c_str(), t.distance.c_str(), t.unit.c_str(), v.road.c_str(), (unsigned)b.calls.size(),
                shadow_ ? " (shadow: not sent)" : "");
            if (lanes == kLanesOff)
                logLanes(lanes, v, lanesOff ? "in the far view's batch" : "too long for the far view's batch: after it");
            SubmitResult sr;
            bool ok = submit(b, &sr);
            sent_any_ = true;
            if (!ok) return refused(b, sr);
            far_visible_ = far_visible_ == p_.farA ? p_.farB : p_.farA;
            far_panel_ = true;
            far_left_ = false;
            redraw_ = false;
            held_ = false;
            claim_ = false;
            epoch_ = e;
            shown_ = t;
            barLevel_ = -1;
            near_shown_ = false;
            bmw_rb_ = false;
            bmw_turn_ = false;
            far_shown_ = true;
            far_lanes_ = false;
            idle_ = false;
            route_dirty_ = false;
            stage_shown_ = 0;
            if (lanesOff) lanesQueued(kLanesOff, v.lanes);
            return sendLanes(v);
        }
    }
    bool bmwRb = s_.junction && close_ && look && spec.kind == kShapeRoundabout;
    bool bmwRbAngle = bmwRb && v.has_exit_angle && v.exit_angle >= 1 && v.exit_angle <= 360;
    int bmwRbExit = (v.has_exit_number && v.exit_number >= 1 && v.exit_number <= 99) ? (int)v.exit_number : 0;
    bool bmwTurn = false;
    if (farWithLanes) {
        pic.swap(farLanesPic);
        what = "far view with lanes, next " + describeSpec(spec) + " (panel 1)";
    } else if (farPlain) {
        farPicture(spec, p_, far_field_->icon, pic);
        t.street.clear();
        what = "far view, next " + describeSpec(spec);
    } else if (bmwRb) {
        bmwRoundaboutRoads(bmwRbAngle, bmwRbAngle ? (int)v.exit_angle : 0, spec.clockwise, bmwRbExit, p_.edge, p_.road,
                           p_.fill, pic);
        if (!routeInOverlay() && bmwRbAngle)
            bmwRoundaboutRoute(true, (int)v.exit_angle, spec.clockwise, p_.fill, pic);
        what = "junction view, " + describeSpec(spec) + " (bmw)";
        if (!bmwRbAngle && bmwRbExit) {
            char n[24];
            snprintf(n, sizeof(n), " exit %d", bmwRbExit);
            what += n;
        }
    } else if (junction && look && bmwNearRoads(v.aa_type, v.has_exit_angle, v.exit_angle, colours(), pic)) {
        bmwTurn = true;
        if (!routeInOverlay()) bmwNearRoute(v.aa_type, v.has_exit_angle, v.exit_angle, colours(), pic);
        what = "junction view, " + describeSpec(spec) + " (bmw)";
    } else if (junction) {
        if (art) {
            const HudProfile paint = nearPaintProfile(p_, s_.hud_night);
            unified::roads(v.aa_type, paint, true, pic, explicitF30Near(p_) || s_.hud_night);
            if (!routeInOverlay())
                unified::route(v.aa_type, paint, stage_, pic, explicitF30Near(p_) || s_.hud_night);
        } else {
            drawRoads(layout_, colours(), kJunctionStyle, pic);
            if (!routeInOverlay()) drawRoute(layout_, tailFor(layout_, stage_, kStages), colours(), kJunctionStyle, pic);
            fitJunction(pic);
        }
        what = "junction view, " + describeSpec(spec);
        if (layout_.exitNumber) {
            char n[24];
            snprintf(n, sizeof(n), " exit %d", layout_.exitNumber);
            what += n;
        }
    } else {
        int number = v.has_exit_number && v.exit_number >= 1 && v.exit_number <= 99 ? (int)v.exit_number : 0;
        if (!arrowPicture(spec, p_, pic, number, s_.hud_night, art, look))
            log("exit number %d omitted: no room for a readable number in this canvas", number);
        what = describeSpec(spec);
        if (art && spec.kind == kShapeRoundabout && !isRoundaboutExit(spec) && number) {
            char n[24];
            snprintf(n, sizeof(n), " number %d", number);
            what += n;
        }
    }
    bool emptyRoute = (!junction || (bmwRb && !bmwRbAngle)) && route_dirty_;
    bmw_rb_ = bmwRb;                                  // what the route below is drawn for
    bmw_rb_has_angle_ = bmwRbAngle;
    bmw_rb_angle_ = bmwRbAngle ? (int)v.exit_angle : 0;
    bmw_rb_cw_ = spec.clockwise;
    bmw_turn_ = bmwTurn;
    bmw_turn_type_ = v.aa_type;
    bmw_turn_has_angle_ = v.has_exit_angle;
    bmw_turn_angle_ = v.exit_angle;
    Picture route;
    bool withRoute = junction && routeInOverlay() && stage_ > 0 && !(bmwRb && !bmwRbAngle);
    const int tail = withRoute ? tailFor(layout_, stage_, kStages) : 0;
    if (withRoute) {
        // #318's own route in its own artwork; the look's BMW route on its field (4b9484d).
        if (art) unified::route(v.aa_type, nearPaintProfile(p_, s_.hud_night), stage_, route,
                                explicitF30Near(p_) || s_.hud_night);
        else routePicture(tail, route);
    }
    // On the HUD's field the lanes show with the picture: drawn hidden just before, switched (or emptied) in its batch.
    Picture lanePic;
    const LanesMode lanes = look && lanesFree() ? lanesDue(v, farPlain, lanePic) : kLanesNone;
    LanesMode withLanes = lanes;
    const char* label = isNew ? "maneuver" : "redraw";
    if (isNew) barRange_ = 0;
    const int level = distanceBarLevel(v);
    const unsigned limit = batchLimit();
    bool routeAhead = false;
    Batch b = pictureWithBar(label, pic, t, emptyRoute, withRoute ? &route : NULL, false, withLanes, level);
    if (b.calls.size() > limit && withRoute) {   // too long: the route drawn hidden just before, switched here
        routeAhead = true;
        b = pictureWithBar(label, pic, t, emptyRoute, &route, true, withLanes, level);
    }
    if (b.calls.size() > limit && withLanes != kLanesNone) {   // still too long: the lanes after it, on their own
        withLanes = kLanesNone;
        b = pictureWithBar(label, pic, t, emptyRoute, withRoute ? &route : NULL, routeAhead, withLanes, level);
    }
    if (b.calls.size() > limit && withRoute) {   // still too long: the route after it, the old one off with it
        withRoute = routeAhead = false;
        emptyRoute = route_dirty_;
        b = pictureWithBar(label, pic, t, emptyRoute, NULL, false, withLanes, level);
    }
    Batch lanesAhead;
    if (withLanes == kLanesSwitch) lanesAhead = lanesAheadBatch(lanePic);
    if (art) {
        const HudProfile paint = nearPaintProfile(p_, s_.hud_night);
        log("PAINT path=%s mode=%s renderer=%s buffer=%u ink=%u road=%u near-eligible=%d pins=%d%d%d canvas=%d,%d-%d,%d glyph=%d,%d-%d,%d",
            junction ? "near-roads" : isRoundaboutExit(spec) ? "roundabout-exit" : spec.kind == kShapeRoundabout ? "ring" : "far",
            s_.hud_night ? "night" : "day", "unified",
            b.calls.empty() ? 0u : (unsigned)b.calls.front().handle(), (unsigned)(junction ? paint.route : p_.fill),
            (unsigned)p_.road, explicitF30Near(p_) ? 1 : 0, getenv("NBT_HUD_CANVAS") ? 1 : 0,
            getenv("NBT_HUD_GLYPH") ? 1 : 0, getenv("NBT_HUD_FILL") ? 1 : 0,
            p_.canvas.x0, p_.canvas.y0, p_.canvas.x1, p_.canvas.y1,
            p_.glyph.x0, p_.glyph.y0, p_.glyph.x1, p_.glyph.y1);
    }
    log("%s type %d -> %s | '%s' '%s' | road '%s' -> '%s' | %u calls%s", isNew ? "SHOW" : "REDRAW", v.aa_type,
        what.c_str(), t.distance.c_str(), t.unit.c_str(), v.road.c_str(), t.street.c_str(), (unsigned)b.calls.size(),
        shadow_ ? " (shadow: not sent)" : "");
    if (withRoute)
        log("ROUTE stage %d/%d, tail %d | %s", stage_, (int)kStages, tail,
            routeAhead ? "drawn hidden just before, switched in the picture's batch" : "in the picture's batch");
    if (withLanes == kLanesSwitch)
        logLanes(lanes, v, "%u calls, drawn hidden just before, switched in the picture's batch",
                 (unsigned)lanesAhead.calls.size());
    else if (withLanes == kLanesOff)
        logLanes(lanes, v, "in the picture's batch");
    else if (lanes != kLanesNone)
        logLanes(lanes, v, "too long for the picture's batch: after it");
    SubmitResult sr;
    Batch ahead;
    if (routeAhead) {
        ahead = routeAheadBatch(route);
        if (!submit(ahead, &sr)) {
            sent_any_ = true;
            return refused(ahead, sr);
        }
    }
    if (withLanes == kLanesSwitch && !submit(lanesAhead, &sr)) {
        sent_any_ = true;
        return refused(lanesAhead, sr);
    }
    bool ok = submit(b, &sr);
    sent_any_ = true;
    if (!ok) return refused(b, sr);
    if (!p_.singlePicture) visible_ = visible_ == p_.bufA ? p_.bufB : p_.bufA;
    fresh_ = false;
    far_panel_ = false;
    far_left_ = false;
    redraw_ = false;
    held_ = false;
    claim_ = false;
    epoch_ = e;
    shown_ = t;
    barLevel_ = level;
    near_shown_ = junction;
    far_shown_ = far;
    far_lanes_ = farWithLanes;
    idle_ = false;                                    // the maneuver's street text has replaced the idle text
    if (emptyRoute) route_dirty_ = false;
    if (withRoute) {
        route_visible_ = hiddenRoute();
        route_dirty_ = true;
    }
    if (withLanes != kLanesNone) lanesQueued(withLanes, v.lanes);
    if (!junction || emptyRoute) stage_shown_ = 0;
    else if (!routeInOverlay() || withRoute) stage_shown_ = stage_;
    r = sendRoute(v.aa_type);
    if (r != kOk) return r;
    return sendLanes(v);
}

// ---- the idle text ("now playing") ----

std::string Hud6waDisplay::idleText(const std::string& utf8) const {
    return toClusterText(utf8, p_.streetPunct, p_.streetChars, false, scripts_);
}

// Full: everything we show while idle. The picture buffers, and a route or lane layer a maneuver may have left, are
// emptied so that nothing is left under the text.
Batch Hud6waDisplay::idleBatch(const std::string& line) const {
    Batch b("media", true, kSlotMain);
    if (!p_.singlePicture) b.add(kRemoveAllItems, removeAllItems(p_.bufA));
    b.add(kRemoveAllItems, removeAllItems(p_.bufB));
    if (route_dirty_ && routeInOverlay()) {
        b.add(kRemoveAllItems, removeAllItems(p_.routeA));
        b.add(kRemoveAllItems, removeAllItems(p_.routeB));
    }
    if (lanes_dirty_ && laneLayer()) {
        b.add(kRemoveAllItems, removeAllItems(p_.laneA));
        b.add(kRemoveAllItems, removeAllItems(p_.laneB));
    }
    if (p_.panelBeforeText) b.add(kSetVisibility, setVisibility(p_.frame, true));
    if (fresh_) {
        b.add(kSetVisibility, setVisibility(p_.street, true));
        b.add(kSetVisibility, setVisibility(p_.distance, true));
        b.add(kSetVisibility, setVisibility(p_.unit, true));
    }
    b.add(kTextareaSetText, setText(p_.street, line.c_str()), p_.panelBeforeText, p_.panelBeforeText);
    b.add(kTextareaSetText, setText(p_.distance, ""), false, p_.panelBeforeText);
    if (s_.hud_bar && p_.distanceBar) b.add(kSetVisibility, setVisibility(p_.distanceBar, false));
    b.add(kTextareaSetText, setText(p_.unit, ""), false, p_.panelBeforeText);
    if (!p_.panelBeforeText) {
        if ((far_panel_ || far_left_) && hasFarPanel()) appendFarLeave(b);
        else b.add(kSetVisibility, setVisibility(p_.frame, true));
    }
    return b;
}

ClusterDisplay::Result Hud6waDisplay::showIdleText(const std::string& line, double now) {
    uint32_t e;
    Result r = health(&e);
    if (r != kOk || port_.status() == kNavActive || line.empty()) return r;
    const bool whole = !idle_ || redraw_;
    const bool changed = !whole && line != shown_.street;
    const bool refresh = !whole && !changed && s_.media_refresh_s > 0 && now - idle_t_ >= s_.media_refresh_s;
    if (!whole && !changed && !refresh) return kOk;
    // Like a maneuver, the whole picture is built on what the batches before it leave: it waits for the queue.
    if (whole && !shadow_ && port_.waiting(kSlotMain)) return kOk;
    Batch b = whole ? idleBatch(line) : Batch(changed ? "media-text" : "media-refresh");
    if (changed && p_.panelBeforeText) {
        b.add(kSetVisibility, setVisibility(p_.frame, true));
        b.add(kSetVisibility, setVisibility(p_.street, true));
        b.add(kTextareaSetText, setText(p_.street, line.c_str()), true, true);
    } else if (!whole) {
        if (changed) b.add(kTextareaSetText, setText(p_.street, line.c_str()));
        b.add(kSetVisibility, setVisibility(p_.frame, true));
    }
    if (refresh) log("MEDIA panel on again%s", shadow_ ? " (shadow: not sent)" : "");
    else log("MEDIA '%s' | %u calls%s", line.c_str(), (unsigned)b.calls.size(), shadow_ ? " (shadow: not sent)" : "");
    SubmitResult sr;
    bool ok = submit(b, &sr);
    sent_any_ = true;
    if (!ok) return refused(b, sr);
    if (whole) {
        fresh_ = false;
        redraw_ = false;
        held_ = false;
        epoch_ = e;
        shown_ = HudTexts();
        route_dirty_ = false;
        lanes_dirty_ = false;
        near_shown_ = false;
        bmw_rb_ = false;
        bmw_turn_ = false;
        far_shown_ = false;
        far_lanes_ = false;
        far_panel_ = false;
        far_left_ = false;
        stage_shown_ = 0;
    }
    shown_.street = line;
    barLevel_ = -1;
    barRange_ = 0;
    idle_ = true;
    idle_t_ = now;
    return kOk;
}

int Hud6waDisplay::distanceBarLevel(const NavView& v) {
    double metres;
    if (!s_.hud_bar || !p_.distanceBar || departHere(v) ||
        !distanceMetres(v, metres) || !(metres >= 0 && metres < 100000000.0)) return -1;
    if (metres > barRange_) barRange_ = metres;
    return barRange_ > 0 ? (int)(255.0 * (metres / barRange_) + 0.5) : -1;
}

void Hud6waDisplay::appendDistanceBar(Batch& b, int level, bool redraw) const {
    if (!s_.hud_bar || !p_.distanceBar || (!redraw && level == barLevel_)) return;
    if (level >= 0) b.add(kPotentiometerSetValue, setBarValue(p_.distanceBar, (uint8_t)level));
    if (redraw || (level >= 0) != (barLevel_ >= 0))
        b.add(kSetVisibility, setVisibility(p_.distanceBar, level >= 0));
}

Batch Hud6waDisplay::pictureWithBar(const char* label, const Picture& pic, const HudTexts& t, bool emptyRoute,
                                    const Picture* route, bool routeAhead, LanesMode lanes, int level) const {
    Batch b = pictureBatch(label, pic, t, emptyRoute, route, false, routeAhead, lanes);
    appendDistanceBar(b, level, true);
    return b;
}

ClusterDisplay::Result Hud6waDisplay::updateDistance(const NavView& v, double) {
    Result r = health(NULL);
    if (r != kOk || port_.status() == kNavActive) return r;
    HudTexts t = hudTexts(v, p_, scripts_);
    Batch b("distance");
    const uint16_t dh = far_panel_ && hasFarPanel() ? p_.farDistance : p_.distance;
    const uint16_t uh = far_panel_ && hasFarPanel() ? p_.farUnit : p_.unit;
    if (t.distance != shown_.distance) b.add(kTextareaSetText, setText(dh, t.distance.c_str()));
    if (t.unit != shown_.unit) b.add(kTextareaSetText, setText(uh, t.unit.c_str()));
    const int level = far_panel_ ? -1 : distanceBarLevel(v);
    if (!far_panel_) {
        appendDistanceBar(b, level, false);
        addHides(b, p_);                                    // the cluster redraws its strips as the distance changes
    }
    if (b.calls.empty()) return kOk;
    log("DIST '%s' '%s'%s", t.distance.c_str(), t.unit.c_str(), shadow_ ? " (shadow: not sent)" : "");
    SubmitResult sr;
    bool ok = submit(b, &sr);
    sent_any_ = true;
    if (!ok) return refused(b, sr);
    shown_.distance = t.distance;
    shown_.unit = t.unit;
    barLevel_ = level;
    return kOk;
}

// Each step on the maneuver shown: the route's next stage, and the phone's lanes.
ClusterDisplay::Result Hud6waDisplay::keepUp(const NavView& v, double) {
    Result r = health(NULL);
    if (r != kOk || port_.status() == kNavActive) return r;
    updateStage(v);
    r = sendRoute(v.aa_type);
    if (r != kOk) return r;
    return sendLanes(v);
}

// Partial, so it never takes a waiting maneuver's place: merged into it, or sent after it.
ClusterDisplay::Result Hud6waDisplay::remind(const NavView& v, double) {
    Result r = health(NULL);
    if (r != kOk || port_.status() == kNavActive || !sent_any_) return r;
    Batch b("remind");
    b.add(kSetVisibility, setVisibility(far_panel_ && hasFarPanel() ? p_.farFrame : p_.frame, true));
    if (!far_panel_) addHides(b, p_);
    log("REMIND type %d: panel on again%s", v.aa_type, shadow_ ? " (shadow: not sent)" : "");
    SubmitResult sr;
    if (!submit(b, &sr)) return refused(b, sr);
    return kOk;
}

bool Hud6waDisplay::clear(std::string* detail) {
    claim_ = true;                                    // our guidance ends: the next one starts a new session
    Status st = port_.status();
    if (st == kNavActive) {
        log("the factory navigation has the panel: it clears it itself");
        return true;
    }
    if (st == kFailed && !shadow_) {
        port_.reset();                                // one best-effort try
        st = port_.status();
    }
    if (st != kReady && !shadow_) {
        if (detail) *detail = std::string("HUDTerminal ") + statusName(st);
        return false;
    }
    Batch b = clearBatch();
    if (shadow_) log("CLEAR batch: %u calls (shadow: not sent)", (unsigned)b.calls.size());
    SubmitResult sr;
    if (!submit(b, &sr)) {
        if (detail) *detail = std::string("HUDTerminal ") + submitResultName(sr);
        return false;
    }
    visible_ = p_.bufB;
    far_visible_ = p_.farB;
    far_panel_ = false;
    far_left_ = false;
    barLevel_ = -1;
    barRange_ = 0;
    route_visible_ = p_.routeB;
    route_dirty_ = false;
    bmw_rb_ = false;
    bmw_turn_ = false;
    far_shown_ = false;
    far_lanes_ = false;
    if (laneLayer()) {                               // as the clear batch
        lane_visible_ = p_.laneB;
        lanes_dirty_ = false;
        lanes_shown_.clear();
    }
    lanes_note_.clear();
    if (shadow_) return true;
    if (port_.waitIdle(kClearWaitMs)) return true;
    if (detail) *detail = std::string("no answer to every call, HUDTerminal ") + statusName(port_.status());
    return false;
}

void Hud6waDisplay::forget() {
    barLevel_ = -1;
    barRange_ = 0;
    sent_any_ = false;
    claim_ = true;
    fresh_ = true;
    redraw_ = false;
    held_ = false;
    visible_ = p_.bufB;                               // where a clear or the navigation's end of route leaves it
    far_visible_ = p_.farB;
    if (far_panel_) far_left_ = true;
    far_panel_ = false;
    shown_ = HudTexts();
    laid_out_ = false;
    has_layout_ = false;
    close_ = false;
    far_shown_ = false;
    far_lanes_ = false;
    near_ = false;
    near_shown_ = false;
    bmw_rb_ = false;
    bmw_turn_ = false;
    near_m_ = 0;
    stage_ = 0;
    stage_shown_ = 0;
    route_visible_ = p_.routeB;
    route_dirty_ = false;
    lanes_shown_.clear();                             // lanes_dirty_ stays: after a yield ours may still be up
    lane_visible_ = p_.laneB;
    idle_ = false;
}

} // namespace kombinav
} // namespace nbt
