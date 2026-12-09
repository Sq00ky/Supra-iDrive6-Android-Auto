// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: kombi_nav state machine + SOME/IP client against a fake KOMBI on 127.0.0.1, the iDrive-route watch,
// and the daemon runtime end to end (src/cluster/nav_core.cpp, src/cluster/j29_client.cpp).
// Build: g++ -std=gnu++98 -Iinclude -Isrc -Itests tests/test_kombi_nav.cpp src/cluster/nav_core.cpp src/cluster/j29_client.cpp -lpthread
#include "cluster/nav_core.hpp"
#include "kombi_nav_test_util.hpp"
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>
using namespace nbt::kombinav;
using namespace kntest;

static double monoS() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

#include "fake_kombi.hpp"
#include "nbt_env.hpp"   // navAnyDistanceWanted (the "Show directions at any distance" precedence)

// ---- harness -------------------------------------------------------------------------------------------------------
struct TestLink {
    KombiClient& c;
    const Graph& g;
    Link link;
    TestLink(KombiClient& cl, const Graph& gr) : c(cl), g(gr) { link.send = &sendFn; link.cancel = &cancelFn; link.user = this; }
    static KombiClient::Result sendFn(void* u, const std::vector<Frame>& f, std::string* d) {
        return static_cast<TestLink*>(u)->c.send(f, d);
    }
    static bool cancelFn(void* u, std::string* d) {
        TestLink* t = static_cast<TestLink*>(u);
        return t->c.cancel(t->g, 0.0, 0.2, NULL, NULL, d);
    }
};

static std::vector<std::string> g_log;
static void logFn(const char* l, void*) { g_log.push_back(l); }
static int countLog(const char* prefix) {
    int n = 0;
    for (size_t i = 0; i < g_log.size(); ++i) if (!strncmp(g_log[i].c_str(), prefix, strlen(prefix))) ++n;
    return n;
}
static bool hasLog(const char* s) {
    for (size_t i = 0; i < g_log.size(); ++i) if (g_log[i] == s) return true;
    return false;
}

// The tests below pin the full-graph path (NBT_KOMBI_NAV_INPLACE=0); the in-place path has its own tests (inPlace()).
static Settings noApproach() {
    Settings s;
    s.approach = kApproachOff;
    s.approach_mi = 0;
    s.min_update_s = 0;
    s.inplace = 0;
    return s;
}
static Settings inPlace(int mode = 1) { Settings s = noApproach(); s.inplace = mode; return s; }

// method + model type of every frame (0x0004 init has no model)
static std::string shape(const std::vector<Seen>& s, size_t from, size_t to) {
    std::string o;
    char b[16];
    for (size_t i = from; i < to && i < s.size(); ++i) {
        snprintf(b, sizeof(b), "%x/%x ", s[i].method, s[i].method == 0x0004 ? 0 : modelType(s[i].body));
        o += b;
    }
    return o;
}

// One harness per test: graph, client, link, core.
struct Rig {
    FakeKombi k;
    Graph g;
    KombiClient c;
    TestLink l;
    J29Display d;
    Core core;
    explicit Rig(const Settings& s = noApproach())
        : g(0xC8, 255), c("127.0.0.1", k.port()), l(c, g), d(g, l.link), core(d, s, &logFn, NULL) {
        g_log.clear();
    }
    void feed(const NavMessages& m, double t) {
        NavView v;
        bool ok = m.guidanceActive() && viewFromMessages(m, v);
        core.step(ok ? &v : NULL, t);
    }
};

static std::string text0(const Bytes& b, int* unit) {   // ASCII text at the first BOM + the byte after its NUL
    for (size_t i = 18; i + 1 < b.size(); ++i) {
        if (b[i] != 0xFE || b[i + 1] != 0xFF) continue;
        size_t n = b[i - 1];
        std::string s;
        for (size_t k = i + 2; k < i + n - 2; k += 2) s += (char)b[k + 1];
        if (unit) *unit = i + n < b.size() ? b[i + n] : -1;
        return s;
    }
    return "<none>";
}

static NavMessages one(int type, const std::string& road, const Bytes& pos, int st = 1) {
    NavMessages m;
    Bytes s = status(st), ns = navState(type, road);
    m.store(0x8003, &s[0], s.size());
    m.store(0x8006, &ns[0], ns.size());
    if (!pos.empty()) m.store(0x8007, &pos[0], pos.size());
    return m;
}

static NavMessages oneL(int type, const std::string& road, const std::vector<TLane>& lanes, const Bytes& pos) {
    NavMessages m;
    Bytes s = status(1), ns = navStateLanes(type, road, lanes);
    m.store(0x8003, &s[0], s.size());
    m.store(0x8006, &ns[0], ns.size());
    if (!pos.empty()) m.store(0x8007, &pos[0], pos.size());
    return m;
}

static size_t countMethod(const std::vector<Seen>& s, uint16_t m, size_t from = 0) {
    size_t n = 0;
    for (size_t i = from; i < s.size(); ++i) n += s[i].method == m;
    return n;
}

static double lastPos(const std::vector<Seen>& s) {   // the route position in the last 0x11 position update
    for (size_t i = s.size(); i-- > 0;)
        if (s[i].method == 0x0009 && s[i].body.size() >= 30 && s[i].body[8] == 17) return getF64(&s[i].body[22]);
    return -1;
}

static void waitCount(FakeKombi& k, size_t n, double timeout_s = 5.0) {
    double t0 = monoS();
    while (k.count() < n && monoS() - t0 < timeout_s) usleep(10000);
}

// iDrive-route yield through a real child process: a fake `sloginfo -w` on PATH logs a route start after its
// backlog; kombi_nav stops writing WITHOUT a cancel, a new Android Auto route takes over again. `skip` forces start
// methods to fail (KombiNav::kWatchSkip) so each fallback is exercised; `expect` = the method that must run it,
// -1 = none may start: then there is no yield and Android Auto guidance carries on.
static void yieldThroughChild(unsigned skip, int expect) {
    FakeKombi k;
    char port[16], dir[] = "/tmp/kombi_nav_slogXXXXXX";
    assert(mkdtemp(dir));
    std::string flag = std::string(dir) + "/kombi-nav", shown = std::string(dir) + "/shown",
                slog = std::string(dir) + "/sloginfo", path = std::string(dir) + ":" + getenv("PATH");
    FILE* f = fopen(slog.c_str(), "w");
    assert(f);
    fprintf(f, "#!/bin/sh\n[ \"$1\" = -w ] || exit 3\necho 'old backlog RouteGuidanceStarted'\nsleep 4\n"
               "echo 'pid 1: MARKER RouteGuidanceStarted'\n"
               "echo 'pid 2: MARKER NaviRouteVisibleInMap sourceHandle = 2182'\nexec sleep 60\n");
    fclose(f);
    chmod(slog.c_str(), 0755);
    f = fopen(flag.c_str(), "w");
    fclose(f);
    KombiNav::kFlagFile = flag.c_str();
    KombiNav::kManualFile = "/nonexistent/kombi-nav";
    KombiNav::kShownFile = shown.c_str();
    snprintf(port, sizeof(port), "%u", (unsigned)k.port());
    setenv("NBT_KOMBI_NAV_PORT", port, 1);
    setenv("NBT_KOMBI_NAV_YIELD", "1", 1);
    std::string oldpath = getenv("PATH");
    setenv("PATH", path.c_str(), 1);
    KombiNav::kWatchSkip = skip;
    {
        KombiNav nav;
        nav.start();
        Bytes s1 = status(1), s2 = status(2), st = navState(7, "TEST ST"), cp = curPos(800, "0.5", 5);
        KombiNav::navStatusCallback(0x8003, &s1[0], s1.size(), &nav);
        KombiNav::navStatusCallback(0x8006, &st[0], st.size(), &nav);
        KombiNav::navStatusCallback(0x8007, &cp[0], cp.size(), &nav);
        waitCount(k, 97);
        assert(k.count() == 97);
        usleep(5000000);                                               // the route start is logged at ~4 s
        assert(nav.watchMethod() == expect);
        Bytes cp2 = curPos(700, "0.4", 5);
        KombiNav::navStatusCallback(0x8007, &cp2[0], cp2.size(), &nav);
        usleep(800000);
        if (expect < 0) {                                              // no watch: the update is sent
            assert(k.count() > 97);
            nav.stop();
            KombiNav::kWatchSkip = 0;
            setenv("PATH", oldpath.c_str(), 1);
            unlink(slog.c_str()); unlink(flag.c_str()); unlink(shown.c_str()); rmdir(dir);
            return;
        }
        assert(k.count() == 97);                                       // yielded: no update, no cancel
        KombiNav::navStatusCallback(0x8003, &s2[0], s2.size(), &nav);  // AA route ends ...
        usleep(600000);
        KombiNav::navStatusCallback(0x8003, &s1[0], s1.size(), &nav);  // ... and a new one starts: released
        waitCount(k, 97 + 97);
        assert(k.count() == 97 + 97);
        nav.stop();                                                    // exit clears, sloginfo is stopped
        assert(k.count() == 97 + 97 + 6);
    }
    KombiNav::kWatchSkip = 0;
    setenv("PATH", oldpath.c_str(), 1);
    unlink(slog.c_str());
    unlink(flag.c_str());
    unlink(shown.c_str());
    rmdir(dir);
}

