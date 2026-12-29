// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/nav_core.hpp"
#include "cluster/clock_line.hpp"
#include "cluster/mini_oem_display.hpp"
#ifdef NBT_CLUSTER_VIDEO
#include "cluster/video/bridge.hpp"
#include "cluster/video/guidance_owner.hpp"
#endif
#include "cluster/guidance_owner.hpp"
#include "cluster/profiles/guidance.hpp"
#include "nbt_env.hpp"
#ifdef NBT_CLUSTER_VIDEO
#include "cluster/video_settings.hpp"
#endif
#include "nbt_paths.hpp"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

extern char** environ;

namespace nbt {
namespace kombinav {

namespace {

const size_t kMaxRoad = 40;   // characters; the cluster shows far fewer
const size_t kMaxDist = 8;
const double kTickS = 0.25;
const double kLinkBackoffS = 30.0;
const int kLinkGiveUp = 5;    // failed sends in a row without ever drawing: no KOMBI there (not a J29?)
const double kExitCancelRetryS = 0.0;
const double kCancelRetryS = 60.0;
const double kStalePosS = 3.0;   // a new maneuver waits at most this long for a position of its own
const double kRenewM = 100.0;    // a jump up by more than this on a changed step body = a new step that looks the same

double monoS() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

volatile int g_mayShow = 0;   // an arrow may be up: the fatal-signal handler sends the cancel

} // namespace

// ---- Core ---------------------------------------------------------------------------------------------------------

Core::Core(ClusterDisplay& d, const Settings& s, LogFn log, void* log_user)
    : d_(d), s_(s), log_fn_(log), log_user_(log_user), has_shown_(false), last_dist_t_(0), off_(false), off_since_(0),
      no_dist_(false), no_dist_since_(0), last_cancel_ok_(true), stop_(kRunning), have_next_(false), next_since_(0),
      stage_(kHidden), timed_(false), remind_(false), far_(false), fallback_(false), idle_shown_(false), idle_since_(0),
      drawn_step_seq_(0), has_min_m_(false), min_m_(0), renew_(false), depart_(false) {
    d_.setSettings(s);
    d_.setLog(log, log_user);
}

void Core::log(const char* fmt, ...) {
    char buf[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (log_fn_) log_fn_(buf, log_user_);
}

void Core::fail(ClusterDisplay::Result r) {
    stop_ = r == ClusterDisplay::kLink ? kStoppedLink : kStoppedRejected;
    clear(r == ClusterDisplay::kLink ? "KOMBI link failed" :
          r == ClusterDisplay::kRejected ? "KOMBI rejected a frame" : "template layout");
}

const char* approachName(Approach a) {
    return a == kApproachIdrive ? "idrive" : a == kApproachTime ? "time" : a == kApproachDistance ? "distance" : "off";
}

// True: v is held back (not shown, and a different maneuver shown is cleared).
bool Core::approachHold(const NavView& v, double now) {
    if (s_.approach == kApproachOff) return false;
    if (s_.approach == kApproachDistance) return distanceHold(v);
    return timeHold(v, now);
}

// The maneuver shown, with a step body that changed since it was drawn, and a distance more than kRenewM above the
// nearest it got: the turn was made and the next one looks the same. Without this the arrow stays up and counts up
// to the far turn (0 yd, then most of a mile), with no time rule. A same step only counts down, give or take GPS
// noise. The nearest, not the last, so the new position may come before or after the new step body.
bool Core::renewedStep(const NavView& v) {
    if (!has_shown_ || !v.sameManeuver(shown_)) return false;
    double m;
    if (!distanceMetres(v, m)) return false;
    bool jump = has_min_m_ && v.step_seq != drawn_step_seq_ && m > min_m_ + kRenewM;
    if (jump) {
        log("NEW STEP type %d: looks like the one shown, but %.0f m -> %.0f m", v.aa_type, min_m_, m);
        return true;
    }
    if (!has_min_m_ || m < min_m_) min_m_ = m;
    has_min_m_ = true;
    return false;
}

void Core::drawn(const NavView& v) {
    has_shown_ = true;
    idle_shown_ = false;                           // the maneuver took the idle text's place
    shown_ = v;
    drawn_step_seq_ = v.step_seq;
    double m;
    has_min_m_ = distanceMetres(v, m);
    min_m_ = has_min_m_ ? m : 0;
    renew_ = false;
}

// Notes a new next maneuver. True: it came with the last step's position (a few metres, a few seconds right after a
// turn), so it is judged only on a position stored after its step, or after kStalePosS. Meanwhile nothing changes on
// the cluster.
bool Core::newNext(const NavView& v, double now, bool same) {
    if (!have_next_ || !v.sameManeuver(next_)) {
        have_next_ = true;
        next_ = v;
        next_since_ = now;
        stage_ = same ? kWarned : kHidden;
        timed_ = same;
    }
    return !same && v.pos_seq != 0 && v.pos_seq == v.step_pos_seq && now - next_since_ < kStalePosS;
}

bool Core::timeHold(const NavView& v, double now) {
    bool same = isShown(v);
    if (newNext(v, now, same)) return true;
    double m = 0;
    bool has_m = distanceMetres(v, m), mway = motorwayTurn(v.aa_type) && has_m;
    if (!v.has_step_s && !mway) {                     // nothing to time it by
        // A position without seconds (not a step still waiting for one), away from the turn: at it the phone often
        // leaves them out, which says nothing about whether it sends them.
        if (v.pos_seq != 0 && (!has_m || m >= kNoSecondsM)) fallback_ = true;
        if (same && timed_) return false;             // shown by time: one position without seconds doesn't hide it
        return distanceHold(v);                       // the distance rule
    }
    bool by_s = v.has_step_s && v.step_s <= s_.warn_s;
    bool warn = by_s || (mway && m <= s_.mway_warn_m);
    bool main = s_.main_s > 0 && ((v.has_step_s && v.step_s <= s_.main_s) || (mway && m <= s_.mway_main_m));
    if (same) {                                       // shown: it stays, whatever the traffic does to the seconds
        if (stage_ < kMain && main) {
            stage_ = kMain;
            remind_ = true;
        }
        return false;
    }
    if (!warn) {
        if (has_shown_) {
            log("APPROACH: next maneuver %s%lld s, %.0f m away: hidden", v.has_step_s ? "" : "?",
                (long long)v.step_s, has_m ? m : -1.0);
            clear("approach");
        }
        no_dist_ = false;
        return true;
    }
    stage_ = main ? kMain : kWarned;
    timed_ = true;
    log("WARN type %d: %lld s, %.0f m (%s)%s", v.aa_type, (long long)(v.has_step_s ? v.step_s : -1), has_m ? m : -1.0,
        by_s ? "time" : "motorway distance", main ? ", main prompt already due" : "");
    return false;
}

// The far view has every maneuver up at once: nothing held back but a new one on the last step's position. No
// main prompt either: the driver's switch to the near view redraws, and a picture switches the panel on.
bool Core::farHold(const NavView& v, double now) {
    return newNext(v, now, isShown(v));
}

bool Core::distanceHold(const NavView& v) {
    if (s_.approach_mi <= 0) return false;
    double m;
    if (!distanceMetres(v, m)) return false;           // unknown distance: show as before (fail open)
    bool same = isShown(v);                            // hysteresis: same maneuver only
    double lim = s_.approach_mi * 1609.344 * (same ? s_.hysteresis : 1.0);
    if (m <= lim) return false;
    if (has_shown_) {
        log("APPROACH: next maneuver %.1f mi away (> %g mi): hidden", m / 1609.344, s_.approach_mi);
        clear("approach");
    }
    no_dist_ = false;
    return true;
}

void Core::step(const NavView* in, double now, const char* why_none, bool ended) {
    if (stop_ != kRunning) return;
    // A DEPART at 0 m counts as no guidance: after a reroute the arrow shown stays through it (and goes after grace_s,
    // as in any gap) instead of a straight arrow at 0 yd for a second, drawn and then replaced or cleared.
    const bool parkDeparture = s_.show_departure && (!has_shown_ || departHere(shown_));
    bool depart = in && departHere(*in) && !parkDeparture;
    if (depart) {
        if (!depart_) log("DEPART at 0 m: not shown%s", has_shown_ ? ", the arrow shown stays" : "");
        in = NULL;
        why_none = "depart only";
    }
    depart_ = depart;
    if (!in) {
        no_dist_ = false;
        if (!has_shown_) return;
        if (ended && s_.clear_route_end) {
            clear(why_none);
            return;
        }
        d_.guidanceGap();                              // a guidance gap (a reroute)
        if (!off_) { off_ = true; off_since_ = now; }
        if (now - off_since_ >= s_.grace_s) clear(why_none);
        return;
    }
    off_ = false;
    NavView v = *in;
    // The road as it is stored in shown_, before anything compares the two (an unnamed road is " ").
    v.road = utf8Prefix(v.road.empty() ? std::string(" ") : v.road, kMaxRoad);
    if (!renew_ && renewedStep(v)) {
        renew_ = true;                                 // until it is drawn or cleared
        have_next_ = false;                            // and the time rule judges it from now
    }
    bool far = s_.approach == kApproachIdrive && d_.farView();
    if (far != far_) {
        far_ = far;
        have_next_ = false;                            // the time rule judges afresh
        if (!far && has_shown_) clear("far view off: the guidance moved to the cluster");
    }
    if (far ? farHold(v, now) : approachHold(v, now)) return;
    // A snapshot without a distance (0x8006 before its 0x8007): keep the last one rather than flicker "-".
    if (v.dist_text.empty() && has_shown_ && !shown_.dist_text.empty() && shown_.dist_text != "-") {
        v.dist_text = shown_.dist_text;
        v.aa_unit = shown_.aa_unit;
        v.has_step_m = shown_.has_step_m;
        v.step_m = shown_.step_m;
    }
    if (v.dist_text.empty()) {                         // never show the template's own "600"
        if (!no_dist_) { no_dist_ = true; no_dist_since_ = now; }
        if (!has_shown_ && now - no_dist_since_ < s_.first_dist_s) return;
        v.dist_text = "-";
    } else {
        no_dist_ = false;
    }
    std::string text;
    int unit;
    if (kombiUnit(v.aa_unit) < 0 && v.has_step_m && v.dist_text != "-") {   // unknown display unit: mi / ft
        mapsDisplay((double)v.step_m, text, unit);
        v.dist_text = text;
        v.aa_unit = unit;
    }
    if (shortDist() && v.dist_text != "-") {
        shortDistance(v, s_.dist_chars, text, unit);
        v.dist_text = text;
        v.aa_unit = unit;
    }
    v.dist_text = utf8Prefix(v.dist_text, kMaxDist);
    bool new_man = !isShown(v);
    bool redraw = !new_man && d_.sameManeuver(v, now);
    if (new_man || redraw) {
        ClusterDisplay::Result r = d_.showManeuver(v, now, new_man, !has_shown_);
        if (r != ClusterDisplay::kOk) {
            fail(r);
            return;
        }
        drawn(v);
        last_dist_ = v;
        last_dist_t_ = now;
        remind_ = false;                               // drawn whole: the panel is on anyway
        return;
    }
    if (remind_) {
        remind_ = false;
        double m;
        log("MAIN type %d: %lld s, %.0f m", v.aa_type, (long long)(v.has_step_s ? v.step_s : -1),
            distanceMetres(v, m) ? m : -1.0);
        ClusterDisplay::Result r = d_.remind(v, now);
        if (r != ClusterDisplay::kOk) {
            fail(r);
            return;
        }
    }
    const bool barChanged = s_.hud_bar && (v.has_step_m != last_dist_.has_step_m ||
                            (v.has_step_m && v.step_m != last_dist_.step_m));
    if ((!v.sameDistance(last_dist_) || barChanged) && now - last_dist_t_ >= s_.min_update_s) {
        ClusterDisplay::Result r = d_.updateDistance(v, now);
        if (r != ClusterDisplay::kOk) {
            fail(r);
            return;
        }
        last_dist_ = v;
        last_dist_t_ = now;
    }
    ClusterDisplay::Result r = d_.keepUp(v, now);
    if (r != ClusterDisplay::kOk) {
        fail(r);
        return;
    }
    shown_ = v;
}

void Core::idle(const std::string& utf8, double now) {
    if (stop_ != kRunning || has_shown_) return;
    std::string line = utf8.empty() ? std::string() : d_.idleText(utf8);
    if (line.empty()) {
        idle_done_.clear();                            // playback starting again shows its line again
        if (idle_shown_) clear("nothing playing");
        return;
    }
    const bool up = idle_shown_ && line == idle_line_;
    if (s_.media_show_s > 0) {
        if (up && now - idle_since_ >= s_.media_show_s) {
            clear("now playing shown");
            idle_done_ = line;
            return;
        }
        if (!idle_shown_ && line == idle_done_) return;   // it had its time: wait for the next one
    }
    ClusterDisplay::Result r = d_.showIdleText(line, now);
    if (r != ClusterDisplay::kOk) {
        fail(r);
        return;
    }
    idle_shown_ = d_.sentAny();                        // false while the factory navigation has the panel
    if (idle_shown_ && !up) {
        idle_line_ = line;
        idle_since_ = now;
    }
}

void Core::forget() {
    has_shown_ = false;
    idle_shown_ = false;
    remind_ = false;
    renew_ = false;
    has_min_m_ = false;
    shown_ = NavView();
    last_dist_ = NavView();
    off_ = false;
    no_dist_ = false;
    d_.forget();
}

void Core::clear(const char* why) {
    log("CLEAR (%s)", why);
    if (d_.sentAny() || has_shown_) {
        std::string detail;
        bool ok = d_.clear(&detail);
        log("cancel: %s%s%s", ok ? "OK" : "FAILED", ok ? "" : ": ", ok ? "" : detail.c_str());
        last_cancel_ok_ = ok;
    }
    forget();
}

void Core::yieldToFactory() {
    if (has_shown_ || d_.sentAny()) log("YIELD (iDrive route active): stop writing, no cancel");
    forget();
}

// ---- FactoryRouteWatch --------------------------------------------------------------------------------------------

void FactoryRouteWatch::line(const char* s, double now) {
    if (!have_first_) { have_first_ = true; t_first_ = now; }
    if (now - t_first_ < settle_) return;             // the log's backlog dump, not live events
    if (strstr(s, "RouteGuidanceStarted")) {
        active_ = true;
        route_[0] = 0;
        return;
    }
    const char* p = strstr(s, "NaviRouteVisibleInMap sourceHandle = ");
    if (p && active_) {
        p += strlen("NaviRouteVisibleInMap sourceHandle = ");
        size_t n = 0;
        while (p[n] >= '0' && p[n] <= '9' && n + 1 < sizeof(route_)) ++n;
        if (n) { memcpy(route_, p, n); route_[n] = 0; }
        return;
    }
    p = strstr(s, "disable route: routeId ");
    if (p && active_ && route_[0]) {
        p += strlen("disable route: routeId ");
        size_t n = strlen(route_);
        if (!strncmp(p, route_, n) && !(p[n] >= '0' && p[n] <= '9')) {
            active_ = false;
            route_[0] = 0;
        }
    }
}

// ---- KombiNav -----------------------------------------------------------------------------------------------------

namespace {
const char* const kKombiNavFlagName = "kombi-nav";

// The checkbox flag: the usual pair of files (nbt_paths.hpp), or the paths a host test put in kFlagFile / kManualFile.
bool kombiNavFlagSet() {
    if (!KombiNav::kFlagFile && !KombiNav::kManualFile) return nbt::flagSet(kKombiNavFlagName);
    return (KombiNav::kFlagFile && access(KombiNav::kFlagFile, F_OK) == 0) ||
           (KombiNav::kManualFile && access(KombiNav::kManualFile, F_OK) == 0);
}

const char* const kKombiMediaFlagName = "kombi-media";
const char* const kKombiClockFlagName = "kombi-clock";

// "Now playing in the cluster": the same pair of files, or a host test's paths.
bool kombiMediaFlagSet() {
    if (!KombiNav::kMediaFlagFile && !KombiNav::kMediaManualFile) return nbt::flagSet(kKombiMediaFlagName);
    return (KombiNav::kMediaFlagFile && access(KombiNav::kMediaFlagFile, F_OK) == 0) ||
           (KombiNav::kMediaManualFile && access(KombiNav::kMediaManualFile, F_OK) == 0);
}

// "Day and time when no song plays": the same pair of files, or a host test's paths.
bool kombiClockFlagSet() {
    if (!KombiNav::kClockFlagFile && !KombiNav::kClockManualFile) return nbt::flagSet(kKombiClockFlagName);
    return (KombiNav::kClockFlagFile && access(KombiNav::kClockFlagFile, F_OK) == 0) ||
           (KombiNav::kClockManualFile && access(KombiNav::kClockManualFile, F_OK) == 0);
}
} // namespace

const char* KombiNav::kFlagFile = NULL;     // NULL: nbt::flagSet(kKombiNavFlagName)
const char* KombiNav::kManualFile = NULL;
const char* KombiNav::kShownFile = "/dev/shmem/nbt-aad-kombi-nav.shown";
const char* KombiNav::kMediaFlagFile = NULL;      // NULL: nbt::flagSet(kKombiMediaFlagName)
const char* KombiNav::kMediaManualFile = NULL;
const char* KombiNav::kClockFlagFile = NULL;      // NULL: nbt::flagSet(kKombiClockFlagName)
const char* KombiNav::kClockManualFile = NULL;
unsigned KombiNav::kWatchSkip = 0;

KombiNav::KombiNav()
    : last_msg_t_(0), night_mode_(false), session_ended_(false), quit_(false), started_(false), handle_(nbt::cluster::buildGuidanceProfile().handle),
      host_(nbt::cluster::buildGuidanceProfile().host), port_(nbt::cluster::buildGuidanceProfile().port), yield_enabled_(true), oem_prev_route_(false), oem_sent_(false), forced_(-1), media_forced_(-1), clock_forced_(-1), clock_24h_(false), enabled_(false), media_enabled_(false), clock_enabled_(false),
      t_setting_(-1e9), prev_guidance_(false),
      disabled_session_(false), backoff_until_(0), link_failures_(0), marked_(false), fallback_noted_(false),
      watch_pid_(-1), watch_fd_(-1),
      watch_thread_(false), watch_spawned_(-1e9), watch_failed_logged_(false), watch_fp_(NULL),
      watch_method_(-1), watch_method_logged_(-1), graph_(NULL), client_(NULL), terminal_(NULL), shadow_(false),
      stopHint_(""), stale_shown_(false), display_(NULL), core_(NULL) {
    pthread_mutex_init(&mu_, NULL);
    pthread_mutex_init(&watch_mu_, NULL);
}

KombiNav::~KombiNav() {
    stop();
    delete core_;
    delete display_;
    delete terminal_;
    delete client_;
    delete graph_;
}

// Keep the saved choice separate from the live owner. The route watcher
// needs the choice even while we are waiting for the first picture.
static bool mapSelected() {
#ifdef NBT_CLUSTER_VIDEO
    return aa_cluster::setting_enabled();
#else
    return false;
#endif
}

static bool mapPlayerUsable() {
#ifdef NBT_CLUSTER_VIDEO
    return aa_cluster::mapPlayerUsable();
#else
    return false;
#endif
}

static bool mapPlayerRunning() {
#ifdef NBT_CLUSTER_VIDEO
    return access(aa_cluster::ActiveMarker, F_OK) == 0;
#else
    return false;
#endif
}

static bool mapOwnsGuidance() {
#ifdef NBT_CLUSTER_VIDEO
    return nbt::cluster::mapOwnsGuidance(aa_cluster::guidance_owner().claimed(), mapPlayerRunning());
#else
    return false;
#endif
}

// The start-up line says who holds the graph; a selected map profile with no player under it gets one line of its own,
// because that is the state in which a G-series/F-series owner sees no map and, before this, no arrows either.
static void reportGuidanceOwner() {
#ifdef NBT_CLUSTER_VIDEO
    if (!mapSelected()) return;
    if (!mapPlayerUsable() && !mapOwnsGuidance()) {
        printf("[KombiNav] Cluster map profile is on but its player '%s' cannot run: the map is off, so the cluster/HUD "
               "arrows stay on (install kombi-player next to nbt-aad, or set the profile to Off)\n",
               aa_cluster::mapPlayerPath().c_str());
        return;
    }
    if (!mapOwnsGuidance())
        printf("[KombiNav] map selected, keeping normal guidance until the first picture\n");
#endif
}

bool KombiNav::settingOn() {
    if (mapOwnsGuidance()) return false;
    int f = envFlag("NBT_KOMBI_NAV");
    if (f >= 0) return f == 1;
    return kombiNavFlagSet();
}

bool KombiNav::quitting(void* self) {
    KombiNav* k = static_cast<KombiNav*>(self);
    pthread_mutex_lock(&k->mu_);
    bool q = k->quit_;
    pthread_mutex_unlock(&k->mu_);
    return q;
}

KombiClient::Result KombiNav::linkSend(void* self, const std::vector<Frame>& frames, std::string* detail) {
    return static_cast<KombiNav*>(self)->client_->send(frames, detail);
}

// The cancel retries through a link blip (up to 60 s), unless we're quitting (one attempt).
bool KombiNav::linkCancel(void* self, std::string* detail) {
    KombiNav* k = static_cast<KombiNav*>(self);
    return k->client_->cancel(*k->graph_, quitting(k) ? kExitCancelRetryS : kCancelRetryS, 5.0, &KombiNav::quitting, k,
                              detail);
}

bool KombiNav::enabledNow() const {
    if (mapOwnsGuidance()) return false;
    if (forced_ >= 0) return forced_ == 1;
    return kombiNavFlagSet();
}

bool KombiNav::mediaSettingOn() {
    if (mapOwnsGuidance()) return false;
    int f = envFlag("NBT_KOMBI_MEDIA");
    if (f >= 0) return f == 1;
    return kombiMediaFlagSet();
}

bool KombiNav::clockSettingOn() {
    if (mapOwnsGuidance()) return false;
    int f = envFlag("NBT_KOMBI_CLOCK");
    if (f >= 0) return f == 1;
    return kombiClockFlagSet();
}

bool KombiNav::clockEnabledNow() const {
    if (mapOwnsGuidance()) return false;
    if (clock_forced_ >= 0) return clock_forced_ == 1;
    return kombiClockFlagSet();
}

// The local time as the cluster line ("Sun 6:42 PM").
std::string KombiNav::clockText() const {
    time_t now = time(NULL);
    struct tm t;
    if (!carLocalTime(now, &t)) return std::string();
    return clockLine(t, clock_24h_);
}

bool KombiNav::mediaEnabledNow() const {
    if (mapOwnsGuidance()) return false;
    if (media_forced_ >= 0) return media_forced_ == 1;
    return kombiMediaFlagSet();
}

void KombiNav::postNightMode(bool night) {
    pthread_mutex_lock(&mu_);
    night_mode_ = night;
    pthread_mutex_unlock(&mu_);
}

void KombiNav::setNowPlaying(const std::string& line) {
    pthread_mutex_lock(&mu_);
    if (line != now_playing_) now_playing_ = line;
    pthread_mutex_unlock(&mu_);
}

void KombiNav::logLine(const char* line, void* /*user*/) {
    printf("[KombiNav] %s\n", line);
}

// The place to add a cluster: its driver, what it needs, and how the log names it.
bool KombiNav::createDisplay(const char* id, most::Client* most) {
    const nbt::cluster::GuidanceProfile* profile = nbt::cluster::guidanceProfile(id);
    if (profile) {
        graph_ = new Graph(handle_, settings_.hide_bar ? 255 : -1);
        client_ = new KombiClient(host_, port_);
        client_->prepareEmergency(*graph_);
        Link link;
        link.send = &KombiNav::linkSend;
        link.cancel = &KombiNav::linkCancel;
        link.user = this;
        display_ = new J29Display(*graph_, link, profile->name);
        char t[64];
        snprintf(t, sizeof(t), "KOMBI at %s:%u", host_.c_str(), (unsigned)port_);
        target_ = t;
        stopHint_ = "unsupported Guidance endpoint, or a changed instance handle: NBT_KOMBI_NAV_HANDLE";
        return true;
    }
    if (!strcmp(id, "6wa") || !strcmp(id, "6wa-f15") || !strcmp(id, "6wa-f30")) {
        if (!most) {
            printf("[KombiNav] NBT_CLUSTER=%s: no MOST client to send through: cluster arrows disabled\n", id);
            return false;
        }
        const char* h = getenv("NBT_HUDTERM");
        shadow_ = h && *h && strcmp(h, "on") != 0;
        if (shadow_ && strcmp(h, "log") != 0)
            printf("[KombiNav] NBT_HUDTERM=%s unknown (log, on): shadow mode, nothing is sent\n", h);
        hudterm::HudProfile p = hudterm::k6wa;
        if (!strcmp(id, "6wa-f15")) p = hudterm::k6waF15;
        if (!strcmp(id, "6wa-f30")) p = hudterm::k6waF30;
        hudterm::applyHudEnv(p);
        printf("[KombiNav] HUD %s: start canvas %d,%d-%d,%d glyph %d,%d-%d,%d fill %u (fitted to the cluster's own "
               "picture buffer at start; NBT_HUD_CANVAS/GLYPH/FILL pin it)\n",
               p.name, p.canvas.x0, p.canvas.y0, p.canvas.x1, p.canvas.y1,
               p.glyph.x0, p.glyph.y0, p.glyph.x1, p.glyph.y1, (unsigned)p.fill);
        hudterm::Config c;
        c.handles = hudterm::handlesOf(p);
        c.navFrame = p.frame;
        c.nativeBars = !shadow_ && hudterm::compactNativeBarProfile(p);
        c.logBatches = !shadow_;
        // 32 unless this terminal opts into a path that builds more calls than that (see hudterm::batchCap)
        c.maxBatch = hudterm::batchCap(p, settings_.hud_lanes == kHudLanesOn || envFlag("NBT_HUD_LANES") == 1);
        c.measureHandle = shadow_ ? 0 : (p.singlePicture ? p.bufB : p.bufA);   // ask the buffer's real size once ready; the display fits the box to it
        // Every 6WA profile shows the route's own departure (TYPE_DEPART at 0 m) as soon as a route starts: the factory
        // navigation draws its first turn then, so a route started while parked leaving the cluster dark reads as "the
        // arrows do not work" (#275, #347). The F15/F30 profiles have done this since they were added; the F20-style
        // `6wa` did not. An explicit route end clears at once on the profile whose panel must be up for its texts.
        settings_.show_departure = p.departure;
        if (p.panelBeforeText) settings_.clear_route_end = true;
        settings_.hud_bar = p.distanceBar && envFlag("NBT_KOMBI_NAV_SHOW_BAR") != 0;
        terminal_ = new hudterm::HudTerminal(c);   // never deleted before exit once attached: the client calls it
        if (!most->requireConsumer("HUDTerminal", terminal_->attach(*most, !shadow_) && terminal_->start())) {
            printf("[KombiNav] cannot attach the HUDTerminal to the MOST client: cluster arrows disabled\n");
            return false;
        }
        display_ = new Hud6waDisplay(*terminal_, p, shadow_);
        target_ = "HUDTerminal 82/00 on MOST";
        stopHint_ = "a call failed, or this cluster is not laid out like the selected HUD profile: see the [HudTerm] lines";
        return true;
    }
    if (!strcmp(id, "6wb-mini")) {
        // MINI digital cluster (6WB, F60): the factory navigation's own drawing (cluster/mini_oem_display.hpp)
        if (!most) {
            printf("[KombiNav] NBT_CLUSTER=%s: no MOST client to send through: cluster arrows disabled\n", id);
            return false;
        }
        const char* h = getenv("NBT_HUDTERM");
        shadow_ = h && *h && strcmp(h, "on") != 0;
        if (shadow_ && strcmp(h, "log") != 0)
            printf("[KombiNav] NBT_HUDTERM=%s unknown (log, on): shadow mode, nothing is sent\n", h);
        const hudterm::HudProfile& p = hudterm::kMiniOem;
        hudterm::Config c;
        c.handles = hudterm::handlesOf(p);
        c.handles.allow(7);
        c.handles.allow(8);
        c.navFrame = p.frame;
        c.nativeBars = false;
        c.logBatches = !shadow_;
        c.maxBatch = hudterm::kOptInMaxBatch;
        c.measureHandle = 0;
        c.maxInFlight = 64;     // answers come in bursts seconds apart (11 Dec drive): calls must not wait for them
        c.doneWhenSent = true;
        c.txType = 4;   // the MINI 6WB answers ErrorAck 0x41 to type 0 (issue #176, tx4)
        c.barHandle = hudterm::kMiniOem.distanceBar;   // a refused bar must not stop the arrows
        // st1ng (issue #176): the head unit's MOST stack sends type-4 calls on its own timer (answers 3 s or more apart
        // in the 11 Dec drive); a packetizer flush after each batch sends them at once. NBT_HUD_FLUSH=0 turns it off.
        const char* fl = getenv("NBT_HUD_FLUSH");
        c.packetizerFlush = !(fl && !strcmp(fl, "0"));
        printf("[KombiNav] 6wb-mini: packetizer flush after each batch %s (NBT_HUD_FLUSH=0 turns it off)\n",
               c.packetizerFlush ? "on" : "off");
        settings_.hud_bar = true;
        terminal_ = new hudterm::HudTerminal(c);   // never deleted before exit once attached: the client calls it
        if (!most->requireConsumer("HUDTerminal", terminal_->attach(*most, !shadow_) && terminal_->start())) {
            printf("[KombiNav] cannot attach the HUDTerminal to the MOST client: cluster arrows disabled\n");
            return false;
        }
        display_ = new MiniOemDisplay(*terminal_, shadow_);
        target_ = "HUDTerminal 82/00 on MOST (MINI factory look)";
        stopHint_ = "a call failed, or this cluster is not laid out like the MINI 6WB: see the [HudTerm] lines";
        return true;
    }
    printf("[KombiNav] NBT_CLUSTER=%s unknown (j29, g30, 6wa, 6wa-f15, 6wa-f30, 6wb-mini): cluster arrows disabled\n", id);
    return false;
}

void KombiNav::logHealth() {
    if (terminal_) terminal_->logHealth();
}

namespace {
// A number from the environment in lo..hi; anything else is logged and the default kept. True: taken.
bool envNumber(const char* name, double lo, double hi, double& v) {
    const char* e = getenv(name);
    if (!e || !*e) return false;
    char* end = NULL;
    double x = strtod(e, &end);
    if (end != e && !*end && x >= lo && x <= hi) {
        v = x;
        return true;
    }
    printf("[KombiNav] %s=%s out of range (%g..%g): keeping %g\n", name, e, lo, hi, v);
    return false;
}
}

// NBT_KOMBI_NAV_APPROACH=idrive|time|distance|off, NBT_KOMBI_NAV_WARN_S, _MAIN_S (0 = no reminder), _MWAY_WARN_M,
// _MWAY_MAIN_M, and NBT_KOMBI_NAV_APPROACH_MI for the distance rule (and time's fallback; 0 = off, as before).
// Either of the two set keeps the rule it meant before idrive: time unless it says otherwise. Neither set: the Settings
// page "Show directions" (menuValue), else the older "Show directions at any distance" flag, else idrive.
void approachFromEnv(Settings& s, const char* menuValue, bool anyDistanceFlag) {
    const char* e = getenv("NBT_KOMBI_NAV_APPROACH");
    const char* mi = getenv("NBT_KOMBI_NAV_APPROACH_MI");
    const bool set = e && *e, miSet = mi && *mi;
    if (set) {
        if (!strcmp(e, "idrive")) s.approach = kApproachIdrive;
        else if (!strcmp(e, "time")) s.approach = kApproachTime;
        else if (!strcmp(e, "distance")) s.approach = kApproachDistance;
        else if (!strcmp(e, "off")) s.approach = kApproachOff;
        else {
            s.approach = kApproachTime;
            printf("[KombiNav] NBT_KOMBI_NAV_APPROACH=%s is not idrive, time, distance or off: using time\n", e);
        }
    } else if (miSet) {
        s.approach = kApproachTime;
    }
    if (miSet) {
        char* end = NULL;
        double a = strtod(mi, &end);
        if (end != mi && !*end && (a == 0 || (a >= 0.1 && a <= 9.9))) {
            s.approach_mi = a;
            if (a == 0 && !set) s.approach = kApproachOff;
        } else {
            printf("[KombiNav] NBT_KOMBI_NAV_APPROACH_MI=%s is not 0 or 0.1..9.9: keeping %g\n", mi, s.approach_mi);
        }
    }
    // The Settings page "Show directions" (or the older "at any distance" flag) - only while neither env var above
    // is set (they are the documented overrides).
    const char* menu = nbt::navApproachMenuChoice(e, mi, menuValue, anyDistanceFlag);
    if (menu) {
        if (!strcmp(menu, "idrive")) s.approach = kApproachIdrive;
        else if (!strcmp(menu, "time")) s.approach = kApproachTime;
        else if (!strcmp(menu, "distance")) s.approach = kApproachDistance;
        else {
            s.approach = kApproachOff;
            s.approach_mi = 0;
        }
        printf("[KombiNav] Settings \"Show directions\": %s%s\n", menu,
               menuValue && !strcmp(menuValue, menu) ? "" : " (the older \"at any distance\" checkbox)");
    } else if (menuValue && *menuValue && !set && !miSet) {
        printf("[KombiNav] Settings \"Show directions\" file says %s, not idrive, time, distance or off: ignored\n",
               menuValue);
    }
    envNumber("NBT_KOMBI_NAV_WARN_S", 10, 120, s.warn_s);
    envNumber("NBT_KOMBI_NAV_MAIN_S", 0, 60, s.main_s);
    if (s.main_s >= s.warn_s) {
        printf("[KombiNav] the main prompt (%g s) must come after the warning (%g s): no reminder\n", s.main_s,
               s.warn_s);
        s.main_s = 0;
    }
    envNumber("NBT_KOMBI_NAV_MWAY_WARN_M", 200, 5000, s.mway_warn_m);
    envNumber("NBT_KOMBI_NAV_MWAY_MAIN_M", 200, 5000, s.mway_main_m);
    if (s.mway_main_m >= s.mway_warn_m) {
        printf("[KombiNav] the motorway main prompt (%g m) must come after the warning (%g m): using %g m\n",
               s.mway_main_m, s.mway_warn_m, s.mway_warn_m / 2);
        s.mway_main_m = s.mway_warn_m / 2;
    }
}

std::string KombiNav::approachText() const {
    char t[160], b[320];
    const Settings& s = settings_;
    if (timedApproach(s.approach)) {
        snprintf(t, sizeof(t), "warning %g s, main %g s, off-ramps/forks %g/%g m; no seconds: %g mi", s.warn_s,
                 s.main_s, s.mway_warn_m, s.mway_main_m, s.approach_mi);
        if (s.approach == kApproachIdrive)
            snprintf(b, sizeof(b), "idrive (HUD far view, the near view at %d s or %d m, roundabouts at %g s or %g m; "
                     "elsewhere time: %s)", kJunctionS, kJunctionM, s.main_s, s.near_m, t);
        else
            snprintf(b, sizeof(b), "time (%s)", t);
    } else if (s.approach == kApproachDistance && s.approach_mi > 0) {
        snprintf(b, sizeof(b), "distance %g mi", s.approach_mi);
    } else {
        snprintf(b, sizeof(b), "off");
    }
    return b;
}

std::string KombiNav::junctionText() const {
    char b[96];
    if (!settings_.junction) return "off";
    snprintf(b, sizeof(b), "at the main prompt or %g m", settings_.near_m);
    return b;
}

void KombiNav::start(most::Client* most) {
    if (started_) return;
    char clusterFlag[24];
    const char* profile_name = nbt::clusterProfile(clusterFlag, sizeof(clusterFlag), nbt::cluster::buildGuidanceProfile().name);
    const nbt::cluster::GuidanceProfile* profile = nbt::cluster::guidanceProfile(profile_name);
    if (profile) {
        handle_ = profile->handle;
        host_ = profile->host;
        port_ = profile->port;
    }
    forced_ = envFlag("NBT_KOMBI_NAV");
    const char* e = getenv("NBT_KOMBI_NAV_HANDLE");
    if (e && *e) handle_ = (uint32_t)strtoul(e, NULL, 0);
    e = getenv("NBT_KOMBI_NAV_HOST");
    if (e && *e) host_ = e;
    e = getenv("NBT_KOMBI_NAV_PORT");
    if (e && *e) port_ = (uint16_t)atoi(e);
    char menuApproach[16];
    const bool menuSet = nbt::flagText(nbt::kNavApproachFileName, menuApproach, sizeof(menuApproach));
    approachFromEnv(settings_, menuSet ? menuApproach : NULL, nbt::flagSet(nbt::kNavAnyDistFlagName));
    if (envFlag("NBT_KOMBI_NAV_SHOW_BAR") == 1) settings_.hide_bar = false;
    if (envFlag("NBT_KOMBI_NAV_YIELD") == 0) yield_enabled_ = false;
    if (envFlag("NBT_KOMBI_NAV_LANES") == 0) settings_.lanes = false;
    if (envFlag("NBT_HUD_JUNCTION") == 0) settings_.junction = false;
    envNumber("NBT_HUD_NEAR_M", 50, 2000, settings_.near_m);
    int f = envFlag("NBT_HUD_LANES");
    if (f >= 0) settings_.hud_lanes = f;
    media_forced_ = envFlag("NBT_KOMBI_MEDIA");
    envNumber("NBT_KOMBI_MEDIA_REFRESH_S", 0, 600, settings_.media_refresh_s);
    envNumber("NBT_KOMBI_MEDIA_SHOW_S", 0, 600, settings_.media_show_s);
    clock_forced_ = envFlag("NBT_KOMBI_CLOCK");
    clock_24h_ = envFlag("NBT_KOMBI_CLOCK_24H") == 1;
    e = getenv("NBT_KOMBI_NAV_INPLACE");
    if (e && *e && e[0] >= '0' && e[0] <= '2' && !e[1]) settings_.inplace = e[0] - '0';
    if (!createDisplay(profile_name, most)) return;
    core_ = new Core(*display_, settings_, &KombiNav::logLine, this);
    if (client_)
        printf("[KombiNav] cluster/HUD arrows %s (%s); KOMBI %s:%u handle 0x%X, approach %s, bar %s, iDrive-route "
               "yield %s, lanes %s, in-place %d\n", enabledNow() ? "ON" : "off",
               forced_ >= 0 ? "NBT_KOMBI_NAV" : nbt::cluster::guidanceOwnerReason(mapSelected(), mapPlayerUsable(),
                                                                                  mapOwnsGuidance()),
               host_.c_str(), (unsigned)port_, handle_,
               approachText().c_str(), settings_.hide_bar ? "hidden" : "factory", yield_enabled_ ? "on" : "off",
               settings_.lanes ? "on" : "off", settings_.inplace);
    else
        printf("[KombiNav] cluster arrows %s (%s); cluster %s: %s%s, approach %s, junction view %s, departure %s, "
               "lanes %s, iDrive-route yield %s (and the factory navigation on the terminal, always)\n",
               enabledNow() ? "ON" : "off",
               forced_ >= 0 ? "NBT_KOMBI_NAV" : nbt::cluster::guidanceOwnerReason(mapSelected(), mapPlayerUsable(),
                                                                                  mapOwnsGuidance()),
               display_->name(), target_.c_str(), shadow_ ? ", SHADOW MODE (NBT_HUDTERM=log): nothing is sent" : "",
               approachText().c_str(), junctionText().c_str(), settings_.show_departure ? "shown at 0 m" : "hidden",
               settings_.hud_lanes == kHudLanesAuto ? "HUD field" : settings_.hud_lanes == kHudLanesOn ? "on" : "off",
               yield_enabled_ ? "on" : "off");
    reportGuidanceOwner();
    if (!display_->idleText("a").empty())
        printf("[KombiNav] now playing in the cluster %s (%s), shown for %g s (0 = while it plays), panel refresh "
               "%g s\n", mediaEnabledNow() ? "ON" : "off",
               media_forced_ >= 0 ? "NBT_KOMBI_MEDIA" : "iDrive menu / flag file", settings_.media_show_s,
               settings_.media_refresh_s);
    if (!display_->idleText("a").empty())
        printf("[KombiNav] day and time in the cluster when no song plays %s (%s), %s clock, now '%s'\n",
               clockEnabledNow() ? "ON" : "off", clock_forced_ >= 0 ? "NBT_KOMBI_CLOCK" : "iDrive menu / flag file",
               clock_24h_ ? "24 h" : "12 h (NBT_KOMBI_CLOCK_24H=1 for 24 h)", clockText().c_str());
    if (display_->idleText("a").empty() && mediaEnabledNow())
        printf("[KombiNav] now playing in the cluster is on, but the %s driver has no text of its own: nothing is "
               "shown\n", display_->name());
    if (pthread_create(&thread_, NULL, &KombiNav::workerStub, this) != 0) {
        printf("[KombiNav] cannot start the worker thread: feature disabled\n");
        if (most && terminal_) most->requireConsumer("HUD worker", false);
        return;
    }
    started_ = true;
}

void KombiNav::stop() {
    if (!started_) return;
    pthread_mutex_lock(&mu_);
    quit_ = true;
    pthread_mutex_unlock(&mu_);
    pthread_join(thread_, NULL);
    started_ = false;
}

void KombiNav::navStatusCallback(uint16_t msg_id, const uint8_t* body, size_t len, void* user) {
    KombiNav* self = static_cast<KombiNav*>(user);
    if (!self) return;
    pthread_mutex_lock(&self->mu_);
    if (self->msgs_.store(msg_id, body ? body : (const uint8_t*)"", body ? len : 0)) self->last_msg_t_ = monoS();
#ifdef NBT_CLUSTER_VIDEO
    idriver_cluster_card_guidance(self->msgs_.guidanceActive());   // the media card steps aside for a route
#endif
    pthread_mutex_unlock(&self->mu_);
}

void KombiNav::onSessionEnded() {
    pthread_mutex_lock(&mu_);
    msgs_.clear();
    now_playing_.clear();
    session_ended_ = true;
    pthread_mutex_unlock(&mu_);
}

void KombiNav::onFatalSignal() {
    if (g_mayShow) KombiClient::emergencyCancel();
}

// Marker file + flag for the fatal-signal handler while an arrow may be up. It is removed only after an acknowledged
// cancel (or a yield: the factory graph owns the models then), so the next start retries a cancel that failed.
// The shadow mode draws nothing and never touches it: a file a live run left stays for the next live run to clear.
void KombiNav::markShown(bool on, bool force) {
    if (shadow_ || on == marked_) return;
    if (on) {
        int fd = open(kShownFile, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) close(fd);
        g_mayShow = 1;
        marked_ = true;
    } else if (force || core_->lastCancelOk()) {
        unlink(kShownFile);
        g_mayShow = 0;
        marked_ = false;
    }
}

void* KombiNav::workerStub(void* self) {
    static_cast<KombiNav*>(self)->worker();
    return NULL;
}

void KombiNav::worker() {
    // An arrow left up by a killed daemon (SIGKILL after Force Stop, power loss of the HU only): clear it once. The
    // J29's cancel goes now; another cluster's waits until its transport is ready (tick).
    if (access(kShownFile, F_OK) == 0 && !client_ && shadow_)
        printf("[KombiNav] a picture may be left by an earlier live run: the shadow mode leaves it for the next live "
               "run to clear\n");
    else if (access(kShownFile, F_OK) == 0 && !client_)
        stale_shown_ = true;
    if (access(kShownFile, F_OK) == 0 && client_) {
        std::string detail;
        bool ok = client_->cancel(*graph_, 0.0, 5.0, &KombiNav::quitting, this, &detail);
        printf("[KombiNav] arrow possibly left by the previous run: cancel %s%s%s\n", ok ? "OK" : "FAILED",
               ok ? "" : ": ", ok ? "" : detail.c_str());
        if (ok) unlink(kShownFile);
        else g_mayShow = 1;   // the file stays: the crash handler and the next start try again
    }
    while (!quitting(this)) {
        tick(monoS());
        for (double t = 0; t < kTickS && !quitting(this); t += 0.05) usleep(50000);
    }
    if (client_) client_->setTimeoutMs(1500);   // Force Stop sends SIGKILL 10 s after 'quit': keep the exit clear short
    if (core_->shown() || core_->sentAny()) core_->clear("nbt-aad exiting");
    markShown(false);
    stopWatch();
}

// The cluster picture's first tier (cluster/video/picture_priority.hpp): the factory navigation, by the same two signs the
// arrows yield to: an iDrive route in the system log, and the factory navigation drawing on a 6WA's terminal. The log
// watch also runs for the picture while a Cluster map profile is selected, arrows or not. As for the arrows, a new
// Android Auto route releases an iDrive route that was never seen to end.
void KombiNav::picturePriorityTick(double now) {
#ifdef NBT_CLUSTER_VIDEO
    const aa_cluster::MapProfile map = aa_cluster::map_setting();
    const bool picture = map != aa_cluster::MapOff;
    if (picture && yield_enabled_) startWatch(now);
    const bool mirror = map == aa_cluster::MapJ29 && (forced_ >= 0 ? forced_ == 1 : kombiNavFlagSet());
    pthread_mutex_lock(&mu_);
    const bool route = msgs_.guidanceActive();
    // Update the existing PiP graph only with a fresh AA step and its own position.
    unsigned direction = 0;
    NavView turn;
    if (mirror && route && !session_ended_ && now - last_msg_t_ <= settings_.nav_stale_s &&
        viewFromMessages(msgs_, turn) && turn.aa_type > 0 && turn.aa_type <= 46 &&
        turn.pos_seq != turn.step_pos_seq && !departHere(turn)) {
        direction = kombiDirection(turn.aa_type);
    }
    aa_cluster::guidance_owner().setDirection(direction);
    pthread_mutex_unlock(&mu_);
    bool oem = display_ && display_->factoryActive();
    if (yield_enabled_) {
        pthread_mutex_lock(&watch_mu_);
        if (watch_.active() && route && !oem_prev_route_) {
            watch_.release();
            printf("[KombiNav] cluster picture: iDrive-route yield released: new Android Auto route\n");
        }
        oem = oem || watch_.active();
        pthread_mutex_unlock(&watch_mu_);
    }
    oem_prev_route_ = route;
    oem = oem && picture;
    if (oem != oem_sent_) {
        printf("[KombiNav] cluster picture: factory navigation %s\n", oem ? "active, nbt-aad steps back" : "finished");
        oem_sent_ = oem;
    }
    idriver_cluster_card_oem(oem);
#else
    (void)now;
#endif
}

void KombiNav::tick(double now) {
    if (stale_shown_ && display_->ready()) {
        stale_shown_ = false;
        if (!core_->shown() && !core_->sentAny()) {    // else our own picture has replaced it already
            std::string detail;
            bool ok = display_->clear(&detail);
            printf("[KombiNav] picture possibly left by the previous run: clear %s%s%s\n", ok ? "OK" : "FAILED",
                   ok ? "" : ": ", ok ? "" : detail.c_str());
            if (ok) unlink(kShownFile);                // else the file stays: the next start tries again
            display_->forget();
        }
    }
    if (now - t_setting_ >= 1.0) {
        t_setting_ = now;
        bool on = enabledNow();
        bool media = mediaEnabledNow();
        bool clock = clockEnabledNow();
        const bool was = enabled_ || media_enabled_ || clock_enabled_;
        if (on != enabled_) {
            printf("[KombiNav] cluster/HUD arrows turned %s\n", on ? "ON" : "off");
            enabled_ = on;
            // The idle text, if it is on, is drawn again on this tick.
            if (!on && (core_->shown() || core_->sentAny())) core_->clear("turned off");
        }
        if (media != media_enabled_) {
            printf("[KombiNav] now playing in the cluster turned %s\n", media ? "ON" : "off");
            media_enabled_ = media;
            if (!media && core_->idleShown()) core_->clear("now playing turned off");
        }
        if (clock != clock_enabled_) {
            printf("[KombiNav] day and time in the cluster turned %s\n", clock ? "ON" : "off");
            clock_enabled_ = clock;
            if (!clock && core_->idleShown()) core_->clear("day and time turned off");
        }
        const bool is = enabled_ || media_enabled_ || clock_enabled_;
        if (!is && !mapSelected() && (was || watch_thread_)) {   // the cluster picture still needs the watch
            stopWatch();
        } else if (!was && is && !watch_thread_) {
            pthread_mutex_lock(&watch_mu_);
            watch_.reset();
            pthread_mutex_unlock(&watch_mu_);
        }
    }
    markShown(core_->shown() || core_->sentAny());
    picturePriorityTick(now);
    if (yield_enabled_ && (enabled_ || media_enabled_ || clock_enabled_)) startWatch(now);

    NavMessages m;
    double last_msg;
    bool ended, night;
    std::string playing;
    pthread_mutex_lock(&mu_);
    m = msgs_;
    night = night_mode_;
    last_msg = last_msg_t_;
    ended = session_ended_;
    session_ended_ = false;
    if (media_enabled_) playing = now_playing_;
    pthread_mutex_unlock(&mu_);
    // Nothing playing (or the song title off): the day and time, when that is on. It changes once a minute, and the
    // idle text then goes up as an in-place update like a new title.
    if (playing.empty() && clock_enabled_) playing = clockText();

    if (settings_.hud_night != night) {
        settings_.hud_night = night;
        core_->setSettings(settings_);
    }
    if (ended) {
        if (core_->shown() || core_->sentAny()) core_->clear("Android Auto session ended");
        core_->resetStop();
        disabled_session_ = false;
        backoff_until_ = 0;
        link_failures_ = 0;
        prev_guidance_ = false;
        fallback_noted_ = false;
        markShown(core_->shown() || core_->sentAny());
        return;
    }
    if (!enabled_ && !media_enabled_ && !clock_enabled_) return;
    if (disabled_session_ || now < backoff_until_) return;

    bool guidance = enabled_ && m.guidanceActive();   // with the arrows off, only the idle text is ours
    bool factory = false;
    if (yield_enabled_) {
        pthread_mutex_lock(&watch_mu_);
        factory = watch_.active();
        if (factory && guidance && m.has_status && !prev_guidance_) {
            watch_.release();
            factory = false;
            printf("[KombiNav] iDrive-route yield released: new Android Auto route\n");
        }
        pthread_mutex_unlock(&watch_mu_);
    }
    if (m.has_status) prev_guidance_ = guidance;
    // The cluster's own transport sees the factory navigation drawing (the 6WA): never optional, and released only by
    // the navigation finishing, not by a new Android Auto route.
    if (display_->factoryActive()) factory = true;
    if (factory) {
        core_->yieldToFactory();
        markShown(false, true);
        return;
    }
    NavView v;
    const NavView* pv = NULL;
    const char* why = "guidance ended";
    if (guidance && viewFromMessages(m, v)) {
        if (now - last_msg > settings_.nav_stale_s) why = "navigation status frozen";
        else pv = &v;
    }
#ifdef NBT_CLUSTER_VIDEO
    aa_cluster::GuidanceOwner::Draw draw(aa_cluster::guidance_owner());
    if (mapOwnsGuidance()) return;
#endif
    core_->step(pv, now, why, m.guidanceEnded());
    core_->idle(playing, now);
    if (core_->takeFallback() && !fallback_noted_) {
        fallback_noted_ = true;
        printf("[KombiNav] the phone sends no seconds to the next turn: using the %g mi distance rule\n",
               settings_.approach_mi);
    }
    if (core_->shown()) link_failures_ = 0;
    if (core_->stopped() == Core::kStoppedRejected) {
        printf("[KombiNav] %s: arrows off until the next Android Auto session (%s)\n",
               client_ ? "the KOMBI rejected a frame" : "the cluster's terminal failed", stopHint_);
        disabled_session_ = true;
        core_->resetStop();
    } else if (core_->stopped() == Core::kStoppedLink) {
        core_->resetStop();
        if (++link_failures_ >= kLinkGiveUp) {
            printf("[KombiNav] no %s after %d tries: arrows off until the next Android Auto session\n",
                   target_.c_str(), link_failures_);
            disabled_session_ = true;
        } else {
            printf("[KombiNav] %s: retrying in %.0f s\n", client_ ? "KOMBI link failed" : "HUDTerminal offline",
                   kLinkBackoffS);
            backoff_until_ = now + kLinkBackoffS;
        }
    }
    markShown(core_->shown() || core_->sentAny());
}

// ---- system-log watch (iDrive route yield) -------------------------------------------------------------------------

namespace {

const char* const kWatchMethodName[KombiNav::kWatchMethods] = { "posix_spawn", "spawn", "popen" };

void addError(std::string& why, const char* what, int err) {
    if (!why.empty()) why += ", ";
    why += what;
    why += ": ";
    why += strerror(err);
}

// posix_spawn with file actions: stdout = the pipe's write end, stderr = /dev/null, the read end closed. Every path's
// error is kept (the first car build reported only the last one).
pid_t spawnPosix(int rd, int wr, char* const* argv, char* const* envp, std::string& why) {
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_adddup2(&fa, wr, 1);
    posix_spawn_file_actions_addopen(&fa, 2, "/dev/null", O_WRONLY, 0);
    posix_spawn_file_actions_addclose(&fa, rd);
    posix_spawn_file_actions_addclose(&fa, wr);
    static const char* const kPaths[] = { "sloginfo", "/usr/bin/sloginfo", "/bin/sloginfo" };
    pid_t pid = -1;
    for (size_t i = 0; i < sizeof(kPaths) / sizeof(kPaths[0]); ++i) {
        int rc = i == 0 ? posix_spawnp(&pid, kPaths[i], &fa, NULL, argv, envp)
                        : posix_spawn(&pid, kPaths[i], &fa, NULL, argv, envp);
        if (rc == 0) break;
        if (rc == -1) rc = errno;     // some libcs return -1 + errno instead of the error number
        addError(why, kPaths[i], rc);
        pid = -1;
    }
    posix_spawn_file_actions_destroy(&fa);
    return pid;
}

#ifdef __QNX__
// QNX spawn() with an fd map, the call the HU's own popen() is built on: the child gets exactly stdin closed,
// stdout = the pipe, stderr = /dev/null (fds not in the map are not inherited).
pid_t spawnQnx(int wr, char* const* argv, char* const* envp, std::string& why) {
    int nul = open("/dev/null", O_WRONLY);
    int map[3] = { SPAWN_FDCLOSED, wr, nul >= 0 ? nul : SPAWN_FDCLOSED };
    struct inheritance inh;
    memset(&inh, 0, sizeof(inh));
    static const char* const kPaths[] = { "/usr/bin/sloginfo", "/bin/sloginfo" };
    pid_t pid = -1;
    for (size_t i = 0; i < sizeof(kPaths) / sizeof(kPaths[0]) && pid == -1; ++i) {
        pid = spawn(kPaths[i], 3, map, &inh, argv, envp);
        if (pid == -1) addError(why, kPaths[i], errno);
    }
    if (nul >= 0) close(nul);
    return pid;
}
#endif

// popen through the shell: it prints its pid, then becomes sloginfo (exec keeps the pid) so stopWatch can signal it.
// The pid line is read straight from the descriptor, so no stdio buffer holds back later lines.
pid_t spawnPopen(FILE** fp_out, std::string& why) {
    FILE* fp = popen("unset LD_PRELOAD; echo $$; exec sloginfo -w 2>/dev/null", "r");
    if (!fp) {
        addError(why, "popen", errno ? errno : ENOMEM);
        return -1;
    }
    int fd = fileno(fp);
    char line[24];
    size_t n = 0;
    while (n < sizeof(line) - 1) {
        ssize_t r = read(fd, line + n, 1);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0 || line[n] == '\n') break;
        ++n;
    }
    line[n] = 0;
    pid_t pid = (pid_t)atol(line);
    if (pid <= 0) {
        addError(why, "popen (no sloginfo)", EIO);
        pclose(fp);              // the shell has exited (no pid line), so this does not block
        return -1;
    }
    *fp_out = fp;
    return pid;
}

} // namespace

void KombiNav::startWatch(double now) {
    if (watch_pid_ > 0) {
        int st;
        if (waitpid(watch_pid_, &st, WNOHANG) != watch_pid_) return;   // still running
        if (watch_thread_) pthread_join(watch_tid_, NULL);
        watch_thread_ = false;
        if (watch_fp_) pclose(watch_fp_);                               // already reaped: returns at once
        else if (watch_fd_ >= 0) close(watch_fd_);
        watch_fp_ = NULL;
        watch_fd_ = -1;
        watch_pid_ = -1;
        watch_method_ = -1;
        printf("[KombiNav] sloginfo ended: restarting the iDrive-route watch\n");
    }
    if (now - watch_spawned_ < 10.0) return;
    watch_spawned_ = now;
    // The child gets our environment minus LD_PRELOAD (the HMI's graphics preload is no use to sloginfo).
    std::vector<char*> env;
    for (char** e = environ; e && *e; ++e)
        if (strncmp(*e, "LD_PRELOAD=", 11) != 0) env.push_back(*e);
    env.push_back(NULL);
    char a0[] = "sloginfo", a1[] = "-w";
    char* argv[] = { a0, a1, NULL };
    std::string why;
    pid_t pid = -1;
    int fd = -1, method = -1;
    FILE* fp = NULL;
    for (int m = 0; m < kWatchMethods && pid <= 0; ++m) {
        std::string err;
        if (kWatchSkip & (1u << m)) {
            err = "skipped (test)";
        } else if (m == kWatchPopen) {
            pid = spawnPopen(&fp, err);
            if (pid > 0) fd = fileno(fp);
        } else {
            int p[2];
            if (pipe(p) != 0) { addError(err, "pipe", errno); }
            else {
                fcntl(p[0], F_SETFD, FD_CLOEXEC);   // other children (popen / system elsewhere) must not keep it open
                fcntl(p[1], F_SETFD, FD_CLOEXEC);
                if (m == kWatchPosixSpawn) pid = spawnPosix(p[0], p[1], argv, &env[0], err);
#ifdef __QNX__
                else pid = spawnQnx(p[1], argv, &env[0], err);
#else
                else err = "not QNX";
#endif
                close(p[1]);
                if (pid > 0) fd = p[0];
                else close(p[0]);
            }
        }
        if (pid > 0) method = m;
        else { if (!why.empty()) why += "; "; why += std::string(kWatchMethodName[m]) + " (" + err + ")"; }
    }
    if (pid <= 0) {
        if (!watch_failed_logged_)
            printf("[KombiNav] cannot start sloginfo [%s]: no iDrive-route yield, don't start an iDrive route while "
                   "Android Auto guides\n", why.c_str());
        watch_failed_logged_ = true;
        return;
    }
    if (method != watch_method_logged_) {
        printf("[KombiNav] iDrive-route watch: sloginfo -w via %s (pid %d)%s%s\n", kWatchMethodName[method], (int)pid,
               why.empty() ? "" : "; failed first: ", why.c_str());
        watch_method_logged_ = method;
    }
    watch_failed_logged_ = false;
    watch_pid_ = pid;
    watch_fd_ = fd;
    watch_fp_ = fp;
    watch_method_ = method;
    pthread_mutex_lock(&watch_mu_);
    watch_.restartSettle();
    pthread_mutex_unlock(&watch_mu_);
    watch_thread_ = pthread_create(&watch_tid_, NULL, &KombiNav::watchStub, this) == 0;
    if (!watch_thread_) { kill(pid, SIGTERM); }
}

void* KombiNav::watchStub(void* self) {
    KombiNav* k = static_cast<KombiNav*>(self);
    k->watchReader(k->watch_fd_);
    return NULL;
}

void KombiNav::watchReader(int fd) {
    char buf[1024];
    size_t n = 0;
    for (;;) {
        ssize_t r = read(fd, buf + n, sizeof(buf) - 1 - n);
        if (r < 0 && errno == EINTR) continue;
        if (r <= 0) return;
        n += (size_t)r;
        size_t start = 0;
        for (size_t i = 0; i < n; ++i) {
            if (buf[i] != '\n') continue;
            buf[i] = 0;
            pthread_mutex_lock(&watch_mu_);
            watch_.line(buf + start, monoS());
            pthread_mutex_unlock(&watch_mu_);
            start = i + 1;
        }
        if (start) { memmove(buf, buf + start, n - start); n -= start; }
        else if (n == sizeof(buf) - 1) n = 0;            // over-long line: drop it
    }
}

void KombiNav::stopWatch() {
    bool reaped = true;
    if (watch_pid_ > 0) {
        kill(watch_pid_, SIGTERM);
        int st;
        reaped = false;
        for (int i = 0; i < 20; ++i) {
            if (waitpid(watch_pid_, &st, WNOHANG) == watch_pid_) { reaped = true; break; }
            if (i == 10) kill(watch_pid_, SIGKILL);
            usleep(50000);
        }
        watch_pid_ = -1;
    }
    if (watch_thread_) pthread_join(watch_tid_, NULL);
    watch_thread_ = false;
    if (watch_fp_ && reaped) pclose(watch_fp_);          // the child is reaped: pclose does not block
    else if (watch_fp_) close(fileno(watch_fp_));        // never reaped: pclose would wait forever, leak the FILE
    else if (watch_fd_ >= 0) close(watch_fd_);
    watch_fp_ = NULL;
    watch_fd_ = -1;
    watch_method_ = -1;
    watch_spawned_ = -1e9;
}

} // namespace kombinav
} // namespace nbt
