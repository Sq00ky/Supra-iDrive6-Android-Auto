// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The 6WA driver: Android Auto guidance drawn on an F-series cluster's MOST HUDTerminal (cluster/hudterm.hpp) through
// HudTerminal (cluster/hud_terminal.hpp), with the instances of a fixed profile (cluster/hud6wa_profile.hpp) and our
// own pictures (cluster/hudterm_shapes.hpp, cluster/hudterm_junction.hpp).
//
// Two stages per maneuver, like the factory navigation's: from the warning, the maneuver's arrow; from the main prompt
// (or within near_m), a junction view: the maneuver's roads in the picture buffers and the route over them in the
// route overlay, its tail shorter at each of kStages stages on the way in. Lanes, when on, go in a layer of their own.
// On the HUD's own picture field (hud6wa_profile.hpp hudFarField) the junction views and lanes are BMW's
// (cluster/hud_bmw.hpp) in every approach mode, and with idrive the far view comes before them: until 10 s or
// 100 m before the maneuver (roundabouts: the main prompt), a straight arrow with the next maneuver's symbol small in a corner, no street, no lanes. With lanes to show,
// the far view with lanes instead, on the near view's panel: that arrow with the symbol on its tip, street, lanes.
// Each event is one batch of calls, sent back to back:
//   maneuver    RemoveAllItems(hidden buffer), the picture's items into it (SetFillColor whenever the colour changes),
//               SwitchVisibility(shown -> hidden), RemoveAllItems(old buffer), [both route buffers emptied, for an
//               arrow after a route of ours was in them], [the three texts switched on, the first time], street,
//               distance and unit texts, the panel (frame) on. A junction view is drawn the same way, as a redraw of
//               the maneuver, with its route: drawn into the hidden route buffer too, and both switched back to back
//               (too long for one batch: the route drawn into its hidden buffer in a batch just before, still both
//               switched here; longer still: the route follows in its own, the old one emptied right after the switch).
//   route       a later stage of the route alone, the same double-buffered drawing in the route overlay
//   lanes       the same in the lane layer, or both lane buffers emptied when the phone's lanes went away (lanes
//               are the phone's, not the maneuver's: they come and go on their own). With a new picture on the HUD's
//               field, drawn hidden in a batch just before it and switched (or emptied) in the picture's batch; the
//               far view's batch empties them.
//   distance    the distance text, and the unit text when it changed
//   remind      the panel (frame) on again, at the main prompt: the driver may have dismissed it with the stalk
//               button, as the factory navigation's turns can be (what the cluster does with it is a car check)
//   clear       panel off, every buffer emptied, SwitchVisibility(5 -> 6, 7 -> 8, 9 -> 10) so the navigation's buffers
//               are on show whatever happened before, texts emptied, street off: the state the factory navigation
//               leaves at the end of a route
// Each batch belongs to a transport slot (main, route, lanes; a clear to all). A maneuver or a clear is a full batch,
// a distance or a reminder a partial one (HudTerminal merges it into a main batch still waiting). A batch is built on
// what the batches of its slot before it leave (which buffer is on show), so it never takes the place of a waiting one
// of its slot: while one waits, it is held and drawn on a later step, from the newest view. A clear does not depend on
// what came before, so it may take the place of anything waiting. A later stage goes into the queue after the
// picture it is drawn on.
//
// If a profile has no route overlay, a junction view's route is drawn into the picture with its roads, and each stage
// redraws them.
//
// The transport works on its own thread, so a draw returns once the batch is queued; how the cluster took it shows on
// the next call: a failed terminal (no answer, an error answer) stops guidance for the session
// like a rejected J29 frame, an offline one like a lost link. A batch the transport refused that carried one of the
// look's own handles (the far view's 11..15, the HUD field's lanes 9/10) is contained instead: that look is off for
// the rest of the run, the cluster's look is drawn again, and the guidance goes on. The handles the cluster's look
// already used stop it, as on main: a refusal there means our own data is wrong. Work the terminal dropped (its status left ready) makes
// the next step draw the maneuver again, and its route and lanes. While the factory navigation uses the terminal,
// factoryActive() is true and the state machine yields; nothing is sent.
//
// Shadow mode (NBT_HUDTERM=log): everything is worked out and each call is logged, nothing is submitted. The terminal
// still watches the bus (and is attached without send rights), so the log shows the factory navigation coming and going.
#ifndef CLUSTER_HUD6WA_DISPLAY_HPP
#define CLUSTER_HUD6WA_DISPLAY_HPP

#include <string>
#include <vector>

