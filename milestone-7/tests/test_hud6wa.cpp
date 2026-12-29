// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the 6WA cluster driver (cluster/hud6wa_display.hpp) and what it draws.
//   - shapes: every Android Auto maneuver type and roundabout exit gives items of 1..99 points that stay inside the
//     design square without clamping and inside the profile's box on the cluster; left and right mirror exactly
//   - texts: the street, distance and unit filter (cluster/hudterm.hpp toClusterText)
//   - batches: the exact calls for a maneuver, the next one, a distance and a clear, against a fake transport
//   - the driver's answers to the transport's states (failed, offline, factory navigation, lost work), shadow mode
//   - the guidance state machine (cluster/nav_core.hpp Core) driving the driver
//   - KombiNav with NBT_CLUSTER=6wa on a MOST client over the fake DsiClient: shadow mode sends nothing, live mode
//     sends to 82/00
// Every road name and distance here is invented.
#include "cluster/nav_core.hpp"
#include "cluster/hud_bmw.hpp"
#include "cluster/mapbox_hud.hpp"
#include "cluster/hudterm_ring.hpp"
#include "cluster/hud_ring60.hpp"
#include "cluster/hud_roundabout_exit.hpp"
#include "cluster/hud_unified.hpp"
#include "fake_dsi_client.hpp"
#include "kombi_nav_test_util.hpp"
#include <algorithm>
#include <utility>
#include <map>
#include <math.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

using namespace nbt;
using namespace nbt::hudterm;
using nbt::kombinav::ClusterDisplay;

using nbt::kombinav::Hud6waDisplay;
using nbt::kombinav::HudTexts;
using nbt::kombinav::KombiNav;
using nbt::kombinav::NavView;
using nbt::kombinav::Settings;

// ---- a fake transport ---------------------------------------------------------------------------------------------

struct FakePort : public Port {
    Status st;
    uint32_t ep;
    SubmitResult result;
    bool idle;
    bool wait;               // a batch waits behind the one in progress
    int waitSlot;            // ... of this slot only (-1: any)
    int refuseIn;            // > 0: that many submits on, the batch is refused (nothing of it sent)
    int resets;
    Status afterReset;
    std::vector<Batch> batches;
    int mw, mh;              // the picture buffer's size once "measured" (ImageGetSize); 0 = no answer
    bool sizing;             // a measurement is due or awaited
    bool lanes;              // the terminal's Config raises the batch cap for the lane layer (as nav_core does)
    bool claimable;          // claim() takes the HUD from the navigation we yield to
    int claims;
    uint32_t refusals;       // TextareaSetText calls the "cluster" refused (a glyph its font lacks)
    uint16_t refusedHandle;
    const HudProfile& profile;
    explicit FakePort(const HudProfile& p = k6wa) : st(kReady), ep(0), result(kQueued), idle(true), wait(false),
                 waitSlot(-1), refuseIn(0), resets(0), afterReset(kReady), mw(0), mh(0), sizing(false), lanes(false),
                 claimable(false), claims(0), refusals(0), refusedHandle(0), profile(p) {}
    SubmitResult submit(const Batch& b) {
        if (st != kReady) return kNotReady;
        for (size_t i = 0; i < b.calls.size(); ++i) assert(callOk(b.calls[i], handlesOf(profile)));
        assert(b.calls.size() <= batchCap(profile, lanes));   // what nav_core puts in Config::maxBatch per terminal
        if (refuseIn > 0 && --refuseIn == 0) return kRefused;
        batches.push_back(b);
        return result;
    }
    Status status() const { return st; }
    uint32_t epoch() const { return ep; }
    bool waiting(int slot) const { return wait && (waitSlot < 0 || waitSlot == slot); }
    void reset() { ++resets; if (st == kFailed) st = afterReset; }
    bool waitIdle(uint32_t) { return st == kReady && idle; }
    bool measuredSize(int& w, int& h) const { if (!mw) return false; w = mw; h = mh; return true; }
    bool measuring() const { return sizing; }
    bool claim() { ++claims; if (st == kNavActive && claimable) st = kReady; return st == kReady; }
    uint32_t textRefusals(uint16_t* h) const { if (h) *h = refusedHandle; return refusals; }
};

static std::vector<std::string> g_log;
static void logFn(const char* line, void*) {
    g_log.push_back(line);
    printf("  | %s\n", line);
}
static bool logged(const char* part) {
    for (size_t i = 0; i < g_log.size(); ++i)
        if (strstr(g_log[i].c_str(), part)) return true;
    return false;
}

static NavView view(int type, const char* road, const char* dist, int unit, int64_t m) {
    NavView v;
    v.aa_type = type;
    v.road = road;
    v.dist_text = dist;
    v.aa_unit = unit;
    v.has_step_m = m >= 0;
    v.step_m = m;
    return v;
}

// The arrow alone, as before junction views: the tests of the arrow's batches use it.
static Settings arrows() {
    Settings s;
    s.junction = false;
    return s;
}

static std::string text(const Call& c) { return decodeText(&c.payload[0], c.payload.size()); }

// ---- shapes ---------------------------------------------------------------------------------------------------------

static long area2(const std::vector<Point>& p) {
    long a = 0;
    for (size_t i = 0; i < p.size(); ++i) {
        const Point& q = p[i];
        const Point& r = p[(i + 1) % p.size()];
        a += (long)q.x * r.y - (long)r.x * q.y;
    }
    return a < 0 ? -a : a;
}

static void checkShape(const ShapeSpec& s, const char* what) {
    Shape d, f;
    drawShape(s, d);
    assert(!d.empty() && d.size() <= 5);
    fitShape(d, k6wa.glyph, f);
    assert(f.size() == d.size());
    for (size_t i = 0; i < d.size(); ++i) {
        assert(d[i].type == kPolygon);
        assert(d[i].pts.size() >= 3 && d[i].pts.size() <= (size_t)kMaxPoints);
        assert(area2(d[i].pts) > 0);
        for (size_t k = 0; k < d[i].pts.size(); ++k) {
            const Point& p = d[i].pts[k];
            if (p.x < 0 || p.x > kDesign || p.y < 0 || p.y > kDesign) {
                printf("%s: item %u point %u at %d,%d outside the design square\n", what, (unsigned)i, (unsigned)k,
                       p.x, p.y);
                assert(false);
            }
            const Point& q = f[i].pts[k];
            assert(q.x >= k6wa.glyph.x0 && q.x <= k6wa.glyph.x1 && q.y >= k6wa.glyph.y0 && q.y <= k6wa.glyph.y1);
            assert(q.x >= k6wa.canvas.x0 && q.x <= k6wa.canvas.x1 && q.y >= k6wa.canvas.y0 && q.y <= k6wa.canvas.y1);
        }
        std::vector<uint8_t> pl = addPolygon(5, (uint16_t)i, f[i].type, f[i].pts);
        assert(payloadShapeOk(kAddPolygon, pl));
    }
}

static void testShapesInside() {
    for (int t = 0; t <= 60; ++t) {
        char what[32];
        snprintf(what, sizeof(what), "type %d", t);
        checkShape(shapeFor(t, false, 0), what);
        checkShape(shapeFor(t, true, 90), what);
    }
    for (int a = 1; a <= 360; ++a) {
        char what[48];
        snprintf(what, sizeof(what), "roundabout exit %d", a);
        checkShape(shapeFor(34, true, a), what);       // anticlockwise
        checkShape(shapeFor(33, true, a), what);       // clockwise
    }
    for (int a = -180; a <= 180; ++a) {
        ShapeSpec s;
        s.angle = a;
        checkShape(s, "arrow sweep");
        s.stub = -a / 2;
        checkShape(s, "arrow with stub sweep");
    }
}

static void testShapeFamilies() {
    assert(describeSpec(shapeFor(36, false, 0)) == "arrow +0");
    assert(describeSpec(shapeFor(7, false, 0)) == "arrow -90");
    assert(describeSpec(shapeFor(8, false, 0)) == "arrow +90");
    assert(describeSpec(shapeFor(5, false, 0)) == "arrow -45");
    assert(describeSpec(shapeFor(10, false, 0)) == "arrow +135");
    assert(describeSpec(shapeFor(11, false, 0)) == "u-turn left");
    assert(describeSpec(shapeFor(12, false, 0)) == "u-turn right");
    assert(describeSpec(shapeFor(24, false, 0)) == "arrow +45 stub -20");
    assert(describeSpec(shapeFor(25, false, 0)) == "arrow -40 stub +40");
    for (int t = 39; t <= 42; ++t) assert(describeSpec(shapeFor(t, false, 0)) == "flag");
    assert(describeSpec(shapeFor(34, false, 0)) == "roundabout ccw exit unknown");   // no angle: no invented exit
    assert(describeSpec(shapeFor(34, true, 90)) == "roundabout ccw exit 90");
    assert(describeSpec(shapeFor(33, true, 270)) == "roundabout cw exit 270");
    assert(describeSpec(shapeFor(34, true, 400)) == "roundabout ccw exit unknown");  // out of range: unknown
    assert(describeSpec(shapeFor(0, false, 0)) == "arrow +0");                    // unknown: straight on
}

// Left and right are mirror images in the design square: x -> 1000 - x.
static void testMirror() {
    int pairs[][2] = { {5, 6}, {7, 8}, {9, 10}, {11, 12}, {23, 24}, {25, 26}, {27, 28} };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); ++i) {
        Shape l, r;
        drawShape(shapeFor(pairs[i][0], false, 0), l);
        drawShape(shapeFor(pairs[i][1], false, 0), r);
        assert(l.size() == r.size());
        for (size_t k = 0; k < l.size(); ++k) {
            assert(l[k].pts.size() == r[k].pts.size());
            for (size_t j = 0; j < l[k].pts.size(); ++j) {
                // Mirrored polygons run the other way round, so compare as point sets.
                bool found = false;
                for (size_t m = 0; m < r[k].pts.size() && !found; ++m)
                    found = r[k].pts[m].x == kDesign - l[k].pts[j].x && r[k].pts[m].y == l[k].pts[j].y;
                assert(found);
            }
        }
    }
}

// The roundabout's exit arrow (the last item) points where the direction of travel says.
static void testRoundaboutExit() {
    struct { int type, angle; int dx, dy; } c[] = {
        {34, 90, 1, 0}, {34, 180, 0, -1}, {34, 270, -1, 0},     // anticlockwise (right-hand traffic)
        {33, 90, -1, 0}, {33, 180, 0, -1}, {33, 270, 1, 0},     // clockwise (left-hand traffic)
    };
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); ++i) {
        Shape s;
        drawShape(shapeFor(c[i].type, true, c[i].angle), s);
        const Point& tip = s.back().pts[3];
        int dx = tip.x - 500, dy = tip.y - 420;
        if (c[i].dx) assert(dx * c[i].dx > 300 && dy > -20 && dy < 20);
        else assert(dy * c[i].dy > 300 && dx > -20 && dx < 20);
    }
}

// ---- texts ----------------------------------------------------------------------------------------------------------

static void testTexts() {
    assert(toClusterText("Testroad Alpha", "-./", 32, false) == "Testroad Alpha");
    assert(toClusterText("Pr\xc3\xbc" "fweg \xc3\x84rger \xe2\x86\x92 Nirgendwo", "-./", 32, false) ==
           "Pruefweg Aerger Nirgendwo");
    assert(toClusterText("Gro\xc3\x9fweg Beta", "-./", 32, false) == "Grossweg Beta");
    assert(toClusterText("Caf\xc3\xa9 Lane, Sample", "-./", 32, false) == "Cafe Lane Sample");   // comma -> space
    assert(toClusterText("  Sample-Lane  St. 4/5 & Co ", "-./", 32, false) == "Sample-Lane St. 4/5 Co");
    assert(toClusterText("\xc5\x83\xc4\x85\xc5\xba\xc4\x99 Test", "", 32, false) == "Naze Test");   // invented
    assert(toClusterText("Emoji \xf0\x9f\x9a\x97 Way", "", 32, false) == "Emoji Way");
    assert(toClusterText("Bad \xff\xfe bytes", "", 32, false) == "Bad bytes");
    assert(toClusterText("Testroad Alpha Testroad Beta Testroad Gamma", "", 32, false) ==
           "Testroad Alpha Testroad Beta Tes");
    assert(toClusterText("Testroad Alpha Testroad Beta Tes ", "", 32, false).size() <= 32);
    assert(toClusterText("1,2", ".", 8, true) == "1.2");
    assert(toClusterText("0.3", ".", 8, true) == "0.3");
    // Cyrillic street names (NBT_HUD_CYRILLIC): blanked by default, kept verbatim with the opt-in (re-encoded to UTF-8,
    // then to UTF-16BE in setText). "\xd0\xa2\xd0\xb2\xd0\xb5\xd1\x80" is the UTF-8 for "Твер".
    assert(toClusterText("\xd0\xa2\xd0\xb2\xd0\xb5\xd1\x80", "", 32, false) == "");
    assert(toClusterText("\xd0\xa2\xd0\xb2\xd0\xb5\xd1\x80", "", 32, false, true) == "\xd0\xa2\xd0\xb2\xd0\xb5\xd1\x80");
    assert(toClusterText("\xd0\xa2\xd0\xb2\xd0\xb5\xd1\x80", "", 32, false, kTextAll) == "\xd0\xa2\xd0\xb2\xd0\xb5\xd1\x80");

    // Every script with no ASCII form (kTextAll, the 6WA default). "\xed\x85\x8c\xed\x97\xa4\xeb\x9e\x80\xeb\xa1\x9c" is
    // the UTF-8 for the Hangul street name "Teheran-ro".
    const std::string teheran = "\xed\x85\x8c\xed\x97\xa4\xeb\x9e\x80\xeb\xa1\x9c";
    assert(toClusterText(teheran + " 123", "-./", 32, false) == "123");                 // the old filter: digits only
    assert(toClusterText(teheran + " 123", "-./", 32, false, kTextCyrillic) == "123");
    assert(toClusterText(teheran + " 123", "-./", 32, false, kTextAll) == teheran + " 123");
    assert(toClusterText("\xec\x84\x9c\xec\x9a\xb8 \xe2\x86\x92 \xeb\xb6\x80\xec\x82\xb0", "", 32, false, kTextAll) ==
           "\xec\x84\x9c\xec\x9a\xb8 \xeb\xb6\x80\xec\x82\xb0");                          // arrow (U+2192) -> space
    assert(toClusterText("\xe5\x8c\x97\xe4\xba\xac\xe3\x80\x81\xe8\xb7\xaf", "", 32, false, kTextAll) ==
           "\xe5\x8c\x97\xe4\xba\xac \xe8\xb7\xaf");                                      // CJK, ideographic comma
    assert(toClusterText("\xef\xbc\x91\xef\xbc\x92\xef\xbc\xa1", "", 32, false) == "12A");   // fullwidth -> ASCII
    assert(toClusterText("\xce\x91\xce\xb8\xce\xae\xce\xbd\xce\xb1", "", 32, false, kTextAll) ==
           "\xce\x91\xce\xb8\xce\xae\xce\xbd\xce\xb1");                                   // Greek "Athina"
    assert(toClusterText("\xd7\xaa\xd7\x9c Aviv", "", 32, false, kTextAll) == "Aviv");    // Hebrew (RTL) left out
    assert(toClusterText("Emoji \xf0\x9f\x9a\x97 Way", "", 32, false, kTextAll) == "Emoji Way");
    assert(toClusterText("Gro\xc3\x9fweg", "", 32, false, kTextAll) == "Grossweg");      // Latin: still its ASCII form
    // cut by code points: 33 Hangul syllables (99 bytes) -> 32 syllables (96 bytes)
    std::string hangul33;
    for (int i = 0; i < 33; ++i) hangul33 += "\xea\xb0\x80";                             // U+AC00
    assert(toClusterText(hangul33, "", 32, false, kTextAll).size() == 96);
    assert(toClusterText(hangul33, "", 5, false, kTextAll) == "\xea\xb0\x80\xea\xb0\x80\xea\xb0\x80\xea\xb0\x80\xea\xb0\x80");
    // what reaches the cluster: UTF-16BE
    assert(setText(2, teheran.c_str()).size() == 3 + 2 * 4 + 2);
    std::vector<uint8_t> ga = setText(2, "\xea\xb0\x80");
    const uint8_t gaWant[] = { 0x00, 0x02, 0x00, 0xAC, 0x00, 0x00, 0x00 };
    assert(ga.size() == sizeof(gaWant) && memcmp(&ga[0], gaWant, sizeof(gaWant)) == 0);
    HudTexts k = kombinav::hudTexts(view(7, (teheran + " 123").c_str(), "300", 1, 300), k6wa, kTextAll);
    assert(k.street == teheran + " 123" && k.distance == "300" && k.unit == "m");
    k = kombinav::hudTexts(view(7, (teheran + " 123").c_str(), "300", 1, 300), k6wa, kTextLatin);
    assert(k.street == "123");

    HudTexts t = kombinav::hudTexts(view(7, "Sample Lane Beta", "1,2", 3, 1200), k6wa);
    assert(t.street == "Sample Lane Beta" && t.distance == "1.2" && t.unit == "km");
    t = kombinav::hudTexts(view(7, " ", "-", 1, -1), k6wa);
    assert(t.street.empty() && t.distance.empty() && t.unit.empty());
    t = kombinav::hudTexts(view(7, "Testroad", "300", 0, 300), k6wa);
    assert(t.distance == "300" && t.unit.empty());
    const char* units[] = { "", "m", "km", "km", "mi", "mi", "ft", "yd", "" };
    for (int u = 0; u <= 8; ++u) assert(strcmp(kombinav::hudUnitText(u), units[u]) == 0);
}

// ---- batches --------------------------------------------------------------------------------------------------------

static void expectCall(const Call& c, uint16_t fkt, uint16_t h) {
    if (c.fkt != fkt || c.handle() != h) {
        printf("expected %03X h%u, got %s\n", fkt, h, describeCall(c).c_str());
        assert(false);
    }
}

// The street text the batch writes, or "?" when it writes none.
static std::string streetSent(const Batch& b, uint16_t street) {
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kTextareaSetText && b.calls[i].handle() == street) {
            const std::vector<uint8_t>& p = b.calls[i].payload;
            std::string s;                                // UTF-16BE back to UTF-8 (BMP)
            for (size_t k = 3; k + 1 < p.size(); k += 2) {
                uint32_t cp = (uint32_t)((p[k] << 8) | p[k + 1]);
                if (!cp) break;
                if (cp < 0x80) s += (char)cp;
                else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
                else {
                    s += (char)(0xE0 | (cp >> 12));
                    s += (char)(0x80 | ((cp >> 6) & 0x3F));
                    s += (char)(0x80 | (cp & 0x3F));
                }
            }
            return s;
        }
    return "?";
}

// Every script by default; once the cluster refuses a street text with non-Latin letters (its font lacks them), the
// texts go back to Latin letters and the maneuver is drawn again with them.
static void testUnicodeFallback() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    assert(d.textScripts() == kTextAll);
    const std::string teheran = "\xed\x85\x8c\xed\x97\xa4\xeb\x9e\x80\xeb\xa1\x9c 123";
    NavView v = view(8, teheran.c_str(), "300", 1, 300);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
    assert(streetSent(port.batches[0], k6wa.street) == teheran);

    port.refusals = 1;                                    // a distance text refused: not the font's letters
    port.refusedHandle = k6wa.distance;
    assert(d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk);
    assert(d.textScripts() == kTextAll && streetSent(port.batches.back(), k6wa.street) == teheran);

    port.refusals = 2;                                    // the street text refused: Latin letters from now on
    port.refusedHandle = k6wa.street;
    assert(d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
    assert(d.textScripts() == kTextLatin && logged("Latin letters only from now on"));
    assert(streetSent(port.batches.back(), k6wa.street) == "123");
    assert(d.idleText("\xea\xb0\x80 Song") == "Song");
}

static void testShowBatches() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    assert(strcmp(d.name(), "6wa") == 0 && !d.sentAny() && d.visibleBuffer() == 6);

    NavView v = view(8, "Testroad Alpha", "300", 1, 300);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && d.sentAny() && d.visibleBuffer() == 5);
    const Batch& b = port.batches[0];
    assert(b.full && b.label == "maneuver");
    Shape s;
    drawShape(shapeFor(8, false, 0), s);
    size_t n = s.size(), i = 0;
    assert(b.calls.size() == 2 + n + 2 + 3 + 3 + 1);
    expectCall(b.calls[i++], kRemoveAllItems, 5);
    expectCall(b.calls[i], kSetFillColor, 5);
    assert(b.calls[i++].payload[2] == 4);
    for (size_t k = 0; k < n; ++k, ++i) {
        expectCall(b.calls[i], kAddPolygon, 5);
        assert(rdBe16(&b.calls[i].payload[2]) == k);
    }
    expectCall(b.calls[i], kSwitchVisibility, 6);
    assert(rdBe16(&b.calls[i++].payload[2]) == 5);
    expectCall(b.calls[i++], kRemoveAllItems, 6);
    for (uint16_t h = 2; h <= 4; ++h) {
        expectCall(b.calls[i], kSetVisibility, h);
        assert(b.calls[i++].payload[2] == 1);
    }
    expectCall(b.calls[i], kTextareaSetText, 2);
    assert(text(b.calls[i++]) == "Testroad Alpha");
    expectCall(b.calls[i], kTextareaSetText, 3);
    assert(text(b.calls[i++]) == "300");
    expectCall(b.calls[i], kTextareaSetText, 4);
    assert(text(b.calls[i++]) == "m");
    expectCall(b.calls[i], kSetVisibility, 1);
    assert(b.calls[i++].payload[2] == 1);
    assert(i == b.calls.size());
    assert(logged("SHOW type 8 -> arrow +90 | '300' 'm' | road 'Testroad Alpha' -> 'Testroad Alpha'"));

    // The next maneuver: into the other buffer, the texts already on.
    NavView v2 = view(7, "Sample Lane Beta", "0.2", 5, 320);
    assert(d.showManeuver(v2, 1, true, false) == ClusterDisplay::kOk);
    const Batch& b2 = port.batches[1];
    drawShape(shapeFor(7, false, 0), s);
    assert(b2.calls.size() == 2 + s.size() + 2 + 3 + 1 && d.visibleBuffer() == 6);
    expectCall(b2.calls[0], kRemoveAllItems, 6);
    expectCall(b2.calls[1], kSetFillColor, 6);
    expectCall(b2.calls[2 + s.size()], kSwitchVisibility, 5);
    assert(rdBe16(&b2.calls[2 + s.size()].payload[2]) == 6);
    expectCall(b2.calls[3 + s.size()], kRemoveAllItems, 5);
    assert(text(b2.calls[4 + s.size()]) == "Sample Lane Beta");
    assert(text(b2.calls[5 + s.size()]) == "0.2" && text(b2.calls[6 + s.size()]) == "mi");

    // Distances: only what changed, as a partial batch.
    NavView v3 = v2;
    v3.dist_text = "0.1";
    assert(d.updateDistance(v3, 2) == ClusterDisplay::kOk);
    assert(port.batches.size() == 3 && !port.batches[2].full && port.batches[2].calls.size() == 1);
    expectCall(port.batches[2].calls[0], kTextareaSetText, 3);
    assert(text(port.batches[2].calls[0]) == "0.1");
    NavView v4 = v2;
    v4.dist_text = "500";
    v4.aa_unit = 6;
    assert(d.updateDistance(v4, 3) == ClusterDisplay::kOk);
    assert(port.batches[3].calls.size() == 2 && text(port.batches[3].calls[1]) == "ft");
    assert(d.updateDistance(v4, 4) == ClusterDisplay::kOk && port.batches.size() == 4);   // nothing new
    assert(logged("DIST '500' 'ft'"));

    // Every maneuver type's batch keeps the limits (FakePort::submit checks each call and the length).
    for (int t = 0; t <= 60; ++t) assert(d.showManeuver(view(t, "Testroad", "1", 2, 1000), 5, true, false) == 0);
}

