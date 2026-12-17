// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for the touch PDU parser with real captures from two head units:
//   Supra (1280x480), whole message per 112-byte datagram: two-finger pinch (w9.log, 2026-10-23)
//   F-series NBT Evo (1440x540), message split over 24..64-byte datagrams: corner touches (touch.log, 2026-10-26)
//   F30 NBT Evo with a retrofitted touch display: touch messages interleaved with non-touch ones (2026-12-08)
// g++ -std=gnu++98 -Wall -Wextra -Iinclude -Isrc -o /tmp/test_touch_frame tests/test_touch_frame.cpp
// /tmp/test_touch_frame tests/fixtures/touch_multi_2026-10-23_pinch.txt tests/fixtures/touch_fseries_2026-10-26_corners.txt
//     tests/fixtures/touch_f30_retrofit_2026-12-08_drag.txt tests/fixtures/touch_f30_retrofit_2026-12-10_tap_drag_pinch.txt
//     (third and fourth arguments)
#include "touch_frame.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
using namespace nbt;

// F-series controllers send many non-touch messages between touch messages: the 2026-12-10 tcpdump capture of one tap,
// one drag and one pinch is 1443 datagrams, of which 250 are touch messages. A fixture that does not fit is an error.
enum { kMaxFrames = 4096 };
static unsigned char g_buf[kMaxFrames][128];
static size_t g_len[kMaxFrames];

static int loadFixture(const char* path) {
    FILE* f = fopen(path, "r");
    if (!f) { printf("cannot open %s\n", path); exit(1); }
    char line[1024];
    int nf = 0;
    while (fgets(line, sizeof(line), f)) {
        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (nf == kMaxFrames) { printf("%s: more than %d frames, raise kMaxFrames\n", path, kMaxFrames); exit(1); }
        size_t n = 0;
        const char* p = line;
        unsigned b; int k;
        while (n < sizeof(g_buf[0]) && sscanf(p, " %2x%n", &b, &k) == 1) { g_buf[nf][n++] = (unsigned char)b; p += k; }
        g_len[nf++] = n;
    }
    fclose(f);
    return nf;
}

static void testSupraPinch(const char* path) {
    const int nf = loadFixture(path);
    int frames = 0, firstX0 = -1, firstX1 = -1, lastX0 = -1, lastX1 = -1;
    TouchReassembler r;
    for (int i = 0; i < nf; ++i) {
        assert(g_len[i] == 112);
        TouchContact c[kTouchMaxContacts];
        int declared = 0;
        int nc = parseTouchFrame(g_buf[i], g_len[i], c, kTouchMaxContacts, &declared);
        assert(nc == 2 && declared == 2);
        assert(c[0].id == 0 && c[1].id == 1);
        for (int j = 0; j < 2; ++j) {
            assert(c[j].state >= 1 && c[j].state <= 3);
            assert(c[j].x >= 0 && c[j].x < 1280 && c[j].y >= 0 && c[j].y < 480);
        }
        // the streaming reassembler (what the forwarder uses) gives the same result
        TouchMsg m[kTouchMaxMsgs];
        assert(r.feed(g_buf[i], g_len[i], m, kTouchMaxMsgs) == 1 && m[0].recs == 12);
        assert(hasTouchMarker(m[0]) && !isNonTouchMessage(m[0]));
        TouchContact c2[kTouchMaxContacts];
        int d2 = 0;
        assert(parseTouchStream(m[0], c2, kTouchMaxContacts, &d2) == 2 && d2 == 2);
        assert(c2[0].x == c[0].x && c2[1].y == c[1].y);
        if (frames == 0) {
            assert(c[0].state == 1 && c[1].state == 1);           // both fingers land in the first frame
            firstX0 = c[0].x; firstX1 = c[1].x;
        }
        lastX0 = c[0].x; lastX1 = c[1].x;
        ++frames;
    }
    printf("supra: frames=%d finger0 x %d->%d finger1 x %d->%d\n", frames, firstX0, lastX0, firstX1, lastX1);
    assert(frames == 60);
    assert(firstX0 == 959 && firstX1 == 683);
    assert((lastX0 - lastX1) < (firstX0 - firstX1));             // pinch: fingers moved together
}