#include "cluster/display.hpp"
#include "cluster/hud6wa_profile.hpp"
#include "cluster/hud_terminal.hpp"
#include "cluster/hudterm_junction.hpp"
#include "cluster/hudterm_shapes.hpp"

namespace nbt {
namespace kombinav {

// The three texts the cluster shows for a view: street, distance and unit, as the profile's font can take them.
struct HudTexts {
    std::string street, distance, unit;
};
HudTexts hudTexts(const NavView& v, const hudterm::HudProfile& p);               // scripts from hudTextScripts()
HudTexts hudTexts(const NavView& v, const hudterm::HudProfile& p, int scripts);  // hudterm::TextScripts
int hudTextScripts();   // kTextAll; kTextLatin (or kTextCyrillic) when the extended set is off (hud-ascii / NBT_HUD_UNICODE=0)
const char* hudUnitText(int aa_unit);   // "m", "km", "mi", "ft", "yd"; "" when unknown

bool sameLanes(const std::vector<AaLane>& a, const std::vector<AaLane>& b);

// The far view: the straight arrow in p's glyph box, where the near view's arrow goes, and the next maneuver's
// symbol, small, in icon.
void farPicture(const hudterm::ShapeSpec& next, const hudterm::HudProfile& p, const hudterm::Rect& icon,
                hudterm::Picture& pic);

// BMW's lanes on field f's lane buffers; false (nothing drawn) as for hud_bmw.hpp bmwLanes.
bool hudLanes(const std::vector<AaLane>& lanes, const hudterm::HudFarField& f, hudterm::Picture& pic);

class Hud6waDisplay : public ClusterDisplay {
public:
    enum { kClearWaitMs = 3000 };
    enum { kStages = 4 };    // route stages on the way into a junction

    // maxBatch: the transport's batch limit (0: hudterm::Config().maxBatch), so a test can drive the fallbacks.
    Hud6waDisplay(hudterm::Port& port, const hudterm::HudProfile& p, bool shadow, unsigned maxBatch = 0);

    const char* name() const { return p_.name; }
    void setSettings(const Settings& s);
    void setLog(LogFn log, void* user) { log_fn_ = log; log_user_ = user; }

    bool sameManeuver(const NavView& v, double now);
    Result showManeuver(const NavView& v, double now, bool isNew, bool first);
    Result updateDistance(const NavView& v, double now);
    Result keepUp(const NavView& v, double now);
    Result remind(const NavView& v, double now);
    std::string idleText(const std::string& utf8) const;
    Result showIdleText(const std::string& line, double now);
    void guidanceGap() {}
    bool clear(std::string* detail);
    void forget();
    bool sentAny() const { return sent_any_; }
    bool factoryActive();
    bool ready();
    // kApproachIdrive, live, and the guidance on a HUD field with a far view (hud6wa_profile.hpp hudFarField). Takes
    // a new measurement first.
    bool farView();

    // pictureBatch's lanes: kLanesSwitch switches to what lanesAheadBatch drew, kLanesOff empties both lane buffers.
    enum LanesMode { kLanesNone = 0, kLanesSwitch = 1, kLanesOff = 2 };

