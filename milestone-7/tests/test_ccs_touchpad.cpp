// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "car/ccs_touchpad.hpp"
#include "touchpad_fixture.hpp"
#include <assert.h>
#include <stdio.h>

using nbt::TouchEventOut;
using nbt::car::CcsTouchpadDecoder;
using nbt::car::TouchpadStroke;

typedef CcsTouchpadDecoder Pad;
typedef TouchpadStroke Stroke;

static void expect(const Pad::Sample& s, Pad::Phase phase, unsigned x, unsigned y) {
    assert(s.phase == phase && s.x == x && s.y == y);
}

static void expect(const TouchEventOut& e, int action, int x, int y) {
    if (e.action != action || e.p[0].x != x || e.p[0].y != y || e.n != 1 || e.p[0].id != 0) {
        fprintf(stderr, "event %d (%d,%d), want %d (%d,%d)\n", e.action, e.p[0].x, e.p[0].y, action, x, y);
        assert(false);
    }
}

static Pad::Sample sample(Pad::Phase phase, uint16_t x, uint16_t y) {
    Pad::Sample s;
    s.phase = phase;
    s.x = x;
    s.y = y;
    return s;
}

// C44 payloads from handwriting in the factory navigation.
static void testDecoder() {
    Pad pad;
    Pad::Sample s[Pad::kSamples];
    const uint8_t idle[] = {0x00, 0,0,0,0,1,1, 0x0F,0xFF,0x0F,0xFF,0x0F,3};
    const uint8_t start[] = {0x01, 4,8,1,0xC8,0,1, 4,0x10,1,0xE8,0,0};
    const uint8_t change[] = {0x0A, 0,0,0,0,1,1, 3,0x98,7,0x60,0,1};
    const uint8_t endSecond[] = {0x04, 6,0x28,5,0xA8,0,0, 0,0,0,0,1,1};
    assert(pad.feed(idle, sizeof(idle), s) == 1);
    expect(s[0], Pad::kEnd, 0, 0);
    assert(pad.feed(idle, sizeof(idle), s) == 0);   // repeated
    assert(pad.feed(start, sizeof(start), s) == 2);
    expect(s[0], Pad::kBegin, 1032, 456);
    expect(s[1], Pad::kMove, 1040, 488);
    assert(pad.feed(change, sizeof(change), s) == 2);
    expect(s[0], Pad::kEnd, 0, 0);
    expect(s[1], Pad::kBegin, 920, 1888);
    assert(pad.feed(endSecond, sizeof(endSecond), s) == 2);
    expect(s[0], Pad::kMove, 1576, 1448);
    expect(s[1], Pad::kEnd, 0, 0);
    assert(pad.feed(start, sizeof(start) - 1, s) == 0);
    assert(pad.feed(NULL, sizeof(start), s) == 0);
    const uint8_t bad[] = {0, 0x10,0,0,0,0,0, 0,0,0,0,1,0};
    assert(pad.feed(bad, sizeof(bad), s) == 0);
    pad.reset();
    assert(pad.feed(endSecond, sizeof(endSecond), s) == 2);
}

static void testMapping() {
    assert(Stroke::mapX(0) == 0 && Stroke::mapX(4064) == 239 && Stroke::mapX(4095) == 239 && Stroke::mapX(2032) == 120);
    assert(Stroke::mapY(4064) == 0 && Stroke::mapY(4095) == 0 && Stroke::mapY(0) == 239 && Stroke::mapY(2032) == 120);
}

static void testStroke() {
    Stroke t;
    TouchEventOut ev[Stroke::kMaxEvents];
    Pad::Sample s[2] = { sample(Pad::kBegin, 0, 4064), sample(Pad::kMove, 2032, 4064) };
    assert(t.onSamples(s, 2, 100, ev) == 2);
    expect(ev[0], Stroke::kPress, 0, 0);
    expect(ev[1], Stroke::kDrag, 120, 0);
    s[0] = sample(Pad::kMove, 2033, 4060);   // the same point after scaling
    assert(t.onSamples(s, 1, 180, ev) == 0);
    s[0] = sample(Pad::kMove, 4064, 2032);
    s[1] = sample(Pad::kEnd, 0, 0);
    assert(t.onSamples(s, 2, 260, ev) == 2);
    expect(ev[0], Stroke::kDrag, 239, 120);
    expect(ev[1], Stroke::kRelease, 239, 120);
    s[0] = sample(Pad::kEnd, 0, 0);          // nothing pressed
    assert(t.onSamples(s, 1, 300, ev) == 0);
}