static void testF30Profile() {
    HudProfile p = k6waF30;
    assert(p.frame == 1 && p.street == 2 && p.distance == 3 && p.unit == 4);
    assert(p.bufA == 5 && p.bufB == 6 && !p.singlePicture && p.panelBeforeText);
    assert(!p.distanceBar && !p.routeA && !p.laneA);
    fitMeasured(126, 77, p);
    assert(p.canvas.x1 == 125 && p.canvas.y1 == 76 && p.glyph.x1 == 82 && p.glyph.y1 == 68);
    fitMeasured(176, 126, p);
    assert(p.canvas.x1 == 175 && p.canvas.y1 == 125 && p.glyph.x1 == 115 && p.glyph.y1 == 111);
    FakePort port(k6waF30);
    Hud6waDisplay display(port, k6waF30, false);
    display.setSettings(arrows());
    NavView turn = view(8, "Example", "100", 1, 100);
    assert(display.showManeuver(turn, 0, true, true) == ClusterDisplay::kOk);
    assert(display.showManeuver(turn, 1, true, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 2);
    for (unsigned i = 0; i < 2; ++i) {
        bool swapped = false;
        for (size_t j = 0; j < port.batches[i].calls.size(); ++j) {
            const Call& c = port.batches[i].calls[j];
            if (c.fkt == kSwitchVisibility) swapped = c.payload == switchVisibility(i ? 5 : 6, i ? 6 : 5);
        }
        assert(swapped);
    }
}

static void testLineWidth() {
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    Picture pic;
    Item a;
    a.colour = 4;
    a.poly = shapes::bar(50, 50, 0, 10, 4);
    assert(a.width == kNoWidth);
    pic.push_back(a);

    Item b;
    b.colour = 4;
    b.width = 11;
    b.poly.type = kPolyline;
    b.poly.pts.push_back(shapes::pt(60, 52));
    b.poly.pts.push_back(shapes::pt(60, 71));
    pic.push_back(b);

    Item c = b;
    c.poly.pts[0] = shapes::pt(77, 35);
    c.poly.pts[1] = shapes::pt(82, 35);
    pic.push_back(c);

    Item e = b;
    e.width = 7;
    pic.push_back(e);

    Batch batch = d.pictureBatch("width", pic, HudTexts(), false);
    // Calls after RemoveAllItems(5) and before SwitchVisibility(6, 5):
    // SetFillColor 4, AddPolygon #0, SetLineWidth 11, AddPolygon #1, AddPolygon #2, SetLineWidth 7, AddPolygon #3.
    size_t i = 0;
    expectCall(batch.calls[i++], kRemoveAllItems, 5);
    expectCall(batch.calls[i], kSetFillColor, 5);
    assert(batch.calls[i++].payload[2] == 4);
    expectCall(batch.calls[i++], kAddPolygon, 5);
    expectCall(batch.calls[i], kSetLineWidth, 5);
    assert(batch.calls[i++].payload[2] == 11);
    expectCall(batch.calls[i++], kAddPolygon, 5);
    expectCall(batch.calls[i++], kAddPolygon, 5);
    expectCall(batch.calls[i], kSetLineWidth, 5);
    assert(batch.calls[i++].payload[2] == 7);
    expectCall(batch.calls[i++], kAddPolygon, 5);
    expectCall(batch.calls[i++], kSwitchVisibility, 6);

    // Without widths, no SetLineWidth is emitted.
    Picture plain;
    plain.push_back(a);
    plain.push_back(a);
    Batch bp = d.pictureBatch("plain", plain, HudTexts(), false);
    for (size_t k = 0; k < bp.calls.size(); ++k) assert(bp.calls[k].fkt != kSetLineWidth);
    assert(bp.calls.size() == 1 + 1 + 2 + 2 + 3 + 3 + 1);
}

static void testF15Batches() {
    assert(k6wa.glyph.x0 == 70 && !k6wa.singlePicture);
    assert(k6waF15.bufA == 4 && k6waF15.bufB == 5 && k6waF15.singlePicture);
    assert(k6waF15.street == 0x0C && k6waF15.distance == 0x10 && k6waF15.unit == 0x0D);
    assert(k6waF15.glyph.x0 == 35 && k6waF15.glyph.y0 == 20 &&
           k6waF15.glyph.x1 == 136 && k6waF15.glyph.y1 == 110 && k6waF15.fill == 4);
    assert(!k6waF15.routeA && !k6waF15.laneA);
    // The F30-specific 176x126 calibration must not move the F15's already verified box.
    HudProfile fitted = k6waF15;
    fitMeasured(0, 0, fitted);
    assert(fitted.canvas.x0 == 35 && fitted.glyph.x1 == 136);
    fitMeasured(176, 126, fitted);
    assert(fitted.canvas.x1 == 175 && fitted.glyph.x0 == 35 && fitted.glyph.y1 == 110);
    fitMeasured(126, 77, fitted);
    assert(fitted.canvas.x1 == 125 && fitted.glyph.x1 < 126 && fitted.glyph.y1 < 77);
    FakePort port(k6waF15);
    Hud6waDisplay display(port, k6waF15, false);
    Settings settings = arrows();
    settings.hud_bar = true;
    display.setSettings(settings);
    NavView v = view(8, "Testroad Alpha", "300", 1, 300);
    assert(display.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(display.showManeuver(v, 1, true, true) == ClusterDisplay::kOk);
    assert(port.batches.size() == 2 && display.visibleBuffer() == 5);
    for (size_t n = 0; n < port.batches.size(); ++n) {
        bool panel = false, polygon = false, text = false, bar = false;
        const Batch& batch = port.batches[n];
        for (size_t i = 0; i < batch.calls.size(); ++i) {
            const Call& call = batch.calls[i];
            if (call.fkt == kSetVisibility && call.handle() == 1) panel = call.payload[2] == 1;
            if (call.fkt == kAddPolygon) {
                polygon = true;
                assert(call.handle() == 5);
            }
            if (call.fkt == kTextareaSetText) {
                assert(panel && (text || call.afterReplies));
                text = true;
            }
            assert(call.fkt != kSwitchVisibility);
            if (call.fkt == kPotentiometerSetValue) {
                bar = true;
                assert(call.handle() == 0x13 && call.payload[5] == 255 && call.payload[6] == 2);
            }
        }
        assert(panel && polygon && text && bar);
    }
    v.step_m = 150;
    assert(display.updateDistance(v, 2) == ClusterDisplay::kOk);
    assert(port.batches.back().calls.size() == 1);
    assert(port.batches.back().calls[0].fkt == kPotentiometerSetValue && port.batches.back().calls[0].payload[5] == 128);
    assert(display.clear(NULL));
    const Batch& clear = port.batches.back();
    assert(clear.calls.size() == 6);
    const uint16_t hide[] = {0x13, 0x0C, 0x10, 0x0D, 1};
    expectCall(clear.calls[0], kRemoveAllItems, 5);
    for (size_t i = 0; i < sizeof(hide) / sizeof(hide[0]); ++i) {
        expectCall(clear.calls[i + 1], kSetVisibility, hide[i]);
        assert(clear.calls[i + 1].payload[2] == 0);
    }
    assert(clear.calls.back().afterReplies);
}

// Every 6WA profile shows the route's own departure at 0 m (#275, #347): a route started while parked draws the
// straight arrow at once, instead of leaving the cluster/HUD dark until the first real turn, as the factory navigation
// draws its first turn at route start. createDisplay() takes the flag from the profile.
static void testProfileDeparture() {
    assert(k6wa.departure && k6waF15.departure && k6waF30.departure);
    FakePort port(k6wa);
    Hud6waDisplay display(port, k6wa, false);
    Settings settings = arrows();
    settings.show_departure = k6wa.departure;      // as createDisplay() sets it from the profile
    nbt::kombinav::Core core(display, settings);
    NavView departure = view(1, "", "0", 1, 0);    // TYPE_DEPART at 0 m, what Maps sends at route start
    core.step(&departure, 0);
    assert(core.shown() && port.batches.size() == 1 && port.batches.back().label == "maneuver");
    puts("  6WA: the profile shows the 0 m departure, so a route started while parked is not silent");
}

static void testF15RouteRestart() {
    FakePort port(k6waF15);
    Hud6waDisplay display(port, k6waF15, false);
    Settings settings = arrows();
    settings.show_departure = true;
    settings.clear_route_end = true;
    nbt::kombinav::Core core(display, settings);
    NavView departure = view(1, "", "0", 1, 0);
    core.step(&departure, 0);
    core.step(&departure, 10);
    assert(core.shown() && port.batches.size() == 1);
    core.step(NULL, 11, "guidance ended", true);
    assert(!core.shown() && port.batches.back().label == "clear");
    core.idle("Song one", 11.2);
    assert(core.idleShown() && port.batches.back().label == "media");
    expectCall(port.batches.back().calls[0], kRemoveAllItems, 5);
    core.idle("", 11.3);                        // between tracks, the phone can briefly report nothing playing
    assert(!core.idleShown() && port.batches.back().label == "clear");
    core.idle("Song two", 11.4);
    assert(core.idleShown() && port.batches.back().label == "media");
    core.idle("Song three", 11.5);
    const Batch& title = port.batches.back();
    assert(title.label == "media-text" && title.calls.size() == 3);
    expectCall(title.calls[0], kSetVisibility, 1);
    expectCall(title.calls[1], kSetVisibility, 0x0C);
    expectCall(title.calls[2], kTextareaSetText, 0x0C);
    assert(title.calls[2].afterReplies && title.calls[2].allowTimeout);
    core.step(&departure, 12);
    assert(core.shown() && !core.idleShown() && port.batches.back().label == "maneuver");
    NavView turn = view(8, "Next Road", "100", 1, 100);
    core.step(&turn, 13);
    core.step(&departure, 14);
    assert(core.shown() && core.current().aa_type == 8);
}

static void testClearBatch() {
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    assert(d.showManeuver(view(36, "Testroad", "100", 1, 100), 0, true, true) == ClusterDisplay::kOk);
    assert(d.visibleBuffer() == 5);
    std::string detail;
    assert(d.clear(&detail));
    const Batch c = port.batches.back();          // a copy: more batches follow
    assert(c.full && c.label == "clear" && c.calls.size() == 17);
    expectCall(c.calls[0], kSwitchVisibility, 11);
    assert(rdBe16(&c.calls[0].payload[2]) == 1);
    expectCall(c.calls[1], kSetVisibility, 1);
    assert(c.calls[1].payload[2] == 0);
    expectCall(c.calls[2], kRemoveAllItems, 5);
    expectCall(c.calls[3], kRemoveAllItems, 6);
    expectCall(c.calls[4], kSwitchVisibility, 5);
    assert(rdBe16(&c.calls[4].payload[2]) == 6);                 // the navigation's buffer left visible
    expectCall(c.calls[5], kRemoveAllItems, 9);                  // the lanes with lanes off too: a crashed run's
    expectCall(c.calls[6], kRemoveAllItems, 10);
    expectCall(c.calls[7], kSwitchVisibility, 9);
    assert(rdBe16(&c.calls[7].payload[2]) == 10);
    expectCall(c.calls[8], kRemoveAllItems, 14);
    expectCall(c.calls[9], kRemoveAllItems, 15);
    expectCall(c.calls[10], kSwitchVisibility, 14);
    assert(rdBe16(&c.calls[10].payload[2]) == 15);               // far-view rest buffer
    for (int k = 11; k <= 15; ++k) assert(c.calls[k].fkt == kTextareaSetText && text(c.calls[k]).empty());
    expectCall(c.calls[16], kSetVisibility, 2);
    assert(c.calls[16].payload[2] == 0);
    d.forget();
    assert(d.visibleBuffer() == 6 && !d.sentAny());

    // Buffer 6 on show by our count: the same clear, swap included, since a restart or lost work can leave 5 on show.
    assert(d.showManeuver(view(36, "Testroad", "100", 1, 100), 0, true, true) == ClusterDisplay::kOk);
    assert(d.showManeuver(view(7, "Testroad", "90", 1, 90), 1, true, false) == ClusterDisplay::kOk);
    assert(d.visibleBuffer() == 6 && d.clear(&detail));
    const Batch& c2 = port.batches.back();
    assert(c2.calls.size() == 17);
    for (size_t k = 0; k < 17; ++k) assert(c2.calls[k].fkt == c.calls[k].fkt && c2.calls[k].payload == c.calls[k].payload);
    Hud6waDisplay fresh(port, k6wa, false);                     // just started, nothing drawn yet: the same clear
    fresh.setSettings(arrows());
    assert(fresh.clear(&detail));
    assert(port.batches.back().calls.size() == 17 && port.batches.back().calls[4].payload == c.calls[4].payload);
    assert(port.batches.back().calls[7].payload == c.calls[7].payload);

    port.idle = false;                                           // the cluster does not answer everything
    assert(!d.clear(&detail) && strstr(detail.c_str(), "no answer"));
}

// A maneuver while a batch is still waiting is held, not put in its place: the waiting batch was built first and its
// calls (the texts switched on, the buffer swap) are what the next picture builds on.
static void testHold() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    assert(d.showManeuver(view(8, "Testroad Alpha", "300", 1, 300), 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && d.visibleBuffer() == 5);
    port.wait = true;
    NavView b = view(7, "Sample Lane Beta", "150", 1, 150);
    assert(d.showManeuver(b, 0.1, true, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && logged("HOLD type 7"));
    assert(d.sameManeuver(b, 0.35));                             // still waiting: held again, nothing sent
    assert(d.showManeuver(b, 0.35, false, false) == ClusterDisplay::kOk && port.batches.size() == 1);
    port.wait = false;
    assert(d.sameManeuver(b, 0.6));
    assert(d.showManeuver(b, 0.6, false, false) == ClusterDisplay::kOk && port.batches.size() == 2);
    const Batch& r = port.batches[1];
    expectCall(r.calls[0], kRemoveAllItems, 6);                  // into the buffer the first batch hid
    for (size_t i = 0; i < r.calls.size(); ++i) {
        if (r.calls[i].fkt == kSwitchVisibility) assert(r.calls[i].handle() == 5 && rdBe16(&r.calls[i].payload[2]) == 6);
        if (r.calls[i].fkt == kSetVisibility) assert(r.calls[i].handle() == 1);   // the texts are on already
        if (r.calls[i].fkt == kTextareaSetText && r.calls[i].handle() == 2) assert(text(r.calls[i]) == "Sample Lane Beta");
    }
    assert(d.visibleBuffer() == 6 && !d.sameManeuver(b, 0.7));

    // The state machine: the held maneuver goes out on the next step once nothing waits.
    FakePort p2;
    Hud6waDisplay d2(p2, k6wa, false);
    d2.setSettings(arrows());
    Settings s = arrows();
    kombinav::Core core(d2, s, &logFn, NULL);
    NavView a = view(8, "Testroad Alpha", "300", 1, 300);
    core.step(&a, 0);
    assert(p2.batches.size() == 1);
    p2.wait = true;
    core.step(&b, 0.25);
    core.step(&b, 0.5);
    assert(p2.batches.size() == 1 && core.shown());
    p2.wait = false;
    core.step(&b, 0.75);
    assert(p2.batches.size() == 2 && p2.batches[1].full);
    bool texts = false;
    for (size_t i = 0; i < p2.batches[1].calls.size(); ++i)
        texts = texts || (p2.batches[1].calls[i].fkt == kTextareaSetText && text(p2.batches[1].calls[i]) == "150");
    assert(texts);
    core.step(&b, 1.0);
    assert(p2.batches.size() == 2);
}

// The main-prompt reminder: one partial SetVisibility(frame, on), nothing before a picture, in shadow mode or while
// the factory navigation has the panel; through the state machine, once per maneuver at main_s.
static void testRemind() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    NavView v = view(8, "Testroad Alpha", "300", 1, 300);
    assert(d.remind(v, 0) == ClusterDisplay::kOk && port.batches.empty());   // nothing of ours is up
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
    port.wait = true;                                            // a batch waits: partial, so merged, never a replacement
    assert(d.remind(v, 1) == ClusterDisplay::kOk && port.batches.size() == 2);
    const Batch& r = port.batches[1];
    assert(r.label == "remind" && !r.full && r.calls.size() == 1);
    expectCall(r.calls[0], kSetVisibility, 1);
    assert(r.calls[0].payload.size() == 3 && r.calls[0].payload[2] == 1);
    assert(logged("REMIND type 8: panel on again"));
    port.st = kNavActive;
    assert(d.remind(v, 2) == ClusterDisplay::kOk && port.batches.size() == 2);
    port.st = kFailed;
    assert(d.remind(v, 3) == ClusterDisplay::kRejected && port.batches.size() == 2);

    FakePort ps;
    Hud6waDisplay ds(ps, k6wa, true);
    ds.setSettings(arrows());
    ds.setLog(&logFn, NULL);
    assert(ds.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(ds.remind(v, 1) == ClusterDisplay::kOk && ps.batches.empty() && logged("[shadow] 204 SetVisibility h1 on"));

    FakePort p2;
    Hud6waDisplay d2(p2, k6wa, false);
    d2.setSettings(arrows());
    kombinav::Core core(d2, arrows(), &logFn, NULL);
    NavView a = view(8, "Testroad Alpha", "0.4", 5, 640);
    a.has_step_s = true;
    a.step_s = 60;
    core.step(&a, 0);
    assert(!core.shown() && p2.batches.empty());
    a.step_s = 45;
    core.step(&a, 1);
    assert(core.shown() && p2.batches.size() == 1 && p2.batches[0].full);
    a.step_s = 25;
    a.dist_text = "0.2"; a.step_m = 350;
    core.step(&a, 2);
    assert(p2.batches.size() == 2 && p2.batches[1].label == "distance");
    a.step_s = 18;
    core.step(&a, 3);
    assert(p2.batches.size() == 3 && p2.batches[2].label == "remind" && logged("MAIN type 8: 18 s, 350 m"));
    a.step_s = 9;
    core.step(&a, 4);
    assert(p2.batches.size() == 3);
}

// ---- junction views -------------------------------------------------------------------------------------------------

static void checkPicture(const Picture& pic, const char* what) {
    for (size_t i = 0; i < pic.size(); ++i) {
        const Poly& q = pic[i].poly;
        if (q.pts.size() < 3 || q.pts.size() > (size_t)kMaxPoints || area2(q.pts) == 0) {
            printf("%s: item %u has %u points, area2 %ld\n", what, (unsigned)i, (unsigned)q.pts.size(), area2(q.pts));
            assert(false);
        }
        for (size_t k = 0; k < q.pts.size(); ++k) {
            const Point& p = q.pts[k];
            if (p.x < -120 || p.x > 320 || p.y < -120 || p.y > 260) {
                printf("%s: item %u point %u at %d,%d far off the canvas\n", what, (unsigned)i, (unsigned)k, p.x, p.y);
                assert(false);
            }
        }
        assert(payloadShapeOk(kAddPolygon, addPolygon(5, (uint16_t)i, q.type, q.pts)));
    }
}

static bool onCanvas(const Point& p) {
    return p.x >= k6wa.canvas.x0 && p.x <= k6wa.canvas.x1 && p.y >= k6wa.canvas.y0 && p.y <= k6wa.canvas.y1;
}

static std::vector<std::pair<int, int> > allPoints(const Picture& pic, bool mirror) {
    std::vector<std::pair<int, int> > out;
    int bx = (k6wa.glyph.x0 + k6wa.glyph.x1) / 2;
    for (size_t i = 0; i < pic.size(); ++i)
        for (size_t k = 0; k < pic[i].poly.pts.size(); ++k)
            out.push_back(std::make_pair(mirror ? 2 * bx - pic[i].poly.pts[k].x : (int)pic[i].poly.pts[k].x,
                                         (int)pic[i].poly.pts[k].y));
    std::sort(out.begin(), out.end());
    return out;
}

// Every maneuver type, exit angle and exit number: items of 3..99 points with an area, near the canvas, the route's
// arrowhead on it, edges before roads, the stages' tails growing, and each batch within the transport's limit.
static void testJunctionGeometry() {
    const JunctionColours c = { 7, 3, 4 };
    const int angles[] = { -1, 1, 45, 90, 135, 180, 225, 270, 315, 360 };
    const int numbers[] = { 0, 1, 3, 12 };
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    int views = 0;
    for (int t = 0; t <= 60; ++t)
        for (size_t a = 0; a < sizeof(angles) / sizeof(angles[0]); ++a)
            for (size_t n = 0; n < sizeof(numbers) / sizeof(numbers[0]); ++n) {
                char what[64];
                snprintf(what, sizeof(what), "type %d angle %d exit %d", t, angles[a], numbers[n]);
                Layout L;
                bool has = junctionLayout(t, angles[a] >= 0, angles[a], numbers[n] > 0, numbers[n], k6wa.glyph,
                                          k6wa.canvas.y1, L);
                int family = kombinav::kombiDirection(t);
                if (family == 10 || ((family == 14 || family == 15) && (angles[a] < 1 || angles[a] > 360))) {
                    assert(!has);   // destination, or unknown roundabout geometry: use the plain picture
                    continue;
                }
                assert(has && L.maxTail >= 8 && !L.roads.empty());
                assert(junctionFits(L, Hud6waDisplay::kStages, k6wa.canvas, k6wa.glyph, k6wa.canvas.y1 + 1, k6wa.glyph,
                                    k6wa.canvas.y1 + 1));   // the display's guard agrees (the F20: no scaling)
                ++views;
                Picture roads;
                drawRoads(L, c, kJunctionStyle, roads);
                checkPicture(roads, what);
                int changes = 0;
                for (size_t i = 0; i < roads.size(); ++i)
                    if (!i || roads[i].colour != roads[i - 1].colour) ++changes;
                assert(roads[0].colour == 7 && changes <= 3);
                assert(L.exitNumber == (L.ring ? numbers[n] : 0));
                Batch mb = d.pictureBatch("t", roads, HudTexts(), true);
                assert(mb.calls.size() <= Config().maxBatch);
                for (int st = 1; st <= Hud6waDisplay::kStages; ++st) {
                    if (st > 1)
                        assert(tailFor(L, st, Hud6waDisplay::kStages) > tailFor(L, st - 1, Hud6waDisplay::kStages));
                    Picture r;
                    drawRoute(L, tailFor(L, st, Hud6waDisplay::kStages), c, kJunctionStyle, r);
                    checkPicture(r, what);
                    assert(r.size() == 2 && r[0].colour == 7 && r[1].colour == 4);
                    size_t tip = (r[1].poly.pts.size() - 3) / 2 + 1;   // left edge, wing, tip, wing, right edge
                    if (!onCanvas(r[1].poly.pts[tip])) {
                        printf("%s: route tip at %d,%d off the canvas\n", what, r[1].poly.pts[tip].x,
                               r[1].poly.pts[tip].y);
                        assert(false);
                    }
                    assert(d.routeBatch(r).calls.size() <= Config().maxBatch);
                    Picture both = roads;                        // a profile without an overlay: one picture
                    both.insert(both.end(), r.begin(), r.end());
                    assert(d.pictureBatch("t", both, HudTexts(), true).calls.size() <= Config().maxBatch);
                }
            }
    assert(views > 1000);

    // Left and right turns, forks, exits, U-turns and the two ways round a roundabout mirror each other exactly.
    const int pairs[][2] = { {5, 6}, {7, 8}, {9, 10}, {11, 12}, {13, 14}, {21, 22}, {25, 26}, {27, 28}, {32, 30} };
    for (size_t i = 0; i < sizeof(pairs) / sizeof(pairs[0]); ++i) {
        Layout l, r;
        assert(junctionLayout(pairs[i][0], true, 90, false, 0, k6wa.glyph, k6wa.canvas.y1, l));
        assert(junctionLayout(pairs[i][1], true, 90, false, 0, k6wa.glyph, k6wa.canvas.y1, r));
        Picture pl, pr;
        drawRoads(l, c, kJunctionStyle, pl);
        drawRoute(l, l.maxTail, c, kJunctionStyle, pl);
        drawRoads(r, c, kJunctionStyle, pr);
        drawRoute(r, r.maxTail, c, kJunctionStyle, pr);
        if (allPoints(pl, false) != allPoints(pr, true)) {
            fprintf(stderr, "types %d and %d don't mirror\n", pairs[i][0], pairs[i][1]);
            assert(false);
        }
    }
}

// Mapbox glyphs (cluster/mapbox_hud.hpp) are opt-in: unset or off draws the parametric shapes the tests above count;
// on, every maneuver they have a picture for comes as valid convex pieces near the canvas.
static void testMapboxGlyphs() {
    Picture none;
    unsetenv("NBT_HUD_GLYPHS");
    assert(!mbxManeuver(shapeFor(8, false, 0), k6wa, none) && none.empty());   // default: the parametric shape
    setenv("NBT_HUD_GLYPHS", "off", 1);
    assert(!mbxManeuver(shapeFor(8, false, 0), k6wa, none) && none.empty());
    setenv("NBT_HUD_GLYPHS", "1", 1);
    int drawn = 0;
    for (int t = 0; t <= 60; ++t)
        for (int a = 0; a <= 360; a += 90) {
            Picture pic;
            if (!mbxManeuver(shapeFor(t, true, a), k6wa, pic)) continue;
            char what[48];
            snprintf(what, sizeof(what), "glyph type %d angle %d", t, a);
            checkPicture(pic, what);
            ++drawn;
        }
    unsetenv("NBT_HUD_GLYPHS");
    assert(drawn > 0);
    printf("  Mapbox glyphs: opt-in, %d pictures valid\n", drawn);
}

// AA exit angles are measured from the entry, for both traffic directions; CarPlay uses a heading instead.
static void testMapboxRoundaboutExit() {
    HudProfile profiles[] = { k6wa, k6wa };
    fitMeasured(126, 77, profiles[1]);
    for (size_t p = 0; p < sizeof(profiles) / sizeof(profiles[0]); ++p)
        for (int cw = 0; cw <= 1; ++cw)
            for (int angle = 1; angle <= 360; ++angle) {
                Picture pic;
                mbxRoundabout(angle, cw != 0, profiles[p], pic);
                checkPicture(pic, "Mapbox roundabout");
                rb::P16 c = rb::centre(angle);
                Point centre = mbxPoint(rb::boxX(c.x), rb::boxY(c.y), cw != 0, profiles[p].glyph);
                Point tip = centre;
                long farthest = 0;
                for (size_t i = 0; i < pic.size(); ++i)
                    for (size_t j = 0; j < pic[i].poly.pts.size(); ++j) {
                        Point q = pic[i].poly.pts[j];
                        long dx = q.x - centre.x, dy = q.y - centre.y, distance = dx * dx + dy * dy;
                        if (distance > farthest) { farthest = distance; tip = q; }
                    }
                double rad = angle * 3.141592653589793 / 180;
                double x = sin(rad) * (cw ? -1 : 1), y = cos(rad);
                int dx = tip.x - centre.x, dy = tip.y - centre.y;
                assert(dx * x + dy * y > 20);
                assert(fabs(dx * y - dy * x) < 2);
            }
}

// sabifa's test (#264), on a 6WA with a HUD (a 120 x 72 picture, the factory arrow box 37,23-82,68): the junction
// view, laid out on the F20 and scaled onto it, keeps the route's arrowhead on the canvas, the ring and the roads
// no wider than the factory's here (roads 11, the route 6), and every item a valid call.
static void testJunctionScaled() {
    HudProfile p = k6wa;
    const Rect canvas = { 0, 0, 119, 71 }, glyph = { 37, 23, 82, 68 };
    p.canvas = canvas;
    p.glyph = glyph;
    const JunctionColours c = { 7, 3, 4 };
    for (int t = 0; t <= 60; ++t) {
        Layout L;
        if (!junctionLayout(t, true, 90, true, 2, k6wa.glyph, k6wa.canvas.y1, L)) continue;
        Picture pic;
        drawRoads(L, c, kJunctionStyle, pic);
        drawRoute(L, L.maxTail, c, kJunctionStyle, pic);
        fitPicture(pic, k6wa.glyph, k6wa.canvas.y1 + 1, p.glyph, p.canvas.y1 + 1);
        for (size_t i = 0; i < pic.size(); ++i)
            assert(payloadShapeOk(kAddPolygon, addPolygon(5, (uint16_t)i, pic[i].poly.type, pic[i].poly.pts)));
        const Poly& route = pic.back().poly;
        const Point& tip = route.pts[(route.pts.size() - 3) / 2 + 1];
        if (tip.x < p.canvas.x0 || tip.x > p.canvas.x1 || tip.y < p.canvas.y0 || tip.y > p.canvas.y1) {
            printf("type %d: route tip at %d,%d off the 120 x 72 canvas\n", t, tip.x, tip.y);
            assert(false);
        }
    }
    Picture one;
    Item it;
    it.colour = 4;
    it.poly = shapes::bar(120, 129, 0, 100, kJunctionStyle.roadW);    // a road on the F20, 22 wide
    one.push_back(it);
    fitPicture(one, k6wa.glyph, k6wa.canvas.y1 + 1, p.glyph, p.canvas.y1 + 1);
    int w = one[0].poly.pts[3].x - one[0].poly.pts[0].x;
    assert(w >= 11 && w <= 13);                                     // 22 * 72 / 130
}

static void testDigits() {
    for (int n = 0; n <= 9; ++n) {
        Shape s;
        digits::drawNumber(n, 50, 10, 18, s);
        assert(s.size() == (n == 0 || n == 4 || n == 6 || n == 8 || n == 9 ? 2u : 1u));
        for (size_t i = 0; i < s.size(); ++i) {
            assert(s[i].pts.size() >= 3 && area2(s[i].pts) > 0);
            for (size_t k = 0; k < s[i].pts.size(); ++k)
                assert(s[i].pts[k].x >= 45 && s[i].pts[k].x <= 55 && s[i].pts[k].y >= 10 && s[i].pts[k].y <= 28);
        }
    }
    Shape s;
    digits::drawNumber(808, 100, 0, 20, s);                      // 8 fills its cell, so its ink shows the centring
    int x0 = 999, x1 = -999;
    for (size_t i = 0; i < s.size(); ++i)
        for (size_t k = 0; k < s[i].pts.size(); ++k) {
            if (s[i].pts[k].x < x0) x0 = s[i].pts[k].x;
            if (s[i].pts[k].x > x1) x1 = s[i].pts[k].x;
        }
    assert(s.size() == 6 && x0 + x1 >= 198 && x0 + x1 <= 202);
}

static kombinav::AaLane oneLane(int shape, bool take) {
    return kombinav::AaLane(1, kombinav::LaneDirection(shape, take));
}

static std::vector<kombinav::AaLane> threeLanes() {
    std::vector<kombinav::AaLane> l;
    l.push_back(oneLane(1, false));
    l.push_back(oneLane(1, false));
    l.push_back(oneLane(5, true));
    return l;
}
static std::vector<kombinav::AaLane> noneRecommended() {
    std::vector<kombinav::AaLane> l = threeLanes();
    l[2][0].highlighted = false;
    return l;
}
// One more than BMW's drawing takes.
static std::vector<kombinav::AaLane> sevenLanes() {
    std::vector<kombinav::AaLane> l(7, oneLane(1, false));
    l[3][0].highlighted = true;
    return l;
}

// Read the actual wire polygons so caption checks do not depend on the production layout helper.
static Shape packetPolygons(const Batch& batch) {
    Shape out;
    for (size_t i = 0; i < batch.calls.size(); ++i) {
        const Call& c = batch.calls[i];
        if (c.fkt != kAddPolygon) continue;
        Poly p; p.type = (PolyType)c.payload[4];
        for (size_t j = 0; j < c.payload[5]; ++j)
            p.pts.push_back(shapes::pt((int16_t)rdBe16(&c.payload[6 + j * 4]),
                                      (int16_t)rdBe16(&c.payload[8 + j * 4])));
        out.push_back(p);
    }
    return out;
}

static Rect boundsForTest(const Shape& s) {
    assert(!s.empty() && !s[0].pts.empty());
    Rect b = {s[0].pts[0].x, s[0].pts[0].y, s[0].pts[0].x, s[0].pts[0].y};
    for (size_t i = 0; i < s.size(); ++i)
        for (size_t j = 0; j < s[i].pts.size(); ++j) {
            b.x0 = std::min(b.x0, s[i].pts[j].x); b.x1 = std::max(b.x1, s[i].pts[j].x);
            b.y0 = std::min(b.y0, s[i].pts[j].y); b.y1 = std::max(b.y1, s[i].pts[j].y);
        }
    return b;
}

static void samePolygons(const Shape& actual, size_t offset, const Shape& expected, int dx = 0, int dy = 0) {
    assert(actual.size() >= offset + expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        const Poly& a = actual[offset + i]; const Poly& e = expected[i];
        assert(a.type == e.type && a.pts.size() == e.pts.size());
        for (size_t j = 0; j < e.pts.size(); ++j) {
            if (a.pts[j].x != e.pts[j].x + dx || a.pts[j].y != e.pts[j].y + dy)
                fprintf(stderr, "polygon mismatch offset=%u poly=%u point=%u: actual=%d,%d expected=%d,%d\n",
                        (unsigned)offset, (unsigned)i, (unsigned)j, a.pts[j].x, a.pts[j].y,
                        e.pts[j].x + dx, e.pts[j].y + dy);
            assert(a.pts[j].x == e.pts[j].x + dx && a.pts[j].y == e.pts[j].y + dy);
        }
    }
}

// Independent analytic reference for the selected SVG: 92-degree circular arcs, tangent 18x10 heads,
// 0.4-unit quadratic corner trims and rotations of 120 degrees. Oversample here, not from production tables.
static Shape approvedCirculation() {
    const double pi = 3.141592653589793, outer = 26.296875, inner = 18.046875;
    const double middle = (outer+inner)/2;
    Shape out;
    for (int arrow = 0; arrow < 3; ++arrow) {
        std::vector<std::pair<double,double> > q;
        for (int angle = -92; angle <= 0; ++angle) {
            double a = angle*pi/180;
            q.push_back(std::make_pair(outer*sin(a),-outer*cos(a)));
        }
        const double head[][2] = {{0,-outer},{0,-middle-9},{10,-middle},{0,-middle+9},{0,-inner}};
        for (int corner = 1; corner < 4; ++corner) {
            double bx = head[corner-1][0]-head[corner][0], by = head[corner-1][1]-head[corner][1];
            double ax = head[corner+1][0]-head[corner][0], ay = head[corner+1][1]-head[corner][1];
            double before = sqrt(bx*bx+by*by), after = sqrt(ax*ax+ay*ay);
            bx = head[corner][0]+0.4*bx/before; by = head[corner][1]+0.4*by/before;
            ax = head[corner][0]+0.4*ax/after; ay = head[corner][1]+0.4*ay/after;
            for (int step = 0; step <= 4; ++step) {
                double t = step/4.0, u = 1-t;
                q.push_back(std::make_pair(u*u*bx+2*u*t*head[corner][0]+t*t*ax,
                                          u*u*by+2*u*t*head[corner][1]+t*t*ay));
            }
        }
        for (int angle = 0; angle >= -92; --angle) {
            double a = angle*pi/180;
            q.push_back(std::make_pair(inner*sin(a),-inner*cos(a)));
        }
        Poly poly; poly.type = kPolygon;
        double a = arrow*120*pi/180;
        for (size_t i = 0; i < q.size(); ++i)
            poly.pts.push_back(shapes::pt((int)floor(62+q[i].first*cos(a)-q[i].second*sin(a)+0.5),
                                          (int)floor(34+q[i].first*sin(a)+q[i].second*cos(a)+0.5)));
        out.push_back(poly);
    }
    Poly entrance; entrance.type = kPolygon;
    const int xy[] = {58,52,66,52,66,76,58,76};
    for (int i = 0; i < 4; ++i) entrance.pts.push_back(shapes::pt(xy[2*i],xy[2*i+1]));
    out.push_back(entrance);
    return out;
}

static void sameRect(const Rect& a, const Rect& b) {
    assert(a.x0 == b.x0 && a.x1 == b.x1 && a.y0 == b.y0 && a.y1 == b.y1);
}

static void checkCirculation(const Shape& actual, const HudProfile& p, const Rect& frame,
                             int number, bool clockwise, bool standardHud = false) {
    sameRect(ringGlyphBox(p), frame);
    const RingLayout layout = circulationLayout(p);
    int wanted = std::min(frame.x1-frame.x0, frame.y1-frame.y0);
    assert(layout.side > 0 && layout.side <= wanted);
    // The reference fits a symmetric 54-by-74 envelope at side 66, including its entrance.
    // Permit its subpixel extrema, but reject gratuitous shrinking even if the resulting picture would fit.
    int available = std::min((p.canvas.x1-p.canvas.x0)*66/54, (p.canvas.y1-p.canvas.y0)*66/74);
    assert(layout.side >= std::min(wanted, available)-1);
    if (standardHud) assert(layout.cx == 62 && layout.cy == 34 && layout.side == 66);
    const Shape approved = approvedCirculation();
    assert(actual.size() >= approved.size());
    for (size_t i = 0; i < approved.size(); ++i) {
        assert(actual[i].type == kPolygon && actual[i].pts.size() <= approved[i].pts.size());
        // Compare contour segments in both directions: rounding may remove a redundant native vertex.
        std::vector<std::pair<double,double> > paths[2];
        for (size_t j = 0; j < actual[i].pts.size(); ++j)
            paths[0].push_back(std::make_pair(actual[i].pts[j].x,actual[i].pts[j].y));
        for (size_t j = 0; j < approved[i].pts.size(); ++j) {
            double x = approved[i].pts[j].x-62, y = approved[i].pts[j].y-34;
            if (i < 3 && !clockwise) x = -x;
            paths[1].push_back(std::make_pair(layout.cx+x*layout.side/66,layout.cy+y*layout.side/66));
        }
        double tolerance = 0.51+0.51*layout.side/66;
        for (int direction = 0; direction < 2; ++direction) {
            const std::vector<std::pair<double,double> >& from = paths[direction];
            const std::vector<std::pair<double,double> >& to = paths[1-direction];
            for (size_t j = 0; j < from.size(); ++j) {
                bool close = false;
                for (size_t k = 0; k < to.size(); ++k) {
                    const std::pair<double,double>& a = to[k];
                    const std::pair<double,double>& b = to[k+1 < to.size() ? k+1 : 0];
                    double dx = b.first-a.first, dy = b.second-a.second, length2 = dx*dx+dy*dy;
                    double t = length2 ? ((from[j].first-a.first)*dx+(from[j].second-a.second)*dy)/length2 : 0;
                    t = std::max(0.0,std::min(1.0,t));
                    if (fabs(from[j].first-a.first-t*dx) <= tolerance &&
                        fabs(from[j].second-a.second-t*dy) <= tolerance) { close = true; break; }
                }
                if (!close) fprintf(stderr,"circulation reference: side%d shape%zu direction%d point%zu\n",
                                    layout.side,i,direction,j);
                assert(close);
            }
        }
    }
    const Poly& entrance = actual[3];
    assert(entrance.pts.size() == 4);     // plain attachment: no incoming arrowhead
    assert(entrance.pts[0].x == entrance.pts[3].x && entrance.pts[1].x == entrance.pts[2].x);
    assert(entrance.pts[0].y == entrance.pts[1].y && entrance.pts[2].y == entrance.pts[3].y);
    assert(entrance.pts[0].x < entrance.pts[1].x && entrance.pts[0].y < entrance.pts[3].y);
    for (size_t i = 0; i < actual.size(); ++i) {
        assert(actual[i].type == kPolygon && actual[i].pts.size() >= 3 && actual[i].pts.size() <= 99);
        assert(area2(actual[i].pts) > 0);
        for (size_t j = 0; j < actual[i].pts.size(); ++j) {
            Point q = actual[i].pts[j];
            assert(q.x >= p.canvas.x0 && q.x <= p.canvas.x1 && q.y >= p.canvas.y0 && q.y <= p.canvas.y1);
        }
    }
    int h = layout.side * (number > 9 ? 15 : 24) / 66;
    if (layout.side < 66) --h;
    if (number < 1 || number > 99 || h < 6) { assert(actual.size() == 4); return; }
    if (standardHud) assert(h == (number > 9 ? 15 : 24));
    Shape expected;
    digits::drawNumber(number, layout.cx, layout.cy - h/2, h, expected);
    assert(actual.size() == 4 + expected.size());
    samePolygons(actual, 4, expected);   // the central text is upright in both traffic directions
    Shape body(actual.begin(), actual.begin()+4);
    Rect before = boundsForTest(body), after = boundsForTest(actual);
    sameRect(before, after);            // a number cannot enlarge, shrink or displace the ring
}

static void checkCirculationPacket(const Batch& b, const HudProfile& p, const Rect& frame,
                                   int number, bool clockwise, bool standardHud = false) {
    if (standardHud) {
        Picture expected;
        assert(ring60::picture(shapeFor(clockwise ? 33 : 34, false, 0), p, expected, number));
        Shape shapes;
        for (size_t i = 0; i < expected.size(); ++i) shapes.push_back(expected[i].poly);
        Shape actual = packetPolygons(b);
        assert(actual.size() == shapes.size());
        samePolygons(actual, 0, shapes);
    } else checkCirculation(packetPolygons(b), p, frame, number, clockwise);
    int colour = -1;
    for (size_t i = 0; i < b.calls.size(); ++i) {
        if (b.calls[i].fkt == kSetFillColor) colour = b.calls[i].payload[2];
        if (b.calls[i].fkt == kAddPolygon) assert(colour == p.fill);
    }
    assert(b.calls.size() <= Config().maxBatch && b.calls.size() <= 64);
}

// Missing/invalid angle never invents an exit direction: show circulation and only the supplied valid number.
static void testUnknownRoundabout() {
    assert(shapeFor(34, false, 0).exit == 0);
    assert(describeSpec(shapeFor(34, false, 0)) == "roundabout ccw exit unknown");
    const int widths[] = {0,126,176,120}, heights[] = {0,77,126,72};
    const Rect expanded[] = {{57,4,182,129},{29,9,95,75},{44,29,122,120},{29,9,91,71}};
    struct ExitNumber { bool has; int value, shown; };
    const ExitNumber numbers[] = {
        {false, 5, 0}, {true, 0, 0}, {true, -1, 0}, {true, 1, 1},
        {true, 2, 2}, {true, 3, 3}, {true, 4, 4}, {true, 5, 5}, {true, 6, 6}, {true, 7, 7}, {true, 8, 8},
        {true, 9, 9}, {true, 10, 10}, {true, 12, 12}, {true, 99, 99}, {true, 100, 0}
    };
    struct ExitAngle { bool has; int value; };
    const ExitAngle angles[] = {{false,0},{false,90},{true,-1},{true,0},{true,361},{true,400}};
    unsetenv("NBT_HUD_CANVAS");
    unsigned cases = 0;
    {   // #318 review: the ring is what NBT_HUD_GLYPHS=1 draws on the measured 126x77 HUD; an explicit 0 keeps main's
        // parametric arrow there (testGlyphKillSwitch), so the packet is checked in the unified mode only.
        setenv("NBT_HUD_GLYPHS", "1", 1);
        for (int measured = 0; measured < 4; ++measured)
            for (int pinned = 0; pinned <= 1; ++pinned) {
                if (pinned) setenv("NBT_HUD_GLYPH", "4 5 34 35", 1);
                else unsetenv("NBT_HUD_GLYPH");
                HudProfile profile = k6wa; applyHudEnv(profile);
                if (measured) fitMeasured(widths[measured], heights[measured], profile);
                profile.bmwFarLook = false;   // #318's own art draws this field (the 6wa takes #420's look, testLookPrecedence)
                Rect box = pinned ? profile.glyph : expanded[measured];
                for (int type = 33; type <= 34; ++type)
                    for (int junction = 0; junction <= 1; ++junction)
                        for (size_t n = 0; n < sizeof(numbers)/sizeof(numbers[0]); ++n)
                            for (size_t a = 0; a < sizeof(angles)/sizeof(angles[0]); ++a) {
                                FakePort port; Hud6waDisplay display(port, profile, false);
                                Settings settings = arrows(); settings.junction = junction != 0; display.setSettings(settings);
                                NavView v = view(type, "", "580", 1, 580);
                                v.has_exit_number = numbers[n].has; v.exit_number = numbers[n].value;
                                v.has_exit_angle = angles[a].has; v.exit_angle = angles[a].value;
                                ShapeSpec spec = shapeFor(type, angles[a].has, angles[a].value);
                                assert(spec.exit == 0);
                                assert(display.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
                                assert(!display.nearShown() && port.batches.size() == 1);
                                checkCirculationPacket(port.batches[0], profile, box, numbers[n].shown,
                                                       spec.clockwise, measured == 1 && !pinned);
                                Picture unknown;
                                assert(!mbxManeuver(spec, profile, unknown) && unknown.empty());
                                Layout layout;
                                assert(!junctionLayout(type, angles[a].has, angles[a].value, numbers[n].has,
                                                       numbers[n].value, profile.glyph, profile.canvas.y1, layout));
                                ++cases;
                            }
            }
    }
    assert(cases == 3072);
    unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_GLYPHS");

    // Refit from the original profile as guidance moves HUD -> cluster -> HUD -> MINI -> HUD.
    HudProfile refitBase = k6wa; refitBase.bmwFarLook = false;   // #318's art on the measured field
    FakePort port; Hud6waDisplay display(port, refitBase, false); display.setSettings(arrows());
    NavView v = view(34, "", "580", 1, 580); v.has_exit_number = true; v.exit_number = 4;
    const int moves[] = {1,2,1,3,1};
    for (size_t i = 0; i < sizeof(moves)/sizeof(moves[0]); ++i) {
        int index = moves[i]; port.mw = widths[index]; port.mh = heights[index];
        assert(display.showManeuver(v, (double)i, i == 0, true) == ClusterDisplay::kOk);
        assert(!display.nearShown() && port.batches.size() == i+1);
        HudProfile profile = refitBase; fitMeasured(widths[index], heights[index], profile);
        checkCirculationPacket(port.batches.back(), profile, expanded[index], 4, false, index == 1);
    }
}

static void testUnknownCanvasPins() {
    unsetenv("NBT_HUD_GLYPH");
    const char* pins[] = {"70 20 170 120", "10 20 135 96"};
    const Rect expected[] = {{70,20,170,120},{39,29,105,95}};
    for (size_t p = 0; p < sizeof(pins)/sizeof(pins[0]); ++p) {
        setenv("NBT_HUD_CANVAS", pins[p], 1);
        HudProfile profile = k6wa; applyHudEnv(profile);
        // P2 is a fitting-box regression, independent of the newly chosen circulation contour and caption.
        sameRect(ringGlyphBox(profile), expected[p]);
        for (int type = 33; type <= 34; ++type) {
            FakePort port; Hud6waDisplay display(port, profile, false); display.setSettings(arrows());
            NavView v = view(type, "", "80", 1, 80); v.has_exit_number = true; v.exit_number = 7;
            assert(display.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
            checkCirculationPacket(port.batches.back(), profile, expected[p], 7, type == 33);
        }
    }
    setenv("NBT_HUD_CANVAS", "10 20 135 96", 1); setenv("NBT_HUD_GLYPH", "40 30 70 60", 1);
    HudProfile profile = k6wa; applyHudEnv(profile);
    FakePort port; Hud6waDisplay display(port, profile, false); display.setSettings(arrows());
    NavView v = view(34, "", "80", 1, 80); v.has_exit_number = true; v.exit_number = 12;
    assert(display.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    checkCirculationPacket(port.batches.back(), profile, profile.glyph, 12, false);
    unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_CANVAS");
}

static Shape picturePolygons(const Picture& picture) {
    Shape result;
    for (size_t i = 0; i < picture.size(); ++i) result.push_back(picture[i].poly);
    return result;
}

static void testCirculationGeometry() {
    const int widths[] = {0,126,176,120}, heights[] = {0,77,126,72};
    const Rect frames[] = {{57,4,182,129},{29,9,95,75},{44,29,122,120},{29,9,91,71}};
    const int numbers[] = {0,1,2,3,4,5,6,7,8,12,99,-1,100};
    for (size_t p = 0; p < 4; ++p) {
        HudProfile profile = k6wa; if (p) fitMeasured(widths[p], heights[p], profile);
        profile.nHide = 8;
        for (int i = 0; i < 8; ++i) profile.hide[i] = 20+i;
        for (size_t n = 0; n < sizeof(numbers)/sizeof(numbers[0]); ++n) {
            Picture cw, ccw;
            assert(roundaboutPicture(shapeFor(33, false, 0), profile, cw, numbers[n]));
            assert(roundaboutPicture(shapeFor(34, false, 0), profile, ccw, numbers[n]));
            Shape a = picturePolygons(cw), b = picturePolygons(ccw);
            checkCirculation(a, profile, frames[p], numbers[n], true, p == 1);
            checkCirculation(b, profile, frames[p], numbers[n], false, p == 1);
            int cx = circulationLayout(profile).cx;
            assert(a.size() == b.size());
            for (size_t i = 0; i < a.size(); ++i) {
                assert(cw[i].colour == profile.fill && ccw[i].colour == profile.fill);
                assert(a[i].pts.size() == b[i].pts.size());
                for (size_t j = 0; j < a[i].pts.size(); ++j) {
                    assert(a[i].pts[j].y == b[i].pts[j].y);
                    if (i < 3) assert(a[i].pts[j].x + b[i].pts[j].x == 2*cx);
                    else assert(a[i].pts[j].x == b[i].pts[j].x);   // entrance and text are never flipped
                }
            }
            FakePort port; Hud6waDisplay display(port, profile, false);
            Batch batch = display.pictureBatch("circulation", cw, HudTexts(), true);
            assert(batch.calls.size() <= Config().maxBatch && batch.calls.size() <= 64);
            for (size_t i = 0; i < batch.calls.size(); ++i) assert(callOk(batch.calls[i], handlesOf(profile)));
        }
    }
    // A thin canvas and a tall/narrow glyph pin must reduce both axes uniformly, without clipping or oval rings.
    const char* canvases[] = {"10 20 29 99", "10 20 135 96"};
    const char* glyphs[] = {"11 21 28 98", "40 30 60 90"};
    for (size_t i = 0; i < 2; ++i) {
        setenv("NBT_HUD_CANVAS", canvases[i], 1); setenv("NBT_HUD_GLYPH", glyphs[i], 1);
        HudProfile profile = k6wa; applyHudEnv(profile);
        for (int cw = 0; cw <= 1; ++cw) {
            const int labels[] = {0,7,12};
            for (size_t n = 0; n < 3; ++n) {
                Picture pic;
                int h = circulationLayout(profile).side * (labels[n] > 9 ? 15 : 24) / 66;
                if (circulationLayout(profile).side < 66) --h;
                bool ok = roundaboutPicture(shapeFor(cw ? 33 : 34, false, 0), profile, pic, labels[n]);
                assert(ok == (!labels[n] || h >= 6));
                checkCirculation(picturePolygons(pic), profile, profile.glyph, labels[n], cw != 0);
            }
        }
    }
    unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_CANVAS");
}

// Known exits retain a radial arrow outside a circular ring; the circulation fallback is reserved for unknown angles.
static bool containsPoint(const Poly& p, double x, double y) {
    bool inside = false;
    for (size_t i = 0, j = p.pts.size()-1; i < p.pts.size(); j = i++) {
        Point a = p.pts[i], b = p.pts[j];
        if ((a.y > y) != (b.y > y) && x < (b.x-a.x)*(y-a.y)/(b.y-a.y)+a.x) inside = !inside;
    }
    return inside;
}

static int pictureColourAt(const Picture& p, double x, double y) {
    int colour = -1;
    for (size_t i = 0; i < p.size(); ++i)
        if (containsPoint(p[i].poly, x, y)) colour = p[i].colour;
    return colour;
}

static int roundForTest(double n) { return n < 0 ? (int)ceil(n-0.5) : (int)floor(n+0.5); }

static void nearPointSet(const Poly& actual, const Shape& expected, int tolerance = 1) {
    assert(expected.size() == 1 && actual.pts.size() == expected[0].pts.size());
    for (size_t i = 0; i < expected[0].pts.size(); ++i) {
        bool found = false;
        for (size_t j = 0; j < actual.pts.size(); ++j)
            if (abs(actual.pts[j].x-expected[0].pts[i].x) <= tolerance &&
                abs(actual.pts[j].y-expected[0].pts[i].y) <= tolerance) found = true;
        assert(found);
    }
}

static Shape expectedPolygon(const double* xy, size_t n, const RingLayout& l) {
    Poly poly; poly.type = kPolygon;
    for (size_t i = 0; i < n; ++i)
        poly.pts.push_back(shapes::pt(l.cx+roundForTest(xy[2*i]), l.cy+roundForTest(xy[2*i+1])));
    Shape out; out.push_back(poly); return out;
}

static void checkPictureBounds(const Picture& picture, const HudProfile& profile) {
    for (size_t i = 0; i < picture.size(); ++i) {
        const Poly& poly = picture[i].poly;
        assert(poly.type == kPolygon && poly.pts.size() >= 3 && poly.pts.size() <= 99);
        assert(area2(poly.pts) > 0);
        for (size_t j = 0; j < poly.pts.size(); ++j) {
            Point q = poly.pts[j];
            assert(q.x >= profile.canvas.x0 && q.x <= profile.canvas.x1);
            assert(q.y >= profile.canvas.y0 && q.y <= profile.canvas.y1);
        }
    }
}

static void checkKnownBase(const Picture& picture, const ShapeSpec& spec, const HudProfile& p, bool f30) {
    assert(spec.exit >= 1 && spec.exit <= 360 && picture.size() >= 4);
    RingLayout l = knownRingLayout(spec, p);
    assert(l.side > 0);
    if (f30) assert(l.cx == 62 && l.side == 66);   // translate the body; never change its diameter with the angle
    double scale = l.side/66.0, outer = 26.296875*scale, inner = 18.046875*scale;
    Shape circle; circle.push_back(picture[0].poly); circle.push_back(picture[1].poly);
    Rect bounds = boundsForTest(circle);
    assert(bounds.x0+bounds.x1 == 2*l.cx && bounds.y0+bounds.y1 == 2*l.cy);
    assert(bounds.x1-bounds.x0 == bounds.y1-bounds.y0);
    if (f30) assert(bounds.x1-bounds.x0 >= 52 && bounds.x1-bounds.x0 <= 53);
    bool hasInner = false, hasOuter = false;
    for (size_t i = 0; i < 2; ++i) {
        assert(picture[i].colour == (spec.exit == 360 ? p.fill : p.road));
        for (size_t j = 0; j < circle[i].pts.size(); ++j) {
            double dx = circle[i].pts[j].x-l.cx, dy = circle[i].pts[j].y-l.cy;
            double radius = sqrt(dx*dx+dy*dy);
            bool ri = fabs(radius-inner) <= 0.8, ro = fabs(radius-outer) <= 0.8;
            assert(ri || ro); hasInner |= ri; hasOuter |= ro;
        }
    }
    assert(hasInner && hasOuter);
    for (size_t i = 2; i < picture.size(); ++i) assert(picture[i].colour == p.fill);
    checkPictureBounds(picture, p);
    const Poly& head = picture.back().poly;
    assert(head.pts.size() == 7);
    if (spec.exit < 360) {
        Shape input; input.push_back(picture[picture.size()-2].poly);
        Rect entry = boundsForTest(input);
        assert(entry.x0+entry.x1 == 2*l.cx);
        assert(entry.x1-entry.x0 == 2*roundForTest(4.125*scale));   // input and exit use the ring's 8.25px stroke
        assert(entry.y0 == l.cy+roundForTest(inner));
        assert(entry.y1 > bounds.y1);   // the incoming bar must remain visible outside the circular body after fitting
        double a = spec.exit*3.141592653589793/180, dx = sin(a)*(spec.clockwise ? -1 : 1), dy = cos(a);
        double nx = -dy, ny = dx, base = (26.296875+8)*scale, tip = (26.296875+21.75)*scale;
        double wingBase = base-(186.0/256)*scale;
        const double points[] = {inner*dx+4.125*scale*nx, inner*dy+4.125*scale*ny,
                                 base*dx+4.125*scale*nx, base*dy+4.125*scale*ny,
                                 wingBase*dx+8.23828125*scale*nx, wingBase*dy+8.23828125*scale*ny,
                                 tip*dx, tip*dy,
                                 wingBase*dx-8.23828125*scale*nx, wingBase*dy-8.23828125*scale*ny,
                                 base*dx-4.125*scale*nx, base*dy-4.125*scale*ny,
                                 inner*dx-4.125*scale*nx, inner*dy-4.125*scale*ny};
        nearPointSet(head, expectedPolygon(points, 7, l));
        size_t farthest = 0;
        long radius2 = -1;
        for (size_t i = 0; i < head.pts.size(); ++i) {
            long x = head.pts[i].x-l.cx, y = head.pts[i].y-l.cy, r = x*x+y*y;
            if (r > radius2) { radius2 = r; farthest = i; }
        }
        double x = head.pts[farthest].x-l.cx, y = head.pts[farthest].y-l.cy;
        assert(fabs(x*dy-y*dx) <= 1.5);   // strict normal axis at the displayed angle, including clamped boundary inputs
        assert(fabs(x*dx+y*dy-tip) <= 1.0 && x*dx+y*dy > outer+10*scale);
        if (f30)
            for (size_t i = 0; i < picture.size(); ++i)
                for (size_t j = 0; j < picture[i].poly.pts.size(); ++j) {
                    Point q = picture[i].poly.pts[j];
                    long u = q.x-l.cx, v = q.y-l.cy;
                    if (q.x != head.pts[farthest].x || q.y != head.pts[farthest].y)
                        assert(u*u+v*v < radius2);   // an entrance footer cannot paint over the downward tip
                }
    } else if (f30) {
        assert(l.cx == 62 && l.cy == 29 && l.side == 66 && picture.size() == 4);
        const int mirror = spec.clockwise ? -1 : 1;
        const double input[] = {2.875*mirror,18,11.125*mirror,18,
                                11.125*mirror,45,2.875*mirror,45};
        const double output[] = {-12.125*mirror,18,-12.125*mirror,33.25,
                                 -16.23828125*mirror,32.5234375,-8.0*mirror,47,0.23828125*mirror,32.5234375,
                                 -3.875*mirror,33.25,-3.875*mirror,18};
        nearPointSet(picture[picture.size()-2].poly, expectedPolygon(input, 4, l), 0);
        nearPointSet(head, expectedPolygon(output, 7, l), 0);   // the sole nonnormal exception: approved C360
    }
    if (spec.exit % 90 == 0) {
        for (int progress = 45; progress < 360; progress += 90) {
            double a = progress*3.141592653589793/180, radius = (inner+outer)/2;
            double x = l.cx+sin(a)*radius*(spec.clockwise ? -1 : 1), y = l.cy+cos(a)*radius;
            assert(pictureColourAt(picture, x, y) == (progress < spec.exit ? p.fill : p.road));
        }
    }
}

static void checkKnownNumber(const Picture& numbered, const Picture& plain, const ShapeSpec& spec,
                             const HudProfile& profile, int number) {
    Shape actual = picturePolygons(numbered), body = picturePolygons(plain);
    samePolygons(actual, 0, body);
    for (size_t i = 0; i < plain.size(); ++i) assert(numbered[i].colour == plain[i].colour);
    RingLayout l = knownRingLayout(spec, profile);
    if (number < 1 || number > 99) { assert(numbered.size() == plain.size()); return; }
    int h = l.side*(number > 9 ? 18 : 24)/66;
    assert(h >= 6);
    Shape digits;
    hudterm::digits::drawNumber(number, l.cx, l.cy-h/2, h, digits);
    assert(numbered.size() == plain.size()+digits.size());
    samePolygons(actual, plain.size(), digits);
    const double hole = 18.046875*l.side/66.0-0.5;
    for (size_t i = plain.size(); i < numbered.size(); ++i) {
        assert(numbered[i].colour == profile.fill);
        for (size_t j = 0; j < numbered[i].poly.pts.size(); ++j) {
            Point q = numbered[i].poly.pts[j];
            double dx = q.x-l.cx, dy = q.y-l.cy;
            assert(dx*dx+dy*dy < hole*hole);
        }
    }
    sameRect(boundsForTest(actual), boundsForTest(body));
    checkPictureBounds(numbered, profile);
}

static void checkKnownBatch(const Picture& picture, const HudProfile& profile) {
    FakePort port; Hud6waDisplay display(port, profile, false);
    Batch batch = display.pictureBatch("known ring", picture, HudTexts(), true);
    assert(batch.calls.size() <= Config().maxBatch && batch.calls.size() <= 64);
    for (size_t i = 0; i < batch.calls.size(); ++i) assert(callOk(batch.calls[i], handlesOf(profile)));
}

static void testKnownRoundabouts() {
    unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_CANVAS");
    const int widths[] = {126,176,120,0}, heights[] = {77,126,72,0};
    const int labels[] = {0,1,2,3,4,5,6,7,8,9,12,99,-1,100};
    unsigned angles = 0;
    for (size_t p = 0; p < 4; ++p) {
        HudProfile profile = k6wa; if (widths[p]) fitMeasured(widths[p], heights[p], profile);
        profile.nHide = 8; for (int h = 0; h < 8; ++h) profile.hide[h] = 20+h;
        for (int angle = 1; angle <= 360; ++angle) {
            Picture pictures[2];
            for (int cw = 0; cw <= 1; ++cw) {
                ShapeSpec spec = shapeFor(cw ? 33 : 34, true, angle);
                assert(spec.exit == (angle < 30 ? 30 : angle > 330 && angle < 360 ? 330 : angle));
                assert(roundaboutPicture(spec, profile, pictures[cw]));
                checkKnownBase(pictures[cw], spec, profile, p == 0);
                Picture seven; assert(roundaboutPicture(spec, profile, seven, 7));
                checkKnownNumber(seven, pictures[cw], spec, profile, 7);
                checkKnownBatch(seven, profile);
                if (angle == 1 || angle % 45 == 0 || angle == 359)
                    for (size_t n = 0; n < sizeof(labels)/sizeof(labels[0]); ++n) {
                        Picture numbered;
                        assert(roundaboutPicture(spec, profile, numbered, labels[n]));
                        checkKnownNumber(numbered, pictures[cw], spec, profile, labels[n]);
                        checkKnownBatch(numbered, profile);
                    }
                ++angles;
            }
            RingLayout ccw = knownRingLayout(shapeFor(34, true, angle), profile);
            RingLayout cw = knownRingLayout(shapeFor(33, true, angle), profile);
            assert(ccw.side == cw.side && ccw.cy == cw.cy && pictures[0].size() == pictures[1].size());
            for (size_t i = 0; i < pictures[0].size(); ++i) {
                Poly reflected = pictures[0][i].poly;
                for (size_t j = 0; j < reflected.pts.size(); ++j)
                    reflected.pts[j].x = cw.cx-(reflected.pts[j].x-ccw.cx);
                Shape expected; expected.push_back(reflected);
                // A centred input rectangle is its own mirror even if its winding remains unchanged.
                nearPointSet(pictures[1][i].poly, expected, 0);
            }
        }
    }
    assert(angles == 2880);
}

// An upward exit can translate the circle down past its original footer: a rectangle wholly inside the ring
// is not a visible entrance. Check native output against the actual circle, including valid top-aligned pins.
static void testKnownEntryVisibility() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH");
    const int angles[] = {170,179,180,190};
    for (int p = 0; p < 5; ++p) {
        if (p == 2) setenv("NBT_HUD_GLYPH", "20 0 50 30", 1);
        if (p == 3) setenv("NBT_HUD_GLYPH", "20 0 120 60", 1);
        if (p == 4) {
            setenv("NBT_HUD_CANVAS", "10 20 209 149", 1);
            setenv("NBT_HUD_GLYPH", "30 20 60 50", 1);
        }
        HudProfile profile = k6wa; applyHudEnv(profile);
        if (p == 1) fitMeasured(199, 129, profile);
        for (size_t a = 0; a < sizeof(angles)/sizeof(angles[0]); ++a)
            for (int cw = 0; cw <= 1; ++cw) {
                ShapeSpec spec = shapeFor(cw ? 33 : 34, true, angles[a]);
                Picture picture; assert(roundaboutPicture(spec, profile, picture));
                checkKnownBase(picture, spec, profile, false);
                Shape circle, input;
                circle.push_back(picture[0].poly); circle.push_back(picture[1].poly);
                input.push_back(picture[picture.size()-2].poly);
                Rect body = boundsForTest(circle), entrance = boundsForTest(input);
                assert(entrance.y0 <= body.y1 && entrance.y1 >= body.y1+(p < 2 ? 2 : 1));
                assert(entrance.y1 <= profile.canvas.y1);
                Picture numbered; assert(roundaboutPicture(spec, profile, numbered, 7));
                checkKnownNumber(numbered, picture, spec, profile, 7);
                checkKnownBatch(numbered, profile);
            }
    }
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH");
}

// Read the actual serialized picture, so these checks cover arrowPicture and the real terminal batch.
static Picture batchPicture(const Batch& batch) {
    Picture picture;
    uint8_t colour = 0;
    for (size_t i = 0; i < batch.calls.size(); ++i) {
        const Call& call = batch.calls[i];
        if (call.fkt == kSetFillColor) colour = call.payload[2];
        if (call.fkt != kAddPolygon) continue;
        Item item; item.colour = colour; item.poly.type = (PolyType)call.payload[4];
        unsigned n = call.payload[5];
        assert(call.payload.size() == 6 + n * 4);
        for (unsigned j = 0; j < n; ++j)
            item.poly.pts.push_back(shapes::pt((int16_t)rdBe16(&call.payload[6 + j * 4]),
                                              (int16_t)rdBe16(&call.payload[8 + j * 4])));
        picture.push_back(item);
    }
    return picture;
}

static Rect pictureBounds(const Picture& picture) {
    assert(!picture.empty());
    Rect box = { 32767, 32767, -32768, -32768 };
    for (size_t i = 0; i < picture.size(); ++i)
        for (size_t j = 0; j < picture[i].poly.pts.size(); ++j) {
            const Point& pt = picture[i].poly.pts[j];
            box.x0 = std::min(box.x0, pt.x); box.x1 = std::max(box.x1, pt.x);
            box.y0 = std::min(box.y0, pt.y); box.y1 = std::max(box.y1, pt.y);
        }
    return box;
}

static void samePictureItems(const Picture& actual, const Picture& expected, size_t offset = 0);

// The 6wa's measured HUD field as #318 knew it (no iDrive look): the unified art draws it, with the profile's route and
// lane handles. The real k6wa on a 126x77 buffer takes #420's look instead (testLookPrecedence); this is the k6wa after
// the look has given way, and the field #318's own tests were written on.
static HudProfile unifiedField() {
    HudProfile p = k6wa;
    p.bmwFarLook = false;
    fitMeasured(126, 77, p);
    return p;
}

static void testReadableHudArrows() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH");
    HudProfile profile = unifiedField();
    std::map<int,Picture> baseline;
    // #318 review: the unified art is the picture with glyphs on; an explicit NBT_HUD_GLYPHS=0 is main's kill switch and
    // draws main's parametric arrow instead (testGlyphKillSwitch). The two passes are therefore the same configuration
    // twice: the art has to be deterministic.
    for (int pass = 0; pass < 2; ++pass) {
        setenv("NBT_HUD_GLYPHS","1",1);
        FakePort port; Hud6waDisplay display(port,profile,false);
        for (int type = 0; type <= 60; ++type) {
            ShapeSpec spec = shapeFor(type,true,90);
            if (spec.kind == kShapeRoundabout) continue;
            Picture pic = batchPicture(display.showBatch(true,HudTexts(),spec));
            if (!pass) baseline[type] = pic; else samePictureItems(pic,baseline[type]);
            Rect bounds = pictureBounds(pic);
            assert(std::max(bounds.x1-bounds.x0,bounds.y1-bounds.y0) >= 40);
            for (size_t i = 0; i < pic.size(); ++i) {
                assert(area2(pic[i].poly.pts) > 0 && pic[i].poly.pts.size() <= 99);
                for (size_t j = 0; j < pic[i].poly.pts.size(); ++j) {
                    const Point& q = pic[i].poly.pts[j];
                    assert(q.x >= 0 && q.x <= 125 && q.y >= 0 && q.y <= 76);
                }
            }
            if (spec.kind == kShapeFlag) {
                assert(pic.size() == 2 && pic[0].colour == profile.fill && pic[1].colour == profile.edge);
                assert(pic[0].poly.pts.size() == 18 && pic[1].poly.pts.size() == 16);
            }
        }
        const int pairs[][2] = {{5,6},{7,8},{9,10},{11,12},{13,14},{21,22},{25,26},{27,28}};
        for (size_t pair = 0; pair < sizeof(pairs)/sizeof(pairs[0]); ++pair) {
            const Picture& left = baseline[pairs[pair][0]]; const Picture& right = baseline[pairs[pair][1]];
            assert(left.size() == right.size());
            for (size_t i = 0; i < left.size(); ++i) {
                assert(left[i].colour == right[i].colour && left[i].poly.pts.size() == right[i].poly.pts.size());
                for (size_t j = 0; j < left[i].poly.pts.size(); ++j) {
                    const Point& a = left[i].poly.pts[j];
                    const Point& b = right[i].poly.pts[right[i].poly.pts.size()-1-j];
                    assert(a.x+b.x == 124 && a.y == b.y);
                }
            }
        }
    }
    unsetenv("NBT_HUD_GLYPHS");
    printf("  unified F30 arrows: identical passes, native bounds, exact mirrors and 16-facet pin window\n");
}

static void testReadableHudCompatibility() {
    for (int mode = 0; mode < 2; ++mode)
        for (int layout = 0; layout < 6; ++layout) {
            setenv("NBT_HUD_GLYPHS", mode ? "1" : "0", 1);
            if (layout == 3) setenv("NBT_HUD_GLYPH", "4 5 34 35", 1);
            else unsetenv("NBT_HUD_GLYPH");
            if (layout == 4) setenv("NBT_HUD_CANVAS", "0 0 125 76", 1);
            else unsetenv("NBT_HUD_CANVAS");
            HudProfile profile = k6wa; applyHudEnv(profile);
            if (layout == 1) fitMeasured(176, 126, profile);
            if (layout == 2) fitMeasured(120, 72, profile);
            if (layout >= 3) fitMeasured(126, 77, profile);
            if (layout == 5) profile.glyph = Rect{5, 6, 30, 35};
            FakePort port; Hud6waDisplay display(port, profile, false);
            for (int type = 0; type <= 60; ++type) {
                ShapeSpec spec = shapeFor(type, true, 90);
                if (spec.kind == kShapeRoundabout) continue;   // shared ring renderer is tested separately
                Picture pic;
                if (!mbxManeuver(spec, profile, pic)) {
                    Shape source, fitted; drawShape(spec, source); fitShape(source, profile.glyph, fitted);
                    for (size_t i = 0; i < fitted.size(); ++i) {
                        Item item; item.colour = profile.fill; item.poly = fitted[i]; pic.push_back(item);
                    }
                }
                Batch expected = display.pictureBatch("legacy", pic, HudTexts(), false);
                Batch actual = display.showBatch(true, HudTexts(), spec);
                assert(actual.calls.size() == expected.calls.size());
                for (size_t i = 0; i < actual.calls.size(); ++i)
                    assert(actual.calls[i].fkt == expected.calls[i].fkt && actual.calls[i].payload == expected.calls[i].payload);
            }
        }
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_GLYPHS");
    printf("  F20, cluster, MINI and manually pinned ordinary pictures retain their fitting\n");
}

static void testGlyphBatchBudget() {
    unsigned largest = 0;
    const int widths[] = {0, 126, 176, 120}, heights[] = {0, 77, 126, 72};
    for (int mode = 0; mode < 2; ++mode) {
        setenv("NBT_HUD_GLYPHS", mode ? "1" : "0", 1);
        for (int layout = 0; layout < 4; ++layout) {
            HudProfile profile = k6wa;
            if (layout) fitMeasured(widths[layout], heights[layout], profile);
            profile.nHide = 8;
            for (int i = 0; i < profile.nHide; ++i) profile.hide[i] = 21 + i;
            FakePort port; Hud6waDisplay display(port, profile, false);
            for (int type = 0; type <= 60; ++type)
                for (int angle = 0; angle <= 360; angle += 90) {
                    // showBatch uses the production fitter; add the worst-case previous-route cleanup to that picture.
                    Batch normal = display.showBatch(true, HudTexts(), shapeFor(type, true, angle));
                    Batch complete = display.pictureBatch("budget", batchPicture(normal), HudTexts(), true);
                    // #318 review: main's 32-call admission refuses this picture; the per-terminal cap (batchCap, set
                    // in nav_core) admits it only because this profile opts into a path that builds more.
                    if (complete.calls.size() > kDefaultMaxBatch) {
                        Config tight; tight.handles = handlesOf(profile);
                        hudterm::Core refused(tight);
                        refused.setLink(true, 0x2077, 0); refused.setHost(0x0123, 0);
                        assert(refused.submit(complete, 0) != kQueued);
                        assert(batchCap(profile, false) == kOptInMaxBatch);
                    }
                    Config config; config.handles = handlesOf(profile);
                    config.maxBatch = batchCap(profile, false);
                    hudterm::Core terminal(config);
                    terminal.setLink(true, 0x2077, 0); terminal.setHost(0x0123, 0);
                    assert(terminal.submit(complete, 0) == kQueued);
                    largest = std::max(largest, (unsigned)complete.calls.size());
                }
        }
    }
    unsetenv("NBT_HUD_GLYPHS");
    assert(largest > kDefaultMaxBatch && largest <= kOptInMaxBatch);
    printf("  production glyph batches: maximum %u calls with fresh texts, eight hides and old-route cleanup\n", largest);
}

static void testLanes() {
    std::vector<kombinav::AaLane> lanes = threeLanes();
    Picture p;
    assert(drawLanes(lanes, k6wa.lanes, 3, 4, p));
    assert(p.size() == 3 && p[0].colour == 3 && p[1].colour == 3 && p[2].colour == 4);
    checkPicture(p, "lanes");
    std::vector<kombinav::AaLane> none;
    assert(!drawLanes(none, k6wa.lanes, 3, 4, p) && p.size() == 3);
    std::vector<kombinav::AaLane> many(5, kombinav::AaLane(5, kombinav::LaneDirection(1, false)));
    assert(!drawLanes(many, k6wa.lanes, 3, 4, p));               // 25 arrows: no lane picture rather than a mess
    for (int n = 1; n <= 8; ++n)                                 // every shape, up to 8 lanes: on the canvas
        for (int shape = 0; shape <= 9; ++shape) {
            std::vector<kombinav::AaLane> l(n, oneLane(shape, false));
            l[0][0].highlighted = true;
            Picture q;
            assert(drawLanes(l, k6wa.lanes, 3, 4, q) && q.size() == (size_t)n && q[n - 1].colour == 4);
            checkPicture(q, "lanes");
            for (size_t i = 0; i < q.size(); ++i)
                for (size_t k = 0; k < q[i].poly.pts.size(); ++k) assert(onCanvas(q[i].poly.pts[k]));
        }
}

static NavView timed(int type, const char* road, const char* dist, int unit, int64_t m, int64_t s) {
    NavView v = view(type, road, dist, unit, m);
    v.has_step_s = s >= 0;
    v.step_s = s;
    return v;
}

static size_t callsOn(const Batch& b, uint16_t h) {
    size_t n = 0;
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].handle() == h) ++n;
    return n;
}

static size_t fills(const Batch& b) {
    size_t n = 0;
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kSetFillColor) ++n;
    return n;
}

// Roundabouts use one common static picture far and near, independently of glyph mode or a supplied number.
static void testKnownRoundaboutDriver() {
    HudProfile profile = unifiedField();
    const int angles[] = {1,90,225,359,360};
    {   // #318 review: the ring is the glyphs-on picture on this HUD; glyphs=0 keeps main's (testGlyphKillSwitch).
        setenv("NBT_HUD_GLYPHS", "1", 1);
        for (int type = 33; type <= 34; ++type)
            for (size_t a = 0; a < sizeof(angles)/sizeof(angles[0]); ++a)
                for (int label = 0; label <= 1; ++label) {
                    FakePort port; Hud6waDisplay display(port, profile, false);
                    NavView v = timed(type, "Ring Road", "800", 1, 800, 60);
                    v.has_exit_angle = true; v.exit_angle = angles[a];
                    v.has_exit_number = label != 0; v.exit_number = 7;
                    assert(display.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
                    assert(port.batches.size() == 1 && !display.nearShown() && display.routeStage() == 0);
                    Picture expected;
                    assert(ring60::picture(shapeFor(type, true, angles[a]), profile, expected, label ? 7 : 0));
                    Shape expectedShape = picturePolygons(expected);
                    Shape far = packetPolygons(port.batches[0]);
                    assert(far.size() == expectedShape.size()); samePolygons(far, 0, expectedShape);
                    v.step_m = 280; v.step_s = 15;
                    assert(!display.sameManeuver(v, 1));
                    assert(display.keepUp(v, 1) == ClusterDisplay::kOk && port.batches.size() == 1);
                    v.step_m = 100; v.step_s = 5;
                    assert(!display.sameManeuver(v, 2));
                    assert(display.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
                    assert(port.batches.size() == 2 && !display.nearShown() && display.routeStage() == 0);
                    Shape near = packetPolygons(port.batches[1]);
                    assert(near.size() == far.size()); samePolygons(near, 0, far);
                    assert(callsOn(port.batches[0], 7) == 0 && callsOn(port.batches[0], 8) == 0);
                    assert(callsOn(port.batches[1], 7) == 0 && callsOn(port.batches[1], 8) == 0);
                    v.step_m = 0; v.step_s = 0;
                    assert(!display.sameManeuver(v, 3));
                    assert(display.keepUp(v, 3) == ClusterDisplay::kOk && port.batches.size() == 2);
                }
    }
    unsetenv("NBT_HUD_GLYPHS");

    // Switching from an ordinary junction clears its dirty overlay in the first roundabout batch, exactly once. On the
    // measured F30 HUD, where a roundabout is the ring picture and owns no annotation; the F20 keeps main's roundabout
    // junction view and is covered by testRoundaboutJunctionScope (review of #318).
    HudProfile hud = unifiedField();
    FakePort port; Hud6waDisplay display(port, hud, false);
    NavView turn = timed(8, "Testroad", "200", 1, 280, 15);
    assert(display.showManeuver(turn, 0, true, true) == ClusterDisplay::kOk);
    // Roads and the stage-4 route in the picture's batch (the merge's flow; #318 drew the route in a batch of its own).
    assert(port.batches.size() == 1 && display.nearShown() && display.routeStage() == 4);
    NavView ring = timed(34, "Ring Road", "100", 1, 100, 8);
    ring.has_exit_angle = true; ring.exit_angle = 225;
    ring.has_exit_number = true; ring.exit_number = 7;
    assert(display.showManeuver(ring, 1, true, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 2 && !display.nearShown() && display.routeStage() == 0);
    const Batch& first = port.batches[1];
    assert(callsOn(first, 7) == 1 && callsOn(first, 8) == 1);
    for (size_t i = 0; i < first.calls.size(); ++i)
        if (first.calls[i].handle() == 7 || first.calls[i].handle() == 8)
            assert(first.calls[i].fkt == kRemoveAllItems);
    ring.exit_angle = 90;
    assert(display.showManeuver(ring, 2, true, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 3 && callsOn(port.batches[2], 7) == 0 && callsOn(port.batches[2], 8) == 0);
    assert(display.showManeuver(turn, 3, true, false) == ClusterDisplay::kOk);
    // The turn's junction view again, its route in the same batch (the merge's flow).
    assert(port.batches.size() == 4 && display.nearShown() && callsOn(port.batches.back(), 7) > 0);
}

// Rendering clamps near-parallel exits while preserving the phone's original angle and the distinct full circuit.
static void testRoundaboutAngleLimits() {
    struct Case { bool has; int raw, shown; };
    const Case cases[] = {{true,1,30},{true,29,30},{true,30,30},{true,31,31},
                          {true,329,329},{true,330,330},{true,331,330},{true,359,330},{true,360,360},
                          {true,0,0},{true,-1,0},{true,361,0},{false,1,0},{false,359,0}};
    HudProfile profile = unifiedField();
    {   // #318 review: on this HUD the roundabout is the ring picture in glyphs mode only; glyphs=0 keeps main's
        // arrow and its junction view, which is covered by testRoundaboutJunctionScope.
        setenv("NBT_HUD_GLYPHS", "1", 1);
        for (int type = 33; type <= 34; ++type)
            for (size_t i = 0; i < sizeof(cases)/sizeof(cases[0]); ++i)
                for (int numbered = 0; numbered < 2; ++numbered) {
                    const Case& c = cases[i];
                    assert(shapeFor(type,c.has,c.raw).exit == c.shown);
                    NavView input = timed(type,"Ring Road","100",1,100,8);
                    input.has_exit_angle = c.has; input.exit_angle = c.raw;
                    input.has_exit_number = numbered != 0; input.exit_number = 1;
                    FakePort rawPort, shownPort;
                    Hud6waDisplay rawDisplay(rawPort,profile,false), shownDisplay(shownPort,profile,false);
                    assert(rawDisplay.showManeuver(input,0,true,true) == ClusterDisplay::kOk);
                    assert(input.has_exit_angle == c.has && input.exit_angle == c.raw);
                    NavView shown = input; shown.has_exit_angle = c.shown != 0; shown.exit_angle = c.shown;
                    assert(shownDisplay.showManeuver(shown,0,true,true) == ClusterDisplay::kOk);
                    assert(rawPort.batches.size() == 1 && shownPort.batches.size() == 1);
                    const Batch& a = rawPort.batches[0]; const Batch& b = shownPort.batches[0];
                    assert(a.calls.size() == b.calls.size());
                    for (size_t k = 0; k < a.calls.size(); ++k)
                        assert(a.calls[k].fkt == b.calls[k].fkt && a.calls[k].payload == b.calls[k].payload);
                }
    }
    unsetenv("NBT_HUD_GLYPHS");
}

// The near stage through the driver: the arrow first, the junction view (roads in 5/6, route in 7/8) at the main
// prompt, the route's stages on the way in, held while a route waits, all drawn again after lost work, the route
// emptied for the next maneuver's arrow, and the clear putting 7/8 back.
// The display's guard (cluster/hudterm_junction.hpp junctionFits) checks what is drawn: the junction laid out on the
// F20 and scaled onto the picture area (fitPicture). Counted below on the F30's 126x77 HUD. With the glyph box against
// the canvas's edge some arrowheads leave it, and near those the display keeps the plain arrow (and says so) instead of
// a junction view with its way cut off. A buffer measured while a view is up drops that view, laid out for the old one.
static void testJunctionFits() {
    const int st = Hud6waDisplay::kStages;
    HudProfile hud = k6wa;
    fitMeasured(126, 77, hud);
    HudProfile edge = hud;
    const Rect corner = { 95, 46, 125, 76 };                     // the glyph box in the canvas's bottom-right corner
    edge.glyph = corner;
    int fits = 0, cut = 0, edgeCut = 0, cutType = -1, cutAngle = 0;
    for (int t = 0; t <= 60; ++t)
        for (int a = 0; a <= 360; a += 45) {
            Layout L;
            if (!junctionLayout(t, true, a, false, 0, k6wa.glyph, k6wa.canvas.y1, L)) continue;   // as the display does
            if (junctionFits(L, st, hud.canvas, k6wa.glyph, k6wa.canvas.y1 + 1, hud.glyph, hud.canvas.y1 + 1))
                ++fits;
            else
                ++cut;
            if (!junctionFits(L, st, edge.canvas, k6wa.glyph, k6wa.canvas.y1 + 1, edge.glyph, edge.canvas.y1 + 1)) {
                if (cutType < 0) { cutType = t; cutAngle = a; }
                ++edgeCut;
            }
        }
    assert(fits > 0 && edgeCut > 0);

    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, edge, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(cutType, "Testroad", "300", 7, 280, 19);    // near: the junction view would be due
    v.has_exit_angle = true;
    v.exit_angle = cutAngle;
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(!d.nearShown() && logged("junction view would leave the 126x77 picture buffer"));

    g_log.clear();
    FakePort port2;
    Hud6waDisplay d2(port2, k6wa, false);
    d2.setLog(&logFn, NULL);
    NavView w = timed(8, "Testroad", "300", 7, 280, 19);
    assert(d2.showManeuver(w, 0, true, true) == ClusterDisplay::kOk && d2.nearShown());   // the F20 field: it fits
    port2.mw = 126;                                                         // the terminal answers ImageGetSize
    port2.mh = 77;
    assert(d2.showManeuver(w, 1, false, false) == ClusterDisplay::kOk);   // whose health check takes the measure
    assert(logged("HUD picture buffer measured 126x77") && d2.nearShown());   // checked again: it fits there too
    printf("  junctionFits scaled onto 126x77: %d fit, %d plain arrow; box in the corner: %d plain arrow (first type %d"
           " angle %d); a re-measure checks the view again\n", fits, cut, edgeCut, cutType, cutAngle);
}

// The guidance moves between the HUD (126 x 77) and the cluster (176 x 126) with the iDrive setting, and each
// measurement is fitted from the profile as given: the factory box scales with either measured field,
// rather than keeping the HUD's small box or the F20's right-shifted cluster box.
static void testRefitFromProfile() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = view(8, "Testroad", "300", 7, 300);
    port.mw = 126;
    port.mh = 77;
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(logged("HUD picture buffer measured 126x77: canvas 0,0-125,76 glyph 37,23-82,68"));
    port.mw = 176;
    port.mh = 126;
    assert(d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk);
    assert(logged("HUD picture buffer measured 176x126: canvas 0,0-175,125 glyph 52,38-115,111"));
    g_log.clear();
    port.mw = 126;
    port.mh = 77;
    assert(d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
    assert(logged("HUD picture buffer measured 126x77: canvas 0,0-125,76 glyph 37,23-82,68"));
    printf("  refit from the profile: HUD 126x77 (factory box), cluster 176x126 (scaled factory box), HUD again\n");
}

static void testJunctionDriver() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(8, "Testroad", "0.5", 5, 800, 60);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && !d.nearShown() && d.routeStage() == 0);
    assert(callsOn(port.batches[0], 7) == 0 && callsOn(port.batches[0], 8) == 0);
    v = timed(8, "Testroad", "0.3", 5, 450, 30);
    assert(!d.sameManeuver(v, 1));
    v = timed(8, "Testroad", "300", 7, 280, 19);                  // the main prompt
    assert(d.sameManeuver(v, 2) && logged("NEAR type 8: 19 s, 280 m: junction view"));
    assert(d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 2 && d.nearShown() && d.routeStage() == 4 && d.visibleRoute() == 7);
    const Batch& j = port.batches[1];                             // the roads and the route, one batch
    assert(j.label == "redraw" && j.slot == kSlotMain && j.calls.size() == 18);
    expectCall(j.calls[0], kRemoveAllItems, 6);
    expectCall(j.calls[1], kSetFillColor, 6);
    assert(j.calls[1].payload[2] == 7);
    expectCall(j.calls[2], kAddPolygon, 6);
    expectCall(j.calls[3], kSetFillColor, 6);
    assert(j.calls[3].payload[2] == 3);
    expectCall(j.calls[4], kAddPolygon, 6);
    expectCall(j.calls[5], kRemoveAllItems, 7);
    expectCall(j.calls[6], kSetFillColor, 7);
    assert(j.calls[6].payload[2] == 7);
    expectCall(j.calls[7], kAddPolygon, 7);
    expectCall(j.calls[8], kSetFillColor, 7);
    assert(j.calls[8].payload[2] == 4);
    expectCall(j.calls[9], kAddPolygon, 7);
    expectCall(j.calls[10], kSwitchVisibility, 5);
    assert(rdBe16(&j.calls[10].payload[2]) == 6);
    expectCall(j.calls[11], kSwitchVisibility, 8);                // 8 -> 7, as the factory navigation swaps it
    assert(rdBe16(&j.calls[11].payload[2]) == 7);
    expectCall(j.calls[12], kRemoveAllItems, 5);
    expectCall(j.calls[13], kRemoveAllItems, 8);
    assert(logged("REDRAW type 8 -> junction view, arrow +90") && logged("ROUTE stage 4/4"));

    // The stages: down only, held while a route waits.
    v.step_m = 200;                                               // 4 * 200 / 280 = 2.9: stage 3
    assert(!d.sameManeuver(v, 3) && d.keepUp(v, 3) == ClusterDisplay::kOk);
    assert(port.batches.size() == 3 && d.routeStage() == 3 && d.visibleRoute() == 8);
    const Batch& r = port.batches[2];
    assert(r.label == "route" && r.slot == kSlotRoute && r.full && r.calls.size() == 7);
    expectCall(r.calls[0], kRemoveAllItems, 8);
    expectCall(r.calls[5], kSwitchVisibility, 7);
    assert(rdBe16(&r.calls[5].payload[2]) == 8);
    expectCall(r.calls[6], kRemoveAllItems, 7);
    v.step_m = 250;                                               // back up a little: stays at 3
    assert(d.keepUp(v, 4) == ClusterDisplay::kOk && port.batches.size() == 3);
    v.step_m = 100;
    port.wait = true;
    assert(d.keepUp(v, 5) == ClusterDisplay::kOk && port.batches.size() == 3 && d.routeStage() == 3);
    port.wait = false;
    assert(d.keepUp(v, 6) == ClusterDisplay::kOk && port.batches.size() == 4 && d.routeStage() == 2);

    // Lost work: the junction view and its route again, together.
    port.ep = 1;
    assert(d.sameManeuver(v, 7));
    assert(d.showManeuver(v, 7, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 5 && port.batches[4].label == "redraw" && callsOn(port.batches[4], 8) > 2);
    assert(d.routeStage() == 2);

    // The next maneuver, far off: its arrow, and both route buffers emptied in the same batch.
    NavView v2 = timed(7, "Sample Way", "0.6", 5, 1000, 70);
    assert(d.showManeuver(v2, 8, true, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 6 && !d.nearShown() && d.routeStage() == 0);
    const Batch& a = port.batches[5];
    Shape s;
    drawShape(shapeFor(7, false, 0), s);
    assert(a.label == "maneuver" && a.calls.size() == 2 + s.size() + 2 + 2 + 3 + 1);
    expectCall(a.calls[3 + s.size()], kRemoveAllItems, 8);         // the route on show first, right after the switch
    expectCall(a.calls[4 + s.size()], kRemoveAllItems, 7);
    assert(d.keepUp(v2, 9) == ClusterDisplay::kOk && port.batches.size() == 6);
    NavView v3 = timed(7, "Other Way", "0.5", 5, 900, 60);        // another arrow: the route is already empty
    assert(d.showManeuver(v3, 10, true, false) == ClusterDisplay::kOk);
    assert(callsOn(port.batches[6], 7) == 0 && callsOn(port.batches[6], 8) == 0);

    // A roundabout already near: its junction view at once, with the exit number in the route's colour.
    NavView ra = timed(32, "Ring Road", "150", 1, 150, 12);
    ra.has_exit_angle = true;
    ra.exit_angle = 270;
    ra.has_exit_number = true;
    ra.exit_number = 3;
    assert(d.showManeuver(ra, 11, true, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 8 && d.nearShown() && logged("junction view at once"));
    assert(logged("exit 3 |"));
    const Batch& rb = port.batches[7];
    assert(rb.label == "maneuver" && fills(rb) == 5 && rb.calls[rb.calls.size() - 1].fkt == kSetVisibility);
    assert(d.routeStage() == 4);

    // The destination keeps its flag, near or not.
    NavView dest = timed(39, "Example Close", "50", 1, 50, 5);
    assert(d.showManeuver(dest, 12, true, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 9 && !d.nearShown() && !d.sameManeuver(dest, 13));
    assert(callsOn(port.batches[8], 7) == 1 && callsOn(port.batches[8], 8) == 1);   // the roundabout's route emptied

    // The #318 case: a 126x77 field where its unified ring is what draws (6wa-f30; the 6wa's own HUD field takes #420's
    // look there, see testLookPrecedence). A known roundabout keeps one standalone picture, no route overlay.
    {
        FakePort rp(k6waF30); Hud6waDisplay rd(rp, k6waF30, false);
        NavView ra2 = timed(32, "Ring Road", "150", 1, 150, 12);
        ra2.has_exit_angle = true; ra2.exit_angle = 270;
        ra2.has_exit_number = true; ra2.exit_number = 3;
        assert(rd.showManeuver(ra2, 11, true, false) == ClusterDisplay::kOk);
        assert(rp.batches.size() == 1 && !rd.nearShown() && rd.routeStage() == 0);
        assert(rp.batches[0].label == "maneuver" && callsOn(rp.batches[0], 7) == 0 && callsOn(rp.batches[0], 8) == 0);
        assert(callsOn(rp.batches[0], 6) > 0);   // the ring is drawn into the picture buffer
    }

    // The clear puts the route overlay back as the factory navigation leaves it: both empty, 8 on show.
    std::string detail;
    assert(d.clear(&detail));
    const Batch c = port.batches.back();
    assert(c.slot == kSlotAll && c.calls.size() == 20 && d.visibleRoute() == 8);
    expectCall(c.calls[5], kRemoveAllItems, 7);
    expectCall(c.calls[6], kRemoveAllItems, 8);
    expectCall(c.calls[7], kSwitchVisibility, 7);
    assert(rdBe16(&c.calls[7].payload[2]) == 8);

    // Off: never a junction view, and the clear leaves 7/8 alone.
    FakePort po;
    Hud6waDisplay off(po, k6wa, false);
    off.setSettings(arrows());
    NavView close = timed(8, "Testroad", "50", 1, 50, 5);
    assert(off.showManeuver(close, 0, true, true) == ClusterDisplay::kOk && po.batches.size() == 1);
    assert(!off.nearShown() && !off.sameManeuver(close, 1) && off.clearBatch().calls.size() == 17);

    // Shadow mode: worked out and logged, nothing sent.
    g_log.clear();
    FakePort ps;
    Hud6waDisplay sh(ps, k6wa, true);
    sh.setLog(&logFn, NULL);
    assert(sh.showManeuver(close, 0, true, true) == ClusterDisplay::kOk && ps.batches.empty());
    assert(logged("ROUTE stage 4/4") && logged("[shadow] 21D ImageAddPolygon h7"));
}

// Where the first call of fkt on handle h is in b (-1: none).
static int callAt(const Batch& b, uint16_t fkt, uint16_t h) {
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == fkt && b.calls[i].handle() == h) return (int)i;
    return -1;
}

// The picture's and the route's buffers switched back to back, after everything is drawn into them.
static bool switchedTogether(const Batch& b, uint16_t pic, uint16_t route) {
    int sp = callAt(b, kSwitchVisibility, pic), sr = callAt(b, kSwitchVisibility, route);
    if (sp < 0 || sr != sp + 1) return false;
    for (size_t i = sp; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kAddPolygon || b.calls[i].fkt == kSetFillColor) return false;
    return true;
}

// A junction view and its route show together (car, 2026-11-23: the roads first and the arrow half a second later, or
// the last junction's arrow over the new roads): both drawn hidden in one batch, then their buffers switched back to
// back. The route's later stages go on their own.
static void testJunctionTogether() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(36, "Testroad", "0.5", 5, 800, 60);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
    v = timed(36, "Testroad", "300", 7, 280, 19);                  // the main prompt
    assert(d.sameManeuver(v, 1) && d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 2 && d.nearShown() && d.routeStage() == 4 && d.visibleRoute() == 7);
    const Batch& j = port.batches[1];
    assert(j.label == "redraw" && j.slot == kSlotMain && switchedTogether(j, 5, 8));
    assert(callAt(j, kRemoveAllItems, 8) > callAt(j, kSwitchVisibility, 8) && logged("ROUTE stage 4/4"));

    NavView w = timed(7, "Sample Way", "150", 1, 150, 12);         // the next junction, already near
    assert(d.showManeuver(w, 2, true, false) == ClusterDisplay::kOk && port.batches.size() == 3 && d.nearShown());
    assert(port.batches[2].label == "maneuver" && switchedTogether(port.batches[2], 6, 7) && d.visibleRoute() == 8);
    w.step_m = 60;                                                  // 4 * 60 / 150 = 1.6: stage 2, on its own
    assert(!d.sameManeuver(w, 3) && d.keepUp(w, 3) == ClusterDisplay::kOk && port.batches.size() == 4);
    assert(port.batches[3].label == "route" && d.routeStage() == 2);

    // Too long for one batch (a roundabout's junction view with eight hides): the route drawn into its hidden buffer
    // in a batch just before, and both still switched back to back in the picture's batch.
    HudProfile many = k6wa;
    many.nHide = 8;
    for (int i = 0; i < 8; ++i) many.hide[i] = (uint16_t)(30 + i);
    FakePort pf(many);
    Hud6waDisplay f(pf, many, false);
    assert(f.showManeuver(timed(8, "Testroad", "100", 1, 100, 8), 0, true, true) == ClusterDisplay::kOk);
    assert(pf.batches.size() == 1 && switchedTogether(pf.batches[0], 6, 8) && f.visibleRoute() == 7);
    NavView ring = timed(32, "Ring Road", "150", 1, 150, 12);
    ring.has_exit_angle = true;
    ring.exit_angle = 270;
    ring.has_exit_number = true;
    ring.exit_number = 3;
    assert(f.showManeuver(ring, 1, true, false) == ClusterDisplay::kOk && f.nearShown() && pf.batches.size() == 3);
    assert(pf.batches[1].label == "route ahead" && callsOn(pf.batches[1], 8) > 2 && callsOn(pf.batches[1], 7) == 0);
    const Batch& fp = pf.batches[2];
    assert(fp.label == "maneuver" && switchedTogether(fp, 5, 7) && callsOn(fp, 8) == 0);
    assert(f.routeStage() == 4 && f.visibleRoute() == 8);

    // Every junction view, on the profile and with eight hides on its first picture: together when it fits.
    const HudProfile* profiles[2] = { &k6wa, &many };
    for (int k = 0; k < 2; ++k) {
        int together = 0, ahead = 0, split = 0;
        for (int t = 0; t <= 60; ++t)
            for (int a = 0; a < 360; a += 15)
                for (int x = 0; x <= 1; ++x) {
                    FakePort pm(*profiles[k]);
                    Hud6waDisplay dm(pm, *profiles[k], false);
                    NavView u = timed(t, "Testroad", "100", 1, 100, 8);
                    u.has_exit_angle = true;
                    u.exit_angle = a;
                    u.has_exit_number = x == 1;
                    u.exit_number = 3;
                    assert(dm.showManeuver(u, 0, true, true) == ClusterDisplay::kOk);
                    if (!dm.nearShown()) continue;
                    if (pm.batches.size() == 1 && switchedTogether(pm.batches[0], 6, 8)) ++together;
                    else if (pm.batches.size() == 2 && pm.batches[0].label == "route ahead" &&
                             switchedTogether(pm.batches[1], 6, 8)) ++ahead;
                    else if (pm.batches.size() == 2 && pm.batches[1].label == "route") ++split;
                    else assert(false);
                }
        assert(together > 0 && split == 0);
        printf("  junction view and route, %s: %d in one batch, %d drawn ahead\n", k ? "eight hides" : "the profile",
               together, ahead);
    }
}

// On the HUD's field the idrive approach keeps the whole route on the way in: no shorter stages.
static void testJunctionIdriveWholeRoute() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(8, "Testroad", "100", 7, 100, 10);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(d.nearShown() && d.routeStage() == 4);
    const size_t n = port.batches.size();
    const int64_t m[] = { 90, 70, 40, 10 };
    for (int i = 0; i < 4; ++i) {
        v.step_m = m[i];
        if (d.sameManeuver(v, i + 1)) assert(d.showManeuver(v, i + 1, false, false) == ClusterDisplay::kOk);
        else assert(d.keepUp(v, i + 1) == ClusterDisplay::kOk);
    }
    for (size_t i = n; i < port.batches.size(); ++i) assert(port.batches[i].label != "route");
    assert(d.routeStage() == 4 && !logged("ROUTE stage 3/4") && !logged("ROUTE stage 1/4"));
}

static void samePictureItems(const Picture& actual, const Picture& expected, size_t offset) {
    assert(actual.size() >= offset + expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
        assert(actual[offset + i].colour == expected[i].colour);
        assert(addPolygon(5, (uint16_t)i, actual[offset + i].poly.type, actual[offset + i].poly.pts)
            == addPolygon(5, (uint16_t)i, expected[i].poly.type, expected[i].poly.pts));
    }
}

static long crossForTest(const Point& a, const Point& b, const Point& c) {
    return (long)(b.x - a.x) * (c.y - a.y) - (long)(b.y - a.y) * (c.x - a.x);
}

static bool simplePolygon(const Poly& polygon) {
    size_t n = polygon.pts.size();
    for (size_t i = 0; i < n; ++i)
        for (size_t j = i + 2; j < n; ++j) {
            if (i == 0 && j + 1 == n) continue;
            const Point& a = polygon.pts[i]; const Point& b = polygon.pts[i + 1 < n ? i + 1 : 0];
            const Point& c = polygon.pts[j]; const Point& d = polygon.pts[j + 1 < n ? j + 1 : 0];
            long x = crossForTest(a, b, c), y = crossForTest(a, b, d);
            long u = crossForTest(c, d, a), v = crossForTest(c, d, b);
            if (((x < 0 && y > 0) || (x > 0 && y < 0)) && ((u < 0 && v > 0) || (u > 0 && v < 0))) return false;
        }
    return true;
}

// At a large pinned scale no samples collapse: outer points stay at 7.5 degrees, inner points at 2.5.
static void testKnownInnerCircleSampling() {
    setenv("NBT_HUD_GLYPH","pinned",1);
    HudProfile p = k6wa; p.canvas = Rect{0,0,2000,2000}; p.glyph = Rect{600,600,1260,1260};
    ShapeSpec spec = shapeFor(34,true,90);
    RingLayout l = knownRingLayout(spec,p);
    assert(l.side == 660);
    Picture pic; assert(roundaboutPicture(spec,p,pic));
    for (int half = 0; half < 2; ++half) {
        const Poly& poly = pic[half].poly;
        assert(poly.pts.size() == 98); // 25 outer + 73 inner; no extra draw command or protocol overflow
        for (int j = 0; j < 98; ++j) {
            double degrees = half*180 + (j < 25 ? j*7.5 : 180-(j-25)*2.5);
            double a = degrees*3.141592653589793/180, radius = (j < 25 ? 26.296875 : 18.046875)*10;
            assert(fabs(poly.pts[j].x-(l.cx+radius*sin(a))) <= 0.8);
            assert(fabs(poly.pts[j].y-(l.cy-radius*cos(a))) <= 0.8);
        }
    }
    unsetenv("NBT_HUD_GLYPH");
}

// Freeze known layouts, entry/exit contours and captions from 9a8570b; circle sampling may become denser.
static void testKnownRoundaboutAnchorsUnchanged() {
    uint64_t hash = 14695981039346656037ULL;
    const int widths[] = {0,126,176,120}, heights[] = {0,77,126,72};
    for (int p = 0; p < 4; ++p) {
        HudProfile profile = k6wa; if (p) fitMeasured(widths[p],heights[p],profile);
        for (int type = 33; type <= 34; ++type)
            for (int angle = 1; angle <= 360; ++angle)
                for (int label = 0; label < 2; ++label) {
                    ShapeSpec spec = shapeFor(type,true,angle);
                    Picture body, numbered;
                    assert(roundaboutPicture(spec,profile,body));
                    assert(roundaboutPicture(spec,profile,numbered,label ? 99 : 0));
                    RingLayout l = knownRingLayout(spec,profile);
                    hash = (hash ^ (uint16_t)l.cx) * 1099511628211ULL;
                    hash = (hash ^ (uint16_t)l.cy) * 1099511628211ULL;
                    hash = (hash ^ (uint16_t)l.side) * 1099511628211ULL;
                    assert(body.size() >= 2 && body[body.size()-2].poly.pts.size() == 4);
                    Picture pic(body.end()-2,body.end()); // entry and exit precede the caption
                    pic.insert(pic.end(),numbered.begin()+body.size(),numbered.end());
                    hash = (hash ^ (unsigned)pic.size()) * 1099511628211ULL;
                    for (size_t i = 0; i < pic.size(); ++i) {
                        hash = (hash ^ pic[i].colour) * 1099511628211ULL;
                        hash = (hash ^ (unsigned)pic[i].poly.type) * 1099511628211ULL;
                        hash = (hash ^ (unsigned)pic[i].poly.pts.size()) * 1099511628211ULL;
                        for (size_t j = 0; j < pic[i].poly.pts.size(); ++j) {
                            hash = (hash ^ (uint16_t)pic[i].poly.pts[j].x) * 1099511628211ULL;
                            hash = (hash ^ (uint16_t)pic[i].poly.pts[j].y) * 1099511628211ULL;
                        }
                    }
                }
    }
    assert(hash == 0x62b420aebd59d0a9ULL);
}

static bool onSegmentForTest(const Point& a, const Point& b, const Point& q) {
    return !crossForTest(a,b,q) && q.x >= std::min(a.x,b.x) && q.x <= std::max(a.x,b.x) &&
        q.y >= std::min(a.y,b.y) && q.y <= std::max(a.y,b.y);
}

// Reject boundary contact as well as filled overlap: a touching number visually merges into an arrow.
static bool polygonsTouch(const Poly& a, const Poly& b) {
    for (size_t i = 0; i < a.pts.size(); ++i)
        for (size_t j = 0; j < b.pts.size(); ++j) {
            Point p = a.pts[i], q = a.pts[i+1 < a.pts.size() ? i+1 : 0];
            Point r = b.pts[j], s = b.pts[j+1 < b.pts.size() ? j+1 : 0];
            long x = crossForTest(p,q,r), y = crossForTest(p,q,s);
            long u = crossForTest(r,s,p), v = crossForTest(r,s,q);
            if ((((x < 0 && y > 0) || (x > 0 && y < 0)) &&
                 ((u < 0 && v > 0) || (u > 0 && v < 0))) ||
                onSegmentForTest(p,q,r) || onSegmentForTest(p,q,s) ||
                onSegmentForTest(r,s,p) || onSegmentForTest(r,s,q)) return true;
        }
    return containsPoint(a,b.pts[0].x,b.pts[0].y) || containsPoint(b,a.pts[0].x,a.pts[0].y);
}

static void testCirculationNativeGrid() {
    setenv("NBT_HUD_GLYPH","pinned",1);
    for (int side = 1; side <= 200; ++side)
        for (int type = 33; type <= 34; ++type) {
            HudProfile p = k6wa; p.canvas = Rect{0,0,1000,1000};
            p.glyph = Rect{400,400,(int16_t)(400+side),(int16_t)(400+side)};
            Picture body;
            assert(roundaboutPicture(shapeFor(type,false,0),p,body));
            checkPictureBounds(body,p);
            for (size_t i = 0; i < body.size(); ++i) {
                const Poly& poly = body[i].poly;
                assert(simplePolygon(poly));
                for (size_t j = 0; j < poly.pts.size(); ++j) {
                    for (size_t k = j + 1; k < poly.pts.size(); ++k)
                        assert(poly.pts[j].x != poly.pts[k].x || poly.pts[j].y != poly.pts[k].y);
                    Point a = poly.pts[j ? j-1 : poly.pts.size()-1], b = poly.pts[j];
                    Point c = poly.pts[j+1 < poly.pts.size() ? j+1 : 0];
                    assert(crossForTest(a,b,c) ||
                        (long)(b.x-a.x)*(c.x-b.x)+(long)(b.y-a.y)*(c.y-b.y) > 0);
                }
            }
            for (int number = 1; number <= 99; ++number) {
                Picture pic;
                bool drawn = roundaboutPicture(shapeFor(type,false,0),p,pic,number);
                int captionHeight = circulationLayout(p).side*(number > 9 ? 15 : 24)/66;
                if (circulationLayout(p).side < 66) --captionHeight;
                assert(drawn == (captionHeight >= 6));
                samePictureItems(pic,body);
                if (!drawn) { assert(pic.size() == body.size()); continue; }
                assert(pic.size() > body.size());
                checkPictureBounds(pic,p);
                for (size_t i = body.size(); i < pic.size(); ++i)
                    for (size_t j = 0; j < body.size(); ++j)
                        if (polygonsTouch(pic[i].poly,body[j].poly)) {
                            fprintf(stderr,"circulation contact: side%d type%d number%d caption%zu body%zu\n",
                                    side,type,number,i-body.size(),j);
                            assert(false);
                        }
            }
        }
    unsetenv("NBT_HUD_GLYPH");
}

// Pixel rounding must not fold an exit neck across its own head on a constrained manual canvas.
static void testSmallRoundaboutExits() {
    HudProfile p = k6wa; p.canvas = p.glyph = Rect{0,0,17,17};
    for (int type = 33; type <= 34; ++type)
        for (int angle = 1; angle <= 360; ++angle) {
            Picture picture;
            assert(roundaboutPicture(shapeFor(type,true,angle),p,picture));
            for (size_t i = 0; i < picture.size(); ++i) assert(simplePolygon(picture[i].poly));
        }
}

static void testNearPolygonsSimple() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH");
    setenv("NBT_HUD_GLYPHS", "1", 1);   // #318 review: glyphs=0 keeps main's picture (testGlyphKillSwitch)
    for (int overlay = 0; overlay < 2; ++overlay)
        for (int type = 9; type <= 12; ++type) {
                HudProfile profile = unifiedField();
                if (!overlay) profile.routeA = profile.routeB = 0;
                FakePort port; Hud6waDisplay display(port, profile, false);
                NavView maneuver = timed(type, "Testroad", "100", 1, 100, 5);
                assert(display.showManeuver(maneuver, 0, true, true) == ClusterDisplay::kOk && display.nearShown());
                Layout layout; assert(junctionLayout(type, false, 0, false, 0, k6wa.glyph, k6wa.canvas.y1, layout));
                for (int stage = 4; stage >= 1; --stage) {
                    if (stage != 4) {
                        maneuver.step_m = stage * 25;
                        if (overlay) assert(display.keepUp(maneuver, 5 - stage) == ClusterDisplay::kOk);
                        else {
                            assert(display.sameManeuver(maneuver, 5 - stage));
                            assert(display.showManeuver(maneuver, 5 - stage, false, false) == ClusterDisplay::kOk);
                        }
                    }
                    Picture route = batchPicture(port.batches.back());
                    size_t start = overlay ? 0 : layout.roads.size() * 2;
                    for (size_t i = start; i < route.size(); ++i) {
                        if (!simplePolygon(route[i].poly))
                            fprintf(stderr, "self-intersecting near polygon: overlay%d type%d stage%d item%u\n",
                                    overlay, type, stage, (unsigned)i);
                        assert(simplePolygon(route[i].poly));
                    }
                }
            }
    unsetenv("NBT_HUD_GLYPHS");
    printf("  sharp turns and U-turns: serialized near polygons have no strict self-intersections\n");
}

static void testReadableNearArrows() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH");
    std::map<int,Picture> scenes;
    unsigned checked = 0;
    for (int pass = 0; pass < 2; ++pass) for (int overlay = 0; overlay < 2; ++overlay)
        for (int type = 0; type <= 60; ++type) {
            ShapeSpec spec = shapeFor(type,false,0);
            if (spec.kind == kShapeRoundabout || spec.kind == kShapeFlag) continue;
            setenv("NBT_HUD_GLYPHS","1",1);
            HudProfile profile = unifiedField();
            if (!overlay) profile.routeA = profile.routeB = 0;
            FakePort port; Hud6waDisplay display(port,profile,false);
            NavView v = timed(type,"Testroad","4000",1,4000,500);
            assert(display.showManeuver(v,0,true,true) == ClusterDisplay::kOk && !display.nearShown());
            Picture far = batchPicture(port.batches.back());
            assert(far.size() >= 4);
            const Poly& farBody = far[far.size()-2].poly;
            const Poly& farEdge = far[far.size()-4].poly;
            int farCap = -32768;
            for (size_t i = 0; i < farBody.pts.size(); ++i) farCap = std::max(farCap,(int)farBody.pts[i].y);
            v.step_m = 100; v.step_s = 5;
            assert(display.sameManeuver(v,1));
            assert(display.showManeuver(v,1,false,false) == ClusterDisplay::kOk && display.nearShown());
            int previousCap = 32767;
            for (int stage = 4; stage >= 1; --stage) {
                if (stage != 4) {
                    v.step_m = stage*25;
                    if (overlay) assert(display.keepUp(v,6-stage) == ClusterDisplay::kOk);
                    else {
                        assert(display.sameManeuver(v,6-stage));
                        assert(display.showManeuver(v,6-stage,false,false) == ClusterDisplay::kOk);
                    }
                }
                assert(display.routeStage() == stage);
                Picture route,roads;
                if (overlay) {
                    // The picture's batch carries the stage-4 route (the merge's flow); the later stages follow in
                    // batches of their own.
                    roads = batchPicture(port.batches[1]);
                    Picture last = batchPicture(port.batches.back());
                    route.assign(last.end()-2,last.end());
                    roads.erase(roads.end()-2,roads.end());
                }
                else {
                    Picture full = batchPicture(port.batches.back());
                    assert(full.size() >= 4);
                    roads.assign(full.begin(),full.end()-4); route.assign(full.end()-4,full.end());
                }
                assert(route.size() == (overlay ? 2u : 4u));
                if (overlay) assert(route[0].colour == 7 && route[1].colour == 7);
                else { assert(route[0].colour == profile.edge && route[1].colour == profile.edge);
                       assert(route[2].colour == profile.route && route[3].colour == profile.route); }
                samePolygons(picturePolygons(Picture(1,route.back())),0,picturePolygons(Picture(1,far.back())));
                const Poly& body = route[overlay ? 0 : 2].poly; int cap = -32768;
                assert(body.pts.size() == farBody.pts.size());
                for (size_t i = 0; i < body.pts.size(); ++i) if (farBody.pts[i].y == farCap) cap = body.pts[i].y;
                assert(cap <= previousCap); previousCap = cap;
                if (stage == 4) assert(cap-farCap == 16);
                int delta = cap-farCap, moved = 0;
                for (size_t i = 0; i < body.pts.size(); ++i) {
                    assert(body.pts[i].x == farBody.pts[i].x);
                    int d = body.pts[i].y-farBody.pts[i].y;
                    assert(d == 0 || d == delta);
                    if (d) ++moved;
                }
                assert(!delta || moved == 2);
                if (!overlay) {
                assert(route[0].poly.pts.size() == farEdge.pts.size());
                for (size_t i = 0; i < farEdge.pts.size(); ++i) {
                    assert(route[0].poly.pts[i].x == farEdge.pts[i].x);
                    int d = route[0].poly.pts[i].y-farEdge.pts[i].y;
                    assert(d == 0 || d == delta);
                }
                }
                for (size_t i = 0; i < route.size(); ++i) {
                    assert(simplePolygon(route[i].poly) && route[i].poly.pts.size() <= 99);
                    if (i%2) for (size_t j = 0; j < route[i].poly.pts.size(); ++j) {
                        const Point& p = route[i].poly.pts[j];
                        assert(p.x >= 0 && p.x <= 125 && p.y >= 0 && p.y <= 76);
                    }
                }
                Picture full;
                for(size_t i=0;i<roads.size();++i)if(overlay || roads[i].colour==3)full.push_back(roads[i]);
                if(overlay) { Picture ink=route; for(size_t i=0;i<ink.size();++i)ink[i].colour=4; full.insert(full.end(),ink.begin(),ink.end()); }
                else full.insert(full.end(),route.end()-2,route.end());
                int key = type*5+stage;
                if (!pass && !overlay) scenes[key] = full; else samePictureItems(full,scenes[key]);
                ++checked;
            }
        }
    assert(checked == 752);
    unsetenv("NBT_HUD_GLYPHS");
    printf("  unified F30 near: %u stages, equal passes/overlay/fused, fixed heads/curves, all tail-border vertices move\n",checked);
}

static void testNearArrowCompatibility() {
    const int widths[] = {0, 176, 120, 126, 126}, heights[] = {0, 126, 72, 77, 77};
    for (int mode = 0; mode < 2; ++mode)
        for (int choice = 0; choice < 5; ++choice) {
            setenv("NBT_HUD_GLYPHS", mode ? "1" : "0", 1);
            if (choice == 3) setenv("NBT_HUD_GLYPH", "37 23 82 68", 1); else unsetenv("NBT_HUD_GLYPH");
            if (choice == 4) setenv("NBT_HUD_CANVAS", "0 0 125 76", 1); else unsetenv("NBT_HUD_CANVAS");
            HudProfile profile = k6wa; applyHudEnv(profile);
            if (choice) fitMeasured(widths[choice], heights[choice], profile);
            for (int type = 0; type <= 60; ++type) {
                Layout layout;
                if (!junctionLayout(type, true, 90, false, 0, k6wa.glyph, k6wa.canvas.y1, layout) || layout.ring) continue;
                FakePort port; Hud6waDisplay display(port, profile, false);
                NavView v = timed(type, "Testroad", "100", 1, 100, 5);
                bool fits = junctionFits(layout, 4, profile.canvas, k6wa.glyph, k6wa.canvas.y1 + 1,
                                         profile.glyph, profile.canvas.y1 + 1);
                assert(display.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
                assert(display.nearShown() == fits);
                if (!fits) continue;
                JunctionColours colours = { profile.edge, profile.road, profile.route };
                Picture roads; drawRoads(layout, colours, kJunctionStyle, roads);
                fitPicture(roads, k6wa.glyph, k6wa.canvas.y1 + 1, profile.glyph, profile.canvas.y1 + 1);
                // The picture's batch carries the stage-4 route after the roads (the merge's flow; #318 kept the route
                // in a batch of its own), so the roads are its first items.
                Picture actualRoads = batchPicture(port.batches[0]);
                assert(actualRoads.size() >= roads.size());
                actualRoads.resize(roads.size());
                samePictureItems(actualRoads, roads);
                for (int stage = 4; stage >= 1; --stage) {
                    if (stage != 4) {
                        v.step_m = stage * 25;
                        assert(display.keepUp(v, 5 - stage) == ClusterDisplay::kOk);
                    }
                    Picture expected;
                    drawRoute(layout, tailFor(layout, stage, 4), colours, kJunctionStyle, expected);
                    fitPicture(expected, k6wa.glyph, k6wa.canvas.y1 + 1, profile.glyph, profile.canvas.y1 + 1);
                    Picture actual = batchPicture(port.batches.back());
                    if (stage == 4) actual.assign(actual.end() - expected.size(), actual.end());   // in the picture's batch
                    if (!mode || stage == 4) {
                        // Stage 4 rides in the picture's batch as the plain route (the merge's flow); the later
                        // stages' own batch carries the glyph-mode edge layer too.
                        assert(actual.size() == expected.size()); samePictureItems(actual, expected);
                    } else if (actual.size() == expected.size()) {
                        samePictureItems(actual, expected);   // the route without the extra edge layer
                    } else {
                        assert(actual.size() == 4 && expected.size() == 2);
                        for (size_t layer = 0; layer < 2; ++layer) {
                            const Poly& old = expected[layer].poly;
                            const Poly& body = actual[layer * 2].poly;
                            const Poly& head = actual[layer * 2 + 1].poly;
                            size_t n = (old.pts.size() - 3) / 2;
                            assert(body.pts.size() == n * 2 && head.pts.size() == 5);
                            assert(actual[layer * 2].colour == expected[layer].colour);
                            for (size_t i = 0; i < body.pts.size(); ++i) {
                                const Point& point = old.pts[i < n ? i : i + 3];
                                assert(body.pts[i].x == point.x && body.pts[i].y == point.y);
                            }
                            assert(head.pts[1].x == old.pts[n + 1].x && head.pts[1].y == old.pts[n + 1].y);
                        }
                    }
                }
            }
        }
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_GLYPHS");
    printf("  other profiles and manual pins: parametric routes unchanged, Mapbox tips and stems unchanged\n");
}

// A profile without a route overlay: the route goes into the picture with its roads, and each stage redraws them.
static void testJunctionNoOverlay() {
    HudProfile p = k6wa;
    p.routeA = p.routeB = 0;
    FakePort port;
    Hud6waDisplay d(port, p, false);
    NavView v = timed(8, "Testroad", "200", 1, 280, 15);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && d.nearShown() && d.routeStage() == 4);
    assert(fills(port.batches[0]) == 4 && callsOn(port.batches[0], 7) == 0);   // edge, road, edge, route
    v.step_m = 120;
    assert(d.keepUp(v, 1) == ClusterDisplay::kOk && port.batches.size() == 1);
    assert(d.sameManeuver(v, 2));
    assert(d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk && port.batches.size() == 2);
    assert(d.routeStage() == 2 && !d.sameManeuver(v, 3));
    assert(d.clearBatch().calls.size() == 17 && callsOn(d.clearBatch(), 7) == 0);
}

// Lanes in 9/10 when on: drawn when the phone sends them, once per change, emptied when they go.
static void testJunctionLanes() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    Settings s;
    s.hud_lanes = kombinav::kHudLanesOn;
    d.setSettings(s);
    NavView v = timed(8, "Testroad", "0.5", 5, 800, 60);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
    v.lanes.push_back(oneLane(1, false));
    v.lanes.push_back(oneLane(1, false));
    v.lanes.push_back(oneLane(5, true));
    assert(d.keepUp(v, 1) == ClusterDisplay::kOk && port.batches.size() == 2);
    const Batch& l = port.batches[1];
    assert(l.label == "lanes" && l.slot == kSlotLanes && l.calls.size() == 8);
    expectCall(l.calls[0], kRemoveAllItems, 9);
    expectCall(l.calls[1], kSetFillColor, 9);                                   // main's lane colours in the cluster
    assert(l.calls[1].payload[2] == 3);
    expectCall(l.calls[4], kSetFillColor, 9);
    assert(l.calls[4].payload[2] == 4);
    expectCall(l.calls[6], kSwitchVisibility, 10);
    assert(rdBe16(&l.calls[6].payload[2]) == 9);
    assert(logged("LANES 3 | 8 calls"));
    assert(d.keepUp(v, 2) == ClusterDisplay::kOk && port.batches.size() == 2);   // the same lanes
    v.lanes[0][0].highlighted = true;
    assert(d.keepUp(v, 3) == ClusterDisplay::kOk && port.batches.size() == 3);
    expectCall(port.batches[2].calls[0], kRemoveAllItems, 10);                  // the other buffer
    v.lanes.clear();
    assert(d.keepUp(v, 4) == ClusterDisplay::kOk && port.batches.size() == 4);
    assert(port.batches[3].label == "lanes off" && port.batches[3].calls.size() == 2);
    assert(d.keepUp(v, 5) == ClusterDisplay::kOk && port.batches.size() == 4);
    std::string detail;
    assert(d.clear(&detail) && port.batches.back().calls.size() == 20);
}

// The measured F30 lane layer uses the same native artwork, within the terminal's 64-call admission limit.
static void testUnifiedLanes() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_LANES_BOX");
    unsigned largest = 0;
    for (int n = 1; n <= 8; ++n) for (int shape = 0; shape <= 10; ++shape) {
        HudProfile field = unifiedField();
        FakePort port; port.mw = 126; port.mh = 77; port.lanes = true;   // hud_lanes: nav_core raises this terminal
        Hud6waDisplay display(port,field,false); Settings settings; settings.hud_lanes = true;
        display.setSettings(settings);
        NavView v = timed(8,"Testroad","1000",1,1000,100);
        int perLane = 24/n;
        v.lanes.assign(n,kombinav::AaLane(perLane,kombinav::LaneDirection(shape,false)));
        v.lanes[0][0].highlighted = true;
        assert(display.showManeuver(v,0,true,true) == ClusterDisplay::kOk);
        const Batch& batch = port.batches.back();
        assert(batch.slot == kSlotLanes);
        Picture actual = batchPicture(batch);
        assert(actual.size() == (size_t)n*perLane*2);
        for (size_t i = 0; i < actual.size(); ++i)
            for (size_t j = 0; j < actual[i].poly.pts.size(); ++j) {
                const Point& p = actual[i].poly.pts[j];
                assert(p.x >= 0 && p.x <= 183 && p.y >= 0 && p.y <= 16);
            }
        Config config; config.handles = handlesOf(k6wa); config.maxBatch = batchCap(k6wa, true);
        hudterm::Core terminal(config);
        terminal.setLink(true,0x2077,0); terminal.setHost(0x0123,0);
        assert(terminal.submit(batch,0) == kQueued);
        largest = std::max(largest,(unsigned)batch.calls.size());
        assert(display.keepUp(v,1) == ClusterDisplay::kOk && port.batches.size() == 2);
        if (shape == 0 || shape == 10) {
            // Unrecognised shapes keep the straight fallback, including its selected colour.
            for (size_t i = 0; i < v.lanes.size(); ++i)
                for (size_t j = 0; j < v.lanes[i].size(); ++j) v.lanes[i][j].shape = 1;
            assert(display.keepUp(v,2) == ClusterDisplay::kOk);
            samePictureItems(batchPicture(port.batches.back()),actual);
        }
    }
    assert(largest == 53);
    for (int choice = 0; choice < 3; ++choice) {
        HudProfile profile = k6wa;
        if (choice == 0) fitMeasured(176,126,profile);
        if (choice == 1) { fitMeasured(126,77,profile); profile.lanes = Rect{2,0,181,16}; }
        if (choice == 2) { fitMeasured(126,77,profile); setenv("NBT_HUD_LANES_BOX","0 0 183 16",1); }
        FakePort port; Hud6waDisplay display(port,profile,false);
        Settings settings; settings.hud_lanes = true; display.setSettings(settings);
        NavView v = timed(8,"Testroad","1000",1,1000,100); v.lanes.push_back(oneLane(6,true));
        assert(display.showManeuver(v,0,true,true) == ClusterDisplay::kOk);
        Picture expected; assert(drawLanes(v.lanes,profile.lanes,profile.road,profile.route,expected));
        Picture actual = batchPicture(port.batches.back()); assert(actual.size() == expected.size());
        samePictureItems(actual,expected);
        unsetenv("NBT_HUD_LANES_BOX");
    }
    printf("  unified lanes: all shapes/fallback, up to 24 arrows / 53 calls, custom boxes and other profiles unchanged\n");
}