// The daemon keeps the newest message of each kind; this does the same, so a new step can meet the old position.
struct Nav {
    NavMessages m;
    Nav() { Bytes s = status(1); m.store(0x8003, &s[0], s.size()); }
    void step(int type, const char* road) { Bytes ns = navState(type, road); m.store(0x8006, &ns[0], ns.size()); }
    // A step body that differs from step()'s only in the steps after it (the phone's next step looks the same).
    void stepThen(int type, const char* road, int then_type, const char* then_road) {
        std::vector<std::pair<int, std::string> > nx(1, std::make_pair(then_type, std::string(then_road)));
        Bytes ns = navState(type, road, -1, nx);
        m.store(0x8006, &ns[0], ns.size());
    }
    void guidance(int st) { Bytes s = status(st); m.store(0x8003, &s[0], s.size()); }
    void pos(int64_t metres, int secs) {
        std::string d;
        int u;
        mapsDisplay((double)metres, d, u);
        Bytes cp = curPos(metres, d, u, secs);
        m.store(0x8007, &cp[0], cp.size());
    }
};

static Approach g_timed = kApproachIdrive;   // the J29 has no far view: kApproachIdrive (the default) is the time rule
static Settings timeApproach() {
    Settings s;
    s.approach = g_timed;
    s.min_update_s = 0;
    s.inplace = 0;
    return s;
}

// kApproachTime: warned by the phone's seconds, shown again at the main prompt, kept until the next maneuver;
// off-ramps and forks by distance too; a new step judged only on a position of its own; no seconds = the distance
// rule. The same for kApproachIdrive on a cluster without a far view.
static void testTimeApproach(Approach a) {
    g_timed = a;
    {
        Rig r(timeApproach());
        Nav n;
        n.pos(1400, 70);
        n.step(8, "TIME RD");
        r.feed(n.m, 0.0);                                            // first seen: waits for a position of its own
        n.pos(1300, 65);
        r.feed(n.m, 1.0);
        assert(!r.core.shown() && r.k.count() == 0 && countLog("APPROACH") == 0);
        n.pos(1000, 50);
        r.feed(n.m, 2.0);
        assert(r.core.shown() && hasLog("WARN type 8: 50 s, 1000 m (time)"));
        n.pos(700, 35);
        r.feed(n.m, 3.0);
        assert(countLog("MAIN") == 0);
        n.pos(380, 19);
        r.feed(n.m, 4.0);
        assert(countLog("MAIN") == 1 && hasLog("MAIN type 8: 19 s, 380 m"));
        n.pos(300, 70);                                              // stuck in traffic: the seconds go up
        r.feed(n.m, 5.0);
        assert(r.core.shown() && countLog("APPROACH") == 0);
        n.pos(200, 15);
        r.feed(n.m, 6.0);
        assert(countLog("MAIN") == 1);                               // once per maneuver
        // the turn is made: the next step arrives before its own position, which still says 10 m / 1 s
        n.pos(10, 1);
        r.feed(n.m, 7.0);
        n.step(7, "NEXT ST");
        r.feed(n.m, 7.25);
        assert(r.core.shown() && r.core.current().road == "TIME RD" && countLog("SHOW ") == 1);
        n.pos(1800, 90);                                             // its own position: far, so hidden
        r.feed(n.m, 7.5);
        assert(!r.core.shown() && hasLog("CLEAR (approach)"));
        n.pos(950, 48);
        r.feed(n.m, 8.5);
        assert(r.core.shown() && r.core.current().road == "NEXT ST" && hasLog("WARN type 7: 48 s, 950 m (time)"));
        // a short step: due for its main prompt when first judged, so no reminder later
        n.step(5, "SHORT AVE");
        r.feed(n.m, 9.0);
        n.pos(150, 12);
        r.feed(n.m, 9.5);
        assert(r.core.current().road == "SHORT AVE");
        assert(hasLog("WARN type 5: 12 s, 150 m (time), main prompt already due"));
        n.pos(100, 8);
        r.feed(n.m, 10.0);
        assert(countLog("MAIN") == 1);
        assert(!r.core.takeFallback());
    }
    // a new step that never gets a position of its own is judged on the old one after 3 s
    {
        Rig r(timeApproach());
        Nav n;
        n.step(8, "A RD");
        n.pos(400, 20);
        r.feed(n.m, 0.0);
        n.pos(390, 19);
        r.feed(n.m, 0.5);
        assert(r.core.shown());
        n.step(7, "B RD");
        r.feed(n.m, 1.0);
        r.feed(n.m, 3.9);
        assert(r.core.current().road == "A RD");
        r.feed(n.m, 4.1);
        assert(r.core.current().road == "B RD");
    }
    // motorway: an off-ramp is warned at 2 km and gets its main prompt at 1 km, whatever the seconds say
    {
        Rig r(timeApproach());
        Nav n;
        n.step(24, "EXIT 9");
        n.pos(2100, 130);
        r.feed(n.m, 0.0);
        n.pos(2050, 125);
        r.feed(n.m, 1.0);
        assert(!r.core.shown());
        n.pos(1990, 120);
        r.feed(n.m, 2.0);
        assert(r.core.shown() && hasLog("WARN type 24: 120 s, 1990 m (motorway distance)"));
        n.pos(990, 60);
        r.feed(n.m, 3.0);
        assert(hasLog("MAIN type 24: 60 s, 990 m"));
    }
    // an on-ramp is not a motorway turn: time only
    {
        Rig r(timeApproach());
        Nav n;
        n.step(16, "RAMP RD");
        n.pos(1900, 100);
        r.feed(n.m, 0.0);
        n.pos(1850, 98);
        r.feed(n.m, 1.0);
        assert(!r.core.shown());
    }
    // no main prompt with main_s 0
    {
        Settings s = timeApproach();
        s.main_s = 0;
        Rig r(s);
        Nav n;
        n.step(8, "NO MAIN RD");
        n.pos(800, 40);
        r.feed(n.m, 0.0);
        n.pos(780, 39);
        r.feed(n.m, 1.0);
        assert(r.core.shown());
        n.pos(100, 5);
        r.feed(n.m, 2.0);
        assert(countLog("MAIN") == 0 && hasLog("WARN type 8: 40 s, 800 m (time)"));
    }
    // an unnamed road and a road longer than the cluster's 40 characters: the shown turn still counts as the same one
    // (warned once, its main prompt, kept when the seconds go up)
    for (int k = 0; k < 2; ++k) {
        Rig r(timeApproach());
        Nav n;
        const char* road = k == 0 ? "" : "AN INVENTED ROAD NAME THAT GOES ON FOR WELL OVER FORTY CHARACTERS";
        n.step(8, road);
        n.pos(900, 45);
        r.feed(n.m, 0.0);
        assert(r.core.shown() && countLog("WARN") == 1);
        n.pos(800, 40);
        r.feed(n.m, 1.0);
        n.pos(400, 19);
        r.feed(n.m, 2.0);
        assert(countLog("WARN") == 1 && countLog("MAIN") == 1);
        n.pos(350, 60);
        r.feed(n.m, 3.0);
        assert(r.core.shown() && countLog("APPROACH") == 0 && countLog("SHOW ") == 1);
    }
    // a shown turn whose position comes once without seconds stays (the 1 mi rule would hide it at 1.15 mi)
    {
        Rig r(timeApproach());
        Nav n;
        n.step(8, "FAST RD");
        n.pos(1800, 48);
        r.feed(n.m, 0.0);
        assert(r.core.shown());
        n.pos(1900, 0);
        r.feed(n.m, 1.0);
        assert(r.core.shown() && countLog("APPROACH") == 0);
        assert(r.core.takeFallback());                               // still noted: a position without seconds
        n.pos(1700, 45);
        r.feed(n.m, 2.0);
        assert(r.core.shown() && countLog("SHOW ") == 1);
    }
    // a shown turn's position at the turn without seconds: not a fallback (the phone sends them, just not at 0 m)
    {
        Rig r(timeApproach());
        Nav n;
        n.step(7, "AT RD");
        n.pos(300, 15);
        r.feed(n.m, 0.0);
        assert(r.core.shown());
        n.pos(0, -1);                                                // no seconds field (-1: never > 0)
        r.feed(n.m, 1.0);
        n.pos(40, -1);
        r.feed(n.m, 1.5);
        assert(r.core.shown() && !r.core.takeFallback());
        n.pos(60, -1);                                               // further out it still counts
        r.feed(n.m, 2.0);
        assert(r.core.takeFallback());
    }
    // a route's first step before any position: not a fallback (no "no seconds" line for every route start)
    {
        Rig r(timeApproach());
        Nav n;
        n.step(8, "START RD");
        r.feed(n.m, 0.0);
        assert(!r.core.takeFallback());
        n.pos(600, 30);
        r.feed(n.m, 1.0);
        assert(r.core.shown() && !r.core.takeFallback());
    }
    // no seconds from the phone: the 1 mi distance rule, and the core says so
    {
        Rig r(timeApproach());
        Nav n;
        n.step(7, "PLAIN RD");
        n.pos(1700, 0);
        r.feed(n.m, 0.0);
        n.pos(1650, 0);
        r.feed(n.m, 1.0);
        assert(!r.core.shown() && r.core.takeFallback() && !r.core.takeFallback());
        n.pos(1500, 0);
        r.feed(n.m, 2.0);
        assert(r.core.shown() && countLog("WARN") == 0);
    }
}