static void testFSeriesCorners(const char* path) {
    const int nf = loadFixture(path);
    assert(nf == 200);
    TouchReassembler r;
    int msgs = 0, withContact = 0, ndown = 0, nup = 0, maxX = 0, maxY = 0, other = 0;
    int downX[8], downY[8];
    for (int i = 0; i < nf; ++i) {
        assert(g_len[i] >= 24 && g_len[i] <= 64);                // never a whole message per datagram here
        TouchMsg m[kTouchMaxMsgs];
        const int nm = r.feed(g_buf[i], g_len[i], m, kTouchMaxMsgs);
        assert(nm >= 0);
        for (int k = 0; k < nm; ++k) {
            ++msgs;
            assert(m[k].recs == 12);
            assert(m[k].seq1 == (unsigned char)(m[k].seq0 + 11));
            TouchContact c[kTouchMaxContacts];
            int declared = 0;
            const int nc = parseTouchStream(m[k], c, kTouchMaxContacts, &declared);
            assert(nc == declared && nc <= 1);
            assert(isNonTouchMessage(m[k]) == !hasTouchMarker(m[k]));
            if (!hasTouchMarker(m[k])) { ++other; assert(nc == 0); }
            if (nc == 0) continue;
            ++withContact;
            assert(c[0].id == 1);
            assert(c[0].x >= 0 && c[0].x < 1440 && c[0].y >= 0 && c[0].y < 540);
            if (c[0].x > maxX) maxX = c[0].x;
            if (c[0].y > maxY) maxY = c[0].y;
            if (c[0].state == 1 && ndown < 8) { downX[ndown] = c[0].x; downY[ndown] = c[0].y; ++ndown; }
            if (c[0].state == 3) ++nup;
        }
    }
    printf("f-series: datagrams=%d messages=%d with-contact=%d downs=%d ups=%d max %d,%d dropped=%u\n",
           nf, msgs, withContact, ndown, nup, maxX, maxY, r.dropped());
    assert(msgs == 65 && withContact == 64 && ndown == 4 && nup == 1);
    assert(other == 1);                              // the one message without contacts has no touch marker either
    assert(downX[0] == 28 && downY[0] == 533);      // bottom-left
    assert(downX[1] == 40 && downY[1] == 25);       // top-left
    assert(downX[2] == 1419 && downY[2] == 8);      // top-right
    assert(downX[3] == 1429 && downY[3] == 519);    // bottom-right
    assert(maxX > 1279 && maxY > 479);              // panel coordinates, 1440x540
    // A fragment alone is not a touch message.
    TouchContact c[kTouchMaxContacts];
    int d = 0;
    assert(parseTouchFrame(g_buf[0], g_len[0], c, kTouchMaxContacts, &d) == -1);
}

// Touch messages interleaved with messages that are not touch frames (no marker, no contacts).
static void testF30RetrofitDrag(const char* path) {
    const int nf = loadFixture(path);
    assert(nf == 23);
    TouchReassembler r;
    int touch = 0, other = 0, downs = 0, moves = 0, firstTouch = -1;
    for (int i = 0; i < nf; ++i) {
        assert(g_len[i] == 112);
        TouchMsg m[kTouchMaxMsgs];
        assert(r.feed(g_buf[i], g_len[i], m, kTouchMaxMsgs) == 1);
        TouchContact c[kTouchMaxContacts];
        int d = 0;
        const int nc = parseTouchStream(m[0], c, kTouchMaxContacts, &d);
        if (isNonTouchMessage(m[0])) {
            ++other;
            assert(nc == 0 && d == 0 && !hasTouchMarker(m[0]));
            continue;
        }
        ++touch;
        if (firstTouch < 0) firstTouch = i;
        assert(hasTouchMarker(m[0]) && nc == 1 && c[0].id == 0);
        assert(c[0].x == 203 && c[0].y == 227);
        if (c[0].state == 1) ++downs;
        if (c[0].state == 2) ++moves;
    }
    printf("f30 retrofit: messages=%d touch=%d other=%d downs=%d moves=%d dropped=%u\n", nf, touch, other, downs, moves,
           r.dropped());
    assert(firstTouch == 5 && downs == 1 && moves == touch - 1 && touch == 9 && other == 14);
    assert(r.dropped() == 0);
}