// Through the state machine: the arrow at the warning, the junction view at the main prompt (in place of the reminder:
// a picture switches the panel on anyway), then the route's stages.
static void testJunctionCore() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    kombinav::Core core(d, Settings(), &logFn, NULL);
    NavView a = timed(8, "Testroad Alpha", "0.4", 5, 640, 60);
    core.step(&a, 0);
    assert(!core.shown() && port.batches.empty());
    a.step_s = 45;
    core.step(&a, 1);
    assert(core.shown() && port.batches.size() == 1 && !d.nearShown());
    a.step_s = 18;
    a.step_m = 330;
    core.step(&a, 2);
    assert(port.batches.size() == 2 && d.nearShown() && switchedTogether(port.batches[1], 5, 8));
    assert(!logged("REMIND"));
    a.step_s = 6;
    a.step_m = 100;
    core.step(&a, 3);
    assert(port.batches.back().label == "route" && d.routeStage() == 2);
}

// ---- the transport's states ----------------------------------------------------------------------------------------

static void testStates() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    NavView v = view(8, "Testroad", "200", 1, 200);
    std::string detail;

    port.st = kOffline;
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kLink && port.batches.empty());
    assert(!d.ready() && !d.factoryActive());
    assert(!d.clear(&detail) && detail == "HUDTerminal offline");

    port.st = kNavActive;
    assert(d.factoryActive());
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.empty());
    assert(d.clear(&detail) && port.batches.empty());           // the navigation clears the panel itself

    port.st = kFailed;
    port.afterReset = kFailed;
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kRejected);
    assert(d.keepUp(v, 0) == ClusterDisplay::kRejected && d.updateDistance(v, 0) == ClusterDisplay::kRejected);
    assert(!d.clear(&detail) && port.resets == 1 && detail == "HUDTerminal failed");
    port.afterReset = kReady;
    assert(d.clear(&detail) && port.resets == 2 && port.batches.size() == 1);   // best effort after a reset
    d.forget();
    port.batches.clear();

    // Work the terminal dropped: the next step draws again, texts switched on again.
    assert(port.st == kReady && d.ready());
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(!d.sameManeuver(v, 1));
    port.ep = 7;
    assert(d.sameManeuver(v, 2));
    assert(logged("drawing it again"));
    assert(d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
    const Batch& r = port.batches.back();
    assert(r.label == "redraw" && r.full);
    bool vis = false;
    for (size_t i = 0; i < r.calls.size(); ++i) vis = vis || (r.calls[i].fkt == kSetVisibility && r.calls[i].handle() == 2);
    assert(vis && !d.sameManeuver(v, 3));

    // The terminal refused our batch: our data is wrong.
    port.result = kRefused;
    assert(d.showManeuver(view(7, "Testroad", "1", 2, 1000), 4, true, false) == ClusterDisplay::kInternal);
}

