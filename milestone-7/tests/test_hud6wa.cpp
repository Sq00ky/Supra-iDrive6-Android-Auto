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
#include "fake_dsi_client.hpp"
#include "kombi_nav_test_util.hpp"
#include <algorithm>
#include <math.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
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
    bool claimable;          // claim() takes the HUD from the navigation we yield to
    int claims;
    uint32_t refusals;       // TextareaSetText calls the "cluster" refused (a glyph its font lacks)
    uint16_t refusedHandle;
    const HudProfile& profile;
    explicit FakePort(const HudProfile& p = k6wa) : st(kReady), ep(0), result(kQueued), idle(true), wait(false),
                 waitSlot(-1), refuseIn(0), resets(0), afterReset(kReady), mw(0), mh(0), sizing(false), claimable(false),
                 claims(0), refusals(0), refusedHandle(0), profile(p) {}
    SubmitResult submit(const Batch& b) {
        if (st != kReady) return kNotReady;
        for (size_t i = 0; i < b.calls.size(); ++i) assert(callOk(b.calls[i], handlesOf(profile)));
        assert(b.calls.size() <= Config().maxBatch);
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
    assert(describeSpec(shapeFor(34, false, 0)) == "roundabout ccw exit 180");   // no angle: straight across
    assert(describeSpec(shapeFor(34, true, 90)) == "roundabout ccw exit 90");
    assert(describeSpec(shapeFor(33, true, 270)) == "roundabout cw exit 270");
    assert(describeSpec(shapeFor(34, true, 400)) == "roundabout ccw exit 180");  // out of range: ignored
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
                if (kombinav::kombiDirection(t) == 10) {
                    assert(!has);                                // the destination keeps its flag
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
        assert(s.size() == (n == 0 || n == 6 || n == 8 || n == 9 ? 2u : 1u));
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
    std::vector<kombinav::AaLane> none = threeLanes();
    none[2][0].highlighted = false;
    std::vector<kombinav::AaLane> seven(7, oneLane(1, false));
    seven[3][0].highlighted = true;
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
        assert(polys(b) == arrowSize(fitted));             // the plain arrow, not BMW's far picture or a junction
        Picture arrow;
        shapePicture(shapeFor(8, false, 0), fitted.glyph, fitted.fill, arrow);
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
    Picture arrow;
    shapePicture(shapeFor(8, false, 0), p.glyph, p.fill, arrow);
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

int main() {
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
    testLanes();
    testJunctionDriver();
    testJunctionFits();
    testRefitFromProfile();
    testRemeasureAtJunction();
    testHoldWhileMeasuring();
    testBackToHudAtJunction();
    testJunctionIdriveWholeRoute();
    testJunctionNoOverlay();
    testJunctionLanes();
    testJunctionCore();
    testJunctionTogether();
    testFarDriver();
    testJunctionTiming();
    testFarCore();
    testFarPanel11();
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
    testRefusedFarLook();
    testFarEntryLimit();
    testFarLanes();
    testFarLanesAfterLoss();
    testFarLanesNone();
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