// A complete tcpdump capture (no probe): one tap, one drag, one two-finger pinch, with every non-touch message
// in between. Checks the whole sequence of touch messages, gesture by gesture.
static void testF30RetrofitTapDragPinch(const char* path) {
    const int nf = loadFixture(path);
    assert(nf == 1443);
    TouchReassembler r;
    enum { kTap, kDrag, kPinch, kGestures };
    int g = -1, touch = 0, other = 0, lifted = 0;
    int downs[kGestures] = {0}, ups[kGestures] = {0}, moves1[kGestures] = {0}, moves2[kGestures] = {0};
    int downX[kGestures][2], downY[kGestures][2], upX[kGestures][2], upY[kGestures][2];
    int prevContacts = 0;
    for (int i = 0; i < nf; ++i) {
        assert(g_len[i] == 112);
        TouchMsg m[kTouchMaxMsgs];
        assert(r.feed(g_buf[i], g_len[i], m, kTouchMaxMsgs) == 1);
        TouchContact c[kTouchMaxContacts];
        int d = 0;
        const int nc = parseTouchStream(m[0], c, kTouchMaxContacts, &d);
        assert(nc == d);
        assert(isNonTouchMessage(m[0]) == !hasTouchMarker(m[0]));
        if (isNonTouchMessage(m[0])) { ++other; assert(nc == 0); continue; }
        ++touch;
        if (nc == 0) { ++lifted; prevContacts = 0; continue; }   // the controller's "no fingers" message after a lift
        if (prevContacts == 0) { ++g; assert(g < kGestures); }  // first finger down starts a gesture
        prevContacts = nc;
        for (int k = 0; k < nc; ++k) {
            assert(c[k].id == k);                                // ids 0 and 1, in order, in this capture
            assert(c[k].x >= 0 && c[k].x < 1280 && c[k].y >= 0 && c[k].y < 480);
            if (c[k].state == 1) { downX[g][downs[g] & 1] = c[k].x; downY[g][downs[g] & 1] = c[k].y; ++downs[g]; }
            if (c[k].state == 3) { upX[g][c[k].id] = c[k].x; upY[g][c[k].id] = c[k].y; ++ups[g]; }
            if (c[k].state == 2) (nc == 2 ? moves2 : moves1)[g]++;
        }
    }
    printf("f30 retrofit tcpdump: datagrams=%d touch=%d other=%d gestures=%d lifts=%d dropped=%u\n", nf, touch, other, g + 1,
           lifted, r.dropped());
    assert(touch == 250 && other == 1193 && g == kPinch && lifted == 3 && r.dropped() == 0);
    // tap: down, 10 small moves, up, all within a pixel
    assert(downs[kTap] == 1 && ups[kTap] == 1 && moves1[kTap] == 10 && moves2[kTap] == 0);
    assert(downX[kTap][0] == 924 && downY[kTap][0] == 420 && upX[kTap][0] == 924 && upY[kTap][0] == 421);
    // drag: one finger, 132 moves, up 177 px higher
    assert(downs[kDrag] == 1 && ups[kDrag] == 1 && moves1[kDrag] == 132 && moves2[kDrag] == 0);
    assert(downX[kDrag][0] == 601 && downY[kDrag][0] == 325 && upX[kDrag][0] == 629 && upY[kDrag][0] == 148);
    // pinch: finger 0 down, finger 1 down, fingers move together, finger 1 up, then finger 0 up
    assert(downs[kPinch] == 2 && ups[kPinch] == 2);
    assert(downX[kPinch][0] == 773 && downY[kPinch][0] == 82 && downX[kPinch][1] == 255 && downY[kPinch][1] == 424);
    assert(upX[kPinch][1] == 344 && upY[kPinch][1] == 361 && upX[kPinch][0] == 620 && upY[kPinch][0] == 171);
    assert(moves2[kPinch] > 0);
    const int d0 = (downX[kPinch][0] - downX[kPinch][1]) * (downX[kPinch][0] - downX[kPinch][1]) +
                   (downY[kPinch][0] - downY[kPinch][1]) * (downY[kPinch][0] - downY[kPinch][1]);
    const int d1 = (upX[kPinch][0] - upX[kPinch][1]) * (upX[kPinch][0] - upX[kPinch][1]) +
                   (upY[kPinch][0] - upY[kPinch][1]) * (upY[kPinch][0] - upY[kPinch][1]);
    assert(d1 < d0 / 2);                                         // the fingers ended much closer together
}