// CarPlay Advanced ended mid-route without its frame-off: the terminal yields for good. A new guidance session of ours
// takes the HUD once that navigation is quiet (Port::claim) and draws everything afresh, also when the step it missed
// while yielding already counts as shown. A session that has drawn keeps yielding as before, until it ends.
static void testClaim() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    NavView v = view(8, "Testroad", "200", 1, 200);
    port.st = kNavActive;
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.empty());   // not quiet yet
    assert(port.claims == 1 && port.st == kNavActive);
    port.claimable = true;
    assert(d.updateDistance(view(8, "Testroad", "150", 1, 150), 1) == ClusterDisplay::kOk);     // quiet now: ours
    assert(port.st == kReady && logged("taken for our new guidance"));
    assert(d.sameManeuver(v, 2));                             // the missed step is drawn afresh, texts on
    assert(d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
    assert(port.batches.back().label == "redraw" && port.batches.back().full);
    bool texts = false;
    for (size_t i = 0; i < port.batches.back().calls.size(); ++i)
        texts = texts || (port.batches.back().calls[i].fkt == kSetVisibility && port.batches.back().calls[i].handle() == k6wa.street);
    assert(texts);

    int claims = port.claims;
    port.st = kNavActive;                                     // the navigation draws over our session again
    assert(d.showManeuver(view(7, "Other", "300", 1, 300), 3, true, false) == ClusterDisplay::kOk);
    assert(port.st == kNavActive && port.claims == claims);   // a session that drew does not take it back
    std::string detail;
    assert(d.clear(&detail));                                 // our guidance ends; the next one may take it
    assert(d.showManeuver(v, 4, true, true) == ClusterDisplay::kOk && port.st == kReady);
    assert(port.claims == claims + 1 && port.batches.back().label == "maneuver");
}

