// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the passthrough media catch-up (audio/media_catchup.hpp): learning, start / stop hysteresis, hard drop,
// one direction only, reset.
#include "audio/media_catchup.hpp"
#include <math.h>
#include <stdio.h>

using namespace nbt;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

static const uint32_t kBlock = 21;   // ms per mixer block at 48 kHz

// Feeds a constant queue level for ms; returns the last action and counts trims applied.
static MediaCatchup::Action feed(MediaCatchup& c, uint64_t& now, double fill, uint32_t ms, int* fast_blocks = NULL) {
    MediaCatchup::Action a;
    a.ppm = 0; a.drop_ms = 0; a.started = a.finished = false;
    for (uint32_t t = 0; t < ms; t += kBlock) {
        now += kBlock;
        a = c.update(fill, now);
        if (fast_blocks && a.ppm) ++*fast_blocks;
    }
    return a;
}

int main() {
    {
        // Learns the level the phone keeps (~720 ms, the 2026-12-11 car), asks for nothing while learning or steady.
        MediaCatchup c;
        uint64_t now = 0;
        int fast = 0;
        feed(c, now, 720, 9000, &fast);
        CHECK(c.learning() && fast == 0);
        feed(c, now, 720, 2000, &fast);
        CHECK(!c.learning() && fabs(c.target() - 720) < 1.0);
        feed(c, now, 740, 60000, &fast);   // jitter well inside start_ms
        CHECK(fast == 0 && c.catchups() == 0);

        // A dry-out recovery: the phone rebuilds to ~1400 ms. Catch-up starts once the smoothed level is +150 ms.
        MediaCatchup::Action a = feed(c, now, 1400, 2000, &fast);
        CHECK(c.active() && c.catchups() == 1 && a.ppm == 5000);
        // Simulate playing it off: the queue falls 5 ms per second of fast play until back near 720.
        double q = 1400;
        bool done = false;
        for (int i = 0; i < 200000 && !done; ++i) {
            now += kBlock;
            a = c.update(q, now);
            if (a.ppm) q -= 5.0 * kBlock / 1000.0;
            if (a.finished) done = true;
        }
        CHECK(done && !c.active() && a.ppm == 0);
        CHECK(q < 720 + 40 && q > 720);   // stops within stop_ms (+ smoothing lag), never below the level
        CHECK(c.hardDrops() == 0);
        // Took ~2-3 minutes of 0.5 % fast (680 ms / 5 ms per s = 136 s).
        CHECK(c.activeMsTotal() > 120000 && c.activeMsTotal() < 160000);
    }
    {
        // Hard drop: more than hard_ms above the level drops the excess at once, at most once per hard_gap_ms.
        MediaCatchup c;
        uint64_t now = 0;
        feed(c, now, 500, 11000);
        CHECK(fabs(c.target() - 500) < 1.0);
        now += kBlock;
        MediaCatchup::Action a = c.update(1700, now);
        CHECK(a.drop_ms > 1199 && a.drop_ms < 1201 && c.hardDrops() == 1 && a.ppm == 0);
        now += kBlock;
        a = c.update(1700, now);   // the drop has not shown yet: no second drop within the gap
        CHECK(a.drop_ms == 0.0);
    }
    {
        // One direction: a shrinking queue (phone slower than the car) asks for nothing.
        MediaCatchup c;
        uint64_t now = 0;
        int fast = 0;
        feed(c, now, 720, 11000);
        feed(c, now, 200, 30000, &fast);
        CHECK(fast == 0 && c.catchups() == 0);
    }
    {
        // Target bounds: a huge level learns at most max_target_ms (acks stay under the 1000 ms force); a tiny one at
        // least min_target_ms.
        MediaCatchup c;
        uint64_t now = 0;
        feed(c, now, 1500, 11000);
        CHECK(fabs(c.target() - 900) < 1.0);
        c.reset();
        feed(c, now, 20, 11000);
        CHECK(fabs(c.target() - 100) < 1.0);
    }
    {
        // Floor (NBT_BROWSER_CATCHUP_FLOOR_MS, 400 in the daemon): car 2026-12-13, after an Assistant session the
        // phone resumed with ~190 ms queued, the catch-up learned 191 ms, and when the phone refilled to 384 ms it
        // played fast back down to ~190 ms; the next 315 ms gap ran dry. With the floor that refill is left alone.
        MediaCatchupConfig cfg;
        cfg.min_target_ms = 400;
        MediaCatchup c;
        c.configure(cfg);
        uint64_t now = 0;
        int fast = 0;
        feed(c, now, 191, 11000);
        CHECK(fabs(c.target() - 400) < 1.0);
        feed(c, now, 384, 60000, &fast);
        CHECK(fast == 0 && c.catchups() == 0);
        feed(c, now, 700, 5000, &fast);       // a real backlog above floor + start_ms still plays off, down to ~420
        CHECK(fast > 0 && c.catchups() == 1);
        feed(c, now, 410, 6000);
        CHECK(!c.active());
    }
    {
        // ppm 0: hard drops only; reset() mid catch-up starts learning again and keeps the counters.
        MediaCatchupConfig cfg;
        cfg.catchup_ppm = 0;
        MediaCatchup c;
        c.configure(cfg);
        uint64_t now = 0;
        int fast = 0;
        feed(c, now, 700, 11000);
        feed(c, now, 1200, 20000, &fast);
        CHECK(fast == 0 && c.catchups() == 0);

        MediaCatchup d;
        now = 0;
        feed(d, now, 700, 11000);
        feed(d, now, 1200, 3000);
        CHECK(d.active());
        d.reset();
        CHECK(d.learning() && !d.active() && d.catchups() == 1);
    }

    {
        // A hard drop that ends an active catch-up counts its time played fast.
        MediaCatchup c;
        uint64_t now = 0;
        feed(c, now, 500, 11000);
        feed(c, now, 900, 3000);
        CHECK(c.active());
        const uint64_t since = c.activeSince();
        now += kBlock;
        MediaCatchup::Action a = c.update(1700, now);
        CHECK(a.drop_ms > 0.0 && a.finished && !c.active());
        CHECK(c.activeMsTotal() == now - since);
    }

    if (fails) { printf("test_media_catchup: %d failure(s)\n", fails); return 1; }
    printf("test_media_catchup OK\n");
    return 0;
}