static void testSplitAndLoss() {
    TouchContact in[3] = { {0, 1, 100, 200, 50}, {1, 2, 1439, 539, 60}, {2, 3, 640, 0, 70} };
    unsigned char fr[112];
    buildTouchFrame(fr, in, 3, 0x80, 0xfa);                  // seq wraps inside the message
    TouchContact out[kTouchMaxContacts];
    int d = 0;
    assert(parseTouchFrame(fr, sizeof(fr), out, kTouchMaxContacts, &d) == 3 && d == 3);
    for (int i = 0; i < 3; ++i)
        assert(out[i].id == in[i].id && out[i].state == in[i].state && out[i].x == in[i].x && out[i].y == in[i].y && out[i].size == in[i].size);

    static const int splits[][4] = { {2, 5, 5, 0}, {2, 4, 6, 0}, {2, 6, 4, 0}, {2, 4, 5, 1}, {1, 1, 1, 9} };
    for (size_t s = 0; s < sizeof(splits) / sizeof(splits[0]); ++s) {
        unsigned char dg[4 * 112];
        int sz[4];
        const int parts = splitTouchFrame(fr, splits[s], 4, dg, sz);
        TouchReassembler r;
        TouchMsg m[kTouchMaxMsgs];
        int got = 0;
        for (int k = 0; k < parts; ++k) {
            const int nm = r.feed(dg + 112 * k, (size_t)sz[k], m, kTouchMaxMsgs);
            assert(nm == (k == parts - 1 ? 1 : 0));
            got += nm;
        }
        assert(got == 1 && parseTouchStream(m[0], out, kTouchMaxContacts, &d) == 3 && d == 3);
        assert(m[0].seq0 == 0xfa && m[0].seq1 == 0x05);
        assert(out[1].x == 1439 && out[1].y == 539 && out[2].state == 3);

        // lose the middle datagram: no message; the next start record resynchronises
        TouchReassembler r2;
        for (int k = 0; k < parts; ++k)
            if (k != 1) assert(r2.feed(dg + 112 * k, (size_t)sz[k], m, kTouchMaxMsgs) == 0);
        assert(r2.feed(fr, sizeof(fr), m, kTouchMaxMsgs) == 1);
    }
    // wrong ident -> -1
    fr[0] = 0;
    assert(parseTouchFrame(fr, sizeof(fr), out, kTouchMaxContacts, &d) == -1);
}

int main(int argc, char** argv) {
    testSupraPinch(argc > 1 ? argv[1] : "tests/fixtures/touch_multi_2026-10-23_pinch.txt");
    testFSeriesCorners(argc > 2 ? argv[2] : "tests/fixtures/touch_fseries_2026-10-26_corners.txt");
    testF30RetrofitDrag(argc > 3 ? argv[3] : "tests/fixtures/touch_f30_retrofit_2026-12-08_drag.txt");
    testF30RetrofitTapDragPinch(argc > 4 ? argv[4] : "tests/fixtures/touch_f30_retrofit_2026-12-10_tap_drag_pinch.txt");
    testSplitAndLoss();
    printf("test_touch_frame OK\n");
    return 0;
}