static void testShadow() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, true);
    d.setSettings(arrows());
    d.setLog(&logFn, NULL);
    NavView v = view(8, "Testroad Alpha", "300", 1, 300);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    NavView v2 = v;
    v2.dist_text = "250";
    assert(d.updateDistance(v2, 1) == ClusterDisplay::kOk);
    std::string detail;
    assert(d.clear(&detail));
    assert(port.batches.empty());
    assert(logged("(shadow: not sent)"));
    assert(logged("[shadow] 21D ImageAddPolygon h5 #0 polygon"));
    assert(logged("[shadow] 210 TextareaSetText h3 '250'"));
    assert(logged("[shadow] 204 SetVisibility h1 off"));
    port.st = kNavActive;                                        // the watch still yields
    assert(d.factoryActive());
}

// ---- the guidance state machine on the 6WA -------------------------------------------------------------------------

static void testCore() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setSettings(arrows());
    Settings s = arrows();
    kombinav::Core core(d, s, &logFn, NULL);
    NavView a = view(8, "Testroad Alpha", "300", 1, 300);
    core.step(&a, 0);
    assert(core.shown() && port.batches.size() == 1 && port.batches[0].label == "maneuver");
    NavView a2 = view(8, "Testroad Alpha", "250", 1, 250);
    core.step(&a2, 0.2);                                         // under min_update_s: held
    assert(port.batches.size() == 1);
    core.step(&a2, 0.6);
    assert(port.batches.size() == 2 && port.batches[1].label == "distance");
    NavView b = view(7, "Sample Lane Beta", "150", 1, 150);
    core.step(&b, 1.0);
    assert(port.batches.size() == 3 && port.batches[2].label == "maneuver");
    port.ep = 1;                                                 // a link blip dropped work
    core.step(&b, 1.5);
    assert(port.batches.size() == 4 && port.batches[3].label == "redraw");
    core.step(NULL, 2.0);                                        // guidance gone: the grace period first
    assert(port.batches.size() == 4);
    core.step(NULL, 2.0 + s.grace_s);
    assert(!core.shown() && port.batches.size() == 5 && port.batches[4].label == "clear");
    assert(logged("CLEAR (guidance ended)") && logged("cancel: OK"));

    port.st = kFailed;                                           // a failed terminal stops guidance
    port.afterReset = kFailed;
    core.step(&a, 20);
    assert(core.stopped() == kombinav::Core::kStoppedRejected);
}

// ---- the idle text ("now playing") ----------------------------------------------------------------------------------

// The driver: the whole picture once, then only what changed; nothing while the factory navigation has the panel or a
// batch waits; drawn again after lost work; a maneuver takes its place and a clear removes it.
static void testIdleText() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    Settings s;
    d.setSettings(s);

    assert(d.idleText("Example Song - Sample Artist") == "Example Song - Sample Artist");
    assert(d.idleText("Za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87, g\xC4\x99\xC5\x9Bl\xC4\x85 (live)") == "Zazolc gesla live");
    assert(d.idleText("An Invented Title That Is Far Too Long For The Line").size() == 32);
    assert(d.idleText("\xE6\x97\xA5\xE6\x9C\xAC") == "\xE6\x97\xA5\xE6\x9C\xAC");   // CJK kept (kTextAll default)
    assert(d.idleText("\xE2\x99\xAA\xE2\x99\xAB").empty());            // symbols only: nothing to show

    assert(d.showIdleText("", 0) == ClusterDisplay::kOk && port.batches.empty() && !d.sentAny());
    assert(d.showIdleText("Example Song - Sample Artist", 0) == ClusterDisplay::kOk && port.batches.size() == 1);
    const Batch& b = port.batches[0];
    assert(b.label == "media" && b.full && b.calls.size() == 9 && d.sentAny());
    expectCall(b.calls[0], kRemoveAllItems, 5);
    expectCall(b.calls[1], kRemoveAllItems, 6);
    expectCall(b.calls[2], kSetVisibility, 2);
    expectCall(b.calls[3], kSetVisibility, 3);
    expectCall(b.calls[4], kSetVisibility, 4);
    expectCall(b.calls[5], kTextareaSetText, 2);
    assert(text(b.calls[5]) == "Example Song - Sample Artist");
    expectCall(b.calls[6], kTextareaSetText, 3);
    expectCall(b.calls[7], kTextareaSetText, 4);
    assert(text(b.calls[6]).empty() && text(b.calls[7]).empty());
    expectCall(b.calls[8], kSetVisibility, 1);
    assert(b.calls[8].payload[2] == 1);
    assert(logged("MEDIA 'Example Song - Sample Artist' | 9 calls"));

    // The same line again: nothing, however often (no refresh by default).
    assert(d.showIdleText("Example Song - Sample Artist", 5) == ClusterDisplay::kOk);
    assert(d.showIdleText("Example Song - Sample Artist", 500) == ClusterDisplay::kOk && port.batches.size() == 1);

    // The next track: the street text and the panel on again, partial (merged into a waiting batch, never replacing it).
    port.wait = true;
    assert(d.showIdleText("Other Song - Sample Artist", 6) == ClusterDisplay::kOk && port.batches.size() == 2);
    const Batch& t = port.batches[1];
    assert(t.label == "media-text" && !t.full && t.calls.size() == 2);
    expectCall(t.calls[0], kTextareaSetText, 2);
    assert(text(t.calls[0]) == "Other Song - Sample Artist");
    expectCall(t.calls[1], kSetVisibility, 1);
    port.wait = false;

    // The refresh, when it is set: the panel on again, once per interval.
    s.media_refresh_s = 10;
    d.setSettings(s);
    assert(d.showIdleText("Other Song - Sample Artist", 15) == ClusterDisplay::kOk && port.batches.size() == 2);
    assert(d.showIdleText("Other Song - Sample Artist", 16.5) == ClusterDisplay::kOk && port.batches.size() == 3);
    assert(port.batches[2].label == "media-refresh" && !port.batches[2].full && port.batches[2].calls.size() == 1);
    expectCall(port.batches[2].calls[0], kSetVisibility, 1);
    assert(d.showIdleText("Other Song - Sample Artist", 20) == ClusterDisplay::kOk && port.batches.size() == 3);
    assert(logged("MEDIA panel on again"));

    // The factory navigation has the panel: nothing is sent.
    port.st = kNavActive;
    assert(d.showIdleText("Third Song", 30) == ClusterDisplay::kOk && port.batches.size() == 3);
    port.st = kReady;

    // Work the terminal dropped: the whole picture again, texts switched on again; it waits for the queue.
    port.ep = 3;
    port.wait = true;
    assert(d.showIdleText("Third Song", 31) == ClusterDisplay::kOk && port.batches.size() == 3);
    port.wait = false;
    assert(d.showIdleText("Third Song", 32) == ClusterDisplay::kOk && port.batches.size() == 4);
    assert(port.batches[3].label == "media" && port.batches[3].full && port.batches[3].calls.size() == 9);
    assert(text(port.batches[3].calls[5]) == "Third Song" && logged("drawing it again"));

    // A maneuver takes the idle text's place: its own street, distance and unit; the texts are on already. Far enough
    // that it is an arrow, not yet the junction view (near_m).
    NavView v = view(8, "Testroad Alpha", "800", 1, 800);
    assert(d.showManeuver(v, 40, true, true) == ClusterDisplay::kOk && port.batches.size() == 5);
    const Batch& m = port.batches[4];
    assert(m.label == "maneuver");
    for (size_t i = 0; i < m.calls.size(); ++i)
        assert(!(m.calls[i].fkt == kSetVisibility && m.calls[i].handle() != 1));
    NavView v2 = view(8, "Testroad Alpha", "750", 1, 750);
    assert(d.updateDistance(v2, 41) == ClusterDisplay::kOk && port.batches.size() == 6);
    assert(port.batches[5].calls.size() == 1 && text(port.batches[5].calls[0]) == "750");

    // After a clear the idle text is the whole picture again.
    std::string detail;
    assert(d.clear(&detail));
    d.forget();
    assert(!d.sentAny());
    assert(d.showIdleText("Third Song", 50) == ClusterDisplay::kOk);
    assert(port.batches.back().label == "media" && port.batches.back().calls.size() == 9);

    // The transport's states, as for a maneuver.
    port.st = kOffline;
    assert(d.showIdleText("Fourth Song", 60) == ClusterDisplay::kLink);
    port.st = kFailed;
    assert(d.showIdleText("Fourth Song", 61) == ClusterDisplay::kRejected);
    port.st = kReady;
    port.result = kRefused;
    assert(d.showIdleText("Fourth Song", 62) == ClusterDisplay::kInternal);

    // Shadow mode: logged, nothing sent.
    FakePort ps;
    Hud6waDisplay ds(ps, k6wa, true);
    ds.setLog(&logFn, NULL);
    assert(ds.showIdleText("Example Song", 0) == ClusterDisplay::kOk && ps.batches.empty());
    assert(logged("[shadow] 210 TextareaSetText h2 'Example Song'"));
}

// The state machine: the idle text only while no maneuver is up, back after the clear, gone when nothing plays.
static void testCoreIdle() {
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    Settings s;
    s.approach = kombinav::kApproachOff;
    kombinav::Core core(d, s, &logFn, NULL);

    core.step(NULL, 0);
    core.idle("", 0);
    assert(!core.idleShown() && port.batches.empty());            // nothing playing: nothing sent
    core.idle("\xE2\x99\xAA\xE2\x99\xAB", 0);                     // music symbols only
    assert(!core.idleShown() && port.batches.empty());            // nothing of it can be shown
    core.idle("Example Song - Sample Artist", 1);
    assert(core.idleShown() && !core.shown() && port.batches.size() == 1 && port.batches[0].label == "media");

    NavView a = view(8, "Testroad Alpha", "800", 1, 800);         // guidance: the maneuver has the panel
    core.step(&a, 2);
    core.idle("Example Song - Sample Artist", 2);
    assert(core.shown() && !core.idleShown() && port.batches.size() == 2 && port.batches[1].label == "maneuver");
    core.step(&a, 3);
    core.idle("Other Song", 3);                                   // a new track changes nothing while it is shown
    assert(port.batches.size() == 2);

    core.step(NULL, 4);                                           // guidance gone: the grace period, then the clear
    core.idle("Other Song", 4);
    assert(port.batches.size() == 2);
    core.step(NULL, 4 + s.grace_s);
    assert(!core.shown() && port.batches.size() == 3 && port.batches[2].label == "clear");
    core.idle("Other Song", 4 + s.grace_s);
    assert(core.idleShown() && port.batches.size() == 4 && port.batches[3].label == "media");
    assert(text(port.batches[3].calls[5]) == "Other Song");

    core.step(NULL, 20);                                          // playback stopped: cleared
    core.idle("", 20);
    assert(!core.idleShown() && port.batches.size() == 5 && port.batches[4].label == "clear");
    assert(logged("CLEAR (nothing playing)"));
    core.step(NULL, 21);
    core.idle("", 21);
    assert(port.batches.size() == 5);

    core.idle("Other Song", 22);                                  // the factory navigation takes the panel
    assert(core.idleShown() && port.batches.size() == 6);
    core.yieldToFactory();
    assert(!core.idleShown() && !core.sentAny() && port.batches.size() == 6);

    port.st = kFailed;                                            // a failed terminal stops it, as for a maneuver
    port.afterReset = kFailed;
    core.idle("Other Song", 30);
    assert(core.stopped() == kombinav::Core::kStoppedRejected);

    // media_show_s: a line is up for that long, then cleared, and stays away until it changes.
    {
        g_log.clear();
        FakePort p;
        Hud6waDisplay dd(p, k6wa, false);
        Settings b = s;
        b.media_show_s = 8;
        kombinav::Core c(dd, b, &logFn, NULL);
        c.idle("Example Song", 0);
        assert(c.idleShown() && p.batches.size() == 1 && p.batches[0].label == "media");
        c.idle("Example Song", 7.9);
        assert(c.idleShown() && p.batches.size() == 1);
        c.idle("Example Song", 8);                                // its time is up
        assert(!c.idleShown() && p.batches.size() == 2 && p.batches[1].label == "clear");
        assert(logged("CLEAR (now playing shown)"));
        c.idle("Example Song", 9);                                // the same line: not again
        c.idle("Example Song", 100);
        assert(!c.idleShown() && p.batches.size() == 2);
        c.idle("Other Song", 101);                                // the next track: up again, with its own time
        assert(c.idleShown() && p.batches.size() == 3 && p.batches[2].label == "media");
        c.idle("Third Song", 105);                                // changed while up: the text, and the time starts again
        assert(c.idleShown() && p.batches.size() == 4 && p.batches[3].label == "media-text");
        c.idle("Third Song", 112.9);
        assert(c.idleShown() && p.batches.size() == 4);
        c.idle("Third Song", 113);
        assert(!c.idleShown() && p.batches.size() == 5 && p.batches[4].label == "clear");

        c.idle("", 120);                                          // paused, then playing again: its line is shown again
        c.idle("Third Song", 121);
        assert(c.idleShown() && p.batches.size() == 6 && p.batches[5].label == "media");

        NavView m = view(8, "Testroad Alpha", "800", 1, 800);     // a maneuver cuts it short ...
        c.step(&m, 122);
        c.idle("Third Song", 122);
        assert(c.shown() && !c.idleShown() && p.batches.size() == 7);
        c.step(NULL, 123);
        c.step(NULL, 123 + b.grace_s);
        assert(!c.shown() && p.batches.size() == 8 && p.batches[7].label == "clear");
        c.idle("Third Song", 123 + b.grace_s);                    // ... so it gets its time afterwards
        assert(c.idleShown() && p.batches.size() == 9 && p.batches[8].label == "media");
    }

    // A cluster without an idle text (the default of the interface): never asked to show one.
    struct NoIdle : public ClusterDisplay {
        int shows;
        NoIdle() : shows(0) {}
        const char* name() const { return "none"; }
        void setSettings(const Settings&) {}
        void setLog(kombinav::LogFn, void*) {}
        bool sameManeuver(const NavView&, double) { return false; }
        Result showManeuver(const NavView&, double, bool, bool) { return kOk; }
        Result updateDistance(const NavView&, double) { return kOk; }
        Result keepUp(const NavView&, double) { return kOk; }
        Result showIdleText(const std::string&, double) { ++shows; return kOk; }
        void guidanceGap() {}
        bool clear(std::string*) { return true; }
        void forget() {}
        bool sentAny() const { return false; }
    } none;
    kombinav::Core c2(none, s, &logFn, NULL);
    c2.idle("Example Song", 0);
    assert(none.shows == 0 && !c2.idleShown());
}

// ---- KombiNav with NBT_CLUSTER=6wa ----------------------------------------------------------------------------------

// ImageGetSize is setup, not a drawing: it is also sent when guidance and now-playing are off.
static size_t hudRequests() {
    size_t n = 0;
    for (size_t i = 0; i < fake_dsi::calls.size(); ++i) {
        const fake_dsi::Call& c = fake_dsi::calls[i];
        if (c.kind != fake_dsi::Call::kRequest || c.id != most::kReqProcessMessage || c.payload.size() < 4) continue;
        most::View v;
        if (most::parseView(&c.payload[4], c.payload.size() - 4, v) && v.fblock == kFBlock && v.fkt != kGetSize) ++n;
    }
    return n;
}

static void runKombiNav(bool shadow) {
    char dir[] = "/tmp/hud6wa_testXXXXXX";
    assert(mkdtemp(dir));
    std::string shown = std::string(dir) + "/shown";
    KombiNav::kFlagFile = "/nonexistent/kombi-nav";
    KombiNav::kManualFile = "/nonexistent/kombi-nav";
    KombiNav::kShownFile = shown.c_str();
    setenv("NBT_KOMBI_NAV", "1", 1);
    setenv("NBT_KOMBI_NAV_YIELD", "0", 1);
    setenv("NBT_CLUSTER", "6wa", 1);
    if (shadow) setenv("NBT_HUDTERM", "log", 1);
    else unsetenv("NBT_HUDTERM");
    if (shadow) {                                                // a picture an earlier live run left up
        FILE* f = fopen(shown.c_str(), "w");
        assert(f);
        fclose(f);
    }
    fake_dsi::reset();
    {
        most::Client client;
        KombiNav nav;
        nav.start(&client);
        assert(strcmp(nav.clusterName(), "6wa") == 0);
        assert(client.start("T"));
        fake_dsi::attach();
        std::vector<uint8_t> resp;
        most::putLe32(resp, 77);
        most::putLe16(resp, 0x2077);
        fake_dsi::data(most::kInfoClientResponse, &resp[0], (uint32_t)resp.size());
        std::vector<uint8_t> reg;
        most::putLe32(reg, 1);
        most::putLe16(reg, 0x0123); most::putLe16(reg, most::registryKey(0x82, 0));
        fake_dsi::data(most::kAttrRegistry, &reg[0], (uint32_t)reg.size());

        kntest::Bytes s1 = kntest::status(1), st = kntest::navState(8, "Testroad Alpha"),
                      cp = kntest::curPos(300, "300", 1);
        KombiNav::navStatusCallback(0x8003, &s1[0], s1.size(), &nav);
        KombiNav::navStatusCallback(0x8006, &st[0], st.size(), &nav);
        KombiNav::navStatusCallback(0x8007, &cp[0], cp.size(), &nav);
        usleep(1000000);
        nav.logHealth();
        nav.stop();                                              // exit clear: logged (shadow) or sent (live)
        fake_dsi::detach();
    }                                                            // the terminal's thread is joined here
    size_t n = hudRequests();
    printf("KombiNav 6wa %s: %u calls to 82/00\n", shadow ? "shadow" : "live", (unsigned)n);
    if (shadow) assert(n == 0 && access(shown.c_str(), F_OK) == 0);   // left for the next live run to clear
    else assert(n >= 8);                                         // a maneuver's calls, up to 8 in flight unanswered
    unsetenv("NBT_CLUSTER");
    unsetenv("NBT_HUDTERM");
    unsetenv("NBT_KOMBI_NAV");
    unsetenv("NBT_KOMBI_NAV_YIELD");
    unlink(shown.c_str());
    rmdir(dir);
}

// KombiNav with only "now playing in the cluster" on (the arrows off): the line goes out to 82/00, and nothing does
// while the setting is off.
static size_t runKombiMedia(bool on) {
    char dir[] = "/tmp/hud6wa_mediaXXXXXX";
    assert(mkdtemp(dir));
    std::string shown = std::string(dir) + "/shown";
    KombiNav::kFlagFile = "/nonexistent/kombi-nav";
    KombiNav::kManualFile = "/nonexistent/kombi-nav";
    KombiNav::kMediaFlagFile = "/nonexistent/kombi-media";
    KombiNav::kMediaManualFile = "/nonexistent/kombi-media";
    KombiNav::kShownFile = shown.c_str();
    setenv("NBT_KOMBI_NAV", "0", 1);
    setenv("NBT_KOMBI_NAV_YIELD", "0", 1);
    setenv("NBT_KOMBI_MEDIA", on ? "1" : "0", 1);
    setenv("NBT_CLUSTER", "6wa", 1);
    unsetenv("NBT_HUDTERM");
    assert(KombiNav::mediaSettingOn() == on);
    fake_dsi::reset();
    {
        most::Client client;
        KombiNav nav;
        nav.start(&client);
        assert(client.start("T"));
        fake_dsi::attach();
        std::vector<uint8_t> resp;
        most::putLe32(resp, 77);
        most::putLe16(resp, 0x2077);
        fake_dsi::data(most::kInfoClientResponse, &resp[0], (uint32_t)resp.size());
        std::vector<uint8_t> reg;
        most::putLe32(reg, 1);
        most::putLe16(reg, 0x0123); most::putLe16(reg, most::registryKey(0x82, 0));
        fake_dsi::data(most::kAttrRegistry, &reg[0], (uint32_t)reg.size());
        nav.setNowPlaying("Example Song - Sample Artist");
        usleep(1500000);                                         // the setting is read once a second
        nav.stop();
        fake_dsi::detach();
    }
    size_t n = hudRequests();
    printf("KombiNav 6wa now playing %s: %u calls to 82/00\n", on ? "on" : "off", (unsigned)n);
    unsetenv("NBT_CLUSTER");
    unsetenv("NBT_KOMBI_NAV");
    unsetenv("NBT_KOMBI_NAV_YIELD");
    unsetenv("NBT_KOMBI_MEDIA");
    unlink(shown.c_str());
    rmdir(dir);
    return n;
}

static void testKombiNavUnknownCluster() {
    setenv("NBT_CLUSTER", "6wb", 1);
    {
        KombiNav nav;
        nav.start(NULL);                                         // logged, nothing started
        assert(strcmp(nav.clusterName(), "none") == 0);
        nav.stop();
    }
    setenv("NBT_CLUSTER", "6wa", 1);
    {
        KombiNav nav;
        nav.start(NULL);                                         // no MOST client: disabled
        assert(strcmp(nav.clusterName(), "none") == 0);
    }
    unsetenv("NBT_CLUSTER");
}

// The picture-buffer size -> canvas and glyph (cluster/hud6wa_profile.hpp fitMeasured): the canvas is the measured
// buffer; the glyph box moves only where the F20 profile's would be cut off (to the factory arrow's place on the F30's
// 126x77 HUD), stays on a buffer it fits, and the profile is left alone on 0x0 (no answer) or an env pin.
static void testFitMeasured() {
    unsetenv("NBT_HUD_CANVAS");
    unsetenv("NBT_HUD_GLYPH");
    {   // the F30's 126x77 HUD cuts the F20 box off: the factory arrow's box there (MOST capture, sabifa in #264)
        HudProfile p = k6wa;
        fitMeasured(126, 77, p);
        assert(p.canvas.x0 == 0 && p.canvas.y0 == 0 && p.canvas.x1 == 125 && p.canvas.y1 == 76);
        assert(p.glyph.x0 == 37 && p.glyph.y0 == 23 && p.glyph.x1 == 82 && p.glyph.y1 == 68);
    }
    {   // a MINI-sized 120x72 buffer: the same proportions
        HudProfile p = k6wa;
        fitMeasured(120, 72, p);
        assert(p.canvas.x1 == 119 && p.canvas.y1 == 71);
        assert(p.glyph.x0 == 35 && p.glyph.y0 == 22 && p.glyph.x1 == 78 && p.glyph.y1 == 64);
    }
    {   // the F30 cluster also fits the F20 box, but the factory arrow is centred further left (sabifa, #264)
        HudProfile p = k6wa;
        fitMeasured(176, 126, p);
        assert(p.glyph.x0 == 52 && p.glyph.y0 == 38 && p.glyph.x1 == 115 && p.glyph.y1 == 111);
    }
    {   // a buffer the F20 box fits (the F20's own): the box it was tuned with stays, only the canvas is the real one
        HudProfile p = k6wa;
        fitMeasured(199, 129, p);
        assert(p.canvas.x1 == 198 && p.canvas.y1 == 128);
        assert(p.glyph.x0 == k6wa.glyph.x0 && p.glyph.y0 == k6wa.glyph.y0 && p.glyph.x1 == k6wa.glyph.x1 &&
               p.glyph.y1 == k6wa.glyph.y1);
    }
    {   // no answer (0x0, a cluster that refuses ImageGetSize): the F20 profile, as before the measuring
        HudProfile p = k6wa;
        fitMeasured(0, 0, p);
        assert(p.canvas.x1 == k6wa.canvas.x1 && p.glyph.x0 == k6wa.glyph.x0 && p.glyph.y1 == k6wa.glyph.y1);
    }
    {   // an env pin wins for its own field; the other is still fitted
        setenv("NBT_HUD_GLYPH", "1 2 3 4", 1);
        HudProfile p = k6wa;
        applyHudEnv(p);                        // as nav_core does before the display sees it
        fitMeasured(126, 77, p);               // would move the box, but it is pinned
        assert(p.glyph.x0 == 1 && p.glyph.y0 == 2 && p.glyph.x1 == 3 && p.glyph.y1 == 4);
        assert(p.canvas.x1 == 125 && p.canvas.y1 == 76);
        unsetenv("NBT_HUD_GLYPH");
    }
    printf("  fitMeasured: F20 box kept where it fits, factory boxes on 126x77/176x126, 0x0 and env pins respected\n");
}

static void testNightOutlinePolicy() {
    HudProfile p=unifiedField();
    for (int type=0;type<=60;++type) for (int stage=0;stage<=4;++stage) {
        bool mirror;const unified::Glyph* glyph=unified::glyph(type,mirror);if(!glyph)continue;
        Picture day,night,expected;
        unified::roads(type,p,stage!=0,day);unified::route(type,p,stage,day);
        unified::roads(type,p,stage!=0,night,true);unified::route(type,p,stage,night,true);
        for(size_t i=0;i<day.size();++i)
            if(day[i].colour!=p.edge || (glyph->hole.count && i+1==day.size())) expected.push_back(day[i]);
        assert(expected.size()==night.size());
        for(size_t i=0;i<night.size();++i)assert(night[i].colour==expected[i].colour);
        samePolygons(picturePolygons(night),0,picturePolygons(expected));
    }
    FakePort port;Hud6waDisplay display(port,p,false);Settings s=arrows();s.junction=false;
    display.setSettings(s);NavView v=timed(8,"Road","800",1,800,60);
    assert(display.showManeuver(v,0,true,true)==ClusterDisplay::kOk);
    Shape day=packetPolygons(port.batches.back());
    s.hud_night=true;display.setSettings(s);
    assert(display.sameManeuver(v,1));
    assert(display.showManeuver(v,1,false,false)==ClusterDisplay::kOk);
    Picture expected;unified::far(8,p,expected,true);
    Shape actual=packetPolygons(port.batches.back());
    assert(actual.size()==expected.size());samePolygons(actual,0,picturePolygons(expected));
    s.hud_night=false;display.setSettings(s);assert(display.sameManeuver(v,2));
    assert(display.showManeuver(v,2,false,false)==ClusterDisplay::kOk);
    Shape restored=packetPolygons(port.batches.back());assert(restored.size()==day.size());samePolygons(restored,0,day);
}

// RemoveAllItems clears contents; it must not be assumed to reset an image's drawing pen.
struct NativePenWitness {
    int width[32], fill[32];
    NativePenWitness() { for(int i=0;i<32;++i){width[i]=6;fill[i]=7;} }
    void apply(const Batch& batch, bool resetRequired) {
        int resetHandle=-1;
        for(size_t i=0;i<batch.calls.size();++i){
            const Call& c=batch.calls[i];unsigned h=c.handle();assert(h<32);
            if(c.fkt==kRemoveAllItems) resetHandle=-1; // retain native width/fill across item clears
            else if(c.fkt==kSetLineWidth){assert(c.payload[2]==0);width[h]=0;resetHandle=h;}
            else if(c.fkt==kSetFillColor)fill[h]=c.payload[2];
            else if(c.fkt==kAddPolygon && resetRequired){
                assert((h==7||h==8) && resetHandle==(int)h && width[h]==0);
                assert(fill[h]==4 || fill[h]==5 || fill[h]==7); // legacy supplied pictures and explicit F30 near ink
            }
        }
    }
};

static void testNativeOverlayPen() {
    HudProfile p=unifiedField();FakePort port;Hud6waDisplay d(port,p,false);
    Settings settings=arrows();settings.junction=true;settings.hud_night=true;d.setSettings(settings);
    NavView v=timed(6,"Road","157",1,157,14);
    NativePenWitness witness;
    assert(d.showManeuver(v,0,true,true)==ClusterDisplay::kOk);
    // The route comes in the picture's batch while it fits (the merged flow; #318 had a batch of its own): its items
    // must still follow a pen reset on their own buffer.
    const Batch picture=port.batches.back();
    uint16_t firstHandle=0;
    {   int zero=-1;
        for(size_t j=0;j<picture.calls.size();++j){
            const Call& c=picture.calls[j];
            if(c.fkt==kSetLineWidth && (c.handle()==7||c.handle()==8)){zero=(int)c.handle();firstHandle=c.handle();}
            if(c.fkt==kAddPolygon && (c.handle()==7||c.handle()==8)) assert((int)c.handle()==zero);
        }
    }
    assert(firstHandle!=0);
    v.step_m=40;d.sameManeuver(v,1);assert(d.keepUp(v,1)==ClusterDisplay::kOk);
    const Batch second=port.batches.back();assert(second.slot==kSlotRoute);
    witness.apply(second,true);assert(second.calls[1].handle()!=firstHandle);
    // Simulate another writer leaving a pen, then check that reuse of each buffer sets it again.
    witness.width[7]=22;witness.width[8]=22;
    v.step_m=10;d.sameManeuver(v,2);assert(d.keepUp(v,2)==ClusterDisplay::kOk);
    witness.apply(port.batches.back(),true);
    assert(witness.width[5]==6 && witness.width[6]==6); // this witness has replayed only route batches
    Picture route;
    for(int night=0;night<=1;++night){
        route.clear();unified::route(6,p,4,route,night!=0);
        Settings st=arrows();st.hud_night=night!=0;
        Hud6waDisplay current(port,p,false);current.setSettings(st);
        Batch b=current.routeBatch(route);int n=0;for(size_t j=0;j<b.calls.size();++j)if(b.calls[j].fkt==kSetLineWidth)++n;
        assert(n==1);witness.width[7]=6;witness.width[8]=6;witness.apply(b,true);
        Batch main=current.pictureBatch("ring",route,HudTexts(),false);
        Batch lanes=current.lanesBatch(route);
        for(size_t j=0;j<main.calls.size();++j)   // the route in the picture's batch resets its own pen
            if(main.calls[j].fkt==kSetLineWidth)assert(main.calls[j].handle()==7||main.calls[j].handle()==8);
        for(size_t j=0;j<lanes.calls.size();++j)assert(lanes.calls[j].fkt!=kSetLineWidth);
        Hud6waDisplay fallback(port,k6wa,false);fallback.setSettings(st);
        Batch other=fallback.routeBatch(route);for(size_t j=0;j<other.calls.size();++j)assert(other.calls[j].fkt!=kSetLineWidth);
    }
    setenv("NBT_HUD_GLYPH","37 23 82 68",1);
    Batch pinned=d.routeBatch(route);for(size_t j=0;j<pinned.calls.size();++j)assert(pinned.calls[j].fkt!=kSetLineWidth);
    unsetenv("NBT_HUD_GLYPH");
    HudProfile otherMap=p;otherMap.routeA=9;otherMap.routeB=10;
    Hud6waDisplay mapped(port,otherMap,false);mapped.setSettings(settings);
    Batch unmapped=mapped.routeBatch(route);
    for(size_t j=0;j<unmapped.calls.size();++j)assert(unmapped.calls[j].fkt!=kSetLineWidth);
    Batch empty=d.routeBatch(Picture());for(size_t j=0;j<empty.calls.size();++j)assert(empty.calls[j].fkt!=kSetLineWidth);
}

// Base profile/far/ring roles stay unchanged; explicit near policy is tested through serialized driver batches.
static void testMeasuredF30ColourRoles() {
    HudProfile p=k6wa;fitMeasured(126,77,p);
    assert(p.fill==4 && p.route==4 && p.road==3);
    for(int type=0;type<=52;++type){
        bool mirror;const unified::Glyph* g=unified::glyph(type,mirror);if(!g)continue;
        Picture roads,route;
        unified::roads(type,p,true,roads,true);
        for(size_t i=0;i<roads.size();++i)assert(roads[i].colour==3);
        for(int stage=0;stage<=4;++stage){
            route.clear();unified::route(type,p,stage,route,true);
            assert(!route.empty());
            // A destination's existing interior mask is separate from the arrow/road roles.
            for(size_t i=0;i<route.size();++i)
                assert(route[i].colour==4 || (g->hole.count && i+1==route.size() && route[i].colour==7));
        }
    }
    for(int clockwise=0;clockwise<2;++clockwise){
        ShapeSpec spec=shapeFor(clockwise?33:35,true,225);Picture ring;
        assert(ring60::picture(spec,p,ring,3));bool background=false,active=false;
        for(size_t i=0;i<ring.size();++i){assert(ring[i].colour==3 || ring[i].colour==4);
            background=background || ring[i].colour==3;active=active || ring[i].colour==4;}
        assert(background && active);
    }
}


static void requireZeroPen(const Batch& b) {
    int cleared=-1,zero=-1; bool polygon=false;
    for(size_t i=0;i<b.calls.size();++i){
        const Call& c=b.calls[i];
        if(c.fkt==kRemoveAllItems){cleared=c.handle();zero=-1;}
        if(c.fkt==kSetLineWidth){assert(c.handle()==cleared && c.payload[2]==0);zero=c.handle();}
        if(c.fkt==kAddPolygon){assert(zero==c.handle());polygon=true;}
    }
    assert(polygon);
}

static void testExplicitF30NearPackets() {
    unsetenv("NBT_HUD_CANVAS");unsetenv("NBT_HUD_GLYPH");unsetenv("NBT_HUD_FILL");
    HudProfile p=unifiedField();
    const int types[]={6,8,11,25};
    for(size_t t=0;t<sizeof(types)/sizeof(types[0]);++t){
        FakePort port;Hud6waDisplay d(port,p,false);Settings s;d.setSettings(s);
        NavView v=timed(types[t],"Paint Road","10000",1,10000,600);
        assert(d.showManeuver(v,0,true,true)==ClusterDisplay::kOk);
        assert(!d.nearShown()); // motorway manoeuvres can already be near at800m
        const Picture far=batchPicture(port.batches.back());
        assert(!far.empty());
        assert(far.size()>=2 && far[far.size()-2].colour==4 && far.back().colour==4);
        for(size_t i=0;i<far.size();++i)assert(far[i].colour==3 || far[i].colour==4 || far[i].colour==7);
        const bool modes[]={false,true,false};
        for(size_t mode=0;mode<3;++mode){
            s.hud_night=modes[mode];d.setSettings(s);v.step_m=100;v.step_s=5;
            const size_t before=port.batches.size();
            assert(d.showManeuver(v,1+mode*5,true,false)==ClusterDisplay::kOk && d.nearShown());
            // The roads and the stage-4 route come in one picture batch (the merge's flow draws the overlay's route
            // into the picture while it fits; #318 had it in a batch of its own). The later stages keep up on their own.
            assert(port.batches.size()==before+1);
            Picture roads=batchPicture(port.batches[before]);
            for(size_t i=0;i<port.batches[before].calls.size();++i)
                if (port.batches[before].calls[i].fkt==kSetLineWidth)   // the route overlay's pen, never the roads'
                    assert(port.batches[before].calls[i].handle()==7 || port.batches[before].calls[i].handle()==8);
            bool mirror;const unified::Glyph* g=unified::glyph(types[t],mirror);assert(g);
            assert(roads.size()==g->nearCount+2); // one road fill per branch, then the route's body and head
            for(size_t i=0;i<(size_t)g->nearCount;++i)assert(roads[i].colour==3);
            for(int stage=4;stage>=1;--stage){
                if(stage!=4){v.step_m=stage*25;d.sameManeuver(v,mode*5+5-stage);assert(d.keepUp(v,mode*5+5-stage)==ClusterDisplay::kOk);}
                assert(d.routeStage()==stage);const Batch& b=port.batches.back();
                Picture route;
                if(stage==4) route.assign(roads.end()-2,roads.end());   // in the picture's batch
                else { requireZeroPen(b); route=batchPicture(b); }       // its own batch, its pen zeroed
                assert(route.size()==2); // body and head, no edge copies
                for(size_t i=0;i<route.size();++i)assert(route[i].colour==(modes[mode]?5:7));
                samePolygons(picturePolygons(Picture(1,route.back())),0,picturePolygons(Picture(1,far.back())));
                assert(b.calls.size()<=64);
            }
        }
    }
    // Accepted far/ring ink remains4 and the ring geometry never changes with the software night bit.
    for(int cw=0;cw<2;++cw)for(int angle=0;angle<=360;angle+=90){
        FakePort port;Hud6waDisplay d(port,p,false);Settings s=arrows();Picture reference;
        NavView v=timed(cw?33:35,"Ring Road","100",1,100,5);
        v.has_exit_angle=angle!=0;v.exit_angle=angle;v.has_exit_number=true;v.exit_number=3;
        for(int mode=0;mode<3;++mode){s.hud_night=mode==1;d.setSettings(s);assert(d.showManeuver(v,mode,true,true)==ClusterDisplay::kOk);
            const Batch& b=port.batches.back();Picture ink=batchPicture(b);assert(!ink.empty());
            assert(ink.back().colour==4); // the accepted centred caption keeps its native fill role
            for(size_t i=0;i<ink.size();++i)assert(ink[i].colour==3 || ink[i].colour==4);
            for(size_t i=0;i<b.calls.size();++i)assert(b.calls[i].fkt!=kSetLineWidth);
            if(!mode)reference=ink;else samePictureItems(ink,reference);
        }
    }
    // Explicit override retains the previous fill/route split, even on the measured F30 geometry.
    setenv("NBT_HUD_FILL","2",1);HudProfile custom=k6wa;custom.bmwFarLook=false;applyHudEnv(custom);fitMeasured(126,77,custom);
    for(int night=0;night<2;++night){
        FakePort port;Hud6waDisplay d(port,custom,false);Settings s;s.hud_night=night!=0;d.setSettings(s);
        NavView v=timed(8,"Override Road","800",1,800,60);assert(d.showManeuver(v,0,true,true)==ClusterDisplay::kOk);
        Picture far=batchPicture(port.batches.back());bool fill=false;for(size_t i=0;i<far.size();++i)fill=fill||far[i].colour==2;assert(fill);
        v.step_m=100;v.step_s=5;assert(d.showManeuver(v,1,true,false)==ClusterDisplay::kOk);
        Picture near=batchPicture(port.batches.back());bool route=false;for(size_t i=0;i<near.size();++i)route=route||near[i].colour==4;assert(route);
    }
    unsetenv("NBT_HUD_FILL");
}