    // The batches, built without sending (tests; the driver uses them itself).
    hudterm::Batch showBatch(bool isNew, const HudTexts& t, const hudterm::ShapeSpec& spec) const;
    hudterm::Batch pictureBatch(const char* label, const hudterm::Picture& pic, const HudTexts& t, bool emptyRoute,
                                const hudterm::Picture* route = NULL, bool resetWidth = false,
                                bool routeAhead = false,   // routeAhead: drawn by routeAheadBatch, only switched
                                LanesMode lanes = kLanesNone) const;
    // The route into its hidden buffer, no switch.
    hudterm::Batch routeAheadBatch(const hudterm::Picture& pic, bool resetWidth = false) const;
    hudterm::Batch lanesAheadBatch(const hudterm::Picture& pic) const;   // the lanes into the hidden buffer, no switch
    // compact: without the cleanups of panel 1 (its buffers, route and texts), for an entry that would not fit a batch.
    hudterm::Batch farEnterBatch(const char* label, const hudterm::Picture& pic, const HudTexts& t,
                                 bool compact = false) const;
    hudterm::Batch farBatch(const char* label, const hudterm::Picture& pic, const HudTexts& t) const;
    hudterm::Batch routeBatch(const hudterm::Picture& pic, bool resetWidth = false) const;
    hudterm::Batch lanesBatch(const hudterm::Picture& pic) const;   // an empty picture empties both lane buffers
    hudterm::Batch clearBatch() const;
    hudterm::Batch idleBatch(const std::string& line) const;
    uint16_t visibleBuffer() const { return visible_; }
    uint16_t visibleRoute() const { return route_visible_; }
    bool nearShown() const { return near_shown_; }     // the picture queued is the junction view
    bool farShown() const { return far_shown_; }       // the picture queued is a far view (with lanes too)
    bool farLanes() const { return far_lanes_; }       // ... the far view with lanes, on panel 1 (BMW's approach)
    bool farPanel() const { return far_panel_; }       // panel 11 is active
    int routeStage() const { return stage_shown_; }    // the route stage queued (0 = none)

private:
    Result health(uint32_t* epoch);
    void takeMeasure();
    bool hudField() const { return far_field_ != NULL && !look_off_; }   // BMW's look, whatever the approach rule
    // The look still draws this picture: a far view given up on its batch limit ends it on that field, and #318's art
    // takes the field from there (the merge's precedence rule).
    bool lookOn() const { return hudField() && !far_unfit_; }
    // #318's unified art (unifiedHud, hud6wa_display.cpp): wherever the look is not drawing it.
    bool unifiedArt() const;
    bool farNow() const {
        return s_.approach == kApproachIdrive && !shadow_ && hudField() && !far_unfit_;
    }
    // The far view is due for v with BMW's lanes to draw, and the far view with lanes (into pic) fits one batch.
    bool farLanesDue(const NavView& v, hudterm::Picture& pic) const;
    bool farPlainShown() const { return far_shown_ && !far_lanes_; }   // a far view without lanes is queued
    bool hasFarPanel() const { return p_.farFrame && p_.farA && p_.farB && p_.farDistance && p_.farUnit; }
    void appendFarLeave(hudterm::Batch& b) const;
    bool submit(const hudterm::Batch& b, hudterm::SubmitResult* r);
    // The look's own handles in b: the far view's, or the HUD field's lanes.
    bool lookHandles(const hudterm::Batch& b) const;
    // What a refused batch means: kInternal as before, or kOk with the look off and a redraw for one of the look's.
    Result refused(const hudterm::Batch& b, hudterm::SubmitResult sr);
    unsigned batchLimit() const { return limit_ ? limit_ : hudterm::Config().maxBatch; }
    void log(const char* fmt, ...);
    // The near view (with the far view, what replaces it; with a layout, the junction view): is it due for v, and
    // which route stage is (1..kStages, kStages the longest tail).
    bool closeDue(const NavView& v, double* m) const;
    void startManeuver(const NavView& v);
    void fitLayout();
    void updateStage(const NavView& v);
    bool routeInOverlay() const { return p_.routeA && p_.routeB; }
    bool laneLayer() const { return p_.laneA && p_.laneB; }
    bool lanesOn() const {
        return laneLayer() && (s_.hud_lanes == kHudLanesOn || (s_.hud_lanes == kHudLanesAuto && lookOn()));
    }
    bool lanesTouched() const { return lanesOn() || lanes_dirty_; }   // or ours still up from the last field
    bool lanesFree() const { return shadow_ || !port_.waiting(hudterm::kSlotLanes); }   // no lanes batch waits
    uint16_t hiddenRoute() const { return route_visible_ == p_.routeA ? p_.routeB : p_.routeA; }
    uint16_t hiddenLane() const { return lane_visible_ == p_.laneA ? p_.laneB : p_.laneA; }
    void appendLanesOff(hudterm::Batch& b) const;   // both lane buffers emptied
    // Draws v's lanes into pic as this field shows them; else why it can't, and pic empty. NULL: drawn.
    const char* lanesRefused(const NavView& v, hudterm::Picture& pic) const;
    void noteLanes(const NavView& v);   // logs why v's lanes are not on show, once while that stays the same
    // What the lane layer needs for v (far: under a far view without lanes): kLanesSwitch with pic drawn, kLanesOff,
    // or none.
    LanesMode lanesDue(const NavView& v, bool far, hudterm::Picture& pic) const;
    void lanesQueued(LanesMode due, const std::vector<AaLane>& lanes);   // the lane state once due is queued
    void logLanes(LanesMode due, const NavView& v, const char* fmt, ...);   // "LANES n (bmw|off) | " and fmt
    hudterm::JunctionColours colours() const;
    void fitJunction(hudterm::Picture& pic) const {   // F20 layout -> this profile's picture area
        hudterm::fitPicture(pic, hudterm::k6wa.glyph, hudterm::k6wa.canvas.y1 + 1, p_.glyph, p_.canvas.y1 + 1);
    }
    bool junctionShows() const {   // its way on the canvas at every stage, drawn as fitJunction scales it
        return hudterm::junctionFits(layout_, kStages, p_.canvas, hudterm::k6wa.glyph, hudterm::k6wa.canvas.y1 + 1,
                                     p_.glyph, p_.canvas.y1 + 1);
    }
    int distanceBarLevel(const NavView& v);
    void appendDistanceBar(hudterm::Batch& b, int level, bool redraw) const;
    hudterm::Batch pictureWithBar(const char* label, const hudterm::Picture& pic, const HudTexts& t, bool emptyRoute,
                                  const hudterm::Picture* route, bool routeAhead, LanesMode lanes, int level) const;
    void routePicture(int tail, hudterm::Picture& pic) const;   // the junction view's route, fitted to this buffer
    // type: the maneuver's AA type, where #318's unified route palette needs it (the look's own routes ignore it).
    Result sendRoute(int type = 0);
    Result sendLanes(const NavView& v);