static void testNextStroke() {
    Stroke t;
    TouchEventOut ev[Stroke::kMaxEvents];
    Pad::Sample s[2] = { sample(Pad::kBegin, 100, 100), sample(Pad::kMove, 120, 100) };
    assert(t.onSamples(s, 2, 0, ev) == 2);
    s[0] = sample(Pad::kBegin, 4000, 4000);  // a begin with no end before it
    s[1] = sample(Pad::kMove, 4000, 4000);
    assert(t.onSamples(s, 2, 80, ev) == 2);
    expect(ev[0], Stroke::kRelease, Stroke::mapX(120), Stroke::mapY(100));
    expect(ev[1], Stroke::kPress, Stroke::mapX(4000), Stroke::mapY(4000));
    s[0] = sample(Pad::kEnd, 0, 0);          // end and begin in one frame
    s[1] = sample(Pad::kBegin, 2000, 2000);
    assert(t.onSamples(s, 2, 160, ev) == 2);
    expect(ev[0], Stroke::kRelease, Stroke::mapX(4000), Stroke::mapY(4000));
    expect(ev[1], Stroke::kPress, Stroke::mapX(2000), Stroke::mapY(2000));
}

static void testLiftAndSilence() {
    Stroke t;
    TouchEventOut ev[Stroke::kMaxEvents];
    TouchEventOut e;
    assert(!t.onLift(e) && !t.onTick(5000, e));
    Pad::Sample s[1] = { sample(Pad::kBegin, 1000, 1000) };
    assert(t.onSamples(s, 1, 0, ev) == 1);
    assert(t.onLift(e));
    expect(e, Stroke::kRelease, Stroke::mapX(1000), Stroke::mapY(1000));
    assert(!t.onLift(e));
    s[0] = sample(Pad::kMove, 2032, 2032);   // begin missed: a press first
    const uint32_t start = 0xFFFFFC00u;      // across the 32-bit wrap
    assert(t.onSamples(s, 1, start, ev) == 1);
    expect(ev[0], Stroke::kPress, 120, 120);
    assert(t.onSamples(s, 1, start + 1500, ev) == 0);   // held still
    assert(!t.onTick(start + 1500 + Stroke::kSilenceMs - 1, e));
    assert(t.onTick(start + 1500 + Stroke::kSilenceMs, e));
    expect(e, Stroke::kRelease, 120, 120);
    assert(!t.release(e));
}

// The recorded frames, with each C45 as a lift and the silence limit checked before every frame.
struct Replay { unsigned presses, releases, lifts, silence; int firstX, firstY, lastX, lastY, minY; };

static Replay replay(const touchpad_fixture::Session& frames) {
    Pad dec;
    Stroke t;
    Replay r = Replay();
    r.minY = 1000;
    bool down = false;
    for (size_t i = 0; i < frames.size(); ++i) {
        TouchEventOut ev[Stroke::kMaxEvents + 1];
        size_t n = 0;
        if (t.onTick(frames[i].ms, ev[0])) { ++r.silence; n = 1; }
        if (frames[i].fkt == 0xC45) {
            if (t.onLift(ev[n])) { ++r.lifts; ++n; }
        } else {
            Pad::Sample s[Pad::kSamples];
            TouchEventOut more[Stroke::kMaxEvents];
            const size_t m = t.onSamples(s, dec.feed(&frames[i].data[0], frames[i].data.size(), s), frames[i].ms, more);
            for (size_t k = 0; k < m; ++k) ev[n++] = more[k];
        }
        for (size_t k = 0; k < n; ++k) {
            const int x = ev[k].p[0].x, y = ev[k].p[0].y;
            assert(x >= 0 && x < Stroke::kSize && y >= 0 && y < Stroke::kSize);
            if (ev[k].action == Stroke::kPress) {
                assert(!down);
                down = true;
                if (++r.presses == 1) { r.firstX = x; r.firstY = y; }
            } else {
                assert(down);
                if (ev[k].action == Stroke::kRelease) { down = false; ++r.releases; }
            }
            if (r.presses == 1 && r.releases == 0) { r.lastX = x; r.lastY = y; if (y < r.minY) r.minY = y; }
        }
    }
    if (down) ++r.releases;
    return r;
}

static void testRecordedFrames() {
    const std::vector<touchpad_fixture::Session> s = touchpad_fixture::load();
    assert(s.size() == 2);

    // Letters A-G: 14 strokes, one C45 per letter (the G's last stroke ends by its own end record). The A's first
    // stroke goes up towards the screen and down again, left to right.
    const Replay letters = replay(s[0]);
    assert(letters.presses == 14 && letters.releases == 14 && letters.lifts == 6 && letters.silence == 0);
    assert(letters.minY < letters.firstY - 100 && letters.lastX > letters.firstX + 40);

    // Android Auto: 8 strokes, the first one flat from left to right; C44 is cut off in the last one, which ends by
    // silence.
    const Replay aa = replay(s[1]);
    assert(aa.presses == 8 && aa.releases == 8 && aa.silence == 1);
    assert(aa.firstX < 40 && aa.lastX > 200 && aa.lastY - aa.firstY > -20 && aa.lastY - aa.firstY < 20);
}

int main() {
    testDecoder();
    testMapping();
    testStroke();
    testNextStroke();
    testLiftAndSilence();
    testRecordedFrames();
    puts("test_ccs_touchpad OK");
    return 0;
}
