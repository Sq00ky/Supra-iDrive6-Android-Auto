// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the MINI 6WB factory-look driver (cluster/mini_oem_display.hpp).
//   - every call passes the terminal's checks (cluster/hudterm.hpp callOk) on the MINI handles, every batch fits 64
//   - far view above 200 m (400 m for roundabouts), near view below, bar 0x16 on only in the near view, 255 -> 0
//   - double buffers 5/6 and 7/8 alternate; the clear switches the panel (1) off
//   - with argument FILE: every batch of a scripted drive written as "label|fkt hex-payload ..." lines for the preview
#include "cluster/mini_oem_display.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace nbt;
using namespace nbt::hudterm;
using nbt::kombinav::ClusterDisplay;
using nbt::kombinav::MiniOemDisplay;
using nbt::kombinav::NavView;

// A filled polygon never starts on a straight edge (the MINI digital cluster stops on that): its first point is a
// corner, not collinear with the points before and after it.
static long g_polygons = 0;
static void firstPointIsCorner(const Call& c) {
    if (c.fkt != kAddPolygon || c.payload.size() < 6 || c.payload[4] != kPolygon) return;
    const uint8_t* p = &c.payload[0];
    size_t n = p[5];
    std::vector<long> x, y;
    for (size_t i = 0; i < n; ++i) {
        x.push_back((int16_t)rdBe16(&p[6 + 4 * i]));
        y.push_back((int16_t)rdBe16(&p[8 + 4 * i]));
    }
    if (n > 1 && x[n - 1] == x[0] && y[n - 1] == y[0]) --n;
    if (n < 3) return;
    const long cross = (x[1] - x[0]) * (y[n - 1] - y[0]) - (y[1] - y[0]) * (x[n - 1] - x[0]);
    assert(cross != 0);
    ++g_polygons;
}

struct FakePort : public Port {
    Status st;
    std::vector<Batch> batches;
    FakePort() : st(kReady) {}
    SubmitResult submit(const Batch& b) {
        if (st != kReady) return kNotReady;
        HandleSet h = handlesOf(kMiniOem);
        h.allow(7);
        h.allow(8);
        for (size_t i = 0; i < b.calls.size(); ++i) {
            assert(callOk(b.calls[i], h));
            firstPointIsCorner(b.calls[i]);
        }
        assert(b.calls.size() <= kOptInMaxBatch);
        batches.push_back(b);
        return kQueued;
    }
    Status status() const { return st; }
    uint32_t epoch() const { return 0; }
    bool waiting(int) const { return false; }
    void reset() {}
    bool waitIdle(uint32_t) { return true; }
};

static NavView view(int type, const char* road, int64_t m, bool exitAngle = false, int angle = 0) {
    NavView v;
    v.aa_type = type;
    v.road = road;
    char d[16];
    snprintf(d, sizeof(d), "%d", (int)m);
    v.dist_text = d;
    v.aa_unit = 1;
    v.has_step_m = true;
    v.step_m = m;
    v.has_exit_angle = exitAngle;
    v.exit_angle = angle;
    return v;
}

static int count(const Batch& b, uint16_t fkt, int handle = -1) {
    int n = 0;
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == fkt && (handle < 0 || b.calls[i].handle() == handle)) ++n;
    return n;
}
static int barValue(const Batch& b) {
    for (size_t i = 0; i < b.calls.size(); ++i)
        if (b.calls[i].fkt == kPotentiometerSetValue) return b.calls[i].payload[5];
    return -1;
}

static FILE* g_out = NULL;
static void dump(const char* label, const Batch& b) {
    if (!g_out) return;
    fprintf(g_out, "%s", label);
    for (size_t i = 0; i < b.calls.size(); ++i) {
        fprintf(g_out, "|%03X ", b.calls[i].fkt);
        for (size_t k = 0; k < b.calls[i].payload.size(); ++k) fprintf(g_out, "%02x", b.calls[i].payload[k]);
    }
    fprintf(g_out, "\n");
}

int main(int argc, char** argv) {
    if (argc > 1) g_out = fopen(argv[1], "w");
    struct Case { const char* name; int type; bool ring; int angle; };
    const Case cases[] = {
        {"destra 90", 8, false, 0}, {"sinistra 90", 7, false, 0}, {"leggera destra", 6, false, 0},
        {"leggera sinistra", 5, false, 0}, {"stretta destra", 10, false, 0}, {"stretta sinistra", 9, false, 0},
        {"rotonda uscita 90", 30, true, 90}, {"rotonda dritto 180", 30, true, 180}, {"rotonda uscita 270", 30, true, 270},
    };
    for (size_t c = 0; c < sizeof(cases) / sizeof(cases[0]); ++c) {
        FakePort port;
        MiniOemDisplay d(port, false);
        const Case& k = cases[c];
        const int far = k.ring ? 600 : 500, nearStart = k.ring ? 400 : 200;
        // far
        NavView v = view(k.type, "Via di Prova", far, k.ring, k.angle);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
        const Batch f = port.batches.back();
        assert(count(f, kSetVisibility, 1) == 1);                 // panel on at the start
        assert(count(f, kPotentiometerSetValue) == 0);
        assert(count(f, kSwitchVisibility, 6) == 1);              // 6 shown at rest -> 5
        char lab[96];
        snprintf(lab, sizeof(lab), "%s - lontano %d m", k.name, far);
        dump(lab, f);
        // into the near view
        v = view(k.type, "Via di Prova", nearStart, k.ring, k.angle);
        assert(d.sameManeuver(v, 1));
        assert(d.updateDistance(v, 1) == ClusterDisplay::kOk);
        const Batch n = port.batches.back();
        assert(barValue(n) == 255);
        assert(count(n, kSetVisibility, 0x16) == 1);
        assert(count(n, kSwitchVisibility, 5) == 1 && count(n, kSwitchVisibility, 8) == 1);
        snprintf(lab, sizeof(lab), "%s - vicino %d m (barra 255)", k.name, nearStart);
        dump(lab, n);
        // a distance in the near view: texts and bar only
        v = view(k.type, "Via di Prova", nearStart / 2, k.ring, k.angle);
        assert(!d.sameManeuver(v, 2));
        assert(d.updateDistance(v, 2) == ClusterDisplay::kOk);
        const Batch u = port.batches.back();
        assert(count(u, kAddPolygon) == 0);
        assert(barValue(u) == 128);
        // the clear
        std::string why;
        assert(d.clear(&why));
        const Batch cl = port.batches.back();
        assert(cl.calls.back().fkt == kSetVisibility && cl.calls.back().handle() == 1 && cl.calls.back().payload[2] == 0);
        if (c == 0) dump("fine guida (pulizia)", cl);
        printf("ok %s: far %u calls, near %u calls, distance %u, clear %u\n", k.name, (unsigned)f.calls.size(),
               (unsigned)n.calls.size(), (unsigned)u.calls.size(), (unsigned)cl.calls.size());
    }
    // straight on and u-turn stay in the far view
    {
        FakePort port;
        MiniOemDisplay d(port, false);
        NavView v = view(2, "Via Dritta", 100);
        assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
        assert(count(port.batches.back(), kPotentiometerSetValue) == 0);
        dump("dritto - 100 m (solo vista lontana)", port.batches.back());
        v = view(11, "Via Dritta", 50);
        assert(!d.sameManeuver(v, 1));
    }
    if (g_out) fclose(g_out);
    puts("test_mini_oem: all passed");
    assert(g_polygons > 0);
    printf("filled polygons checked (first point a corner): %ld\n", g_polygons);
    return 0;
}