// Real KombiNav worker -> real MOST serializer -> fake DSI. Replies are deliberately not immediate.
struct HudPaintWire {
    struct Reply { most::Msg msg; unsigned due; };
    size_t cursor;unsigned tick;std::vector<Reply> pending;std::vector<most::Msg> sent;
    bool measured;
    HudPaintWire():cursor(0),tick(0),measured(false){}
    void step(){
        std::vector<fake_dsi::Call> calls=fake_dsi::snapshot();
        for(;cursor<calls.size();++cursor){
            const fake_dsi::Call& c=calls[cursor];if(c.kind!=fake_dsi::Call::kRequest || c.id!=most::kReqProcessMessage)continue;
            most::Msg m;assert(c.payload.size()>=4 && most::parseMessage(&c.payload[4],c.payload.size()-4,m));
            if(m.fblock!=0x82 || m.inst!=0)continue;
            assert(m.src==0x2077 && m.dst==0x0123 && m.opType==most::kOpStartResultAck);
            sent.push_back(m);Reply r;r.msg=m;r.msg.src=m.dst;r.msg.dst=m.src;r.msg.txType=0;r.msg.varTag=2;r.msg.varVal=0;r.msg.opType=most::kOpResultAck;
            r.due=tick+(m.fkt==kGetSize?10:2);
            if(m.fkt==kGetSize){assert(m.data==getSize(5));r.msg.data=getSize(5);putBe16(r.msg.data,126);putBe16(r.msg.data,77);}
            pending.push_back(r);
        }
        for(size_t i=0;i<pending.size();){
            if(pending[i].due>tick){++i;continue;}
            if(pending[i].msg.fkt==kGetSize)measured=true;
            std::vector<uint8_t> b=most::buildMessage(pending[i].msg);fake_dsi::data(most::kInfoMessage,&b[0],b.size());pending.erase(pending.begin()+i);
        }
        ++tick;usleep(10000);
    }
    // A near picture with routesPolys polygons in its picture buffer and routePolys in the route overlay, the overlay
    // in `active` ink; penZero: the overlay's pen was set to 0 before its items (the unified art, #318).
    bool nearFrame(size_t first,int active,unsigned roadsPolys,unsigned routePolys,bool penZero)const{
        int fill[16],width[16];unsigned polygons[16];uint16_t main=0,route=0;
        for(int h=0;h<16;++h){fill[h]=-1;width[h]=-1;polygons[h]=0;}
        bool correct=true;
        for(size_t i=first;i<sent.size();++i){const most::Msg& m=sent[i];if(m.data.size()<2)continue;unsigned h=rdBe16(&m.data[0]);if(h>=16)continue;
            if(m.fkt==kRemoveAllItems)polygons[h]=0;
            if(m.fkt==kSetFillColor)fill[h]=m.data[2];
            if(m.fkt==kSetLineWidth)width[h]=m.data[2];
            if(m.fkt==kAddPolygon){++polygons[h];if(h==5||h==6)correct=correct&&(fill[h]==3||fill[h]==4||fill[h]==7)&&width[h]==-1;
                if(h==7||h==8)correct=correct&&fill[h]==active&&(!penZero||width[h]==0);}
            if(m.fkt==kSwitchVisibility){uint16_t shown=rdBe16(&m.data[2]);if(shown==5||shown==6)main=shown;if(shown==7||shown==8)route=shown;}
        }
        return correct && measured && main && route && polygons[main]==roadsPolys && polygons[route]==routePolys && pending.empty();
    }
};

static void testRealWorkerNightPaint() {
    const char* oldFlag=KombiNav::kFlagFile;const char* oldManual=KombiNav::kManualFile;const char* oldShown=KombiNav::kShownFile;
    char dir[]="/tmp/hudpaint_workerXXXXXX";assert(mkdtemp(dir));std::string shown=std::string(dir)+"/shown";
    KombiNav::kFlagFile=KombiNav::kManualFile="/nonexistent/hudpaint";KombiNav::kShownFile=shown.c_str();
    setenv("NBT_CLUSTER","6wa",1);setenv("NBT_KOMBI_NAV","1",1);setenv("NBT_KOMBI_NAV_YIELD","0",1);setenv("NBT_KOMBI_MEDIA","0",1);
    unsetenv("NBT_HUDTERM");unsetenv("NBT_HUD_CANVAS");unsetenv("NBT_HUD_GLYPH");unsetenv("NBT_HUD_FILL");fake_dsi::reset();
    {
        most::Client client;KombiNav nav;nav.postNightMode(true);nav.start(&client);assert(client.start("PAINTTEST"));fake_dsi::attach();
        std::vector<uint8_t> r;most::putLe32(r,77);most::putLe16(r,0x2077);fake_dsi::data(most::kInfoClientResponse,&r[0],r.size());
        r.clear();most::putLe32(r,1);most::putLe16(r,0x0123);most::putLe16(r,most::registryKey(0x82,0));fake_dsi::data(most::kAttrRegistry,&r[0],r.size());
        HudPaintWire wire;for(int i=0;i<30;++i)wire.step();assert(wire.measured); // delayed size before guidance -> known F30 guard
        kntest::Bytes status=kntest::status(1),state=kntest::navState(8,"Wire Paint Road"),pos=kntest::curPos(100,"100",1);
        KombiNav::navStatusCallback(0x8003,&status[0],status.size(),&nav);KombiNav::navStatusCallback(0x8006,&state[0],state.size(),&nav);KombiNav::navStatusCallback(0x8007,&pos[0],pos.size(),&nav);
        // The 6wa's measured field is the one #420's look draws, and its ink is the profile's own (the roads in edge 3,
        // the route in 4), not a software day/night pair: the first picture paints it and a day/night switch does not
        // repaint it. #318's 7/5 night palette belongs to its unified art, drawn where the look is not (covered at unit
        // level by testNightOutlinePolicy and testExplicitF30NearPackets).
        const bool modes[]={true,false,true,false};
        for(size_t mode=0;mode<4;++mode){
            size_t first=wire.sent.size();nav.postNightMode(modes[mode]);bool found=false;
            for(int i=0;i<250 && !found;++i){wire.step();found=wire.nearFrame(first,4,2,1,false);}
            if (mode==0) assert(found);
            else assert(!found);   // the look's palette does not follow the night bit: no new near picture
            for(int i=0;i<8;++i)wire.step(); // retire all ACKs before taking the next mode's packet slice
        }
        nav.onSessionEnded();for(int i=0;i<50;++i)wire.step();nav.stop();fake_dsi::detach();
    }
    unsetenv("NBT_CLUSTER");unsetenv("NBT_KOMBI_NAV");unsetenv("NBT_KOMBI_NAV_YIELD");unsetenv("NBT_KOMBI_MEDIA");
    KombiNav::kFlagFile=oldFlag;KombiNav::kManualFile=oldManual;KombiNav::kShownFile=oldShown;unlink(shown.c_str());rmdir(dir);
}

static void testRoundaboutDeparturePhase() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_FILL");
    setenv("NBT_HUD_GLYPHS", "1", 1);   // the approved departure/approach art (glyphs=0 keeps main's, G3)
    for (int cw = 0; cw < 2; ++cw) {
        FakePort port; port.mw = 126; port.mh = 77;
        Hud6waDisplay display(port,unifiedField(),false);
        kombinav::NavMessages messages;
        kntest::Bytes body = kntest::navState(cw ? 33 : 35,"Roundabout",225);
        assert(messages.store(0x8006,&body[0],body.size()));
        NavView v; assert(kombinav::viewFromMessages(messages,v));
        assert(v.has_exit_angle && v.exit_angle == 225 && v.has_exit_number && v.exit_number == 2);
        assert(display.showManeuver(v,0,true,true) == ClusterDisplay::kOk);
        Picture approach = batchPicture(port.batches.back());

        body = kntest::navState(cw ? 44 : 46,"Exit road");
        assert(messages.store(0x8006,&body[0],body.size()));
        assert(kombinav::viewFromMessages(messages,v));
        assert(!v.has_exit_angle && !v.has_exit_number);
        v.has_step_m = true; v.step_m = 10; v.has_step_s = true; v.step_s = 1;
        assert(display.showManeuver(v,1,true,true) == ClusterDisplay::kOk);
        assert(!display.nearShown() && display.routeStage() == 0);
        Picture departure = batchPicture(port.batches.back());
        assert(departure.size() == 3 && approach.size() != departure.size());
        assert(departure[0].colour == 3 && departure[1].colour == 4 && departure[2].colour == 4);
        assert(pictureColourAt(departure,cw ? 64 : 60,35) == 4); // shaft covers the corner where the arcs meet
        assert(pictureColourAt(departure,cw ? 64 : 60,40) == -1); // no heel below the inner circular edge
        assert(describeSpec(shapeFor(v.aa_type,false,0)) == (cw ? "roundabout exit cw" : "roundabout exit ccw"));
        FakePort freshPort; freshPort.mw = 126; freshPort.mh = 77;
        Hud6waDisplay fresh(freshPort,unifiedField(),false);
        assert(fresh.showManeuver(v,0,true,true) == ClusterDisplay::kOk);
        samePictureItems(batchPicture(freshPort.batches.back()),departure);
        const int angles[] = {0,225,360}, numbers[] = {0,3,100};
        for (int a = 0; a < 3; ++a) {
            v.has_exit_angle = v.has_exit_number = true; v.exit_angle = angles[a]; v.exit_number = numbers[a];
            assert(display.showManeuver(v,2+a,true,true) == ClusterDisplay::kOk);
            samePictureItems(batchPicture(port.batches.back()),departure);
        }
        NavView close = timed(8,"Near road","10",1,10,1);
        assert(display.showManeuver(close,6,true,true) == ClusterDisplay::kOk && display.nearShown());
        assert(display.showManeuver(v,7,true,true) == ClusterDisplay::kOk && !display.nearShown());
        const Batch& batch = port.batches.back();
        bool clearedA = false, clearedB = false;
        for (size_t i = 0; i < batch.calls.size(); ++i) {
            const Call& c = batch.calls[i];
            if (c.fkt == kRemoveAllItems && c.handle() == 7) clearedA = true;
            if (c.fkt == kRemoveAllItems && c.handle() == 8) clearedB = true;
            if (c.fkt == kAddPolygon) assert(c.handle() == 5 || c.handle() == 6);
        }
        assert(clearedA && clearedB);
        samePictureItems(batchPicture(batch),departure);
    }
    unsetenv("NBT_HUD_GLYPHS");
    // Fit and serialize the actual driver output on other measured buffers and a manually pinned box.
    const int widths[] = {0,126,176,120,8,11}, heights[] = {0,77,126,72,8,11};
    for (int p = 0; p < 7; ++p) for (int cw = 0; cw < 2; ++cw) {
        HudProfile profile = k6wa;
        if (p == 6) { setenv("NBT_HUD_GLYPH","95 46 125 76",1); applyHudEnv(profile); fitMeasured(126,77,profile); }
        else if (widths[p]) fitMeasured(widths[p],heights[p],profile);
        FakePort port; Hud6waDisplay display(port,profile,false);
        Picture pic = batchPicture(display.showBatch(true,HudTexts(),shapeFor(cw ? 44 : 46,false,0)));
        assert(!pic.empty()); checkPictureBounds(pic,profile); checkKnownBatch(pic,profile);
        for (size_t i = 0; i < pic.size(); ++i) {
            const Poly& poly = pic[i].poly;
            assert(simplePolygon(poly));
            for (size_t a = 0; a < poly.pts.size(); ++a) for (size_t b = a+1; b < poly.pts.size(); ++b)
                assert(poly.pts[a].x != poly.pts[b].x || poly.pts[a].y != poly.pts[b].y);
        }
        unsetenv("NBT_HUD_GLYPH");
    }
    printf("  roundabout departure: 35/33 -> 46/44, no stale angle/number, hidden heel, overlay cleanup, native bounds\n");
}

// The polygons of two batches alike, whichever buffer they went into.
static bool samePolys(const Batch& a, const Batch& b) {
    std::vector<std::vector<uint8_t> > pa, pb;
    for (size_t i = 0; i < a.calls.size(); ++i)
        if (a.calls[i].fkt == kAddPolygon) pa.push_back(std::vector<uint8_t>(a.calls[i].payload.begin() + 2, a.calls[i].payload.end()));
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kAddPolygon) pb.push_back(std::vector<uint8_t>(b.calls[i].payload.begin() + 2, b.calls[i].payload.end()));
    return !pa.empty() && pa == pb;
}

// What a driver with settings s on a w x h field draws for v from the start.
static std::vector<Batch> drawnOn(const NavView& v, int w, int h, const Settings& s) {
    FakePort p;
    p.mw = w;
    p.mh = h;
    Hud6waDisplay d(p, k6wa, false);
    d.setSettings(s);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    return p.batches;
}

// The same with the defaults: the picture with its route, in one batch.
static std::vector<Batch> onField(const NavView& v, int w, int h) {
    std::vector<Batch> b = drawnOn(v, w, h, Settings());
    assert(b.size() == 1);
    return b;
}
static std::vector<Batch> onHud(const NavView& v) { return onField(v, 126, 77); }

// A junction view whose way stays on the cluster's 176 x 126 field but would leave a w x h one with the arrow box of
// `corner`.
static bool clusterOnlyJunction(const HudProfile& corner, int w, int h, int& type, int& angle) {
    HudProfile hud = corner, cl = k6wa;
    fitMeasured(w, h, hud);
    fitMeasured(176, 126, cl);
    const int st = Hud6waDisplay::kStages;
    for (int t = 0; t <= 60; ++t)
        for (int a = 0; a <= 360; a += 5) {
            Layout L;
            if (!junctionLayout(t, true, a, false, 0, k6wa.glyph, k6wa.canvas.y1, L)) continue;
            if (junctionFits(L, st, cl.canvas, k6wa.glyph, k6wa.canvas.y1 + 1, cl.glyph, cl.canvas.y1 + 1) &&
                !junctionFits(L, st, hud.canvas, k6wa.glyph, k6wa.canvas.y1 + 1, hud.glyph, hud.canvas.y1 + 1)) {
                type = t;
                angle = a;
                return true;
            }
        }
    return false;
}

// The guidance moves between the cluster and the HUD at a junction view (car, 2026-11-23): the view is checked on the
// new buffer and drawn there once; where its way would leave it, the plain arrow, also once. Back on a field it fits,
// the junction view again. The HUD's own field has BMW's view, drawn for it, whatever the arrow box.
static void testRemeasureAtJunction() {
    g_log.clear();
    FakePort port;
    port.mw = 176;
    port.mh = 126;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(7, "Testroad", "20", 1, 22, 7);
    const std::vector<Batch> hud = onHud(v);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d.nearShown());
    assert(port.batches.size() == 1 && !samePolys(port.batches[0], hud[0]));   // the cluster's field
    port.mw = 126;
    port.mh = 77;
    assert(d.sameManeuver(v, 1) && d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk);
    assert(d.nearShown() && logged("REDRAW type 7 -> junction view"));
    size_t n = port.batches.size();
    assert(port.batches[n - 1].label == "redraw" && samePolys(port.batches[n - 1], hud[0]));
    assert(!d.sameManeuver(v, 2) && d.keepUp(v, 2) == ClusterDisplay::kOk && port.batches.size() == n);

    // The plain arrow needs a field without BMW's look: 120 x 72 (on the HUD's 126 x 77 BMW's view always fits).
    HudProfile corner = k6wa;
    const Rect box = { 89, 41, 119, 71 };                           // kept on 120 x 72, refitted on 176 x 126
    corner.glyph = box;
    int type = -1, angle = 0;
    assert(clusterOnlyJunction(corner, 120, 72, type, angle));
    g_log.clear();
    FakePort pc;
    pc.mw = 176;
    pc.mh = 126;
    Hud6waDisplay c(pc, corner, false);
    c.setLog(&logFn, NULL);
    NavView w = timed(type, "Testroad", "20", 1, 22, 7);
    w.has_exit_angle = true;
    w.exit_angle = angle;
    assert(c.showManeuver(w, 0, true, true) == ClusterDisplay::kOk && c.nearShown());
    pc.mw = 120;
    pc.mh = 72;
    assert(c.sameManeuver(w, 1) && c.showManeuver(w, 1, false, false) == ClusterDisplay::kOk);
    assert(!c.nearShown() && logged("junction view would leave the 120x72 picture buffer"));
    n = pc.batches.size();
    assert(pc.batches[n - 1].label == "redraw" && callsOn(pc.batches[n - 1], 7) == 1);   // its route emptied
    assert(!c.sameManeuver(w, 2) && c.keepUp(w, 2) == ClusterDisplay::kOk && pc.batches.size() == n);
    pc.mw = 176;
    pc.mh = 126;
    assert(c.sameManeuver(w, 3) && c.showManeuver(w, 3, false, false) == ClusterDisplay::kOk && c.nearShown());
    assert(!c.sameManeuver(w, 4));
    g_log.clear();
    pc.mw = 126;
    pc.mh = 77;
    assert(c.sameManeuver(w, 5) && c.showManeuver(w, 5, false, false) == ClusterDisplay::kOk && c.nearShown());
    assert(logged("(bmw)") && !logged("would leave"));
    printf("  re-measure at a junction view: drawn again once on the new field (type %d angle %d: the arrow on 120x72,"
           " BMW's view on the HUD)\n", type, angle);
}

// While the cluster is asked for its picture buffer's size again, nothing is drawn on the old one: the maneuver waits
// and goes out once the answer is in. Shadow mode does not wait.
static void testHoldWhileMeasuring() {
    g_log.clear();
    FakePort port;
    port.mw = 176;
    port.mh = 126;
    port.sizing = true;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(7, "Testroad", "20", 1, 22, 7);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.empty());
    assert(logged("HOLD type 7: the picture buffer is being measured"));
    assert(d.sameManeuver(v, 1) && d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk && port.batches.empty());
    assert(d.keepUp(v, 1) == ClusterDisplay::kOk && port.batches.empty());
    port.mw = 126;
    port.mh = 77;
    port.sizing = false;
    assert(d.sameManeuver(v, 2) && d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && d.nearShown() && samePolys(port.batches[0], onHud(v)[0]));
    assert(!d.sameManeuver(v, 3));

    g_log.clear();
    FakePort ps;
    ps.sizing = true;
    Hud6waDisplay sh(ps, k6wa, true);
    sh.setLog(&logFn, NULL);
    assert(sh.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && !logged("HOLD"));
}

// The guidance comes back to the HUD at the main prompt (car, 2026-11-23): the factory navigation lets go before the
// cluster answers the new size. Through the state machine the junction view waits for it and is drawn once, on the
// HUD's field, not first on the cluster's and then as a plain arrow on every step.
static void testBackToHudAtJunction() {
    g_log.clear();
    FakePort port;
    port.mw = 176;
    port.mh = 126;
    port.sizing = true;
    Hud6waDisplay d(port, k6wa, false);
    kombinav::Core core(d, Settings(), &logFn, NULL);
    NavView a = timed(7, "Testroad", "20", 1, 22, 7);
    a.pos_seq = 2;
    a.step_pos_seq = 1;
    core.step(&a, 0);
    assert(port.batches.empty() && logged("HOLD type 7"));
    port.mw = 126;
    port.mh = 77;
    port.sizing = false;
    core.step(&a, 1);
    assert(port.batches.size() == 1 && d.nearShown() && samePolys(port.batches[0], onHud(a)[0]));
    assert(logged("REDRAW type 7 -> junction view"));
    core.step(&a, 2);
    core.step(&a, 3);
    assert(port.batches.size() == 1);

    // And to the cluster from the far view: nothing on the HUD's size there, then the clear and the time rule.
    g_log.clear();
    FakePort pc;
    pc.mw = 126;
    pc.mh = 77;
    Hud6waDisplay c(pc, k6wa, false);
    kombinav::Core cc(c, Settings(), &logFn, NULL);
    NavView b = timed(7, "Testroad", "1.4", 2, 1400, 70);
    b.pos_seq = 2;
    b.step_pos_seq = 1;
    cc.step(&b, 0);
    assert(c.farShown() && pc.batches.size() == 1);
    pc.sizing = true;
    cc.step(&a, 1);
    assert(pc.batches.size() == 1 && logged("HOLD type 7"));
    pc.mw = 176;
    pc.mh = 126;
    pc.sizing = false;
    cc.step(&a, 2);
    assert(logged("CLEAR (far view off") && pc.batches.size() == 3 && pc.batches[1].label == "clear");
    assert(c.nearShown() && samePolys(pc.batches[2], onField(a, 176, 126)[0]));
}

// The far view needs the HUD's own field known by its measured size: not the cluster's, not without a
// measurement, not in shadow mode, not with another approach rule. Asking takes a new measurement, sending nothing.
static void testFarField() {
    const HudFarField* f = hudFarField(126, 77);
    assert(f && f->icon.x0 == 0 && f->icon.y0 == 8 && f->icon.x1 == 17 && f->icon.y1 == 25);
    assert(f->laneDy == 0);
    assert(!hudFarField(176, 126) && !hudFarField(120, 72) && !hudFarField(0, 0));
    HudFarField moved = *f;                                       // a field's lanes: BMW's, laneDy rows lower
    moved.laneDy = -3;
    Picture at, up, none;
    assert(kombinav::hudLanes(threeLanes(), *f, at) && kombinav::hudLanes(threeLanes(), moved, up));
    assert(at.size() == up.size() && !at.empty());
    for (size_t i = 0; i < at.size(); ++i) {
        assert(at[i].colour == up[i].colour && at[i].poly.pts.size() == up[i].poly.pts.size());
        for (size_t k = 0; k < at[i].poly.pts.size(); ++k)
            assert(up[i].poly.pts[k].x == at[i].poly.pts[k].x && up[i].poly.pts[k].y == at[i].poly.pts[k].y - 3);
    }
    assert(!kombinav::hudLanes(std::vector<kombinav::AaLane>(), moved, none));
    g_log.clear();
    FakePort port;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    assert(!d.farView());
    port.mw = 126;
    port.mh = 77;
    assert(d.farView() && logged("HUD picture buffer measured 126x77") && port.batches.empty());
    port.mw = 176;
    port.mh = 126;
    assert(!d.farView());
    port.mw = 126;
    port.mh = 77;
    assert(d.farView());
    Settings s;
    s.approach = kombinav::kApproachTime;
    d.setSettings(s);
    assert(!d.farView());
    FakePort ps;
    ps.mw = 126;
    ps.mh = 77;
    Hud6waDisplay sh(ps, k6wa, true);
    assert(!sh.farView());
}

static bool itemIn(const Item& it, const Rect& r) {
    for (size_t k = 0; k < it.poly.pts.size(); ++k) {
        const Point& p = it.poly.pts[k];
        if (p.x < r.x0 || p.x > r.x1 || p.y < r.y0 || p.y > r.y1) return false;
    }
    return true;
}

// The far view's picture: the straight arrow where the near view's arrow goes, then the next maneuver's symbol
// in the icon box, for every maneuver, in one batch. The arrow follows NBT_HUD_GLYPHS (pieces a box flattens to a line
// left out), the symbol is the parametric shape either way.
static void testFarPicture() {
    HudProfile p = k6wa;
    fitMeasured(126, 77, p);
    const Rect icon = hudFarField(126, 77)->icon;
    // Panel 11 (k6wa): BMW hollow far arrow + BMW small symbol or fallback in {75,1,93,19}.
    FakePort port11;
    Hud6waDisplay d11(port11, p, false);
    for (int t = 0; t <= 60; ++t)
        for (int a = 0; a <= 360; a += 90) {
            Picture pic;
            kombinav::farPicture(shapeFor(t, true, a), p, icon, pic);
            assert(pic.size() >= 3);
            assert(pic[0].colour == p.fill && pic[0].width == kNoWidth && pic[1].colour == kCut && pic[1].width == kNoWidth);
            for (size_t i = 0; i < pic.size(); ++i)
                for (size_t k = 0; k < pic[i].poly.pts.size(); ++k)
                    assert(pic[i].poly.pts[k].x >= 0 && pic[i].poly.pts[k].x <= 125 &&
                           pic[i].poly.pts[k].y >= 0 && pic[i].poly.pts[k].y <= 76);
            assert(d11.farEnterBatch("t", pic, HudTexts()).calls.size() <= Config().maxBatch);
            assert(d11.farBatch("t", pic, HudTexts()).calls.size() <= Config().maxBatch);
        }

    // Panel 1 fallback (farFrame = 0): straight parametric arrow + parametric symbol in icon.
    p.farFrame = p.farA = p.farB = p.farDistance = p.farUnit = 0;
    FakePort port(p);
    Hud6waDisplay d(port, p, false);
    for (int g = 0; g < 2; ++g) {
        if (g) setenv("NBT_HUD_GLYPHS", "1", 1);
        else unsetenv("NBT_HUD_GLYPHS");
        for (int t = 0; t <= 60; ++t)
            for (int a = 0; a <= 360; a += 90) {
                char what[48];
                snprintf(what, sizeof(what), "far type %d angle %d glyphs %d", t, a, g);
                Picture pic;
                kombinav::farPicture(shapeFor(t, true, a), p, icon, pic);
                checkPicture(pic, what);
                size_t k = 0;
                while (k < pic.size() && itemIn(pic[k], p.glyph)) ++k;
                assert(k > 0 && k < pic.size());
                Shape straight, big;                                     // the parametric arrow, with any glyph set
                drawShape(shapeFor(36, false, 0), straight);
                fitShape(straight, p.glyph, big);
                assert(k == big.size());
                for (size_t i = 0; i < k; ++i) {
                    assert(pic[i].colour == p.fill && pic[i].poly.pts.size() == big[i].pts.size());
                    for (size_t j = 0; j < big[i].pts.size(); ++j)
                        assert(pic[i].poly.pts[j].x == big[i].pts[j].x && pic[i].poly.pts[j].y == big[i].pts[j].y);
                }
                Shape s, f;
                drawShape(shapeFor(t, true, a), s);
                fitShape(s, icon, f);
                size_t n = k;
                for (size_t i = 0; i < f.size(); ++i) {
                    long area = 0;
                    for (size_t j = 0; j < f[i].pts.size(); ++j) {
                        const Point& u = f[i].pts[j];
                        const Point& v = f[i].pts[(j + 1) % f[i].pts.size()];
                        area += (long)u.x * v.y - (long)v.x * u.y;
                    }
                    if (!area) continue;
                    assert(n < pic.size() && pic[n].colour == p.fill && pic[n].poly.pts.size() == f[i].pts.size());
                    for (size_t j = 0; j < f[i].pts.size(); ++j)
                        assert(pic[n].poly.pts[j].x == f[i].pts[j].x && pic[n].poly.pts[j].y == f[i].pts[j].y);
                    ++n;
                }
                if (n != pic.size()) {
                    printf("%s: the symbol is not the parametric shape in the icon box\n", what);
                    assert(false);
                }
                size_t calls = d.pictureBatch("t", pic, HudTexts(), true).calls.size();
                if (calls > Config().maxBatch) {
                    printf("%s: %u calls in one batch\n", what, (unsigned)calls);
                    assert(false);
                }
            }
    }
    unsetenv("NBT_HUD_GLYPHS");
}

// The last text a batch sets on a text area (2 street, 3 distance, 4 unit); "-" for none.
static std::string textOn(const Batch& b, uint16_t h) {
    std::string t = "-";
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kTextareaSetText && b.calls[i].handle() == h) t = text(b.calls[i]);
    return t;
}

static std::vector<Point> polyPoints(const Call& c) {
    std::vector<Point> pts;
    for (size_t k = 6; k + 3 < c.payload.size(); k += 4) {
        Point p = { (int16_t)rdBe16(&c.payload[k]), (int16_t)rdBe16(&c.payload[k + 2]) };
        pts.push_back(p);
    }
    return pts;
}

// Every polygon the batch adds lies in r.
static bool polysIn(const Batch& b, const Rect& r) {
    bool any = false;
    for (size_t i = 0; i < b.calls.size(); ++i) {
        if (b.calls[i].fkt != kAddPolygon) continue;
        any = true;
        std::vector<Point> pts = polyPoints(b.calls[i]);
        for (size_t k = 0; k < pts.size(); ++k)
            if (pts[k].x < r.x0 || pts[k].x > r.x1 || pts[k].y < r.y0 || pts[k].y > r.y1) return false;
    }
    return any;
}

static const Rect kLaneRows = { 0, 74, 183, 89 };                 // BMW's flat road in the lane buffers' rows

// The lane layer (9/10) as the batches leave it: what each buffer holds, and which one is on show.
struct LaneLayer {
    std::vector<std::vector<uint8_t> > items[2];
    uint16_t shown;
    explicit LaneLayer(const std::vector<Batch>& bs) : shown(10) {
        for (size_t i = 0; i < bs.size(); ++i)
            for (size_t k = 0; k < bs[i].calls.size(); ++k) {
                const Call& c = bs[i].calls[k];
                const uint16_t h = c.handle();
                if (h != 9 && h != 10) continue;
                if (c.fkt == kRemoveAllItems) items[h - 9].clear();
                if (c.fkt == kAddPolygon) items[h - 9].push_back(c.payload);
                if (c.fkt == kSwitchVisibility) {
                    assert(h == shown);
                    shown = rdBe16(&c.payload[2]);
                }
            }
    }
    // pic on show, nothing left in the hidden buffer.
    bool holds(const Picture& pic) const {
        const std::vector<std::vector<uint8_t> >& on = items[shown - 9];
        if (!items[shown == 9 ? 1 : 0].empty() || on.size() != pic.size()) return false;
        for (size_t i = 0; i < pic.size(); ++i)
            if (on[i] != addPolygon(shown, (uint16_t)i, pic[i].poly.type, pic[i].poly.pts)) return false;
        return true;
    }
};

static Picture hudLanePicture(const std::vector<kombinav::AaLane>& lanes) {
    Picture p;
    assert(kombinav::hudLanes(lanes, *hudFarField(126, 77), p));
    return p;
}

static void tick(Hud6waDisplay& d, const NavView& v, double now) {
    if (d.sameManeuver(v, now)) assert(d.showManeuver(v, now, false, false) == ClusterDisplay::kOk);
    else assert(d.keepUp(v, now) == ClusterDisplay::kOk);
}

// One route through the driver on a w x h field (0: not measured) with the approach rule a: its batches.
static std::vector<Batch> farRoute(int w, int h, kombinav::Approach a) {
    FakePort port;
    port.mw = w;
    port.mh = h;
    Hud6waDisplay d(port, k6wa, false);
    Settings s;
    s.approach = a;
    s.hud_lanes = kombinav::kHudLanesOn;
    d.setSettings(s);
    std::vector<kombinav::AaLane> lanes;
    lanes.push_back(oneLane(1, false));
    lanes.push_back(oneLane(5, true));
    NavView v = timed(8, "Testroad", "2.0", 5, 2000, 120);
    v.lanes = lanes;
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    const int64_t steps[][2] = { { 900, 60 }, { 450, 30 }, { 280, 19 }, { 150, 10 } };
    for (size_t i = 0; i < sizeof(steps) / sizeof(steps[0]); ++i) {
        v = timed(8, "Testroad", "0.9", 5, steps[i][0], steps[i][1]);
        v.lanes = lanes;
        tick(d, v, 1 + (double)i);
    }
    NavView x = view(22, "Sample Exit", "2.9", 5, 2900);
    assert(d.showManeuver(x, 6, true, false) == ClusterDisplay::kOk);
    x.step_m = 900;
    tick(d, x, 7);
    return port.batches;
}

static bool sameBatches(const std::vector<Batch>& a, const std::vector<Batch>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].label != b[i].label || a[i].slot != b[i].slot || a[i].calls.size() != b[i].calls.size()) return false;
        for (size_t k = 0; k < a[i].calls.size(); ++k)
            if (a[i].calls[k].fkt != b[i].calls[k].fkt || a[i].calls[k].payload != b[i].calls[k].payload) return false;
    }
    return true;
}

// The far view through the driver (without lanes; with them: testFarLanes): the whole way on the HUD, no street; the
// near view (junction or arrow, street, route, lanes) from 10 s or 100 m (roundabouts: the main prompt), and for good once it
// came; the next maneuver's far view empties the lanes in its batch; the cluster's field and an unmeasured one draw
// exactly what the time rule does.
static void testFarDriver() {
    const Rect box = { 37, 23, 82, 68 }, cluster = { 52, 38, 115, 111 };
    std::vector<kombinav::AaLane> lanes;
    lanes.push_back(oneLane(1, false));
    lanes.push_back(oneLane(5, true));
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    Settings s;
    s.hud_lanes = kombinav::kHudLanesOn;
    d.setSettings(s);
    NavView v = timed(8, "Testroad", "2.0", 5, 2000, 120);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && d.farShown() && !d.nearShown());
    const Rect hudRect = { 0, 0, 125, 76 };
    assert(textOn(port.batches[0], 2) == "" && textOn(port.batches[0], 12) == "2.0" && polysIn(port.batches[0], hudRect));
    assert(logged("SHOW type 8 -> far view, next arrow +90 (panel 11) | '2.0' 'mi' | road 'Testroad' -> ''"));
    v = timed(8, "Testroad", "0.9", 5, 900, 60);
    assert(!d.sameManeuver(v, 1) && d.keepUp(v, 1) == ClusterDisplay::kOk && port.batches.size() == 1);
    v = timed(8, "Testroad", "150", 1, 150, 10);                 // the last prompt
    v.lanes = lanes;
    assert(d.sameManeuver(v, 2) && logged("NEAR type 8: 10 s, 150 m: junction view"));
    assert(d.showManeuver(v, 2, false, false) == ClusterDisplay::kOk);
    assert(d.nearShown() && !d.farShown() && port.batches.size() == 3);
    assert(port.batches[1].label == "lanes ahead" && polysIn(port.batches[1], kLaneRows) && logged("LANES 2 (bmw)"));
    assert(port.batches[2].label == "redraw" && textOn(port.batches[2], 2) == "Testroad");
    assert(callsOn(port.batches[2], 7) + callsOn(port.batches[2], 8) > 2);   // the route with its roads
    assert(callAt(port.batches[2], kSwitchVisibility, 10) >= 0 && logged("ROUTE stage 4/4"));
    v = timed(8, "Testroad", "600", 1, 600, 40);                 // a jam: the near view stays
    v.lanes = lanes;
    assert(!d.sameManeuver(v, 3) && !d.farShown());
    NavView n = timed(7, "Sample Way", "2.5", 5, 2500, 150);    // the next maneuver, far off: the lanes go with it
    assert(d.showManeuver(n, 4, true, false) == ClusterDisplay::kOk && d.farShown() && port.batches.size() == 4);
    assert(callsOn(port.batches[3], 9) == 1 && callsOn(port.batches[3], 10) == 1);
    assert(callsOn(port.batches[3], 7) == 1 && callsOn(port.batches[3], 8) == 1);   // the junction's route emptied
    assert(LaneLayer(port.batches).holds(Picture()));

    // Without junction views: the arrow with its street from the main prompt.
    g_log.clear();
    FakePort pa;
    pa.mw = 126;
    pa.mh = 77;
    Hud6waDisplay a(pa, k6wa, false);
    a.setLog(&logFn, NULL);
    Settings sa;
    sa.junction = false;
    a.setSettings(sa);
    NavView w = timed(8, "Testroad", "2.0", 5, 2000, 120);
    assert(a.showManeuver(w, 0, true, true) == ClusterDisplay::kOk && a.farShown());
    w = timed(8, "Testroad", "150", 1, 150, 10);
    assert(a.sameManeuver(w, 1) && logged("NEAR type 8: 10 s, 150 m: near view"));
    assert(a.showManeuver(w, 1, false, false) == ClusterDisplay::kOk && !a.farShown() && !a.nearShown());
    assert(textOn(pa.batches[1], 2) == "Testroad" && polysIn(pa.batches[1], box));
    w = timed(8, "Testroad", "100", 1, 100, 6);                  // within 100 m: at once
    assert(a.showManeuver(w, 2, true, false) == ClusterDisplay::kOk && !a.farShown());
    assert(logged("near view at once"));

    // Off-ramps without seconds: near within 100 m on the HUD; in the cluster from 1 km, as before.
    g_log.clear();
    FakePort pr;
    pr.mw = 126;
    pr.mh = 77;
    Hud6waDisplay r(pr, k6wa, false);
    r.setLog(&logFn, NULL);
    NavView x = view(22, "Sample Exit", "3.1", 5, 3100);
    assert(r.showManeuver(x, 0, true, true) == ClusterDisplay::kOk && r.farShown());
    x.step_m = 2900;
    assert(!r.sameManeuver(x, 1));
    x.step_m = 90;
    assert(r.sameManeuver(x, 2) && logged("NEAR type 22: -1 s, 90 m"));
    x.step_m = 2900;
    g_log.clear();
    FakePort pc;
    pc.mw = 176;
    pc.mh = 126;
    Hud6waDisplay c(pc, k6wa, false);
    c.setLog(&logFn, NULL);
    assert(c.showManeuver(x, 0, true, true) == ClusterDisplay::kOk && !c.farShown() && !logged("NEAR"));
    assert(!c.sameManeuver(x, 1));
    x.step_m = 900;
    assert(c.sameManeuver(x, 2) && logged("NEAR type 22: -1 s, 900 m"));

    // The guidance moves to the cluster under the far view: the maneuver's arrow with its street there.
    FakePort pm;
    pm.mw = 126;
    pm.mh = 77;
    Hud6waDisplay m(pm, k6wa, false);
    w = timed(8, "Testroad", "2.0", 5, 2000, 120);
    assert(m.showManeuver(w, 0, true, true) == ClusterDisplay::kOk && m.farShown());
    pm.mw = 176;
    pm.mh = 126;
    assert(m.sameManeuver(w, 1) && m.showManeuver(w, 1, false, false) == ClusterDisplay::kOk && !m.farShown());
    assert(textOn(pm.batches[1], 2) == "Testroad" && polysIn(pm.batches[1], cluster));

    // Elsewhere idrive is the time rule, batch for batch.
    std::vector<Batch> hud = farRoute(126, 77, kombinav::kApproachIdrive);
    assert(!sameBatches(hud, farRoute(126, 77, kombinav::kApproachTime)));
    assert(sameBatches(farRoute(176, 126, kombinav::kApproachIdrive), farRoute(176, 126, kombinav::kApproachTime)));
    assert(sameBatches(farRoute(0, 0, kombinav::kApproachIdrive), farRoute(0, 0, kombinav::kApproachTime)));
}

// Under the far view a turn gets the junction view at 10 s or 100 m; roundabouts keep the main prompt or near_m.
static bool nearAt(int type, int64_t m, int64_t s, int mw = 126, int mh = 77, bool time = false) {
    FakePort port;
    port.mw = mw;
    port.mh = mh;
    Hud6waDisplay d(port, k6wa, false);
    Settings st;
    if (time) st.approach = kombinav::kApproachTime;
    d.setSettings(st);
    NavView v = timed(type, "Testroad", "x", 5, m, s);
    return d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d.nearShown();
}