    hudterm::Port& port_;
    hudterm::HudProfile p_;
    hudterm::HudProfile base_;   // as given: each measurement is fitted from it, not from the last fit
    bool shadow_;
    const unsigned limit_;   // the transport's batch limit (0: Config().maxBatch)
    bool look_off_;          // a batch of the look's handles was refused: the cluster's look for the rest of the run
    bool far_unfit_;         // the far view needs more calls than a batch may carry on this field: never again this size
    Settings s_;
    LogFn log_fn_;
    void* log_user_;
    bool sent_any_;
    bool fresh_;             // the texts' visibility is not known: the next picture switches them on
    bool redraw_;            // the terminal dropped work since our last picture: draw it again
    bool held_;              // a maneuver waits for the transport's queue: draw it on the next step
    bool claim_;             // our guidance session has drawn nothing yet: it may take a quiet navigation's HUD
    uint16_t visible_;       // the buffer on show
    uint32_t epoch_;         // the terminal's epoch when our last picture was queued
    int measured_w_, measured_h_;   // the picture-buffer size last fitted into p_ (0 = still on the profile defaults)
    const hudterm::HudFarField* far_field_;   // that size is a HUD field with a far view (NULL: none)
    HudTexts shown_;         // the texts last queued
    double barRange_;        // largest distance reported for the current maneuver
    int barLevel_;           // last queued bar level, -1 when the bar is hidden

    // the junction view of the maneuver shown
    bool laid_out_;          // layout_ is the maneuver's (the destination keeps its flag)
    int layout_type_;        // its AA type, for the log
    bool layout_roundabout_; // the maneuver is a roundabout: no junction view where the unified ring draws
    bool has_layout_;        // laid out, and its way stays on this picture buffer (BMW's on the HUD's field always does)
    hudterm::Layout layout_;
    bool close_;             // the near view is due: from 10 s or 100 m (idrive; else the main prompt or near_m) until the next maneuver
    bool far_shown_;         // the picture queued is a far view: until the near view is due
    bool far_lanes_;         // ... the far view with lanes, on panel 1
    bool far_panel_;         // panel 11 is active
    bool far_left_;          // panel 11 may still be up after a yield/forget without clear
    uint16_t far_visible_;   // the far-view buffer on show
    bool near_;              // the junction view is due: close_, with a layout
    bool near_shown_;        // the picture queued is the junction view
    bool bmw_rb_;            // active near view uses the BMW roundabout geometry
    bool bmw_rb_has_angle_;
    int bmw_rb_angle_;
    bool bmw_rb_cw_;
    bool bmw_turn_;          // active near view uses the BMW non-roundabout turn geometry
    int bmw_turn_type_;
    bool bmw_turn_has_angle_;
    int64_t bmw_turn_angle_;
    double near_m_;          // metres to the maneuver when it became close (0 = not known yet): the stages divide it
    int stage_;              // the route stage due (0 = none yet)
    int stage_shown_;        // the route stage queued (0 = none)
    uint16_t route_visible_; // the route buffer on show
    bool route_dirty_;       // something of ours may be in the route overlay
    std::vector<AaLane> lanes_shown_;   // the lanes queued
    std::string lanes_note_;            // what noteLanes said last, empty while v's lanes are on show
    uint16_t lane_visible_;  // the lane buffer on show
    bool lanes_dirty_;       // something of ours may be in the lane layer
    bool idle_;              // the idle text is what we show (no maneuver)
    double idle_t_;          // when its panel was last switched on
    int scripts_;            // hudterm::TextScripts for the street and idle texts; kTextLatin once the font refused one
    uint32_t refusals_seen_; // the terminal's text refusal count last looked at
public:
    int textScripts() const { return scripts_; }   // tests
};

} // namespace kombinav
} // namespace nbt

#endif
