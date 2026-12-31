// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/key_hook.hpp: which controller keys the key hook would keep from iDrive, when it may be
// installed, and its log ring.
#include "../rhmiapp/key_hook.hpp"
#include "../src/car/key_owner.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt::keyhook;

struct Rec { uint32_t seq, ms; };     // for the log ring (6)

// C20 bytes as the car sends them (2026-12-16: MEDIA down 01 1d 03 01 00 00 10, MAP down ... 40).
static void msg(uint8_t* b, int status, uint8_t sensor, uint8_t cluster = 0, uint8_t counter = 3) {
    const uint8_t m[kC20Len] = { 0x01, 0x1d, counter, (uint8_t)status, 0, cluster, sensor };
    memcpy(b, m, kC20Len);
}

static const uint32_t kOwn = 0x7Cu;   // OPTION COM MEDIA NAV MAP are Android Auto's (key_owner.hpp)

int main() {
    uint8_t b[kC20Len];

    // 1. Slots from the sensor byte.
    msg(b, kPressed, 0x10); assert(hardKeySlot(b) == 4);                 // MEDIA
    msg(b, kPressed, 0x40); assert(hardKeySlot(b) == 6);                 // MAP
    msg(b, kPressed, 0x01); assert(hardKeySlot(b) == 0);                 // MENU
    msg(b, kPressed, 0x50); assert(hardKeySlot(b) == -1);                // two keys at once
    msg(b, kPressed, 0x80); assert(hardKeySlot(b) == -1);                // no such slot
    msg(b, kPressed, 0x00); assert(hardKeySlot(b) == -1);
    msg(b, kPressed, 0x01, 0x1E); assert(hardKeySlot(b) == -1);          // knob push
    msg(b, kPressed, 0x01, 0x1D); assert(hardKeySlot(b) == -1);          // tilt
    msg(b, kPressed, 0x10, 0, 0xFF); assert(hardKeySlot(b) == -1);       // counter 0xFF: iDrive ignores it too

    // 2. An owned MEDIA press: press, held, release all kept; the next press decides anew.
    {
        Tracker t;
        Inputs in = { true, kOwn };
        msg(b, kPressed, 0x10); assert(t.decide(b, in) == kBlock);
        msg(b, kHeld, 0x10);    assert(t.decide(b, in) == kBlockFollow);
        in.ownMask = 0;                                                  // a camera view came up mid-press: same press
        msg(b, kReleased, 0x10); assert(t.decide(b, in) == kBlockFollow);
        msg(b, kPressed, 0x10); assert(t.decide(b, in) == kPassIdriveKey);
        in.ownMask = kOwn;
        msg(b, kReleased, 0x10); assert(t.decide(b, in) == kPassFollow); // the release of a passed press passes
        msg(b, kReleased, 0x10); assert(t.decide(b, in) == kPassNoChange);
    }

    // 3. Two keys down at once keep their own owners; inputs that are not in the mask pass.
    {
        Tracker t;
        Inputs in = { true, kOwn };
        msg(b, kPressed, 0x20); assert(t.decide(b, in) == kBlock);           // NAV
        msg(b, kPressed, 0x02); assert(t.decide(b, in) == kPassIdriveKey);   // BACK
        msg(b, kReleased, 0x02); assert(t.decide(b, in) == kPassFollow);
        msg(b, kReleased, 0x20); assert(t.decide(b, in) == kBlockFollow);
        msg(b, kPressed, 0x01); assert(t.decide(b, in) == kPassIdriveKey);   // MENU
        msg(b, kPressed, 0x01, 0x1E); assert(t.decide(b, in) == kPassIdriveKey);
        msg(b, kPressed, 0x01, 0x1D); assert(t.decide(b, in) == kPassIdriveKey);
        msg(b, kPressed, 0x02, 0x1E); assert(t.decide(b, in) == kPassNotKey);
        msg(b, kPressed, 0x01, 0x1E, 0xFF); assert(t.decide(b, in) == kPassNotKey);
    }

    // 3b. Knob push, tilt, BACK while Android Auto is on screen.
    {
        assert((int)kTilt == (int)nbt::keyown::kTilt && (int)kPush == (int)nbt::keyown::kPush &&
               (int)kTurn == (int)nbt::keyown::kTurn && (int)kGroups == (int)nbt::keyown::kGroups);
        Tracker t;
        Inputs in = { true, 0x3FFu };
        msg(b, kPressed, 0x01, 0x1E); assert(t.decide(b, in) == kBlock);
        msg(b, kPressed, 0x02); assert(t.decide(b, in) == kBlock);           // BACK held until Android Auto goes away ...
        msg(b, kHeld, 0x02); assert(t.decide(b, in) == kBlockFollow);
        in.ownMask = 0;
        msg(b, kReleased, 0x02); assert(t.decide(b, in) == kBlockFollow);    // ... iDrive must not go back on the release
        msg(b, kReleased, 0x01, 0x1E); assert(t.decide(b, in) == kBlockFollow);
        in.ownMask = 0x3FFu;
        msg(b, kPressed, 0x01, 0x1D); b[4] = 8; assert(t.decide(b, in) == kBlock);
        in.ownMask = 0;
        msg(b, kPressed, 0x01, 0x1D); b[4] = 1; assert(t.decide(b, in) == kBlockFollow);   // on to another direction
        msg(b, kReleased, 0x01, 0x1D); assert(t.decide(b, in) == kBlockFollow);
        msg(b, kPressed, 0x01, 0x1D); b[4] = 8; assert(t.decide(b, in) == kPassIdriveKey);
        in.ownMask = 0x3FFu;
        msg(b, kReleased, 0x01, 0x1D); assert(t.decide(b, in) == kPassFollow);
    }

    // 3b2. A kept press still held keeps the hook in; a passed one does not.
    {
        Tracker t;
        Inputs in = { true, 0x3FFu };
        assert(!t.keptOpen());
        msg(b, kPressed, 0x02); t.decide(b, in); assert(t.keptOpen());
        in.fresh = false;                                                    // the phone is gone: the hook is leaving
        msg(b, kPressed, 0x10); assert(t.decide(b, in) == kPassStale && t.keptOpen());
        msg(b, kReleased, 0x02); assert(t.decide(b, in) == kBlockFollow && !t.keptOpen());
        msg(b, kReleased, 0x10); assert(t.decide(b, in) == kPassFollow && !t.keptOpen());

        State35 n;
        Change35 c;
        uint8_t k[7] = { 0 }, d[8] = { 1, 0x80, 0, 0, 0, 0, 0, 0 }, out[8];
        in.fresh = true;
        k[1] = 1; n.keys(k, in, true, out, &c); assert(n.keptOpen());
        in.fresh = false;
        d[4] = 4; n.knob(d, in, true, out, &c); assert(out[4] == 4 && n.keptOpen());
        k[1] = 0; n.keys(k, in, true, out, &c); assert(c.upKept == 2 && !n.keptOpen());
    }

    // 3c. Turns: iDrive only ever sees the ones it got, one after another.
    {
        Turns t;
        Inputs in = { true, 0x3FFu };
        uint16_t pos = 0;
        uint8_t c[7] = { 0x01, 0x1d, 0xbd, 0x80, 0x00, 0x1e, 0x00 };
        #define TURN(p) (c[3] = (uint8_t)((p) >> 8), c[4] = (uint8_t)(p), t.decide(c, in, true, &pos))
        assert(TURN(0x8000) == kPassLearn && pos == 0x8000 && t.shift() == 0);
        assert(TURN(0x8001) == kBlock && TURN(0x8004) == kBlock && t.shift() == 4);
        in.ownMask = 0;
        assert(TURN(0x8005) == kPassIdriveKey && pos == 0x8001);             // iDrive had 8000: one step
        assert(TURN(0x8004) == kPassIdriveKey && pos == 0x8000);
        in.fresh = false; assert(TURN(0x8003) == kPassStale && pos == 0x7FFF); in.fresh = true;
        t.restarted();                                                       // iDrive's main menu
        assert(t.shift() == 0 && TURN(0x8000) == kPassIdriveKey && pos == 0x8000);
        in.ownMask = 0x3FFu;
        assert(TURN(0x7FFD) == kBlock && t.shift() == -3);
        in.ownMask = 0; assert(TURN(0x7FFC) == kPassIdriveKey && pos == 0x7FFF);
        in.ownMask = 0x3FFu;
        assert(t.decide(c, in, false, &pos) == kBlock && t.shift() == -3);   // log only: nothing is kept
        c[6] = 1; assert(TURN(0x1234) == kPassNoChange && pos == 0x1234 && t.shift() == 0); c[6] = 0;   // overflow
        assert(TURN(0xFFFF) == kPassLearn && TURN(0x0001) == kBlock && t.shift() == 2);                 // wraps
        in.ownMask = 0; assert(TURN(0x0002) == kPassIdriveKey && pos == 0x0000);
        c[2] = 0xFF; assert(TURN(0x4000) == kPassNotKey && pos == 0x4000); c[2] = 1;
        assert(TURN(0x0003) == kPassIdriveKey && pos == 0x0001);
        #undef TURN
    }

    // 3d. The newer controller (CCS35up): nothing is dropped, iDrive's copy loses what is Android Auto's.
    {
        State35 t;
        Change35 c;
        Inputs in = { true, 0x3FFu };
        uint8_t k[7] = { 0 }, out[8];
        #define KEYS(slot, v) (k[slot] = (uint8_t)(v), t.keys(k, in, true, out, &c))
        KEYS(4, 1); assert(out[4] == 0 && c.downKept == (1u << 4) && c.downPassed == 0 && c.press == kBlock);
        t.keys(k, in, true, out, &c); assert(out[4] == 0 && !c.downKept && c.press == -1);          // C4F: the same state
        in.ownMask = 0;
        KEYS(1, 1); assert(out[4] == 0 && out[1] == 1 && c.downPassed == 2 && c.downKept == 0);       // BACK is iDrive's now
        KEYS(4, 2); assert(out[4] == 0 && out[1] == 1);                                              // held: still hidden
        in.ownMask = 0x3FFu;
        KEYS(1, 2); assert(out[1] == 2 && out[4] == 0);                                              // still shown
        KEYS(4, 0); assert(c.upKept == (1u << 4) && out[4] == 0 && out[1] == 2);
        KEYS(1, 3); assert(out[1] == 3 && !c.upPassed);                                              // 3: as before
        KEYS(1, 0); assert(c.upPassed == 2 && out[1] == 0);
        KEYS(1, 1); assert(out[1] == 0 && c.downKept == 2);
        in.fresh = false;
        KEYS(1, 0); assert(c.upKept == 2);
        KEYS(1, 1); assert(out[1] == 1 && c.press == kPassStale);                                    // quiet: fail open
        KEYS(1, 0);
        in.fresh = true;
        k[1] = 1; t.keys(k, in, false, out, &c); assert(out[1] == 1 && c.downKept == 2);              // log only: untouched
        #undef KEYS

        uint8_t d[8] = { 1, 0x80, 0x00, 0, 0, 0, 0, 0xff };
        #define KNOB(p) (d[0]++, d[1] = (uint8_t)((p) >> 8), d[2] = (uint8_t)(p), t.knob(d, in, true, out, &c), out[1] << 8 | out[2])
        assert(KNOB(0x8000) == 0x8000 && c.turn == kPassLearn && t.shift() == 0);
        assert(KNOB(0x8001) == 0x8000 && KNOB(0x8003) == 0x8000 && c.turn == kBlock && t.shift() == 3);
        d[3] = 1; d[4] = 10; assert(KNOB(0x8003) == 0x8000 && out[3] == 0 && out[4] == 0 && c.turn == -1);
        assert(c.downKept == ((1u << kPush) | (1u << kTilt)) && out[0] == d[0] && out[7] == 0xff);
        in.ownMask = 0;
        d[4] = 1; assert(KNOB(0x8004) == 0x8001 && out[3] == 0 && out[4] == 0 && c.turn == kPassIdriveKey && c.shift == 3);
        d[3] = d[4] = 0; KNOB(0x8004); assert(c.upKept == ((1u << kPush) | (1u << kTilt)));
        d[4] = 4; KNOB(0x8004); assert(out[4] == 4 && c.downPassed == (1u << kTilt));
        in.ownMask = 0x3FFu; d[4] = 7; KNOB(0x8004); assert(out[4] == 7); d[4] = 0; KNOB(0x8004); assert(out[4] == 0);
        assert(KNOB(0x7FFE) == 0x8001 && t.shift() == -3);
        assert(KNOB(0x7FFF) == 0x8001 && KNOB(0x7FFD) == 0x8001 && KNOB(0x7FFF) == 0x8001);       // turned there: no restart
        KNOB(0x7FF0);
        d[0] = 0x40; assert(KNOB(0x7FFF) == 0x7FFF && c.turn == kPassLearn && t.shift() == 0);     // iDrive activated it again
        in.ownMask = 0;
        d[5] = 1; assert(KNOB(0x8001) == 0x8001 && t.shift() == 0); d[5] = 0;                      // overflow: both at 7FFF
        assert(KNOB(0x8000) == 0x8000);
        in.ownMask = 0x3FFu;
        d[5] = 1; assert(KNOB(0x8002) == 0x8000 && t.shift() == -1); d[5] = 0;                     // kept: iDrive stays at 8000
        in.ownMask = 0; assert(KNOB(0x8000) == 0x8001);
        #undef KNOB
    }

    // 3e. A car's recording (2026-10-22) through the hook into iDrive's own rules: it moves by position differences and
    // acts on a key when its state changes. All kept: nothing happens there. None: every byte as sent. Changing hands in
    // the middle: exactly the passed turns arrive, and no press without its release.
    for (int mode = 0; mode < 3; ++mode) {
        FILE* f = fopen("fixtures/controls_2026-10-22_e5.txt", "r");
        if (!f) f = fopen("tests/fixtures/controls_2026-10-22_e5.txt", "r");
        assert(f);
        State35 t;
        Inputs in = { true, mode == 0 ? 0x3FFu : 0u };
        int stored = -1, moved = 0, last = -1, passed = 0, n = 0, downs = 0, ups = 0;
        uint8_t was[9] = { 0 };
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            unsigned inst, fkt, op, v[8];
            const int got = sscanf(line, "%x %x %x %x %x %x %x %x %x %x %x", &inst, &fkt, &op, &v[0], &v[1], &v[2], &v[3],
                                   &v[4], &v[5], &v[6], &v[7]) - 3;
            if (line[0] == '#' || got < 7 || inst != 3 || (fkt != 0xC46 && fkt != 0xC47 && fkt != 0xC4F)) continue;
            uint8_t d[8] = { 0 }, out[8];
            for (int i = 0; i < got; ++i) d[i] = (uint8_t)v[i];
            Change35 c;
            ++n;
            if (mode == 2) in.ownMask = n % 7 < 3 ? 0x3FFu : 0u;
            if (fkt == 0xC46) {
                t.knob(d, in, true, out, &c);
                const int p = out[1] << 8 | out[2], real = d[1] << 8 | d[2];
                if (stored >= 0) moved += p - stored;
                stored = p;
                if (last >= 0 && !(in.ownMask & (1u << kTurn))) passed += real - last;
                last = real;
                if (mode == 1) assert(!memcmp(out, d, 8));
                for (int i = 0; i < 2; ++i) {
                    if (!was[7 + i] && out[3 + i]) ++downs;
                    if (was[7 + i] && !out[3 + i]) ++ups;
                    was[7 + i] = out[3 + i];
                }
            } else {
                t.keys(d, in, true, out, &c);
                if (mode == 1) assert(!memcmp(out, d, 7));
                for (int i = 0; i < 7; ++i) {
                    if (!was[i] && out[i]) ++downs;
                    if (was[i] && !out[i]) ++ups;
                    was[i] = out[i];
                }
            }
        }
        fclose(f);
        assert(n == 80 && moved == passed && downs == ups);
        if (mode == 0) assert(moved == 0 && downs == 0 && t.shift() != 0);
        if (mode == 1) assert(downs >= 11 && t.shift() == 0);
        if (mode == 2) assert(downs > 0 && downs < 11);
        printf("CCS35up recording, mode %d: %d messages, iDrive moved %d, %d presses\n", mode, n, moved, downs);
    }

    // 4. nbt-aad goes quiet: new presses are iDrive's, but iDrive never sees the release of a press it did not get.
    {
        Tracker t;
        Inputs in = { true, kOwn };
        msg(b, kPressed, 0x40); assert(t.decide(b, in) == kBlock);
        in.fresh = false;
        msg(b, kReleased, 0x40); assert(t.decide(b, in) == kBlockFollow);
        msg(b, kPressed, 0x40); assert(t.decide(b, in) == kPassStale);
        in.fresh = true;
        msg(b, kReleased, 0x40); assert(t.decide(b, in) == kPassFollow);     // ... and does see one whose press it got
        msg(b, kNoChange, 0x40); assert(t.decide(b, in) == kPassNoChange);
    }

    // 5. When the hook may be installed.
    {
        ArmIn a = { kModeLog, true, true, false };
        assert(armRefusal(a) == NULL);
        ArmIn x = a; x.disabled = true;                  assert(armRefusal(x) != NULL);
        x = a; x.modeField = kModeOff;             assert(armRefusal(x) != NULL);
        x = a; x.daemonAlive = false;              assert(armRefusal(x) != NULL);
        x = a; x.connected = false;                assert(armRefusal(x) != NULL);
        x.modeField = kModeLog | kModeBench;       assert(armRefusal(x) == NULL);   // bench: no phone needed
        x = a; x.modeField = kModeBlock;           assert(armRefusal(x) == NULL);
        assert(baseMode(kModeBlock | kModeBench) == kModeBlock && benchMode(kModeBlock | kModeBench));
        assert(baseMode(kModeBlock | kModeUntestedOk) == kModeBlock && untestedOk(kModeBlock | kModeUntestedOk));
        assert(!untestedOk(kModeBlock | kModeBench) && !benchMode(kModeLog | kModeUntestedOk));
    }

    // 5b. The marker on flash goes once the hook has been in for 5 minutes, and stays away for this run of iDrive.
    {
        MarkerRule m;
        assert(m.wantedAtInstall() && !m.tick(0) && !m.tick(kProvenMs - 1));
        assert(m.wantedAtInstall());                                         // out and in again before that: a new one
        assert(!m.tick(1000) && m.tick(kProvenMs) && !m.tick(kProvenMs + 1000));
        assert(!m.wantedAtInstall());
    }

    // 6. The log ring: in order, a lap counts as lost, a half-written record waits.
    {
        Ring<4, Rec> r;
        Rec out;
        assert(!r.next(&out));
        for (int i = 0; i < 3; ++i) {
            uint32_t idx; Rec* w = r.claim(&idx); w->ms = 100 + i; r.publish(w, idx);
        }
        assert(r.next(&out) && out.ms == 100);
        assert(r.next(&out) && out.ms == 101);
        assert(r.next(&out) && out.ms == 102);
        assert(!r.next(&out));
        for (int i = 0; i < 7; ++i) {
            uint32_t idx; Rec* w = r.claim(&idx); w->ms = 200 + i; r.publish(w, idx);
        }
        int n = 0;
        while (r.next(&out)) { assert(out.ms == (uint32_t)(203 + n)); ++n; }
        assert(n == 4 && r.lost() == 3);
        uint32_t idx; Rec* w = r.claim(&idx); w->ms = 300;      // claimed, not yet published
        assert(!r.next(&out));
        r.publish(w, idx);
        assert(r.next(&out) && out.ms == 300);
    }

    printf("test_key_hook: all passed\n");
    return 0;
}