static void testJunctionTiming() {
    assert(!nearAt(8, 150, 15) && nearAt(8, 100, -1) && !nearAt(8, 120, 12) && nearAt(8, 300, 10));
    assert(!nearAt(22, 2500, 90) && nearAt(22, 230, 10));
    assert(nearAt(35, 290, -1) && nearAt(35, 350, 20) && !nearAt(35, 350, 25));
    assert(!nearAt(8, -1, -1));
    assert(nearAt(8, 350, 20, 176, 126));
    assert(nearAt(29, 100, -1) && nearAt(29, 300, 10) && !nearAt(29, 290, 15) && !nearAt(29, 350, 20));
    assert(nearAt(8, 400, 15, 126, 77, true) && !nearAt(8, 400, 25, 126, 77, true));
}

// Through the state machine on the HUD's field: every maneuver at once in the far view, a new one only on a
// position of its own, the junction view at the main prompt without a reminder; the guidance moving to the cluster
// clears it and the time rule judges from scratch, back on the HUD the far view again. The song title waits for the
// end of the guidance, and time on the HUD holds back as before.
static void testFarCore() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    kombinav::Core core(d, Settings(), &logFn, NULL);
    NavView a = timed(8, "Testroad Alpha", "1.4", 2, 1400, 70);
    a.pos_seq = 2;
    a.step_pos_seq = 1;
    core.step(&a, 0);
    assert(core.shown() && d.farShown() && port.batches.size() == 1);
    assert(!logged("APPROACH") && !logged("WARN"));
    core.idle("Example Song - Sample Artist", 0);
    assert(!core.idleShown() && port.batches.size() == 1);

    NavView b = timed(7, "Sample Way", "10", 1, 10, 1);            // the next step, with the last step's position
    b.pos_seq = 3;
    b.step_pos_seq = 3;
    core.step(&b, 1);
    assert(port.batches.size() == 1 && !logged("type 7"));
    b = timed(7, "Sample Way", "1.2", 2, 1200, 60);
    b.pos_seq = 4;
    b.step_pos_seq = 3;
    core.step(&b, 2);
    assert(port.batches.size() == 2 && d.farShown() && logged("SHOW type 7 -> far view, next"));
    b = timed(7, "Sample Way", "150", 1, 150, 10);                 // the last prompt: the junction view
    b.pos_seq = 5;
    b.step_pos_seq = 3;
    core.step(&b, 3);
    assert(d.nearShown() && !d.farShown() && logged("REDRAW type 7 -> junction view"));
    assert(!logged("MAIN") && !logged("REMIND"));

    g_log.clear();
    NavView c = timed(8, "Testroad Beta", "1.4", 2, 1400, 70);
    c.pos_seq = 7;
    c.step_pos_seq = 6;
    core.step(&c, 4);
    assert(d.farShown() && logged("SHOW type 8 -> far view"));
    port.mw = 176;                                                   // the guidance goes to the cluster
    port.mh = 126;
    size_t n = port.batches.size();
    core.step(&c, 5);
    assert(logged("CLEAR (far view off: the guidance moved to the cluster)") && !core.shown() && !logged("WARN"));
    assert(port.batches.size() == n + 1 && port.batches[n].label == "clear");   // 70 s: the time rule holds it
    c.step_s = 50;
    core.step(&c, 6);
    assert(core.shown() && !d.farShown() && logged("WARN type 8: 50 s"));
    assert(textOn(port.batches.back(), 2) == "Testroad Beta");
    port.mw = 126;                                                   // and back to the HUD
    port.mh = 77;
    core.step(&c, 7);
    assert(d.farShown() && logged("REDRAW type 8 -> far view"));

    core.step(NULL, 8);                                              // the guidance ends: the song title
    core.step(NULL, 8 + Settings().grace_s);
    assert(!core.shown());
    core.idle("Example Song - Sample Artist", 8 + Settings().grace_s);
    assert(core.idleShown() && port.batches.back().label == "media");

    FakePort pt;
    pt.mw = 126;
    pt.mh = 77;
    Hud6waDisplay t(pt, k6wa, false);
    Settings st;
    st.approach = kombinav::kApproachTime;
    kombinav::Core ct(t, st, &logFn, NULL);
    ct.step(&a, 0);
    assert(!ct.shown() && pt.batches.empty());
    a.step_s = 45;
    ct.step(&a, 1);
    assert(ct.shown() && !t.farShown());
}

static void testFarPanel11() {
    assert(k6wa.farFrame == 11 && k6wa.farA == 14 && k6wa.farB == 15 && k6wa.farDistance == 12 && k6wa.farUnit == 13);
    assert(k6waF15.farFrame == 0 && k6waF15.farA == 0 && k6waF15.farB == 0);

    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    Settings s;
    s.hud_lanes = kombinav::kHudLanesOn;
    d.setSettings(s);

    // 1. First far view: enters Panel 11 like BMW (12/13 on, draws on 14, switches 15->14, clears 15,
    // SwitchVisibility 1->11, clears 5..8 and texts 2..4).
    NavView v = timed(8, "Testroad", "2.0", 3, 2000, 120);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && d.farShown() && !d.nearShown());
    assert(logged("SHOW type 8 -> far view, next arrow +90 (panel 11)"));
    const Batch& b0 = port.batches[0];
    assert(b0.calls.size() <= Config().maxBatch);
    bool vis12 = false, vis13 = false, sw1_11 = false, sw15_14 = false;
    bool clr5 = false, clr6 = false, clr7 = false, clr8 = false, clr15 = false;
    for (size_t i = 0; i < b0.calls.size(); ++i) {
        const Call& c = b0.calls[i];
        if (c.fkt == kSetVisibility && c.handle() == 12 && c.payload[2] == 1) vis12 = true;
        if (c.fkt == kSetVisibility && c.handle() == 13 && c.payload[2] == 1) vis13 = true;
        if (c.fkt == kSwitchVisibility && c.handle() == 1 && rdBe16(&c.payload[2]) == 11) sw1_11 = true;
        if (c.fkt == kSwitchVisibility && c.handle() == 15 && rdBe16(&c.payload[2]) == 14) sw15_14 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 5) clr5 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 6) clr6 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 7) clr7 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 8) clr8 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 15) clr15 = true;
        if (c.fkt == kAddPolygon) assert(c.handle() == 14);
    }
    assert(vis12 && vis13 && sw1_11 && sw15_14 && clr5 && clr6 && clr7 && clr8 && clr15);
    assert(textOn(b0, 12) == "2.0" && textOn(b0, 13) == "km");
    assert(textOn(b0, 2) == "" && textOn(b0, 3) == "" && textOn(b0, 4) == "");

    // 2. Distance update while on Panel 11 goes to 12/13, never 3/4.
    v.dist_text = "900";
    v.aa_unit = 1;
    v.step_m = 900;
    assert(d.updateDistance(v, 1) == ClusterDisplay::kOk && port.batches.size() == 2);
    assert(textOn(port.batches[1], 12) == "900" && textOn(port.batches[1], 13) == "m");
    assert(callsOn(port.batches[1], 3) == 0 && callsOn(port.batches[1], 4) == 0);

    // 3. Subsequent far view: only double-buffer 14/15 and texts 12/13.
    NavView v2 = timed(7, "Sample Way", "1.5", 3, 1500, 90);
    assert(d.showManeuver(v2, 2, true, false) == ClusterDisplay::kOk && port.batches.size() == 3);
    const Batch& b2 = port.batches[2];
    assert(b2.calls.size() <= Config().maxBatch);
    bool sw14_15 = false;
    for (size_t i = 0; i < b2.calls.size(); ++i) {
        const Call& c = b2.calls[i];
        uint16_t h = c.handle();
        assert(h == 12 || h == 13 || h == 14 || h == 15);
        if (c.fkt == kSwitchVisibility && h == 14 && rdBe16(&c.payload[2]) == 15) sw14_15 = true;
        if (c.fkt == kAddPolygon) assert(h == 15);
    }
    assert(sw14_15 && textOn(b2, 12) == "1.5" && textOn(b2, 13) == "km");

    // 4. Far -> near: draws near picture on Panel 1, switches 11->1, empties 14/15 and 12/13.
    NavView vNear = timed(7, "Sample Way", "90", 1, 90, 8);
    assert(d.sameManeuver(vNear, 3) && d.showManeuver(vNear, 3, false, false) == ClusterDisplay::kOk);
    assert(d.nearShown() && !d.farShown() && port.batches.size() == 4);
    const Batch& bn = port.batches[3];
    assert(bn.calls.size() <= Config().maxBatch);
    bool sw11_1 = false, clr14 = false;
    clr15 = false;
    for (size_t i = 0; i < bn.calls.size(); ++i) {
        const Call& c = bn.calls[i];
        if (c.fkt == kSwitchVisibility && c.handle() == 11 && rdBe16(&c.payload[2]) == 1) sw11_1 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 14) clr14 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 15) clr15 = true;
    }
    assert(sw11_1 && clr14 && clr15);
    assert(textOn(bn, 2) == "Sample Way" && textOn(bn, 3) == "90" && textOn(bn, 4) == "m");
    assert(textOn(bn, 12) == "" && textOn(bn, 13) == "");
    assert(callsOn(bn, 7) + callsOn(bn, 8) > 2);   // the route with its roads, and the far view left in one go

    // 5. Worst-case near -> far: roundabout (10 items = 17 addItems calls) from a dirty junction must fit <= 32 calls.
    NavView rb = timed(35, "Ring Road", "1.2", 3, 1200, 70);
    rb.has_exit_angle = true;
    rb.exit_angle = 90;
    assert(d.showManeuver(rb, 4, true, false) == ClusterDisplay::kOk && d.farShown());
    assert(port.batches.back().calls.size() <= Config().maxBatch);

    // 6. Session end / clear: switches 11->1, Panel 1 off, 14/15 emptied and 14->15, 12/13 emptied.
    std::string detail;
    assert(d.clear(&detail));
    const Batch& cl = port.batches.back();
    assert(cl.calls.size() <= Config().maxBatch);
    bool cSw11_1 = false, cOff1 = false, cSw14_15 = false;
    clr14 = false; clr15 = false;
    for (size_t i = 0; i < cl.calls.size(); ++i) {
        const Call& c = cl.calls[i];
        if (c.fkt == kSwitchVisibility && c.handle() == 11 && rdBe16(&c.payload[2]) == 1) cSw11_1 = true;
        if (c.fkt == kSetVisibility && c.handle() == 1 && c.payload[2] == 0) cOff1 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 14) clr14 = true;
        if (c.fkt == kRemoveAllItems && c.handle() == 15) clr15 = true;
        if (c.fkt == kSwitchVisibility && c.handle() == 14 && rdBe16(&c.payload[2]) == 15) cSw14_15 = true;
    }
    assert(cSw11_1 && cOff1 && clr14 && clr15 && cSw14_15);
    assert(textOn(cl, 12) == "" && textOn(cl, 13) == "");

    // 7. Profile with farFrame = 0 keeps Panel 1 far view and unchanged clear batch.
    HudProfile noFar = k6wa;
    noFar.farFrame = noFar.farA = noFar.farB = noFar.farDistance = noFar.farUnit = 0;
    FakePort p0(noFar);
    p0.mw = 126;
    p0.mh = 77;
    Hud6waDisplay d0(p0, noFar, false);
    assert(d0.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d0.farShown());
    const Batch& b0p1 = p0.batches[0];
    assert(textOn(b0p1, 2) == "" && textOn(b0p1, 3) == "900" && callsOn(b0p1, 11) == 0 && callsOn(b0p1, 14) == 0);
    assert(d0.clearBatch().calls.size() == 14);                // with the lanes

    // 8. Every maneuver on Panel 11 stays <= 32 calls (both enter and update).
    for (int t = 0; t <= 60; ++t) {
        FakePort pe;
        pe.mw = 126;
        pe.mh = 77;
        Hud6waDisplay de(pe, k6wa, false);
        assert(de.showManeuver(timed(t, "Road", "2.0", 3, 2000, 120), 0, true, true) == ClusterDisplay::kOk);
        assert(pe.batches.back().calls.size() <= Config().maxBatch);
        assert(de.showManeuver(timed(t, "Road2", "1.8", 3, 1800, 110), 1, true, false) == ClusterDisplay::kOk);
        assert(pe.batches.back().calls.size() <= Config().maxBatch);
    }

    // 9. Yield/forget while on Panel 11: the next near picture still switches Panel 11 -> 1.
    {
        FakePort py;
        py.mw = 126;
        py.mh = 77;
        Hud6waDisplay dy(py, k6wa, false);
        assert(dy.showManeuver(timed(7, "Sample Way", "2.0", 3, 2000, 120), 0, true, true) == ClusterDisplay::kOk);
        assert(dy.farShown());
        dy.forget();
        assert(dy.showManeuver(timed(7, "Sample Way", "150", 1, 150, 10), 1, true, true) == ClusterDisplay::kOk);
        assert(!dy.farShown());
        const Batch& br = py.batches[1];
        bool sw = false;
        for (size_t i = 0; i < br.calls.size(); ++i)
            if (br.calls[i].fkt == kSwitchVisibility && br.calls[i].handle() == 11 &&
                rdBe16(&br.calls[i].payload[2]) == 1)
                sw = true;
        assert(sw && br.calls.size() <= Config().maxBatch);
    }
}

static bool hasFill(const Batch& b, uint16_t h, uint8_t col) {
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kSetFillColor && b.calls[i].handle() == h && b.calls[i].payload[2] == col) return true;
    return false;
}

static bool hasAnyWidth(const Batch& b) {
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kSetLineWidth) return true;
    return false;
}

static void testBmwRoundabout() {
    // 1. HUD 126x77 + idrive + roundabout with angle: BMW filled-polygon roads with rim (edge, road, kCut) on 5/6 and
    // route (4 + kCut) on 7/8, no SetLineWidth. With the rim the route no longer fits the picture's batch: it is
    // drawn hidden just before, and both are still switched together.
    {
        FakePort port;
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false);
        NavView rb = timed(35, "Ring Road", "150", 1, 150, 10);
        rb.has_exit_angle = true;
        rb.exit_angle = 90;
        rb.has_exit_number = true;
        rb.exit_number = 1;
        assert(d.showManeuver(rb, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 2);
        const Batch& rt = port.batches[0];
        const Batch& pic = port.batches[1];
        assert(pic.calls.size() <= Config().maxBatch && rt.calls.size() <= Config().maxBatch);
        assert(!hasAnyWidth(pic) && hasFill(pic, 5, k6wa.edge) && hasFill(pic, 5, k6wa.road) && hasFill(pic, 5, kCut));
        assert(rt.label == "route ahead" && !hasAnyWidth(rt) && hasFill(rt, 7, k6wa.fill) && hasFill(rt, 7, kCut));
        assert(pic.label == "maneuver" && switchedTogether(pic, 6, 8));

        // 2. Roundabout without angle: BMW roads + filled digit, no route batch, old route overlay emptied.
        NavView rbNo = timed(34, "Ring Road 2", "150", 1, 150, 10);
        rbNo.has_exit_angle = false;
        rbNo.has_exit_number = true;
        rbNo.exit_number = 3;
        assert(d.showManeuver(rbNo, 1, true, false) == ClusterDisplay::kOk && port.batches.size() == 3);
        const Batch& pNo = port.batches[2];
        assert(pNo.calls.size() <= Config().maxBatch && !hasAnyWidth(pNo));
        assert(hasFill(pNo, 6, k6wa.road) && hasFill(pNo, 6, kCut) && hasFill(pNo, 6, k6wa.fill));
        assert(callsOn(pNo, 7) > 0 && callsOn(pNo, 8) > 0);
    }
    // 3. Far -> near transition straight into a 2-digit no-angle roundabout must still stay <= 32 calls.
    {
        FakePort port;
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false);
        NavView far = timed(34, "Ring Road", "1.5", 3, 1500, 90);
        far.has_exit_number = true;
        far.exit_number = 88;
        assert(d.showManeuver(far, 0, true, true) == ClusterDisplay::kOk && d.farShown());
        NavView near = timed(34, "Ring Road", "150", 1, 150, 10);
        near.has_exit_number = true;
        near.exit_number = 88;
        assert(d.sameManeuver(near, 1) && d.showManeuver(near, 1, false, false) == ClusterDisplay::kOk);
        assert(port.batches.back().calls.size() <= Config().maxBatch);
        assert(hasFill(port.batches.back(), 5, k6wa.road) && hasFill(port.batches.back(), 5, kCut) &&
               hasFill(port.batches.back(), 5, k6wa.fill));
    }
    // 4. Cluster field (176x126) in idrive: unchanged (no kCut colour 10).
    {
        FakePort port;
        port.mw = 176;
        port.mh = 126;
        Hud6waDisplay d(port, k6wa, false);
        NavView rb = timed(35, "Ring Road", "150", 1, 150, 10);
        rb.has_exit_angle = true;
        rb.exit_angle = 90;
        assert(d.showManeuver(rb, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
        assert(!hasFill(port.batches[0], 5, kCut) && !hasFill(port.batches[0], 7, kCut));
    }
}

static void testBmwNearTurns() {
    const Rect hudRect = { 0, 0, 125, 80 };
    // 1. HUD 126x77 + idrive: right turn, fork, exit, U-turn use BMW near style inside 0..125 x 0..80 (the entry runs
    // on below the field).
    const int types[] = { 8, 25, 22, 11 };
    for (size_t i = 0; i < sizeof(types) / sizeof(types[0]); ++i) {
        g_log.clear();
        FakePort port;
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false);
        d.setLog(&logFn, NULL);
        NavView far = timed(types[i], "Sample Road", "4.0", 3, 4000, 180);
        assert(d.showManeuver(far, 0, true, true) == ClusterDisplay::kOk && d.farShown());
        NavView near = timed(types[i], "Sample Road", "120", 1, 120, 10);
        assert(d.sameManeuver(near, 1) && d.showManeuver(near, 1, false, false) == ClusterDisplay::kOk);
        assert(d.nearShown() && !d.farShown() && port.batches.size() == 2);
        const Batch& pic = port.batches[1];
        assert(pic.calls.size() <= Config().maxBatch && !hasAnyWidth(pic) && polysIn(pic, hudRect));
        assert(callsOn(pic, 7) > 2 && switchedTogether(pic, 6, 8) && logged("in the picture's batch"));
        assert(logged("(bmw)"));
    }
    // 2. Cluster 176x126 in idrive keeps the classic junction view.
    {
        g_log.clear();
        FakePort port;
        port.mw = 176;
        port.mh = 126;
        Hud6waDisplay d(port, k6wa, false);
        d.setLog(&logFn, NULL);
        NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d.nearShown());
        assert(!logged("(bmw)"));
    }
}

// The items the cluster's own arrow for a turn has, in p's box.
static size_t arrowSize(const HudProfile& p) {
    Picture pic;
    shapePicture(shapeFor(8, false, 0), p.glyph, p.fill, pic);
    return pic.size();
}

static size_t polys(const Batch& b) {
    size_t n = 0;
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kAddPolygon) ++n;
    return n;
}

// The first polygon b adds, as "{x,y} {x,y} ...", whichever buffer it went into.
static std::string firstPoly(const Batch& b) {
    std::string s;
    for (size_t i = 0; i < b.calls.size() && s.empty(); ++i) {
        if (b.calls[i].fkt != kAddPolygon) continue;
        std::vector<Point> pts = polyPoints(b.calls[i]);
        for (size_t k = 0; k < pts.size(); ++k) {
            char p[24];
            snprintf(p, sizeof(p), "%s{%d,%d}", k ? " " : "", pts[k].x, pts[k].y);
            s += p;
        }
    }
    return s;
}

// Some polygon of b has its lowest points at x0 and x1: a band's two edges where it leaves the picture.
static bool bottomEdges(const Batch& b, int x0, int x1) {
    for (size_t i = 0; i < b.calls.size(); ++i) {
        if (b.calls[i].fkt != kAddPolygon) continue;
        std::vector<Point> pts = polyPoints(b.calls[i]);
        int y = -10000, lo = 10000, hi = -10000;
        for (size_t k = 0; k < pts.size(); ++k)
            if (pts[k].y > y) y = pts[k].y;
        for (size_t k = 0; k < pts.size(); ++k)
            if (pts[k].y == y) {
                lo = std::min(lo, (int)pts[k].x);
                hi = std::max(hi, (int)pts[k].x);
            }
        if (lo == x0 && hi == x1) return true;
    }
    return false;
}

// b draws pic into h, polygon for polygon.
static bool drawsPicture(const Batch& b, uint16_t h, const Picture& pic) {
    size_t n = 0;
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& c = b.calls[i];
        if (c.fkt != kAddPolygon || c.handle() != h) continue;
        if (n >= pic.size() || c.payload != addPolygon(h, (uint16_t)n, pic[n].poly.type, pic[n].poly.pts)) return false;
        ++n;
    }
    return n == pic.size() && n > 0;
}

// Some call of b switches to h (SwitchVisibility's second handle).
static bool switchesTo(const Batch& b, uint16_t h) {
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& c = b.calls[i];
        if (c.fkt == kSwitchVisibility && c.payload.size() >= 4 && rdBe16(&c.payload[2]) == h) return true;
    }
    return false;
}

static bool switches(const std::vector<Batch>& bs, uint16_t h) {
    for (size_t i = 0; i < bs.size(); ++i)
        if (callAt(bs[i], kSwitchVisibility, h) >= 0) return true;
    return false;
}

// The cluster's 176x126 field as before the HUD field had its own look: polygon count and first polygon.
static const char* const kClusterTurn = "{53,161} {53,64} {210,64} {210,85} {75,85} {75,161}";
static const char* const kClusterRing = "{80,33} {87,33} {94,35} {102,38} {108,43} {113,47} {116,54} {118,61} "
    "{119,69} {118,76} {116,83} {113,90} {108,95} {102,100} {94,103} {87,105} {80,105} {82,83} {85,83} {88,82} "
    "{91,81} {93,79} {95,77} {97,75} {98,72} {98,69} {98,66} {97,63} {95,60} {93,58} {91,56} {88,55} {85,54} {82,54}";

// The look follows the field, the timing the approach rule: on the HUD's own field BMW's junction views in every
// approach mode, with no far view outside idrive; the cluster's field keeps the classic ones.
static void testLookByField() {
    const kombinav::Approach modes[] = { kombinav::kApproachTime, kombinav::kApproachOff };
    NavView turn = timed(8, "Sample Road", "120", 1, 120, 10);    // within near_m: due in every mode
    NavView ring = timed(35, "Ring Road", "150", 1, 150, 10);
    ring.has_exit_angle = true;
    ring.exit_angle = 90;
    Picture rim;
    bmwRoundaboutRoads(true, 90, shapeFor(35, true, 90).clockwise, 0, k6wa.edge, k6wa.road, k6wa.fill, rim);
    for (int k = 0; k < 2; ++k) {
        Settings s;
        s.approach = modes[k];
        std::vector<Batch> b = drawnOn(turn, 126, 77, s);
        assert(b.size() == 1 && bottomEdges(b[0], 54, 67) && !switches(b, 11));
        b = drawnOn(ring, 126, 77, s);
        assert(b.size() == 2 && b[0].label == "route ahead" && drawsPicture(b[1], 5, rim) && !switches(b, 11));
        b = drawnOn(turn, 176, 126, s);
        assert(b.size() == 1 && polys(b[0]) == 4 && firstPoly(b[0]) == kClusterTurn);
        b = drawnOn(ring, 176, 126, s);
        assert(b.size() == 1 && polys(b[0]) == 10 && firstPoly(b[0]) == kClusterRing);
    }

    // BMW's route has no stages: nothing drawn again on the way in.
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    Settings st;
    st.approach = kombinav::kApproachTime;
    d.setSettings(st);
    assert(d.showManeuver(turn, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
    NavView in = timed(8, "Sample Road", "20", 1, 20, 2);
    tick(d, in, 1);
    assert(port.batches.size() == 1 && d.routeStage() == Hud6waDisplay::kStages);
}

// Lanes by default on the HUD's own field, as BMW draws them, whatever the approach mode; elsewhere only with
// NBT_HUD_LANES=1 (the small arrows); NBT_HUD_LANES=0 nowhere.
static void testLanesDefault() {
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    Picture bmw, arrows;
    assert(bmwLanes(v.lanes, bmw));
    assert(drawLanes(v.lanes, k6wa.lanes, k6wa.laneOther, k6wa.laneTake, arrows));
    const int setting[] = { kombinav::kHudLanesAuto, kombinav::kHudLanesOff, kombinav::kHudLanesOn };
    for (int i = 0; i < 3; ++i)
        for (int f = 0; f < 2; ++f) {
            const bool hud = f == 0;
            FakePort port;
            port.mw = hud ? 126 : 176;
            port.mh = hud ? 77 : 126;
            Hud6waDisplay d(port, k6wa, false);
            Settings s;
            s.approach = kombinav::kApproachTime;
            s.hud_lanes = setting[i];
            d.setSettings(s);
            assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
            const bool on = setting[i] == kombinav::kHudLanesOn || (setting[i] == kombinav::kHudLanesAuto && hud);
            size_t lanes = 0;
            for (size_t k = 0; k < port.batches.size(); ++k)
                lanes += callsOn(port.batches[k], 9) + callsOn(port.batches[k], 10);
            assert(callAt(d.clearBatch(), kRemoveAllItems, 9) >= 0);   // the clear empties them whatever the setting
            if (!on) {
                assert(lanes == 0);
                continue;
            }
            const Batch& l = port.batches[port.batches.size() - (hud ? 2 : 1)];   // on the HUD's field: before it
            assert(l.label == (hud ? "lanes ahead" : "lanes") && drawsPicture(l, 9, hud ? bmw : arrows));
            assert(!hud || polysIn(l, kLaneRows));
        }
}

// The guidance moves between the HUD's field and the cluster's (the iDrive setting): the look and the lanes' default
// follow the field measured now, and lanes left on the HUD are emptied when the cluster has none.
static void testFieldSwitch() {
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    Settings s;
    s.approach = kombinav::kApproachTime;
    d.setSettings(s);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 2);
    assert(port.batches[0].label == "lanes ahead" && polysIn(port.batches[0], kLaneRows));
    assert(bottomEdges(port.batches[1], 54, 67));
    port.mw = 176;
    port.mh = 126;
    tick(d, v, 1);
    assert(port.batches.size() == 4 && port.batches[2].label == "redraw" && firstPoly(port.batches[2]) == kClusterTurn);
    assert(port.batches[3].label == "lanes off" && callsOn(port.batches[3], 9) == 1 && callsOn(port.batches[3], 10) == 1);
    tick(d, v, 2);
    assert(port.batches.size() == 4);
    port.mw = 126;
    port.mh = 77;
    tick(d, v, 3);
    assert(port.batches.size() == 6 && port.batches[4].label == "lanes ahead" && polysIn(port.batches[4], kLaneRows));
    assert(bottomEdges(port.batches[5], 54, 67));

    // idrive: the move to the cluster ends the guidance there with a clear (cluster/nav_core.cpp), which empties the
    // lanes the HUD had.
    FakePort pi;
    pi.mw = 126;
    pi.mh = 77;
    Hud6waDisplay di(pi, k6wa, false);
    assert(di.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && pi.batches[0].label == "lanes ahead");
    pi.mw = 176;
    pi.mh = 126;
    assert(!di.farView() && di.clear(NULL));
    const Batch& c = pi.batches.back();
    assert(c.label == "clear" && callAt(c, kRemoveAllItems, 9) >= 0 && callAt(c, kRemoveAllItems, 10) >= 0);
}

// ---- lanes with their picture ---------------------------------------------------------------------------------------

// On the HUD's field the lanes are drawn into their hidden buffer in a batch just before the picture, and switched
// in the picture's batch, right after the picture and its route: they show together.
static void testLanesWithPicture() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    const uint16_t shown = d.visibleBuffer();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d.nearShown() && port.batches.size() == 2);
    const Batch& a = port.batches[0];
    const Batch& p = port.batches[1];
    assert(a.label == "lanes ahead" && a.slot == kSlotLanes && drawsPicture(a, 9, hudLanePicture(v.lanes)));
    assert(callsOn(a, 9) == a.calls.size() && callAt(a, kSwitchVisibility, 9) < 0);
    const int sp = callAt(p, kSwitchVisibility, shown), sl = callAt(p, kSwitchVisibility, 10);
    assert(p.label == "maneuver" && switchedTogether(p, shown, 8) && sl == sp + 2);
    assert(rdBe16(&p.calls[sl].payload[2]) == 9);
    assert(callAt(p, kRemoveAllItems, 10) > sl && callsOn(p, 9) == 0 && callsOn(p, 10) == 2);
    char line[120];
    snprintf(line, sizeof(line), "LANES 3 (bmw) | %u calls, drawn hidden just before, switched in the picture's batch",
             (unsigned)a.calls.size());
    assert(logged(line));
    tick(d, v, 1);
    assert(port.batches.size() == 2 && LaneLayer(port.batches).holds(hudLanePicture(v.lanes)));

    // A lanes batch still waiting: the picture goes alone, the lanes follow once nothing of theirs waits.
    FakePort pw;
    pw.mw = 126;
    pw.mh = 77;
    pw.wait = true;
    pw.waitSlot = kSlotLanes;
    Hud6waDisplay dw(pw, k6wa, false);
    assert(dw.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && pw.batches.size() == 1);
    assert(pw.batches[0].label == "maneuver" && callsOn(pw.batches[0], 9) == 0 && callsOn(pw.batches[0], 10) == 0);
    tick(dw, v, 1);
    assert(pw.batches.size() == 1);
    pw.wait = false;
    tick(dw, v, 2);
    assert(pw.batches.size() == 2 && pw.batches[1].label == "lanes");
    assert(LaneLayer(pw.batches).holds(hudLanePicture(v.lanes)));
}

// The next picture with the same lanes leaves them alone.
static void testLanesUnchanged() {
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 2);
    NavView w = timed(7, "Sample Way", "100", 1, 100, 8);
    w.lanes = threeLanes();
    assert(d.showManeuver(w, 1, true, false) == ClusterDisplay::kOk && port.batches.size() > 2);
    tick(d, w, 2);
    assert(port.batches.back().label == "maneuver");
    for (size_t i = 2; i < port.batches.size(); ++i)
        assert(callsOn(port.batches[i], 9) == 0 && callsOn(port.batches[i], 10) == 0);
    assert(LaneLayer(port.batches).holds(hudLanePicture(w.lanes)));
}

// A new maneuver without lanes: its picture's batch empties both lane buffers, right after the switch.
static void testLanesGoWithPicture() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 2);
    NavView x = timed(7, "Sample Way", "100", 1, 100, 8);
    const uint16_t shown = d.visibleBuffer();
    assert(d.showManeuver(x, 1, true, false) == ClusterDisplay::kOk);
    tick(d, x, 2);
    const Batch& g = port.batches.back();
    assert(g.label == "maneuver" && callsOn(g, 9) == 1 && callsOn(g, 10) == 1);
    assert(callAt(g, kRemoveAllItems, 9) > callAt(g, kSwitchVisibility, shown) && callAt(g, kRemoveAllItems, 10) >= 0);
    for (size_t i = 2; i + 1 < port.batches.size(); ++i)
        assert(callsOn(port.batches[i], 9) == 0 && callsOn(port.batches[i], 10) == 0);
    assert(logged("LANES 0 (off) | in the picture's batch"));
    assert(LaneLayer(port.batches).holds(Picture()));
}

// Lanes changing under the same picture: their own batch as before (drawn, switched, the old buffer emptied). Nothing
// old is left in a hidden buffer, whichever way they went out.
static void testLanesOnlyChange() {
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 2);
    v.lanes[0][0].highlighted = true;
    assert(!d.sameManeuver(v, 1) && d.keepUp(v, 1) == ClusterDisplay::kOk && port.batches.size() == 3);
    const Batch& l = port.batches[2];
    assert(l.label == "lanes" && l.slot == kSlotLanes && drawsPicture(l, 10, hudLanePicture(v.lanes)));
    expectCall(l.calls[0], kRemoveAllItems, 10);
    const int sw = callAt(l, kSwitchVisibility, 9);
    assert(sw > 0 && rdBe16(&l.calls[sw].payload[2]) == 10 && callAt(l, kRemoveAllItems, 9) > sw);
    assert(LaneLayer(port.batches).holds(hudLanePicture(v.lanes)));

    NavView w = timed(7, "Sample Way", "100", 1, 100, 8);            // a new picture with other lanes: into 9 again
    w.lanes = threeLanes();
    w.lanes.pop_back();
    w.lanes[1][0].highlighted = true;
    assert(d.showManeuver(w, 2, true, false) == ClusterDisplay::kOk);
    tick(d, w, 3);
    assert(port.batches.back().label == "maneuver" && drawsPicture(port.batches[port.batches.size() - 2], 9,
                                                                  hudLanePicture(w.lanes)));
    assert(LaneLayer(port.batches).holds(hudLanePicture(w.lanes)));
}

// The lanes ahead went out, the picture was refused: the lanes stay as they were, and the next step draws them
// again into the same hidden buffer and switches them with the picture.
// A refused lane batch on the HUD's field is contained, not fatal: the HUD's lanes go for the run, the picture is
// drawn again with the cluster's look, and the guidance goes on (#420 review).
static void testLanesPictureRefused() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    port.refuseIn = 1;                              // two lanes drawn hidden, before the picture
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.empty() && logged("refused the lanes ahead batch") && logged("are off for this run"));
    tick(d, v, 1);                                  // the redraw: the near view, no lanes anywhere
    assert(port.batches.size() == 1 && port.batches[0].label == "redraw");
    assert(callsOn(port.batches[0], 9) == 0 && callsOn(port.batches[0], 10) == 0);
    assert(LaneLayer(port.batches).holds(Picture()));
    tick(d, v, 2);
    assert(port.batches.size() == 1);
    // the same through the state machine: a refusal there does not stop it
    FakePort pc;
    pc.mw = 126;
    pc.mh = 77;
    pc.refuseIn = 1;
    Hud6waDisplay dc(pc, k6wa, false);
    kombinav::Core core(dc, Settings(), NULL, NULL);
    core.step(&v, 0);
    assert(core.stopped() == kombinav::Core::kRunning && !dc.farLanes());
}

// No batch over the limit: forced lanes on BMW's roundabout (AA sends none there), whose route already goes ahead,
// with hides on top. Too long with the lanes' two calls, the picture goes out without them and they follow.
static void testLanesBatchLimit() {
    HudProfile many = k6wa;
    many.nHide = 8;
    for (int i = 0; i < 8; ++i) many.hide[i] = (uint16_t)(30 + i);
    const HudProfile* profiles[2] = { &k6wa, &many };
    for (int k = 0; k < 2; ++k) {
        int together = 0, after = 0;
        for (int a = 0; a < 360; a += 15)
            for (int x = 0; x <= 1; ++x) {
                g_log.clear();
                FakePort port(*profiles[k]);
                port.mw = 126;
                port.mh = 77;
                Hud6waDisplay d(port, *profiles[k], false);
                d.setLog(&logFn, NULL);
                NavView rb = timed(35, "Ring Road", "150", 1, 150, 10);
                rb.has_exit_angle = true;
                rb.exit_angle = a;
                rb.has_exit_number = x == 1;
                rb.exit_number = 3;
                rb.lanes = threeLanes();
                assert(d.showManeuver(rb, 0, true, true) == ClusterDisplay::kOk && d.nearShown());
                tick(d, rb, 1);
                const std::vector<Batch>& b = port.batches;
                size_t pic = 0;
                while (pic < b.size() && b[pic].label != "maneuver") ++pic;
                assert(pic < b.size() && pic > 0 && b[pic - 1].label != "lanes");
                if (b[pic - 1].label == "lanes ahead" && b.size() == pic + 1) {
                    ++together;
                } else {
                    assert(b.size() == pic + 2 && b[pic + 1].label == "lanes" && callsOn(b[pic], 9) == 0);
                    assert(logged("LANES 3 (bmw) | too long for the picture's batch: after it"));
                    ++after;
                }
                assert(LaneLayer(b).holds(hudLanePicture(rb.lanes)));
            }
        assert(k == 0 ? after == 0 : after > 0);
        printf("  lanes on BMW's roundabout, %s: %d with the picture, %d after it\n", k ? "eight hides" : "the profile",
               together, after);
    }
}

// In the cluster's field (NBT_HUD_LANES=1) the order stays: the picture, then the lanes in their own batch.
static void testLanesClusterOrder() {
    FakePort port;
    port.mw = 176;
    port.mh = 126;
    Hud6waDisplay d(port, k6wa, false);
    Settings s;
    s.hud_lanes = kombinav::kHudLanesOn;
    d.setSettings(s);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    Picture arrows;
    assert(drawLanes(v.lanes, k6wa.lanes, k6wa.laneOther, k6wa.laneTake, arrows));
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 2);
    assert(port.batches[0].label == "maneuver" && callsOn(port.batches[0], 9) + callsOn(port.batches[0], 10) == 0);
    assert(port.batches[1].label == "lanes" && drawsPicture(port.batches[1], 9, arrows));
    NavView w = timed(7, "Sample Way", "100", 1, 100, 8);
    assert(d.showManeuver(w, 1, true, false) == ClusterDisplay::kOk && port.batches.size() == 4);
    assert(callsOn(port.batches[2], 9) == 0 && port.batches[3].label == "lanes off");
}

// Panel 11 on show, the cluster loses our work, and the picture comes back as the far view with lanes: its batch
// leaves panel 11 and empties 12..15.
static void testFarLanesAfterLoss() {
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    NavView v = timed(6, "Sample Road", "500", 1, 500, 40);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d.farPanel());
    port.ep = 1;
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk && d.farLanes() && !d.farPanel());
    const Batch& p = port.batches[port.batches.size() - 1];
    const int leave = callAt(p, kSwitchVisibility, 11);
    assert(leave >= 0 && rdBe16(&p.calls[leave].payload[2]) == 1);
    assert(callAt(p, kRemoveAllItems, 14) > leave && callAt(p, kRemoveAllItems, 15) > leave);
    assert(textOn(p, 12) == "" && textOn(p, 13) == "");
}

// ---- the far view with lanes ----------------------------------------------------------------------------------------

// A clear from any state: panel 11 back to 1 and 1 off, 5..10 and 14/15 emptied, every text emptied.
static bool clearsAll(const Batch& c) {
    const int sw = callAt(c, kSwitchVisibility, 11), off = callAt(c, kSetVisibility, 1);
    if (c.label != "clear" || sw < 0 || rdBe16(&c.calls[sw].payload[2]) != 1 || off < 0 || c.calls[off].payload[2])
        return false;
    const uint16_t emptied[] = { 5, 6, 7, 8, 9, 10, 14, 15 };
    for (size_t i = 0; i < sizeof(emptied) / sizeof(emptied[0]); ++i)
        if (callAt(c, kRemoveAllItems, emptied[i]) < 0) return false;
    const uint16_t texts[] = { 2, 3, 4, 12, 13 };
    for (size_t i = 0; i < sizeof(texts) / sizeof(texts[0]); ++i)
        if (textOn(c, texts[i]) != "") return false;
    return true;
}