// The turn is made and the next step looks the same (same type and road): drawn again as a new maneuver, judged by
// the time rule from scratch, whichever of its body and its position comes first; a same step's body change (lanes)
// with a little GPS noise is not a new step.
static void testRenewedStep() {
    for (int order = 0; order < 2; ++order) {
        Rig r(timeApproach());
        Nav n;
        n.stepThen(8, "SAME RD", 8, "SAME RD");
        n.pos(600, 30);
        r.feed(n.m, 0.0);
        assert(r.core.shown() && countLog("WARN") == 1);
        n.pos(10, 1);
        r.feed(n.m, 1.0);
        if (order == 0) {                                            // body, its old position, then its own
            n.stepThen(8, "SAME RD", 7, "OTHER ST");
            r.feed(n.m, 2.0);
            n.pos(0, 0);
            r.feed(n.m, 2.5);
            assert(r.core.shown() && countLog("NEW STEP") == 0);
            n.pos(1300, 110);
            r.feed(n.m, 3.0);
        } else {                                                     // its position, then its body
            n.pos(1300, 110);
            r.feed(n.m, 2.0);
            assert(r.core.shown() && countLog("NEW STEP") == 0);
            n.stepThen(8, "SAME RD", 7, "OTHER ST");
            r.feed(n.m, 3.0);
        }
        assert(hasLog(order == 0 ? "NEW STEP type 8: looks like the one shown, but 0 m -> 1300 m"
                                 : "NEW STEP type 8: looks like the one shown, but 10 m -> 1300 m"));
        if (order == 1) {                                            // its position came first: judged on the next one
            assert(r.core.shown() && countLog("CLEAR") == 0);
            n.pos(1250, 75);
            r.feed(n.m, 3.5);
        }
        assert(!r.core.shown() && hasLog("CLEAR (approach)"));
        n.pos(1200, 70);
        r.feed(n.m, 4.0);
        assert(!r.core.shown());
        n.pos(1000, 50);
        r.feed(n.m, 5.0);
        assert(r.core.shown() && countLog("WARN") == 2 && countLog("SHOW ") == 2);
        n.pos(400, 20);
        r.feed(n.m, 6.0);
        assert(countLog("MAIN") == 2 && countLog("NEW STEP") == 1);            // one main prompt each
    }
    // the same step: its body changes near the junction and the distance wobbles up a little
    {
        Rig r(timeApproach());
        Nav n;
        n.step(8, "SAME RD");
        n.pos(500, 25);
        r.feed(n.m, 0.0);
        n.pos(300, 15);
        r.feed(n.m, 1.0);
        n.stepThen(8, "SAME RD", 7, "OTHER ST");
        r.feed(n.m, 1.5);
        n.pos(360, 16);
        r.feed(n.m, 2.0);
        assert(r.core.shown() && countLog("NEW STEP") == 0 && countLog("SHOW ") == 1 && countLog("CLEAR") == 0);
    }
    // no approach rule: still drawn again, as a new maneuver
    {
        Rig r;
        Nav n;
        n.step(8, "SAME RD");
        n.pos(300, 15);
        r.feed(n.m, 0.0);
        n.pos(0, 0);
        r.feed(n.m, 1.0);
        n.stepThen(8, "SAME RD", 7, "OTHER ST");
        n.pos(900, 60);
        r.feed(n.m, 2.0);
        assert(r.core.shown() && countLog("NEW STEP") == 1 && countLog("SHOW ") == 2);
    }
}

// A DEPART at 0 m (route start, each reroute) is never drawn: the arrow shown stays through the reroute, and goes
// after the grace time if nothing else comes.
static void testDepart() {
    {
        Rig r(timeApproach());
        Nav n;
        n.step(1, "TOWARDS START RD");
        n.pos(0, 0);
        r.feed(n.m, 0.0);
        r.feed(n.m, 0.25);
        assert(!r.core.shown() && r.k.count() == 0 && countLog("DEPART") == 1 && hasLog("DEPART at 0 m: not shown"));
        n.step(8, "FIRST RD");
        n.pos(400, 20);
        r.feed(n.m, 1.0);
        assert(r.core.shown() && r.core.current().aa_type == 8 && countLog("SHOW ") == 1);
        assert(!r.core.takeFallback());                              // the DEPART had no seconds: not a fallback
        // a reroute: off, then a DEPART, then the new route's first turn
        n.guidance(2);
        r.feed(n.m, 2.0);
        n.guidance(1);
        n.step(1, "TOWARDS NEW RD");
        n.pos(0, 0);
        r.feed(n.m, 2.5);
        assert(r.core.shown() && r.core.current().aa_type == 8 && countLog("SHOW ") == 1 && countLog("CLEAR") == 0);
        assert(hasLog("DEPART at 0 m: not shown, the arrow shown stays"));
        n.step(7, "NEW RD");
        n.pos(300, 15);
        r.feed(n.m, 3.0);
        assert(r.core.shown() && r.core.current().aa_type == 7 && countLog("SHOW ") == 2);
    }
    // a DEPART that stays: the arrow shown goes after the grace time, counted from guidance off
    {
        Rig r(timeApproach());
        Nav n;
        n.step(8, "FIRST RD");
        n.pos(400, 20);
        r.feed(n.m, 0.0);
        n.guidance(2);
        r.feed(n.m, 1.0);
        n.guidance(1);
        n.step(1, "TOWARDS NEW RD");
        n.pos(0, 0);
        r.feed(n.m, 2.0);
        r.feed(n.m, 8.9);
        assert(r.core.shown());
        r.feed(n.m, 9.1);
        assert(!r.core.shown() && hasLog("CLEAR (depart only)"));
    }
    // a DEPART with a distance of its own is drawn as before
    {
        Rig r;
        Nav n;
        n.step(1, "TOWARDS START RD");
        n.pos(200, 15);
        r.feed(n.m, 0.0);
        assert(r.core.shown() && countLog("DEPART") == 0);
    }
}