static Picture approachPicture(int type) {
    Picture p;
    bmwApproachPicture(shapeFor(type, false, 0), k6wa.fill, p);
    return p;
}

// Under idrive's far view, lanes to show bring BMW's approach (rec-0053 544.6 s): panel 11 left for panel 1 in one
// batch, the hollow arrow with the symbol on its tip, street, distance and unit, the lanes drawn just before and
// switched with it. Lanes gone while still far: panel 11 again, the lanes emptied in its batch. The junction view
// keeps the lanes as they are.
static void testFarLanes() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(6, "Sample Road", "500", 1, 500, 40);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
    assert(d.farPanel() && d.farShown() && !d.farLanes() && callAt(port.batches[0], kSwitchVisibility, 1) >= 0);

    v.lanes = threeLanes();                                          // lanes come, one recommended
    assert(d.sameManeuver(v, 1) && d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 3 && d.farLanes() && d.farShown() && !d.farPanel() && !d.nearShown());
    const Batch& a = port.batches[1];
    const Batch& p = port.batches[2];
    assert(a.label == "lanes ahead" && drawsPicture(a, 9, hudLanePicture(v.lanes)));
    assert(p.label == "redraw" && drawsPicture(p, 5, approachPicture(6)) && callsOn(p, 7) + callsOn(p, 8) == 0);
    const int leave = callAt(p, kSwitchVisibility, 11), sp = callAt(p, kSwitchVisibility, 6);
    assert(leave >= 0 && rdBe16(&p.calls[leave].payload[2]) == 1);
    assert(callAt(p, kRemoveAllItems, 14) > leave && callAt(p, kRemoveAllItems, 15) > leave);
    assert(textOn(p, 12) == "" && textOn(p, 13) == "");
    assert(textOn(p, 2) == "Sample Road" && textOn(p, 3) == "500" && textOn(p, 4) == "m");
    assert(sp >= 0 && callAt(p, kSwitchVisibility, 10) == sp + 1 && callAt(p, kRemoveAllItems, 10) > sp);
    assert(logged("REDRAW type 6 -> far view with lanes, next arrow +45 (panel 1) | '500' 'm' | road 'Sample Road' -> "
                  "'Sample Road'"));
    tick(d, v, 2);
    assert(port.batches.size() == 3 && LaneLayer(port.batches).holds(hudLanePicture(v.lanes)));

    v.dist_text = "400";                                             // the distance in 3/4, as near
    v.step_m = 400;
    v.step_s = 32;
    assert(!d.sameManeuver(v, 3) && d.updateDistance(v, 3) == ClusterDisplay::kOk && port.batches.size() == 4);
    assert(textOn(port.batches[3], 3) == "400" && callsOn(port.batches[3], 12) == 0);

    v.lanes.clear();                                                 // lanes gone, still far: panel 11
    assert(d.sameManeuver(v, 4) && d.showManeuver(v, 4, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 5 && d.farPanel() && d.farShown() && !d.farLanes());
    const Batch& f = port.batches[4];
    const int enter = callAt(f, kSwitchVisibility, 1);
    assert(enter >= 0 && rdBe16(&f.calls[enter].payload[2]) == 11 && textOn(f, 12) == "400");
    assert(callsOn(f, 9) == 1 && callsOn(f, 10) == 1 && callAt(f, kRemoveAllItems, 9) >= 0);
    assert(textOn(f, 2) == "" && textOn(f, 3) == "" && logged("LANES 0 (off) | in the far view's batch"));
    assert(LaneLayer(port.batches).holds(Picture()));
    tick(d, v, 5);
    assert(port.batches.size() == 5);

    v.lanes = threeLanes();                                          // lanes again, then the junction view
    tick(d, v, 6);
    assert(port.batches.size() == 7 && d.farLanes() && port.batches[5].label == "lanes ahead");
    NavView c = timed(6, "Sample Road", "100", 1, 100, 8);
    c.lanes = threeLanes();
    assert(d.sameManeuver(c, 7) && d.showManeuver(c, 7, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 8 && d.nearShown() && !d.farShown() && !d.farLanes());
    const Batch& j = port.batches[7];
    assert(callsOn(j, 9) + callsOn(j, 10) == 0 && callAt(j, kSwitchVisibility, 11) < 0);
    assert(LaneLayer(port.batches).holds(hudLanePicture(c.lanes)));

    // A clear from each state: far view, far view with lanes, junction view.
    for (int state = 0; state < 3; ++state) {
        FakePort pc;
        pc.mw = 126;
        pc.mh = 77;
        Hud6waDisplay dc(pc, k6wa, false);
        NavView w = state == 2 ? timed(6, "Sample Road", "100", 1, 100, 8) : timed(6, "Sample Road", "500", 1, 500, 40);
        if (state) w.lanes = threeLanes();
        assert(dc.showManeuver(w, 0, true, true) == ClusterDisplay::kOk && dc.farLanes() == (state == 1));
        assert(dc.clear(NULL) && clearsAll(pc.batches.back()) && !dc.farLanes() && !dc.farShown());
        assert(!state || (LaneLayer(pc.batches).holds(Picture()) && LaneLayer(pc.batches).shown == 10));
    }
}

// No far view with lanes: lanes without a recommended lane, more lanes than BMW draws, lanes switched off, and any
// approach rule but idrive.
static void testFarLanesNone() {
    const std::vector<kombinav::AaLane> none = noneRecommended(), seven = sevenLanes();
    const std::vector<kombinav::AaLane>* sets[] = { &none, &seven, NULL };
    for (int k = 0; k < 3; ++k) {
        FakePort port;
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false);
        Settings s;
        if (!sets[k]) s.hud_lanes = kombinav::kHudLanesOff;
        d.setSettings(s);
        NavView v = timed(6, "Sample Road", "500", 1, 500, 40);
        v.lanes = sets[k] ? *sets[k] : threeLanes();
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
        assert(d.farPanel() && !d.farLanes() && !d.sameManeuver(v, 1));
    }
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    Settings s;
    s.approach = kombinav::kApproachTime;
    d.setSettings(s);
    NavView v = timed(6, "Sample Road", "500", 1, 500, 40);
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && !d.farLanes() && !d.farShown());
    const Batch& b = port.batches.back();
    assert(!drawsPicture(b, 5, approachPicture(6)) && callAt(b, kSwitchVisibility, 11) < 0);
}

static int timesLogged(const char* line) {
    int n = 0;
    for (size_t i = 0; i < g_log.size(); ++i) n += g_log[i] == line;
    return n;
}

static const char* const kNoneRecommended = "LANES not drawn | 3 lanes, none recommended";

// Lanes BMW's drawing does not cover, in the near and the far view on the HUD's field: nothing on the lane layer, and
// the reason in the log, once while it stays the same.
static void testLanesNotDrawn() {
    for (int far = 0; far < 2; ++far) {
        g_log.clear();
        FakePort port;
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false);
        d.setLog(&logFn, NULL);
        NavView v = far ? timed(7, "Sample Road", "787", 1, 787, 60) : timed(7, "Sample Road", "52", 1, 52, 20);
        v.lanes = noneRecommended();
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
        assert(d.farPanel() == (far == 1) && callsOn(port.batches[0], 9) == 0 && callsOn(port.batches[0], 10) == 0);
        assert(timesLogged(kNoneRecommended) == 1 && !logged("LANES 3"));
        tick(d, v, 1);
        v.road = "Sample Way";                                       // the next maneuver, or a rotating road name
        assert(d.showManeuver(v, 2, true, false) == ClusterDisplay::kOk);
        tick(d, v, 3);
        assert(timesLogged(kNoneRecommended) == 1);
        v.lanes = sevenLanes();
        tick(d, v, 4);
        assert(timesLogged("LANES not drawn | 7 lanes, more than 6") == 1 && !logged("LANES 7"));
        assert(LaneLayer(port.batches).holds(Picture()));
    }
}

// Entries without a direction, on the HUD's own field.
static void testLanesWithoutDirections() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(7, "Sample Road", "59", 1, 59, 20);
    v.lanes = std::vector<kombinav::AaLane>(2);
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
    assert(timesLogged("LANES not drawn | 2 lanes, no directions") == 1);
}

// Lanes on show that lose their recommendation leave the HUD, and come back with it.
static void testLanesLoseRecommendation() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(7, "Sample Road", "52", 1, 52, 20);
    v.lanes = threeLanes();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(LaneLayer(port.batches).holds(hudLanePicture(v.lanes)) && timesLogged(kNoneRecommended) == 0);
    v.lanes = noneRecommended();
    tick(d, v, 1);
    assert(LaneLayer(port.batches).holds(Picture()) && logged("LANES 0 (off)") && timesLogged(kNoneRecommended) == 1);
    v.lanes = threeLanes();
    tick(d, v, 2);
    assert(LaneLayer(port.batches).holds(hudLanePicture(v.lanes)));
    v.lanes = noneRecommended();
    tick(d, v, 3);
    assert(LaneLayer(port.batches).holds(Picture()) && timesLogged(kNoneRecommended) == 2);
}

// Lanes that could be drawn, but not here: switched off, or in the cluster by default.
static void testLanesOffHere() {
    const char* const off = "LANES not drawn | 3 lanes, off here (NBT_HUD_LANES)";
    for (int cluster = 0; cluster < 2; ++cluster) {
        g_log.clear();
        FakePort port;
        port.mw = cluster ? 176 : 126;
        port.mh = cluster ? 126 : 77;
        Hud6waDisplay d(port, k6wa, false);
        d.setLog(&logFn, NULL);
        Settings s;
        if (!cluster) s.hud_lanes = kombinav::kHudLanesOff;
        d.setSettings(s);
        NavView v = timed(7, "Sample Road", "52", 1, 52, 20);
        v.lanes = threeLanes();
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
        tick(d, v, 1);
        assert(timesLogged(off) == 1 && LaneLayer(port.batches).holds(Picture()));
        if (!cluster) continue;
        s.hud_lanes = kombinav::kHudLanesOn;                         // on in the cluster: drawn, unless there is no arrow
        d.setSettings(s);
        tick(d, v, 2);
        assert(logged("LANES 3 | ") && timesLogged(off) == 1);
        v.lanes = std::vector<kombinav::AaLane>(2);
        tick(d, v, 3);
        assert(timesLogged("LANES not drawn | 2 lanes, no directions") == 1);
        v.lanes = std::vector<kombinav::AaLane>(9, kombinav::AaLane(3, oneLane(1, true)[0]));   // 27 arrows
        tick(d, v, 4);
        assert(timesLogged("LANES not drawn | 9 lanes, not drawable here") == 1);
    }
}

// Lanes are up when the factory navigation takes the HUD for a warning, and the phone has none to show when it is ours
// again: ours leave the HUD, in the near and the far view.
static void testLanesLeaveAfterYield() {
    for (int k = 0; k < 4; ++k) {
        FakePort port;
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false);
        kombinav::Core core(d, Settings(), &logFn, NULL);
        NavView v = k & 1 ? timed(7, "Sample Road", "787", 1, 787, 60) : timed(7, "Sample Road", "52", 1, 52, 9);
        v.lanes = threeLanes();
        core.step(&v, 0);
        assert(LaneLayer(port.batches).holds(hudLanePicture(v.lanes)));
        core.yieldToFactory();
        v.lanes = k & 2 ? noneRecommended() : std::vector<kombinav::AaLane>();
        core.step(&v, 1);
        core.step(&v, 2);
        assert(core.shown() && LaneLayer(port.batches).holds(Picture()));
    }
}

// Guidance cleared in between: the next maneuver's lanes get their own line.
static void testLanesNotedAfterClear() {
    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(7, "Sample Road", "52", 1, 52, 20);
    v.lanes = noneRecommended();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && timesLogged(kNoneRecommended) == 1);
    assert(d.clear(NULL));
    d.forget();
    assert(d.showManeuver(v, 1, true, true) == ClusterDisplay::kOk && timesLogged(kNoneRecommended) == 2);
}

// No setting helps here, so the line does not name one: a profile without lane handles, or the look given up after a
// refused batch.
static void testLanesOffWithoutSetting() {
    g_log.clear();
    FakePort pf(k6waF15);
    pf.mw = 126;
    pf.mh = 77;
    Hud6waDisplay df(pf, k6waF15, false);
    df.setLog(&logFn, NULL);
    Settings s;
    s.hud_lanes = kombinav::kHudLanesOn;
    df.setSettings(s);
    NavView v = timed(8, "Sample Road", "1.4", 2, 1400, 70);
    v.lanes = threeLanes();
    assert(df.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(timesLogged("LANES not drawn | 3 lanes, no lane layer on this profile") == 1);

    g_log.clear();
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    port.refuseIn = 1;
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    v.lanes.clear();
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && logged("are off for this run"));
    v.lanes = threeLanes();
    tick(d, v, 1);
    assert(timesLogged("LANES not drawn | 3 lanes, off for this run (a batch was refused)") == 1);
}

// With eight hides on top, some maneuvers' far view has no room for its lanes in one batch.
static void testLanesTooLongForFar() {
    HudProfile many = k6wa;
    many.nHide = 8;
    for (int i = 0; i < 8; ++i) many.hide[i] = (uint16_t)(30 + i);
    int tooLong = 0;
    for (int t = 0; t <= 60; ++t) {
        g_log.clear();
        FakePort port(many);
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, many, false);
        d.setLog(&logFn, NULL);
        NavView v = timed(t, "Sample Way", "5.0", 3, 5000, 300);
        v.lanes = threeLanes();
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d.farShown());
        tooLong += d.farPanel();
        assert(timesLogged("LANES not drawn | 3 lanes, too long for the far view") == (d.farPanel() ? 1 : 0));
    }
    assert(tooLong > 0);
}

// Under the far view: the far view with lanes and its lanes on show, or panel 11 and none; no redraw due.
static void checkFar(Hud6waDisplay& d, const FakePort& port, const NavView& v, double now) {
    assert(d.farShown() && d.farLanes() != d.farPanel() && !d.sameManeuver(v, now));
    assert(LaneLayer(port.batches).holds(d.farLanes() ? hudLanePicture(v.lanes) : Picture()));
}

// New lanes under a far view with lanes: switched in its picture's batch, nothing after it.
static void checkLanesWithPicture(const FakePort& port) {
    const Batch& b = port.batches.back();
    assert(b.label != "lanes" && (callAt(b, kSwitchVisibility, 9) >= 0 || callAt(b, kSwitchVisibility, 10) >= 0));
}

// No batch over the limit on the way into and out of the far view with lanes, for every maneuver (lanes forced where
// AA sends none), with the profile's handles and with eight hides on top. Too long with its lanes, the far view stays
// on panel 11, without lanes.
static void testFarLanesBatchLimit() {
    HudProfile many = k6wa;
    many.nHide = 8;
    for (int i = 0; i < 8; ++i) many.hide[i] = (uint16_t)(30 + i);
    const HudProfile* profiles[2] = { &k6wa, &many };
    for (int k = 0; k < 2; ++k) {
        int with = 0, without = 0;
        for (int t = 0; t <= 60; ++t) {
            FakePort port(*profiles[k]);
            port.mw = 126;
            port.mh = 77;
            Hud6waDisplay d(port, *profiles[k], false);
            NavView n = timed(8, "Sample Road", "100", 1, 100, 8);    // a junction view with its route and lanes
            n.lanes = threeLanes();
            assert(d.showManeuver(n, 0, true, true) == ClusterDisplay::kOk && d.nearShown());
            NavView v = timed(t, "Sample Way", "5.0", 3, 5000, 300);  // the next one far, with lanes
            v.has_exit_angle = true;
            v.exit_angle = 90;
            v.lanes = threeLanes();
            v.lanes[0][0].highlighted = true;
            assert(d.showManeuver(v, 1, true, false) == ClusterDisplay::kOk);
            checkFar(d, port, v, 2);
            if (d.farLanes()) checkLanesWithPicture(port);
            ++(d.farLanes() ? with : without);
            v.lanes.clear();
            if (d.farLanes()) assert(d.sameManeuver(v, 3) && d.showManeuver(v, 3, false, false) == ClusterDisplay::kOk);
            checkFar(d, port, v, 4);
            v.lanes = threeLanes();
            const bool redrawn = d.sameManeuver(v, 5);
            if (redrawn) assert(d.showManeuver(v, 5, false, false) == ClusterDisplay::kOk);
            checkFar(d, port, v, 6);
            if (redrawn) checkLanesWithPicture(port);
            ++(d.farLanes() ? with : without);
        }
        assert(k == 0 ? without == 0 : (without > 0 && with > 0));
        printf("  far view with lanes, %s: %d with lanes, %d on panel 11\n", k ? "eight hides" : "the profile", with,
               without);
    }
}

// The look is the profile's, not the measured size's: only k6wa, the car it was driven on (bmwFarLook), takes BMW's
// views, the far view and the lanes by default. 6wa-f15 and 6wa-f30 on the same 126x77 buffer keep the cluster's look
// and main's batches: the arrow on panel 1, no lanes, no handle 11..15 (#420 review).
static void testLookByProfile() {
    assert(k6wa.bmwFarLook && !k6waF15.bmwFarLook && !k6waF30.bmwFarLook);
    assert(k6waF15.farFrame == 0 && k6waF30.farFrame == 0);
    unsetenv("NBT_HUD_GLYPHS");
    NavView v = timed(8, "Sample Road", "1.4", 2, 1400, 70);
    v.lanes = threeLanes();
    const HudProfile* others[2] = { &k6waF15, &k6waF30 };
    for (int k = 0; k < 2; ++k) {
        const HudProfile& p = *others[k];
        FakePort port(p);
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, p, false);
        Settings s = arrows();
        s.approach = kombinav::kApproachIdrive;       // the mode that would have to have a far view
        d.setSettings(s);
        assert(!d.farView());
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
        const Batch& b = port.batches[0];
        assert(b.label == "maneuver" && !d.farShown() && !d.farPanel() && !d.farLanes());
        if (p.laneA && p.laneB)                           // the HUD's lanes by default: none here
            assert(callsOn(b, p.laneA) == 0 && callsOn(b, p.laneB) == 0);
        HudProfile fitted = p;                               // as the display fits it: the box the 126x77 buffer takes
        fitMeasured(126, 77, fitted);
        Picture arrow;
        const bool readable = fitted.canvas.x0 == 0 && fitted.canvas.y0 == 0 && fitted.canvas.x1 == 125
                              && fitted.canvas.y1 == 76 && fitted.glyph.x0 == 37 && fitted.glyph.y0 == 23
                              && fitted.glyph.x1 == 82 && fitted.glyph.y1 == 68;
        if (readable) {
            // The merge's precedence: a measured 126x77 field these profiles fit takes #318's unified art, not BMW's
            // far picture or a junction (the look is only the 6wa's own field, testLookPrecedence).
            assert(unified::far(8, fitted, arrow, false));
        } else {
            assert(polys(b) == arrowSize(fitted));         // the plain arrow, not BMW's far picture or a junction
            shapePicture(shapeFor(8, false, 0), fitted.glyph, fitted.fill, arrow);
        }
        assert(drawsPicture(b, d.visibleBuffer(), arrow));
    }
    // the tested profile on the same buffer: BMW's picture, panel 11
    FakePort hud;
    hud.mw = 126;
    hud.mh = 77;
    Hud6waDisplay dh(hud, k6wa, false);
    Settings sh = arrows();
    sh.approach = kombinav::kApproachIdrive;
    dh.setSettings(sh);
    NavView w = timed(8, "Sample Road", "1.4", 2, 1400, 70);   // no lanes: the far view on panel 11
    assert(dh.farView());
    assert(dh.showManeuver(w, 0, true, true) == ClusterDisplay::kOk && dh.farShown() && dh.farPanel());
    assert(switchesTo(hud.batches[0], 11));
}


// The merge's precedence rule: on a 126x77 buffer the 6wa keeps #420's iDrive look (the far view on panel 11, handles
// 11..15), the 6wa-f30 takes #318's unified art, and the 6wa after its look's own batch was refused falls back to
// #318's art on the same field.
static void testLookPrecedence() {
    unsetenv("NBT_HUD_GLYPHS"); unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_FILL");
    NavView v = timed(8, "Sample Road", "1.4", 2, 1400, 70);
    {   // the 6wa (#420's look): the far view and its handles on panel 11
        FakePort port; port.mw = 126; port.mh = 77;
        Hud6waDisplay d(port, k6wa, false);
        Settings s; s.approach = kombinav::kApproachIdrive;
        d.setSettings(s);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && d.farShown() && d.farPanel());
        assert(switchesTo(port.batches[0], 11));                                    // the far view's panel
        assert(callsOn(port.batches[0], 12) + callsOn(port.batches[0], 13) > 0);    // its distance and unit texts
    }
    {   // the 6wa-f30 (#318's unified art): the arrow it draws, no far view, none of the look's handles
        FakePort port; port.mw = 126; port.mh = 77;
        Hud6waDisplay d(port, k6waF30, false);
        Settings s; s.approach = kombinav::kApproachIdrive;
        d.setSettings(s);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && !d.farShown() && !d.farPanel());
        HudProfile fitted = k6waF30; fitMeasured(126, 77, fitted);
        Picture expected;
        assert(unified::far(8, fitted, expected, false));
        assert(drawsPicture(port.batches[0], d.visibleBuffer(), expected));
        for (uint16_t h = 11; h <= 15; ++h) assert(callsOn(port.batches[0], h) == 0);
    }
    {   // the 6wa after the look's far entry was refused: #318's art on the same field
        FakePort port; port.mw = 126; port.mh = 77; port.refuseIn = 1;
        Hud6waDisplay d(port, k6wa, false);
        Settings s; s.approach = kombinav::kApproachIdrive;
        d.setSettings(s);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);      // refused: the look goes off for the run
        assert(d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk);    // drawn again as #318's art
        HudProfile fitted = k6wa; fitMeasured(126, 77, fitted);
        Picture expected;
        assert(unified::far(8, fitted, expected, false));
        assert(drawsPicture(port.batches.back(), d.visibleBuffer(), expected));
        assert(!d.farShown() && !d.farPanel());
    }
    printf("  precedence: 6wa 126x77 -> the look's far view, 6wa-f30 -> the unified art, 6wa after a refused look -> "
           "the unified art\n");
}

// A refused batch that carried the far view's handles is contained: the far view is off for the run (logged once),
// the cluster's look is drawn again, and the guidance is not stopped (#420 review).
static void testRefusedFarLook() {
    g_log.clear();
    unsetenv("NBT_HUD_GLYPHS");
    HudProfile p = k6wa;
    fitMeasured(126, 77, p);
    FakePort port;
    port.mw = 126;
    port.mh = 77;
    port.refuseIn = 1;                              // the far view's entry, nothing of it sent
    Hud6waDisplay d(port, k6wa, false);
    d.setLog(&logFn, NULL);
    NavView v = timed(8, "Sample Road", "1.4", 2, 1400, 70);   // no lanes: the far view on panel 11
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.batches.empty() && logged("refused the maneuver batch") && logged("are off for this run"));
    assert(!d.farView() && !d.farLanes());
    assert(d.sameManeuver(v, 1) && d.showManeuver(v, 1, false, false) == ClusterDisplay::kOk);
    assert(port.batches.size() == 1 && port.batches[0].label == "redraw");
    const Batch& b = port.batches[0];
    assert(!switchesTo(b, 11));
    assert(callsOn(b, 12) + callsOn(b, 13) + callsOn(b, 14) + callsOn(b, 15) == 0);
    assert(callsOn(b, 9) + callsOn(b, 10) == 0);    // the HUD's lanes went with the look
    // The field falls back to #318's unified art (the merge's precedence), not to main's plain arrow.
    Picture arrow;
    assert(unified::far(8, p, arrow, false));
    assert(drawsPicture(b, d.visibleBuffer(), arrow));
    assert(!d.farShown() && !d.farPanel());
    assert(!d.sameManeuver(v, 2));                  // drawn: no redraw every step
    // the state machine keeps running, and the next maneuver is a cluster arrow too
    FakePort pc;
    pc.mw = 126;
    pc.mh = 77;
    pc.refuseIn = 1;
    Hud6waDisplay dc(pc, k6wa, false);
    kombinav::Core core(dc, Settings(), &logFn, NULL);
    core.step(&v, 0);
    assert(core.stopped() == kombinav::Core::kRunning && !dc.farShown());
}

// No far view over the batch limit: the entry without its cleanups, then the lanes on their own, then the cluster's
// look (and no retry every step). The entry is 22..27 calls of 32 today, so a symbol a piece or two longer must not
// be refused (#420 review).
static void testFarEntryLimit() {
    HudTexts t;
    Picture pic;
    kombinav::farPicture(shapeFor(8, false, 0), k6wa, hudFarField(126, 77)->icon, pic);
    FakePort p0;
    p0.mw = 126;
    p0.mh = 77;
    Hud6waDisplay d0(p0, k6wa, false);
    const size_t full = d0.farEnterBatch("maneuver", pic, t, false).calls.size();
    const size_t compact = d0.farEnterBatch("maneuver", pic, t, true).calls.size();
    assert(full <= Config().maxBatch && compact < full && full - compact >= 5);
    const NavView v = timed(8, "Sample Road", "5.0", 3, 5000, 300);
    {
        FakePort port;                              // room for the whole entry: as before
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false, (unsigned)full);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
        assert(port.batches.size() == 1 && port.batches[0].calls.size() == full && d.farShown() && d.farPanel());
    }
    {
        FakePort port;                              // one call less: the entry without panel 1's cleanups
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false, (unsigned)(full - 1));
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
        assert(port.batches.size() == 1 && port.batches[0].calls.size() == compact && d.farShown() && d.farPanel());
        assert(switchesTo(port.batches[0], 11));
    }
    {
        g_log.clear();
        FakePort port;                              // the lanes' two calls would break it: they follow
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false, (unsigned)full);
        d.setLog(&logFn, NULL);
        NavView n = timed(8, "Sample Road", "100", 1, 100, 8);
        n.lanes = threeLanes();
        assert(d.showManeuver(n, 0, true, true) == ClusterDisplay::kOk);   // the lanes go up with the near view
        assert(d.showManeuver(v, 1, true, false) == ClusterDisplay::kOk);
        assert(port.batches.size() >= 2 && port.batches[port.batches.size() - 2].calls.size() == full);
        assert(port.batches.back().label == "lanes off" && port.batches.back().calls.size() == 2);
        assert(logged("too long for the far view's batch: after it"));
        assert(d.farShown() && !d.farLanes() && LaneLayer(port.batches).holds(Picture()));
    }
    {
        g_log.clear();
        FakePort port;                              // not even the short entry: the cluster's look, once
        port.mw = 126;
        port.mh = 77;
        Hud6waDisplay d(port, k6wa, false, (unsigned)(compact - 1));
        d.setLog(&logFn, NULL);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 1);
        assert(!d.farShown() && !d.farPanel() && !switchesTo(port.batches[0], 11));
        assert(logged("more than the") && logged("the cluster's look from here"));
        assert(!d.sameManeuver(v, 1) && !d.farView());   // no far view any more on this field
    }
}

// NBT_HUD_LANES=1 in the cluster's field keeps main's lane colours (3/4): 8/5 were measured on the HUD's field only,
// and the HUD's own lanes are BMW's drawing (cluster/hud_bmw.hpp) (#420 review).
static void testClusterLaneColours() {
    FakePort port;
    port.mw = 176;
    port.mh = 126;
    Hud6waDisplay d(port, k6wa, false);
    Settings s;
    s.hud_lanes = kombinav::kHudLanesOn;
    d.setSettings(s);
    NavView v = timed(8, "Sample Road", "120", 1, 120, 10);
    v.lanes = threeLanes();
    Picture arrows;
    assert(drawLanes(v.lanes, k6wa.lanes, 3, 4, arrows));      // main's colours, not the HUD's 8/5
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk && port.batches.size() == 2);
    assert(port.batches[1].label == "lanes" && drawsPicture(port.batches[1], 9, arrows));
    FakePort hud;                                              // the HUD's field: BMW's picture, unchanged
    hud.mw = 126;
    hud.mh = 77;
    Hud6waDisplay dh(hud, k6wa, false);
    dh.setSettings(s);
    assert(dh.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(drawsPicture(hud.batches[hud.batches.size() - 2], 9, hudLanePicture(v.lanes)));
}


// ---- Review of #318: the roundabout junction view, main's kill switch, and the per-terminal batch cap ---------------

// The roundabout junction view is skipped only where #318's unified ring is the picture that draws: the measured 126x77
// F30 HUD (canvas 0,0-125,76 with the factory arrow's glyph box 37,23-82,68). Every other profile -- 6wa/F20, the
// 176x126 cluster field, 6wa-f15 -- keeps main's roundabout junction view, and an explicit NBT_HUD_GLYPHS=0 puts main's
// arrow and its junction view back on the F30 too.
static void testRoundaboutJunctionScope() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_FILL");
    NavView ring = timed(34, "Ring Road", "150", 1, 150, 12);
    ring.has_exit_angle = true; ring.exit_angle = 270;
    ring.has_exit_number = true; ring.exit_number = 3;
    HudProfile profiles[5];
    profiles[0] = k6wa;
    profiles[1] = k6waF30;                                   // #318's art on the 126x77 field
    profiles[2] = k6wa; fitMeasured(176, 126, profiles[2]);
    profiles[3] = k6waF15;
    profiles[4] = k6wa; fitMeasured(126, 77, profiles[4]);    // the 6wa's own field, where #420's look draws
    const char* names[] = { "6wa/F20", "6wa-f30 126x77", "cluster 176x126", "6wa-f15", "6wa 126x77 (look)" };
    for (int i = 0; i < 5; ++i) {
        bool shown[2];
        for (int glyphs = 0; glyphs < 2; ++glyphs) {
            if (glyphs) setenv("NBT_HUD_GLYPHS", "1", 1); else setenv("NBT_HUD_GLYPHS", "0", 1);
            HudProfile p = profiles[i];
            FakePort port(p); Hud6waDisplay d(port, p, false);
            if (i == 4) { port.mw = 126; port.mh = 77; }   // the 6wa's terminal answers ImageGetSize: the look's field
            assert(d.showManeuver(ring, 0, true, true) == ClusterDisplay::kOk);
            shown[glyphs] = d.nearShown();
            // One picture batch, its route in it while it fits (#318's fields); the look's BMW roundabout view draws
            // its route overlay in a batch of its own, as at 4b9484d.
            assert(port.batches.size() == (i == 4 ? 2u : 1u));
            if (i == 1 && glyphs) {                    // the F30 draws the ring picture itself, no junction roads
                Picture expect;
                assert(ring60::picture(shapeFor(34, true, 270), p, expect, 3));
                assert(batchPicture(port.batches[0]).size() == expect.size());
            }
            if (shown[glyphs] && i != 1)
                fprintf(stderr, "roundabout junction scope: %s glyphs=%d keeps the view\n", names[i], glyphs);
        }
        if (i == 1) assert(shown[0] && !shown[1]);     // main's view with glyphs off, the ring with them on
        else assert(shown[0] == shown[1]);             // everywhere else the glyph mode changes nothing
        if (i == 0) assert(shown[0]);                  // the F20 keeps main's roundabout junction view
    }
    unsetenv("NBT_HUD_GLYPHS");
    printf("  roundabout junction view: the 126x77 unified field keeps the ring, F20 and the look's field keep their own,\n"
           "  glyphs=0 restores the view\n");
}

// main's documented kill switch: NBT_HUD_GLYPHS=0 draws main's arrow on the terminal where the unified art is on by
// default too (unset and =1 keep the unified arrow there).
static void testGlyphKillSwitch() {
    unsetenv("NBT_HUD_CANVAS"); unsetenv("NBT_HUD_GLYPH"); unsetenv("NBT_HUD_FILL"); unsetenv("NBT_HUD_GLYPHS");
    HudProfile profile = unifiedField();   // the measured 126x77 field where #318's art draws (not the look's k6wa)
    unsigned checked = 0;
    for (int mode = 0; mode < 3; ++mode) {          // 0: unset (default), 1: =1, 2: =0
        if (mode == 1) setenv("NBT_HUD_GLYPHS", "1", 1);
        else if (mode == 2) setenv("NBT_HUD_GLYPHS", "0", 1);
        else unsetenv("NBT_HUD_GLYPHS");
        FakePort port(profile); Hud6waDisplay d(port, profile, false);
        for (int type = 0; type <= 60; ++type) {
            ShapeSpec spec = shapeFor(type, true, 90);
            if (spec.kind == kShapeRoundabout || spec.kind == kShapeFlag) continue;
            Picture expected;
            if (mode == 2) {
                if (!mbxManeuver(spec, profile, expected)) {   // glyphs off: main's parametric arrow
                    Shape source, fitted;
                    drawShape(spec, source); fitShape(source, profile.glyph, fitted);
                    for (size_t i = 0; i < fitted.size(); ++i) {
                        Item it; it.colour = profile.fill; it.poly = fitted[i]; expected.push_back(it);
                    }
                }
            } else {
                assert(unified::far(spec.aa_type, profile, expected, false));
            }
            Picture got = batchPicture(d.showBatch(true, HudTexts(), spec));
            assert(got.size() == expected.size());
            samePictureItems(got, expected);
            ++checked;
        }
    }
    assert(checked > 100 && checked % 3 == 0);   // every non-roundabout, non-flag type in all three modes
    // and the kill switch draws another picture, not the unified one under another name
    ShapeSpec arrow = shapeFor(8, true, 90);
    FakePort offPort(profile); Hud6waDisplay off(offPort, profile, false);
    Batch offBatch = off.showBatch(true, HudTexts(), arrow);
    setenv("NBT_HUD_GLYPHS", "1", 1);
    FakePort onPort(profile); Hud6waDisplay on(onPort, profile, false);
    Batch onBatch = on.showBatch(true, HudTexts(), arrow);
    unsetenv("NBT_HUD_GLYPHS");
    assert(offBatch.calls.back().payload != onBatch.calls.back().payload ||
           offBatch.calls.size() != onBatch.calls.size());
    printf("  kill switch: NBT_HUD_GLYPHS=0 draws main's arrow on the F30 HUD, unset and 1 the unified one (%u)\n", checked);
}

// #318 review: main's 32-call admission stays the default. Only the terminals that opt into a path which builds more get
// 64, per terminal: the Mapbox glyphs with the eight hidden handles (55 calls) and the unified lane layer (53 calls).
static void testBatchCapPerTerminal() {
    unsetenv("NBT_HUD_GLYPHS"); unsetenv("NBT_HUD_HIDE"); unsetenv("NBT_HUD_LANES");
    HudProfile p = k6wa; fitMeasured(126, 77, p);
    Config plain;
    assert(plain.maxBatch == 32);
    assert(batchCap(p, false) == 32);
    HudProfile f15 = k6waF15;
    assert(batchCap(f15, false) == 32);
    p.nHide = 8;
    assert(batchCap(p, false) == 64);
    p.nHide = 0;
    setenv("NBT_HUD_GLYPHS", "1", 1);
    assert(batchCap(p, false) == 64);
    unsetenv("NBT_HUD_GLYPHS");
    assert(batchCap(p, true) == 64);        // NBT_HUD_LANES / the Settings box
    assert(batchCap(p, false) == 32);
    printf("  batch admission: 32 calls by default, 64 only for the terminals on the opt-in paths (glyphs, hides, lanes)\n");
}

int main() {
    testRoundaboutDeparturePhase();
    testExplicitF30NearPackets();
    testRealWorkerNightPaint();
    testNativeOverlayPen();
    testMeasuredF30ColourRoles();
    testNightOutlinePolicy();
    testShapesInside();
    testShapeFamilies();
    testMirror();
    testRoundaboutExit();
    testFitMeasured();
    testFarField();
    testFarPicture();
    testTexts();
    testUnicodeFallback();
    testShowBatches();
    testLineWidth();
    testF15Batches();
    testF30Profile();
    testF15RouteRestart();
    testClearBatch();
    testHold();
    testRemind();
    testJunctionGeometry();
    testMapboxGlyphs();
    testMapboxRoundaboutExit();
    testJunctionScaled();
    testDigits();
    testUnknownRoundabout();
    testUnknownCanvasPins();
    testCirculationGeometry();
    testKnownRoundabouts();
    testKnownEntryVisibility();
    testKnownRoundaboutDriver();
    testRoundaboutAngleLimits();
    testReadableHudArrows();
    testReadableHudCompatibility();
    testGlyphBatchBudget();
    testBatchCapPerTerminal();
    testRoundaboutJunctionScope();
    testGlyphKillSwitch();
    testLanes();
    testJunctionDriver();
    testKnownInnerCircleSampling();
    testKnownRoundaboutAnchorsUnchanged();
    testCirculationNativeGrid();
    testSmallRoundaboutExits();
    testNearPolygonsSimple();
    testReadableNearArrows();
    testNearArrowCompatibility();
    testJunctionFits();
    testRefitFromProfile();
    testRemeasureAtJunction();
    testHoldWhileMeasuring();
    testBackToHudAtJunction();
    testJunctionIdriveWholeRoute();
    testJunctionNoOverlay();
    testJunctionLanes();
    testUnifiedLanes();
    testJunctionCore();
    testJunctionTogether();
    testFarDriver();
    testJunctionTiming();
    testFarCore();
    testFarPanel11();
    testProfileDeparture();
    testBmwRoundabout();
    testBmwNearTurns();
    testLookByField();
    testLanesDefault();
    testFieldSwitch();
    testLanesWithPicture();
    testLanesUnchanged();
    testLanesGoWithPicture();
    testLanesOnlyChange();
    testLanesPictureRefused();
    testLanesBatchLimit();
    testLanesClusterOrder();
    testClusterLaneColours();
    testLookByProfile();
    testLookPrecedence();
    testRefusedFarLook();
    testFarEntryLimit();
    testFarLanes();
    testFarLanesAfterLoss();
    testFarLanesNone();
    testLanesNotDrawn();
    testLanesWithoutDirections();
    testLanesLoseRecommendation();
    testLanesOffHere();
    testLanesLeaveAfterYield();
    testLanesNotedAfterClear();
    testLanesOffWithoutSetting();
    testLanesTooLongForFar();
    testFarLanesBatchLimit();
    testStates();
    testClaim();
    testShadow();
    testCore();
    testIdleText();
    testCoreIdle();
    runKombiNav(true);
    runKombiNav(false);
    assert(runKombiMedia(false) == 0);
    assert(runKombiMedia(true) >= 8);                            // the idle picture's calls, up to 8 in flight unanswered
    testKombiNavUnknownCluster();
    printf("test_hud6wa: all passed\n");
    return 0;
}