// J29 idle text: the song title as the road name of our own graph (full the first time, in place after), never the
// template's "600", cleared when playback stops, replaced by a full graph when a real maneuver arrives.
static std::string idleRoad(const std::vector<Seen>& s, size_t from, int* dir) {
    std::string road = "<none>";
    for (size_t i = from; i < s.size(); ++i) {
        const Bytes& b = s[i].body;
        if (s[i].method == 0x0003 && modelType(b) == 3 && modelIndex(b) == 0) road = text0(b, NULL);
        if (dir && s[i].method == 0x000A && modelType(b) == 15 && modelIndex(b) == 0 && b.size() > 33) *dir = b[33];
    }
    return road;
}
static void testJ29Idle() {
    {
        Rig r(inPlace());
        assert(r.d.idleText("  Sense\t-  Band Maid ") == "Sense - Band Maid");
        assert(r.d.idleText(std::string(80, 'x')).size() == 40);
        r.core.idle("Sense - Band Maid", 0.0);
        assert(r.k.count() == 97);
        int dir = -1;
        std::vector<Seen> s = r.k.seen();
        assert(idleRoad(s, 0, &dir) == "Sense - Band Maid" && dir == 0);
        for (size_t i = 0; i < s.size(); ++i)
            if (s[i].method == 0x000A && modelType(s[i].body) == 29 && modelIndex(s[i].body) == 0)
                assert(text0(s[i].body, NULL) == "");
        assert(countLog("IDLE 'Sense - Band Maid'") == 1 && r.core.idleShown());
        r.core.idle("Sense - Band Maid", 1.0);              // unchanged: nothing sent
        assert(r.k.count() == 97);
        r.core.idle("Anklebiters - Paramore", 2.0);         // changed: in-place block
        size_t n = r.k.count();
        assert(n > 97 && n < 97 + 40);
        assert(idleRoad(r.k.seen(), 97, NULL) == "Anklebiters - Paramore");
        r.feed(one(7, "TEST ST", curPos(800, "0.5", 5)), 3.0);   // a real maneuver: full graph over the idle one
        assert(r.core.shown() && r.k.count() == n + 97);
        assert(idleRoad(r.k.seen(), n, NULL) == "TEST ST");
    }
    {
        Rig r(inPlace());
        r.core.idle("Sense", 0.0);
        assert(r.k.count() == 97);
        r.core.idle("", 1.0);                                // playback stopped: the factory cancel
        assert(!r.core.idleShown() && r.k.count() > 97 && countLog("CLEAR (nothing playing)") == 1);
    }
    {
        setenv("NBT_KOMBI_MEDIA_DIR", "1", 1);
        setenv("NBT_KOMBI_MEDIA_DIST", "--", 1);
        Rig r(inPlace());
        r.core.idle("Sense", 0.0);
        int dir = -1;
        std::vector<Seen> s = r.k.seen();
        assert(idleRoad(s, 0, &dir) == "Sense" && dir == 1);
        unsetenv("NBT_KOMBI_MEDIA_DIR");
        unsetenv("NBT_KOMBI_MEDIA_DIST");
    }
    {   // search mode: the direction steps every NBT_KOMBI_MEDIA_CYCLE_S with its value in front of the title
        setenv("NBT_KOMBI_MEDIA_CYCLE", "dir", 1);
        setenv("NBT_KOMBI_MEDIA_CYCLE_FROM", "11", 1);
        setenv("NBT_KOMBI_MEDIA_CYCLE_TO", "12", 1);
        setenv("NBT_KOMBI_MEDIA_CYCLE_S", "5", 1);
        setenv("NBT_KOMBI_MEDIA_UNIT", "7", 1);
        Rig r(inPlace());
        r.core.idle("Sense", 100.0);
        int dir = -1;
        assert(idleRoad(r.k.seen(), 0, &dir) == "[d 11] Sense" && dir == 11);
        std::vector<Seen> s = r.k.seen();
        for (size_t i = 0; i < s.size(); ++i)
            if (s[i].method == 0x000A && modelType(s[i].body) == 29 && modelIndex(s[i].body) == 0) {
                int u = -1;
                assert(text0(s[i].body, &u) == "" && u == 7);
            }
        size_t n = r.k.count();
        r.core.idle("Sense", 102.0);                        // same step: nothing
        assert(r.k.count() == n);
        r.core.idle("Sense", 105.5);                        // next step: in place, direction 12
        dir = -1;
        assert(r.k.count() > n && idleRoad(r.k.seen(), n, &dir) == "[d 12] Sense" && dir == 12);
        n = r.k.count();
        r.core.idle("Sense", 110.5);                        // wraps to 11
        dir = -1;
        assert(idleRoad(r.k.seen(), n, &dir) == "[d 11] Sense" && dir == 11);
        unsetenv("NBT_KOMBI_MEDIA_CYCLE");
        unsetenv("NBT_KOMBI_MEDIA_CYCLE_FROM");
        unsetenv("NBT_KOMBI_MEDIA_CYCLE_TO");
        unsetenv("NBT_KOMBI_MEDIA_CYCLE_S");
        unsetenv("NBT_KOMBI_MEDIA_UNIT");
    }
}

static void clearApproachEnv() {
    static const char* const names[] = { "NBT_KOMBI_NAV_APPROACH", "NBT_KOMBI_NAV_APPROACH_MI", "NBT_KOMBI_NAV_WARN_S",
                                         "NBT_KOMBI_NAV_MAIN_S", "NBT_KOMBI_NAV_MWAY_WARN_M",
                                         "NBT_KOMBI_NAV_MWAY_MAIN_M" };
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); ++i) unsetenv(names[i]);
}

static Settings approachEnv(const char* approach, const char* mi, bool anyDistance = false, const char* menu = NULL) {
    clearApproachEnv();
    if (approach) setenv("NBT_KOMBI_NAV_APPROACH", approach, 1);
    if (mi) setenv("NBT_KOMBI_NAV_APPROACH_MI", mi, 1);
    Settings s;
    approachFromEnv(s, menu, anyDistance);
    return s;
}

// kApproachIdrive unless NBT_KOMBI_NAV_APPROACH or _APPROACH_MI is set (they keep what they meant before it), the
// Settings page "Show directions" chose another, or the older "Show directions at any distance" checkbox is on.
static void testApproachFromEnv() {
    assert(Settings().approach == kApproachIdrive && !strcmp(approachName(kApproachIdrive), "idrive"));
    assert(timedApproach(kApproachTime) && timedApproach(kApproachIdrive) && !timedApproach(kApproachDistance));
    assert(approachEnv(NULL, NULL).approach == kApproachIdrive);
    assert(approachEnv("", "").approach == kApproachIdrive);                     // empty = unset
    assert(approachEnv("time", NULL).approach == kApproachTime);
    assert(approachEnv("idrive", NULL).approach == kApproachIdrive);
    assert(approachEnv("distance", NULL).approach == kApproachDistance);
    assert(approachEnv("off", NULL).approach == kApproachOff);
    assert(approachEnv("foo", NULL).approach == kApproachTime);                  // unknown: time, as before
    Settings s = approachEnv(NULL, "0.5");
    assert(s.approach == kApproachTime && s.approach_mi == 0.5);
    s = approachEnv(NULL, "0");
    assert(s.approach == kApproachOff && s.approach_mi == 0);
    s = approachEnv(NULL, "abc");
    assert(s.approach == kApproachTime && s.approach_mi == 1.0);
    s = approachEnv("idrive", "0.5");
    assert(s.approach == kApproachIdrive && s.approach_mi == 0.5);
    s = approachEnv(NULL, NULL, true);
    assert(s.approach == kApproachOff && s.approach_mi == 0);
    assert(approachEnv("idrive", NULL, true).approach == kApproachIdrive);
    assert(approachEnv(NULL, "2", true).approach == kApproachTime);
    // the Settings page "Show directions": its word when no env is set, over the older checkbox
    assert(approachEnv(NULL, NULL, false, "time").approach == kApproachTime);
    assert(approachEnv(NULL, NULL, false, "idrive").approach == kApproachIdrive);
    assert(approachEnv(NULL, NULL, false, "distance").approach == kApproachDistance);
    s = approachEnv(NULL, NULL, false, "off");
    assert(s.approach == kApproachOff && s.approach_mi == 0);
    assert(approachEnv(NULL, NULL, true, "time").approach == kApproachTime);          // the page wins over the box
    assert(approachEnv(NULL, NULL, true, "junk").approach == kApproachOff);           // unknown word: the box counts
    assert(approachEnv(NULL, NULL, false, "junk").approach == kApproachIdrive);       // ... else the default
    assert(approachEnv("distance", NULL, false, "time").approach == kApproachDistance);   // env wins
    s = approachEnv(NULL, "0.5", false, "off");
    assert(s.approach == kApproachTime && s.approach_mi == 0.5);                       // ditto
    // _MWAY_MAIN_M at or past the warning: half of it
    clearApproachEnv();
    setenv("NBT_KOMBI_NAV_MWAY_MAIN_M", "2500", 1);
    s = Settings();
    approachFromEnv(s, NULL, false);
    assert(s.mway_main_m == 1000);
    setenv("NBT_KOMBI_NAV_MWAY_MAIN_M", "1000", 1);
    s = Settings();
    approachFromEnv(s, NULL, false);
    assert(s.mway_main_m == 1000);
    setenv("NBT_KOMBI_NAV_MWAY_MAIN_M", "9000", 1);
    s = Settings();
    approachFromEnv(s, NULL, false);
    assert(s.mway_main_m == 1000);
    clearApproachEnv();
}

int main() {
    // "Disable logging": env wins, then the checkbox
    assert(nbt::noLogWanted(NULL, false) == false);
    assert(nbt::noLogWanted(NULL, true)  == true);
    assert(nbt::noLogWanted("0", true)   == false);
    assert(nbt::noLogWanted("1", false)  == true);
    // nav settings: NBT_KOMBI_NAV_APPROACH / _APPROACH_MI each decide alone; the Settings page, then the older
    // checkbox, only when both are unset
    assert(nbt::navApproachMenuChoice(NULL, NULL, NULL, false) == NULL);
    assert(!strcmp(nbt::navApproachMenuChoice(NULL, NULL, NULL, true), "off"));
    assert(nbt::navApproachMenuChoice("distance", NULL, NULL, true) == NULL);    // env wins
    assert(nbt::navApproachMenuChoice(NULL, "2.5", NULL, true) == NULL);         // ditto
    assert(!strcmp(nbt::navApproachMenuChoice("", "", NULL, true), "off"));      // empty = unset
    assert(!strcmp(nbt::navApproachMenuChoice(NULL, NULL, "time", true), "time"));
    assert(!strcmp(nbt::navApproachMenuChoice(NULL, NULL, "idrive", false), "idrive"));
    assert(nbt::navApproachMenuChoice("time", NULL, "off", false) == NULL);
    assert(nbt::navApproachMenuChoice(NULL, NULL, "TIME", false) == NULL);      // one exact word only
    assert(nbt::navApproachMenuChoice(NULL, NULL, "", false) == NULL);

    // LD_PRELOAD is stripped for children unless the setting is explicitly turned off.
    {
        const char* old = getenv("NBT_CHILD_NO_PRELOAD");
        unsetenv("NBT_CHILD_NO_PRELOAD");
        assert(nbt::childNoPreload() == true);            // unset = on
        setenv("NBT_CHILD_NO_PRELOAD", "", 1);
        assert(nbt::childNoPreload() == true);            // empty = on
        setenv("NBT_CHILD_NO_PRELOAD", "0", 1);
        assert(nbt::childNoPreload() == false);           // explicit off
        setenv("NBT_CHILD_NO_PRELOAD", "off", 1);
        assert(nbt::childNoPreload() == false);
        setenv("NBT_CHILD_NO_PRELOAD", "1", 1);
        assert(nbt::childNoPreload() == true);
        if (old) setenv("NBT_CHILD_NO_PRELOAD", old, 1); else unsetenv("NBT_CHILD_NO_PRELOAD");
    }

    // "Android Auto over USB" closes the wireless path: with NBT_USB set there is no Bluetooth advert and no TCP accept.
    {
        const char* oldUsb = getenv("NBT_USB");
        const char* oldWl = getenv("NBT_WIRELESS");
        unsetenv("NBT_USB");
        unsetenv("NBT_WIRELESS");
        assert(nbt::wirelessEnabledForTransport() == true);      // no USB: wireless as before
        setenv("NBT_USB", "1", 1);
        assert(nbt::wirelessEnabledForTransport() == false);     // USB selected: Wi-Fi is not offered
        setenv("NBT_USB", "0", 1);
        assert(nbt::wirelessEnabledForTransport() == true);
        setenv("NBT_WIRELESS", "0", 1);
        assert(nbt::wirelessEnabledForTransport() == false);     // NBT_WIRELESS=0 still wins
        // every switch in nbt-aad.env parses the same way
        assert(nbt::usbSettingOn("1", false) == true);            // NBT_SPEECH_BT=1 / 0 / unset + flag file
        assert(nbt::usbSettingOn("0", true) == false);
        assert(nbt::usbSettingOn(NULL, false) == false);
        assert(nbt::usbSettingOn("1", false) == true);
        assert(nbt::usbSettingOn("0", true) == false);           // env forces it off
        assert(nbt::usbSettingOn(NULL, true) == true);           // flag file, no env
        if (oldUsb) setenv("NBT_USB", oldUsb, 1); else unsetenv("NBT_USB");
        if (oldWl) setenv("NBT_WIRELESS", oldWl, 1); else unsetenv("NBT_WIRELESS");
    }
    // in-place (default on the car): the first maneuver is the full graph; each next maneuver is the template's own
    // maneuver-0 update block (no route-start state 1), patched; a guidance gap (reroute) gets the full graph again;
    // a gap that comes back on the same maneuver doesn't; mode 2 leaves out the 0x07 guiding model
    {
        const char* kBlock = "3/3 e/28 a/22 b/7 a/1d a/f c/20 4/0 9/21 ";
        Rig r(inPlace());
        std::vector<Tick> drive = demoDrive(demoRoute());
        for (size_t i = 0; i < drive.size(); ++i) r.feed(drive[i].m, drive[i].t);
        r.core.step(NULL, drive.back().t + 100);
        assert(countLog("graph: 97 frame(s) OK") == 1 && countLog("maneuver: 9 frame(s) OK") == 4);
        std::vector<Seen> s = r.k.seen();
        size_t blocks = 0;
        for (size_t i = 97; i < s.size(); ++i) {
            assert(methodAllowed(s[i].method));
            assert(!(s[i].method == 0x0009 && modelType(s[i].body) == 33 && s[i].body[30] == 1));   // never state 1
            if (s[i].method == 0x0003 && modelType(s[i].body) == 3) {
                assert(shape(s, i, i + 9) == kBlock);
                assert(s[i + 8].body[30] == 2);                    // state 2 closes the block
                ++blocks;
            }
        }
        assert(blocks == 4);
        // byte for byte the start() graph's own maneuver-0 update block (frames 24..32 of the template)
        std::vector<Frame> full, blk;
        assert(r.g.start(7, "MAIN ST", "0.3", 0x01, full) && r.g.maneuver(7, "MAIN ST", "0.3", 0x01, blk));
        assert(blk.size() == 9);
        for (size_t i = 0; i < 9; ++i) assert(blk[i].method == full[24 + i].method && blk[i].body == full[24 + i].body);
        assert(blk[5].body[33] == 7 && text0(blk[4].body, NULL) == "0.3" && text0(blk[0].body, NULL) == "MAIN ST");
        std::vector<Frame> blk2;
        assert(r.g.maneuver(7, "MAIN ST", "0.3", 0x01, blk2, NULL, false) && blk2.size() == 8);
        for (size_t i = 0; i < blk2.size(); ++i) assert(blk2[i].method != 0x000B);
    }
    {
        Rig r(inPlace());
        r.feed(one(7, "TEST ST", curPos(400, "0.3", 5)), 0.0);
        r.feed(one(8, "MAIN ST", curPos(400, "0.3", 5)), 1.0);
        assert(r.k.count() == 97 + 9);
        r.core.step(NULL, 2.0);                                     // a guidance gap (reroute) inside the grace
        r.feed(one(8, "MAIN ST", curPos(380, "0.2", 5)), 3.0);      // back on the same maneuver: distance only
        assert(r.k.count() == 97 + 9 + 1);
        r.feed(one(7, "OAK AVE", curPos(500, "0.3", 5)), 4.0);      // nothing to rebuild: in place
        assert(r.k.count() == 97 + 9 + 1 + 9);
        r.core.step(NULL, 5.0);
        r.feed(one(8, "ELM WAY", curPos(500, "0.3", 5)), 6.0);      // a new maneuver after a gap: full graph
        assert(r.k.count() == 97 + 9 + 1 + 9 + 97 && countLog("graph: 97 frame(s) OK") == 2);
        r.feed(one(7, "PINE RD", curPos(500, "0.3", 5)), 7.0);      // and in place again after it
        assert(r.k.count() == 97 + 9 + 1 + 9 + 97 + 9);
    }
    {
        Rig r(inPlace(2));
        r.feed(one(7, "TEST ST", curPos(400, "0.3", 5)), 0.0);
        r.feed(one(8, "MAIN ST", curPos(400, "0.3", 5)), 1.0);
        std::vector<Seen> s = r.k.seen();
        assert(s.size() == 97 + 8 && countMethod(s, 0x000B, 97) == 0);
    }
    // the KOMBI rejects the in-place update: full graph at once, full graphs until the next clear, then in place again
    {
        Rig r(inPlace());
        r.feed(one(7, "TEST ST", curPos(400, "0.3", 5)), 0.0);
        r.k.rejectNth(97 + 1);                                      // the first in-place frame
        r.feed(one(8, "MAIN ST", curPos(400, "0.3", 5)), 1.0);
        assert(hasLog("the KOMBI rejected the in-place update: full graphs until the next clear") && r.core.shown());
        size_t n = r.k.count();
        assert(n == 97 + 1 + 97 && r.core.stopped() == Core::kRunning);
        r.feed(one(7, "OAK AVE", curPos(400, "0.3", 5)), 2.0);
        assert(r.k.count() == n + 97);
        r.core.clear("test");
        n = r.k.count();
        r.feed(one(7, "TEST ST", curPos(400, "0.3", 5)), 3.0);
        r.feed(one(8, "MAIN ST", curPos(400, "0.3", 5)), 4.0);
        assert(r.k.count() == n + 97 + 9);
    }
    // lanes in place: lanes appear on the same maneuver -> the update block with the lane model + the 0x0F ref, then a
    // position; the next maneuver with lanes the same; lanes gone -> the block without a lane model, empty ref list
    {
        Rig r(inPlace());
        r.feed(one(8, "MAIN ST", curPos(600, "0.4", 5)), 0.0);
        r.feed(oneL(8, "MAIN ST", demoLanes(1), curPos(380, "0.2", 5)), 3.5);
        std::vector<Seen> s = r.k.seen();
        assert(s.size() == 97 + 10 + 1 && shape(s, 97, 107) == "3/3 e/28 a/22 b/7 a/1d 10/1b a/f c/20 4/0 9/21 ");
        assert(getU32(s[103].body, 54) == 4 && getU32(s[103].body, 58) == kLaneModel0 && s.back().method == 0x0009);
        assert(lastPos(s) == 4132.0);
        r.feed(oneL(7, "OAK AVE", demoLanes(2), curPos(300, "0.2", 5)), 4.0);
        s = r.k.seen();
        assert(s.size() == 108 + 10 + 1 && countMethod(s, 0x0010, 108) == 1);
        r.feed(one(7, "OAK AVE", curPos(150, "500", 6)), 8.0);
        s = r.k.seen();
        assert(s.size() == 119 + 9 && countMethod(s, 0x0010, 119) == 0 && getU32(s[119 + 5].body, 54) == 0);
        r.feed(one(7, "OAK AVE", curPos(50, "150", 6)), 10.0);
        s = r.k.seen();
        assert(s.size() == 128 + 1 && s.back().method == 0x000A);   // a distance update, no position feed
    }
    // demo drive: one full graph per maneuver, only whitelisted methods, ends with the factory cancel, no second one
    {
        Rig r;
        std::vector<Tick> drive = demoDrive(demoRoute());
        for (size_t i = 0; i < drive.size(); ++i) r.feed(drive[i].m, drive[i].t);
        r.core.step(NULL, drive.back().t + 100);
        assert(countLog("graph: 97 frame(s) OK") == 5);
        assert(countLog("graph:") == 5 && countLog("distance: 1 frame(s) OK") > 10);
        std::vector<Seen> s = r.k.seen();
        bool mi04 = false, ft = false;
        for (size_t i = 0; i < s.size(); ++i) {
            assert(methodAllowed(s[i].method));
            if (s[i].method == 0x000A && modelType(s[i].body) == 29 && s[i].body.size() > 40 && modelIndex(s[i].body) == 0) {
                int u;
                std::string t = text0(s[i].body, &u);
                if (t == "0.4" && u == 0x01) mi04 = true;
                if (u == 0x05) ft = true;
                assert(s[i].body[22] == 255);                      // red bar hidden
            }
        }
        assert(mi04 && ft);
        std::vector<Frame> c;
        r.g.cancel(c);
        for (size_t i = 0; i < 6; ++i) assert(s[s.size() - 6 + i].body == c[i].body);
        assert(!r.core.shown() && hasLog("CLEAR (guidance ended)"));
        size_t n = r.k.count();
        r.core.clear("exit");                                      // nothing shown any more: no second cancel
        assert(r.k.count() == n);
    }
    // stale handle / wrong car: rejected at the first frame -> stop + cancel
    {
        Rig r;
        r.k.rejectNth(1);
        std::vector<Tick> drive = demoDrive(demoRoute());
        r.feed(drive[1].m, 0.0);
        assert(r.core.stopped() == Core::kStoppedRejected && !r.core.shown());
        waitCount(r.k, 7);
        assert(r.k.count() == 1 + 6);
        r.feed(drive[2].m, 1.0);                                   // stopped: nothing more
        assert(r.k.count() == 7);
    }
    // rejected update after the graph -> stop + cancel
    {
        Rig r;
        r.k.rejectNth(98);
        r.feed(one(7, "TEST ST", curPos(800, "0.5", 5)), 0.0);
        r.feed(one(7, "TEST ST", curPos(790, "0.4", 5)), 5.0);
        assert(r.core.stopped() == Core::kStoppedRejected);
        assert(r.k.count() == 97 + 1 + 6);
    }
    // waits up to 3 s for a distance, then shows "-" (never the template's "600"); road capped at 40 characters
    {
        Rig r;
        NavMessages m = one(7, std::string(300, 'X'), Bytes());
        r.feed(m, 0.0);
        assert(r.k.count() == 0);
        r.feed(m, 3.5);
        std::vector<Seen> s = r.k.seen();
        assert(s.size() == 97);
        bool d = false, road = false;
        for (size_t i = 0; i < s.size(); ++i) {
            if (modelIndex(s[i].body) != 0) continue;
            if (s[i].method == 0x000A && modelType(s[i].body) == 29) { assert(text0(s[i].body, NULL) == "-"); d = true; }
            if (s[i].method == 0x0003 && modelType(s[i].body) == 3) { assert(text0(s[i].body, NULL) == std::string(40, 'X')); road = true; }
        }
        assert(d && road);
    }
    // a snapshot without a distance keeps the last one (no "-" flicker, nothing sent)
    {
        Rig r;
        r.feed(one(7, "TEST ST", curPos(800, "0.5", 5)), 0.0);
        size_t n = r.k.count();
        r.feed(one(7, "TEST ST", Bytes()), 2.0);
        assert(r.k.count() == n && r.core.shown());
    }
    // metric stays metric (car-read KOMBI unit bytes: 0x03 m, 0x00 km): 250 m -> "250" m, 1.4 km -> "1.4" km
    {
        Rig r;
        r.feed(one(8, "RUE", curPos(250, "250", 1)), 0.0);
        std::vector<Seen> s = r.k.seen();
        bool found = false;
        for (size_t i = 0; i < s.size(); ++i)
            if (s[i].method == 0x000A && modelType(s[i].body) == 29 && modelIndex(s[i].body) == 0) {
                int u;
                assert(text0(s[i].body, &u) == "250" && u == 0x03);
                found = true;
            }
        assert(found);
    }
    {
        Rig r;
        r.feed(one(8, "RUE", curPos(1400, "1.4", 3)), 0.0);
        std::vector<Seen> s = r.k.seen();
        bool found = false;
        for (size_t i = 0; i < s.size(); ++i)
            if (s[i].method == 0x000A && modelType(s[i].body) == 29 && modelIndex(s[i].body) == 0) {
                int u;
                assert(text0(s[i].body, &u) == "1.4" && u == 0x00);
                found = true;
            }
        assert(found);
    }
    // rerouting blip (status 3 for < 8 s) keeps the arrow; a real end clears it
    {
        Rig r;
        NavMessages on = one(7, "TEST ST", curPos(800, "0.5", 5)), off;
        Bytes s3 = status(3);
        off.store(0x8003, &s3[0], s3.size());
        r.feed(on, 0.0); r.feed(off, 1.0); r.feed(off, 5.0);
        assert(r.core.shown());
        r.feed(on, 6.0); r.feed(off, 7.0); r.feed(off, 16.0);
        assert(!r.core.shown() && hasLog("CLEAR (guidance ended)"));
    }
    // lanes from the start: the 93-frame lane graph, then a position update (the KOMBI re-checks lanes on it); later
    // updates at most once a second and only when the position moved; distance updates carry on as before
    {
        Rig r;
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(320, "0.2", 5)), 0.0);
        std::vector<Seen> s = r.k.seen();
        assert(s.size() == 93 + 1 && countMethod(s, 0x0010) == 2 && s.back().method == 0x0009);
        assert(lastPos(s) == 4132.0);                               // 320 m: clamped into the section (3952 + 180)
        assert(hasLog("SHOW type 7 -> direction 6 | 0.2 mi | road 'TEST ST' | lanes LEFT* STRAIGHT_ON STRAIGHT_ON "
                      "STRAIGHT_ON") && countLog("position:") == 0);   // position sends are quiet unless they fail
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(150, "500", 6)), 0.5);   // < 1 s: no position yet
        s = r.k.seen();
        assert(countMethod(s, 0x0009, 94) == 0 && countMethod(s, 0x000A, 94) == 1);   // the distance update only
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(150, "500", 6)), 1.2);
        s = r.k.seen();
        assert(countMethod(s, 0x0009, 94) == 1 && lastPos(s) == 3952.0 + 150);
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(150, "500", 6)), 2.5);   // not moved: nothing
        assert(r.k.count() == s.size());
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(10, "50", 6)), 3.6);
        s = r.k.seen();
        assert(lastPos(s) == 3962.0);
        for (size_t i = 0; i < s.size(); ++i) assert(methodAllowed(s[i].method));
    }
    // lanes appear on the same maneuver (the phone sends them only near the junction): the graph is resent with the
    // lane row, but not within 3 s of the last graph; they disappear: resent without, and the position feed stops
    {
        Rig r;
        r.feed(one(8, "MAIN ST", curPos(600, "0.4", 5)), 0.0);
        assert(r.k.count() == 97);
        r.feed(oneL(8, "MAIN ST", demoLanes(1), curPos(400, "0.2", 5)), 1.0);   // too soon: only the distance
        assert(r.k.count() == 98);
        r.feed(oneL(8, "MAIN ST", demoLanes(1), curPos(380, "0.2", 5)), 3.5);
        std::vector<Seen> s = r.k.seen();
        assert(s.size() == 98 + 93 + 1 && countMethod(s, 0x0010, 98) == 2 && s.back().method == 0x0009);
        assert(hasLog("LANES type 8 -> direction 7 | 0.2 mi | road 'MAIN ST' | lanes LEFT STRAIGHT_ON STRAIGHT_ON RIGHT*"));
        r.feed(oneL(8, "MAIN ST", demoLanes(1), curPos(100, "0.1", 5)), 5.0);     // same lanes: no new graph
        s = r.k.seen();
        assert(s.size() == 98 + 93 + 1 + 2 && s.back().method == 0x0009);   // the 0.1 mi distance + one position
        r.feed(one(8, "MAIN ST", curPos(150, "500", 6)), 7.0);                    // lanes gone
        s = r.k.seen();
        size_t at = 98 + 93 + 1 + 2;
        assert(s.size() == at + 97);                               // the arrows-only graph (the template's own 97)
        assert(hasLog("LANES type 8 -> direction 7 | 500 ft | road 'MAIN ST' | lanes none"));
        r.feed(one(8, "MAIN ST", curPos(50, "150", 6)), 9.0);
        s = r.k.seen();
        assert(s.size() == at + 97 + 1 && s.back().method == 0x000A);   // a distance update, no position feed
    }
    // a new maneuver with lanes (next turn, reroute) builds its own lane graph; lanes we can't map send none;
    // NBT_KOMBI_NAV_LANES=0 (settings.lanes off) = the arrows-only behaviour, byte for byte
    {
        Rig r;
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(320, "0.2", 5)), 0.0);
        r.feed(oneL(7, "OAK AVE", demoLanes(2), curPos(300, "0.2", 5)), 0.5);   // new maneuver: no rate limit
        std::vector<Seen> s = r.k.seen();
        assert(s.size() == 2 * (93 + 1) && hasLog("SHOW type 7 -> direction 6 | 0.2 mi | road 'OAK AVE' | lanes LEFT "
                                                  "STRAIGHT_ON RIGHT*"));
        std::vector<TLane> bad = demoLanes(3);
        bad[0] = lane(0, true);
        r.feed(oneL(5, "ELM WAY", bad, curPos(300, "0.2", 5)), 1.0);
        s = r.k.seen();
        assert(s.size() == 2 * 94 + 97);                           // the arrows-only graph, no position update
        Settings off = noApproach();
        off.lanes = false;
        Rig o(off), a;
        o.feed(oneL(7, "TEST ST", demoLanes(0), curPos(320, "0.2", 5)), 0.0);
        a.feed(one(7, "TEST ST", curPos(320, "0.2", 5)), 0.0);
        std::vector<Seen> x = o.k.seen(), y = a.k.seen();
        assert(x.size() == 97 && y.size() == 97);
        for (size_t i = 0; i < 97; ++i) assert(x[i].method == y[i].method && x[i].body == y[i].body);
    }
    // a clear or a yield forgets the lane row: no position updates afterwards
    {
        Rig r;
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(320, "0.2", 5)), 0.0);
        r.core.yieldToFactory("iDrive route active");
        size_t n = r.k.count();
        r.core.step(NULL, 5.0);
        assert(r.k.count() == n);
        r.feed(oneL(7, "TEST ST", demoLanes(0), curPos(200, "0.1", 5)), 6.0);   // a new route: full lane graph again
        std::vector<Seen> s = r.k.seen();
        assert(s.size() == n + 94 && s.back().method == 0x0009);
        r.core.clear("test");
        n = r.k.count();
        r.feed(one(7, "OTHER", Bytes()), 20.0);                    // nothing shown, no distance yet: nothing
        assert(r.k.count() == n);
    }
    // KOMBI magic cookies queued while idle are drained before the next request
    {
        Rig r;
        r.k.cookies(20);
        r.feed(one(7, "TEST ST", curPos(800, "0.5", 5)), 0.0);
        usleep(500000);                                             // ~25 cookies queue up
        r.feed(one(7, "TEST ST", curPos(700, "0.4", 5)), 5.0);
        assert(hasLog("distance: 1 frame(s) OK"));
    }
    // the KOMBI drops the connection while idle: one reconnect, the update still goes through
    {
        Rig r;
        r.feed(one(7, "TEST ST", curPos(800, "0.5", 5)), 0.0);
        r.k.dropAll();
        usleep(100000);
        r.feed(one(7, "TEST ST", curPos(700, "0.4", 5)), 5.0);
        assert(hasLog("distance: 1 frame(s) OK") && r.core.stopped() == Core::kRunning);
    }
    // the cancel retries through a blip
    {
        FakeKombi k;
        k.rejectUntil(monoS() + 0.3);
        Graph g;
        KombiClient c("127.0.0.1", k.port());
        assert(c.cancel(g, 3.0, 0.2));
        std::vector<Seen> s = k.seen();
        assert(s.size() > 6);
    }
    // nothing listening = a link failure, not a rejection
    {
        Graph g;
        KombiClient c("127.0.0.1", 9, 500);
        TestLink l(c, g);
        g_log.clear();
        J29Display d(g, l.link);
        Core core(d, noApproach(), &logFn, NULL);
        std::vector<Tick> drive = demoDrive(demoRoute());
        NavView v;
        assert(viewFromMessages(drive[1].m, v));
        core.step(&v, 0.0);
        assert(core.stopped() == Core::kStoppedLink && !core.shown());
    }
    // iDrive route: stop writing without a cancel, exit while yielded sends nothing, then a fresh full graph
    {
        Rig r;
        r.feed(one(7, "TEST ST", curPos(800, "0.5", 5)), 0.0);
        assert(r.k.count() == 97);
        r.core.yieldToFactory("iDrive route active");
        assert(!r.core.shown() && r.k.count() == 97);
        r.core.clear("exit");
        assert(r.k.count() == 97);
        r.feed(one(7, "TEST ST", curPos(700, "0.4", 5)), 3.0);
        assert(r.k.count() == 97 + 97);
    }
    // a factory navigation on the HUD: the yield line names its source
    {
        Rig r;
        r.feed(one(7, "TEST ST", curPos(800, "0.5", 5)), 0.0);
        r.core.yieldToFactory("factory navigation on the HUD");
        assert(hasLog("YIELD (factory navigation on the HUD): stop writing, no cancel") && !r.core.shown());
    }
    // approach by distance: a far maneuver is hidden until within the limit; distance text <= 3 characters
    {
        Settings s;
        s.approach = kApproachDistance;
        s.approach_mi = 2.0;
        s.min_update_s = 0;
        Rig r(s);
        RouteStep far[] = { {7, "FAR ST", 4500, -1}, {8, "NEAR ST", 400, -1}, {5, "NEXT AVE", 5200, -1} };
        std::vector<Tick> drive = demoDrive(std::vector<RouteStep>(far, far + 3), 100.0);
        for (size_t i = 0; i < drive.size(); ++i) r.feed(drive[i].m, drive[i].t);
        std::vector<std::string> shows;
        for (size_t i = 0; i < g_log.size(); ++i)
            if (!strncmp(g_log[i].c_str(), "SHOW ", 5)) shows.push_back(g_log[i]);
        assert(shows.size() == 3);
        assert(shows[0].find("'FAR ST'") != std::string::npos && shows[1].find("'NEAR ST'") != std::string::npos &&
               shows[2].find("'NEXT AVE'") != std::string::npos);
        assert(countLog("APPROACH") == 1 && hasLog("CLEAR (approach)"));
        std::vector<Seen> seen = r.k.seen();
        for (size_t i = 0; i < seen.size(); ++i)
            if (seen[i].method == 0x000A && modelType(seen[i].body) == 29 && modelIndex(seen[i].body) == 0)
                assert(text0(seen[i].body, NULL).size() <= 3);
        // the first frames sent: FAR ST already inside 2 mi
        assert(shows[0].find("| 1.9 mi") != std::string::npos || shows[0].find("| 2.0 mi") != std::string::npos);
    }
    // approach off: the far maneuver shows at once
    {
        Rig r;
        RouteStep far[] = { {7, "FAR ST", 4500, -1} };
        std::vector<Tick> drive = demoDrive(std::vector<RouteStep>(far, far + 1), 100.0);
        r.feed(drive[1].m, 0.0);
        assert(r.core.shown() && countLog("SHOW ") == 1 && countLog("APPROACH") == 0);
    }
    // hysteresis applies to the same maneuver only
    {
        Settings s;
        s.approach = kApproachDistance;
        s.approach_mi = 2.0;
        s.min_update_s = 0;
        Rig r(s);
        int64_t m19 = (int64_t)(1.9 * 1609.344), m21 = (int64_t)(2.1 * 1609.344);
        r.feed(one(7, "X", curPos(m21, "2.1", 5)), 0.0);
        assert(!r.core.shown() && r.k.count() == 0);                  // 2.1 > 2.0, nothing shown yet: hold
        r.feed(one(7, "X", curPos(m19, "1.9", 5)), 1.0);
        assert(r.core.shown());
        r.feed(one(7, "X", curPos(m21, "2.1", 5)), 2.0);              // same maneuver drifting to 2.1 (< 2.3): kept
        assert(r.core.shown());
        r.feed(one(8, "Y", curPos(m21, "2.1", 5)), 3.0);              // a NEW maneuver at 2.1: hidden
        assert(!r.core.shown() && hasLog("CLEAR (approach)"));
    }
    // unknown distance fails open (no approach hold); shown with "-" after the 3 s wait
    {
        Settings s;
        s.approach = kApproachDistance;
        s.approach_mi = 2.0;
        Rig r(s);
        r.feed(one(7, "X", Bytes()), 0.0);
        assert(r.k.count() == 0);
        r.feed(one(7, "X", Bytes()), 3.5);
        assert(r.core.shown() && r.k.count() == 97);
    }
    // iDrive-route watch: backlog ignored, live start, a disable of a route never shown keeps the yield
    {
        FactoryRouteWatch w(0.5);
        w.line("old MARKER RouteGuidanceStarted 20003 1000", 10.0);
        assert(!w.active());
        w.line("live MARKER RouteGuidanceStarted 20003 1000", 11.0);
        assert(w.active());
        w.line("MapViewer: API call --> disable route: routeId 2182", 12.0);
        assert(w.active());
    }
    // car sequence 2026-10-31: START, disable of the OLD preview route 2180, 2182 visible ... cancel = disable 2182
    {
        FactoryRouteWatch w(0.5);
        w.line("backlog", 0.0);
        w.line("pid 229432: MARKER RouteGuidanceStarted", 0.8);
        w.line("pid 299087: MARKER MapViewer: API call --> disable route: routeId 2180", 0.8);
        w.line("pid 299087: MARKER NaviRouteVisibleInMap sourceHandle = 2182", 0.8);
        assert(w.active());
        w.line("pid 299087: MARKER NaviRouteVisibleInMap sourceHandle = 2182", 2.3);
        w.line("pid 229432: MARKER attach EMPTY on guidance viewer:GUIDING LABELS for man id:0", 2.3);
        w.line("pid 299087: MARKER MapViewer: API call --> disable route: routeId 21820", 2.3);   // not 2182
        assert(w.active());
        w.line("pid 299087: MARKER MapViewer: API call --> disable route: routeId 2182", 2.3);
        assert(!w.active());
        w.line("pid 1: MARKER RouteGuidanceStarted", 3.0);
        assert(w.active());
        w.release();                                                  // a new Android Auto route takes over
        assert(!w.active());
    }
    // release() hides the route from active() only; state() follows the log
    {
        using nbt::hudterm::kRouteUnknown; using nbt::hudterm::kRouteNone; using nbt::hudterm::kRouteActive;
        FactoryRouteWatch w(0.5);
        assert(w.state(10.0) == kRouteUnknown);
        w.line("backlog", 10.0);
        assert(w.state(10.4) == kRouteUnknown);
        assert(w.state(10.5) == kRouteNone);
        w.line("MARKER RouteGuidanceStarted", 11.0);
        w.line("MARKER NaviRouteVisibleInMap sourceHandle = 2182", 11.0);
        assert(w.state(11.0) == kRouteActive && w.active());
        w.release();
        assert(!w.active() && w.state(11.5) == kRouteActive);
        w.line("MapViewer: API call --> disable route: routeId 2182", 12.0);
        assert(!w.active() && w.state(12.0) == kRouteNone);
        w.line("MARKER RouteGuidanceStarted", 13.0);
        w.release();
        w.line("MARKER RouteGuidanceStarted", 14.0);
        assert(w.active() && w.state(14.0) == kRouteActive);
        w.restartSettle();
        assert(w.state(15.0) == kRouteUnknown);
    }
    // the daemon runtime end to end: menu flag on, messages in, session end and unticking both clear, exit clears
    {
        FakeKombi k;
        char port[16], dir[] = "/tmp/kombi_nav_testXXXXXX";
        assert(mkdtemp(dir));
        std::string flag = std::string(dir) + "/kombi-nav", manual = std::string(dir) + "/manual",
                    shown = std::string(dir) + "/shown";
        KombiNav::kFlagFile = flag.c_str();
        KombiNav::kManualFile = manual.c_str();
        KombiNav::kShownFile = shown.c_str();
        snprintf(port, sizeof(port), "%u", (unsigned)k.port());
        unsetenv("NBT_KOMBI_NAV");
        setenv("NBT_KOMBI_NAV_HOST", "127.0.0.1", 1);
        setenv("NBT_KOMBI_NAV_PORT", port, 1);
        setenv("NBT_KOMBI_NAV_YIELD", "0", 1);
        setenv("NBT_KOMBI_NAV_APPROACH_MI", "0", 1);
        assert(!KombiNav::settingOn());                                // off by default
        FILE* f = fopen(flag.c_str(), "w");                            // the iDrive checkbox
        assert(f);
        fclose(f);
        assert(KombiNav::settingOn());
        {
            KombiNav nav;
            nav.start();
            Bytes s1 = status(1), st = navState(7, "TEST ST"), cp = curPos(800, "0.5", 5);
            KombiNav::navStatusCallback(0x8003, &s1[0], s1.size(), &nav);
            KombiNav::navStatusCallback(0x8006, &st[0], st.size(), &nav);
            KombiNav::navStatusCallback(0x8007, &cp[0], cp.size(), &nav);
            KombiNav::navStatusCallback(0x8001, &s1[0], s1.size(), &nav);    // a message kombi_nav doesn't use
            waitCount(k, 97);
            assert(k.count() == 97 && access(shown.c_str(), F_OK) == 0);   // marker while an arrow may be up
            Bytes cp2 = curPos(700, "0.4", 5);
            KombiNav::navStatusCallback(0x8007, &cp2[0], cp2.size(), &nav);
            waitCount(k, 98);
            assert(k.count() == 98);
            nav.onSessionEnded();                                          // phone gone: cleared at once
            waitCount(k, 104);
            usleep(400000);
            assert(k.count() == 104 && access(shown.c_str(), F_OK) != 0);
            KombiNav::navStatusCallback(0x8003, &s1[0], s1.size(), &nav);  // next session, new route
            KombiNav::navStatusCallback(0x8006, &st[0], st.size(), &nav);
            KombiNav::navStatusCallback(0x8007, &cp[0], cp.size(), &nav);
            waitCount(k, 104 + 97);
            assert(k.count() == 104 + 97);
            unlink(flag.c_str());                                          // unticked: cleared within ~1 s
            waitCount(k, 104 + 97 + 6, 3.0);
            assert(k.count() == 104 + 97 + 6);
            nav.stop();                                                    // nothing up: no cancel at exit
            assert(k.count() == 104 + 97 + 6);
        }
        size_t base = 104 + 97 + 6;
        f = fopen(manual.c_str(), "w");                                    // the hand-made flag counts too
        assert(f);
        fclose(f);
        {
            KombiNav nav2;                                                 // exit with an arrow up: cancelled
            nav2.start();
            Bytes s1 = status(1), st = navState(8, "MAIN ST"), cp = curPos(300, "0.2", 5);
            KombiNav::navStatusCallback(0x8003, &s1[0], s1.size(), &nav2);
            KombiNav::navStatusCallback(0x8006, &st[0], st.size(), &nav2);
            KombiNav::navStatusCallback(0x8007, &cp[0], cp.size(), &nav2);
            waitCount(k, base + 97);
            nav2.stop();
            assert(k.count() == base + 97 + 6 && access(shown.c_str(), F_OK) != 0);
        }
        base += 97 + 6;
        f = fopen(shown.c_str(), "w");                                     // marker left by a killed run
        assert(f);
        fclose(f);
        unlink(manual.c_str());
        {
            KombiNav nav3;                                                 // start: one cancel, marker removed
            nav3.start();
            waitCount(k, base + 6);
            nav3.stop();
            assert(k.count() == base + 6 && access(shown.c_str(), F_OK) != 0);
        }
        std::vector<Seen> s = k.seen();
        for (size_t i = 0; i < s.size(); ++i) assert(methodAllowed(s[i].method));
        rmdir(dir);
    }
    yieldThroughChild(0, KombiNav::kWatchPosixSpawn);                       // the normal path
    yieldThroughChild(1u << KombiNav::kWatchPosixSpawn,                      // posix_spawn refused (car 2026-11-01)
#ifdef __QNX__
                      KombiNav::kWatchQnxSpawn);
#else
                      KombiNav::kWatchPopen);                                // no QNX spawn() on a host: popen
#endif
    yieldThroughChild((1u << KombiNav::kWatchPosixSpawn) | (1u << KombiNav::kWatchQnxSpawn), KombiNav::kWatchPopen);
    yieldThroughChild(7u, -1);                                               // nothing starts: no yield, AA carries on
    testTimeApproach(kApproachTime);
    testTimeApproach(kApproachIdrive);
    testRenewedStep();
    testDepart();
    testJ29Idle();
    testApproachFromEnv();
    printf("test_kombi_nav OK\n");
    return 0;
}
