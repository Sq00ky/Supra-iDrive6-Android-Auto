// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "touch_probe.hpp"
#include "touch_frame.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <unistd.h>
#include <pthread.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <vector>
using namespace nbt;

static std::vector<TouchEventOut> g_ev;
static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;
static void cb(const TouchEventOut& e, void*) { pthread_mutex_lock(&g_mx); g_ev.push_back(e); pthread_mutex_unlock(&g_mx); }

static int s_sock;
static sockaddr_in s_to;
static unsigned char s_ctr = 0;
static unsigned char s_seq = 0;           // record seq, continuous across messages like the HMI's
static unsigned char s_last[112];
static void sendFrame(const unsigned char* f);
// Up to two contacts in the real HMI layout (touch_frame.hpp). state 0 = contact not listed.
static void send3(int s0, int x0, int y0, int s1, int x1, int y1) {
    TouchContact c[2];
    int n = 0;
    if (s0) { c[n].id = 0; c[n].state = s0; c[n].x = x0; c[n].y = y0; c[n].size = 80; ++n; }
    if (s1) { c[n].id = 1; c[n].state = s1; c[n].x = x1; c[n].y = y1; c[n].size = 80; ++n; }
    buildTouchFrame(s_last, c, n, s_ctr, s_seq);
    s_ctr = (unsigned char)(s_ctr + 0x40);
    s_seq = (unsigned char)(s_seq + 12);
    sendFrame(s_last);
}
// A message that is not a touch frame (no touch marker, no contacts), as the F30 retrofit interleaves them.
static void sendOther(unsigned v) {
    unsigned char f[112];
    buildOtherFrame(f, s_seq, v);
    s_seq = (unsigned char)(s_seq + 12);
    sendFrame(f);
}
static void loseMessage() { s_ctr = (unsigned char)(s_ctr + 0x40); s_seq = (unsigned char)(s_seq + 12); }
static void resendLast() { sendFrame(s_last); }
static void sendFrame(const unsigned char* f) {
    if (getenv("TOUCH_SPLIT")) {          // 1440x540 head units: one message over several short datagrams
        static const int parts[3] = { 2, 5, 5 };
        unsigned char dg[3 * 112];
        int sz[3];
        const int nd = splitTouchFrame(f, parts, 3, dg, sz);
        for (int k = 0; k < nd; ++k) sendto(s_sock, dg + 112 * k, (size_t)sz[k], 0, (sockaddr*)&s_to, sizeof(s_to));
    } else {
        sendto(s_sock, f, 112, 0, (sockaddr*)&s_to, sizeof(s_to));
    }
    usleep(30000);
}
// Presses (action 0 / 5) and releases (1 / 6) since event index base.
static void countTaps(size_t base, int* downs, int* ups) {
    *downs = *ups = 0;
    pthread_mutex_lock(&g_mx);
    for (size_t i = base; i < g_ev.size(); ++i) {
        printf("  ev action=%d n=%d\n", g_ev[i].action, g_ev[i].n);
        if (g_ev[i].action == 0 || g_ev[i].action == 5) ++*downs;
        if (g_ev[i].action == 1 || g_ev[i].action == 6) ++*ups;
    }
    pthread_mutex_unlock(&g_mx);
}
static size_t evCount() { pthread_mutex_lock(&g_mx); size_t n = g_ev.size(); pthread_mutex_unlock(&g_mx); return n; }
int main() {
    unlink("/tmp/nbt-test-touch-peer");   // a peer learned by an earlier run (touch_probe.cpp, NBT_HOST_TEST path)
    setenv("NBT_TOUCH_SY", "1.0", 1); setenv("NBT_TOUCH_H", "480", 1);
    assert(startTouchForward(30599, &cb, NULL));
    setTouchOwned(true);                  // the forwarder only binds the port while Android Auto is on screen
    usleep(400000);
    s_sock = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&s_to, 0, sizeof(s_to)); s_to.sin_family = AF_INET; s_to.sin_port = htons(30599);
    s_to.sin_addr.s_addr = inet_addr("127.0.0.1");
    // single finger tap
    send3(1, 100, 200, 0, 0, 0);
    send3(2, 101, 200, 0, 0, 0);
    send3(3, 101, 200, 0, 0, 0);
    // pinch: finger 0 down, finger 1 down, both move, finger 1 up, finger 0 up
    send3(1, 300, 240, 0, 0, 0);
    send3(2, 300, 240, 1, 400, 240);
    send3(2, 280, 240, 2, 420, 240);
    send3(2, 280, 240, 3, 420, 240);
    send3(3, 280, 240, 0, 0, 0);
    usleep(200000);
    pthread_mutex_lock(&g_mx);
    for (size_t i = 0; i < g_ev.size(); ++i) {
        printf("ev%u action=%d idx=%d n=%d", (unsigned)i, g_ev[i].action, g_ev[i].index, g_ev[i].n);
        for (int j = 0; j < g_ev[i].n; ++j) printf(" (%d:%d,%d)", g_ev[i].p[j].id, g_ev[i].p[j].x, g_ev[i].p[j].y);
        printf("\n");
    }
    // expected: 0 down, move, up(1) | press(0) | pointer_down(5, idx1) | drag(2,n2) | pointer_up(6, idx1) | release(1)
    assert(g_ev.size() >= 8);
    assert(g_ev[0].action == 0 && g_ev[0].n == 1);
    assert(g_ev[1].action == 2);
    assert(g_ev[2].action == 1);
    assert(g_ev[3].action == 0);
    assert(g_ev[4].action == 5 && g_ev[4].index == 1 && g_ev[4].n == 2);
    assert(g_ev[5].action == 2 && g_ev[5].n == 2);
    assert(g_ev[6].action == 6 && g_ev[6].index == 1 && g_ev[6].n == 2);
    assert(g_ev[7].action == 1 && g_ev[7].n == 1);
    // lost "up": finger down, the "up" message lost, a second down on the same slot -> synthesized release then press;
    // then silence -> idle release
    size_t base = g_ev.size();
    pthread_mutex_unlock(&g_mx);
    send3(1, 500, 100, 0, 0, 0);
    loseMessage();
    send3(1, 600, 120, 0, 0, 0);
    usleep(700000);
    pthread_mutex_lock(&g_mx);
    for (size_t i = base; i < g_ev.size(); ++i) printf("lost-up ev action=%d n=%d\n", g_ev[i].action, g_ev[i].n);
    assert(g_ev.size() >= base + 4);
    assert(g_ev[base].action == 0 && g_ev[base + 1].action == 1 && g_ev[base + 2].action == 0 && g_ev[base + 3].action == 1);
    pthread_mutex_unlock(&g_mx);

    // Each of these is ONE physical tap and must reach the phone as exactly one press and one release.
    int downs = 0, ups = 0;
    printf("repeated down:\n");                   // "down" repeated in consecutive messages
    base = evCount();
    send3(1, 700, 100, 0, 0, 0);
    send3(1, 700, 100, 0, 0, 0);
    send3(1, 702, 100, 0, 0, 0);
    send3(3, 702, 100, 0, 0, 0);
    usleep(100000);
    countTaps(base, &downs, &ups);
    assert(downs == 1 && ups == 1);

    printf("duplicated datagrams:\n");            // every message arrives twice
    base = evCount();
    send3(1, 300, 300, 0, 0, 0); resendLast();
    send3(2, 300, 300, 0, 0, 0); resendLast();
    send3(3, 300, 300, 0, 0, 0); resendLast();
    usleep(100000);
    countTaps(base, &downs, &ups);
    assert(downs == 1 && ups == 1);

    printf("contact missing from one message:\n");
    base = evCount();
    send3(1, 400, 200, 0, 0, 0);
    send3(0, 0, 0, 0, 0, 0);                      // finger not listed: released at once
    send3(2, 400, 200, 0, 0, 0);                  // ...but it is still there: must not press again
    send3(2, 401, 200, 0, 0, 0);
    send3(3, 401, 200, 0, 0, 0);
    usleep(100000);
    countTaps(base, &downs, &ups);
    assert(downs == 1 && ups == 1);

    printf("pause longer than the idle release, then the same touch goes on:\n");
    base = evCount();
    send3(1, 900, 300, 0, 0, 0);
    usleep(700000);                               // idle release
    send3(2, 900, 300, 0, 0, 0);
    send3(2, 905, 300, 0, 0, 0);
    send3(3, 905, 300, 0, 0, 0);
    usleep(100000);
    countTaps(base, &downs, &ups);
    assert(downs == 1 && ups == 1);

    printf("drag with non-touch messages in between (F30 retrofit):\n");
    base = evCount();
    send3(1, 203, 227, 0, 0, 0);
    sendOther(0x5ec0);                            // must not release the finger
    send3(2, 203, 227, 0, 0, 0);
    sendOther(0x5e80); sendOther(0x5e40);
    send3(2, 230, 227, 0, 0, 0);
    sendOther(0x5e80);
    send3(2, 260, 228, 0, 0, 0);
    send3(3, 260, 228, 0, 0, 0);
    sendOther(0x5e40);
    send3(0, 0, 0, 0, 0, 0);                      // after a lift the controller sends a touch message with no contacts
    sendOther(0x5e80);
    usleep(100000);
    countTaps(base, &downs, &ups);
    assert(downs == 1 && ups == 1);
    {
        int drags = 0, lastX = -1;
        pthread_mutex_lock(&g_mx);
        for (size_t i = base; i < g_ev.size(); ++i) if (g_ev[i].action == 2) { ++drags; lastX = g_ev[i].p[0].x; }
        assert(g_ev.back().action == 1);
        pthread_mutex_unlock(&g_mx);
        assert(drags == 2 && lastX == 260);       // the moves reach the phone
    }

    // Shaped like the 2026-12-10 tcpdump capture (tests/fixtures/touch_f30_retrofit_2026-12-10_tap_drag_pinch.txt):
    // non-touch messages between the touch messages, in both the one- and the two-finger phases, and a touch message
    // with no contacts after the last finger lifts.
    printf("pinch with non-touch messages in between (F30 retrofit):\n");
    base = evCount();
    send3(1, 773, 82, 0, 0, 0);
    sendOther(0x5e40);
    send3(2, 773, 82, 0, 0, 0);
    sendOther(0x5e80); sendOther(0x5e40);
    send3(2, 773, 82, 1, 255, 424);               // second finger down
    sendOther(0x5e80);
    send3(2, 770, 91, 2, 256, 418);
    sendOther(0x5e40); sendOther(0x5e80);
    send3(2, 700, 130, 2, 300, 390);
    sendOther(0x5e40);
    send3(2, 621, 171, 3, 344, 361);              // second finger lifts
    sendOther(0x5e80);
    send3(2, 620, 171, 0, 0, 0);
    sendOther(0x5e40);
    send3(3, 620, 171, 0, 0, 0);                  // first finger lifts
    sendOther(0x5e80);
    send3(0, 0, 0, 0, 0, 0);                      // no contacts
    sendOther(0x5e40); sendOther(0x5e80);
    usleep(100000);
    {
        pthread_mutex_lock(&g_mx);
        std::vector<TouchEventOut> ev(g_ev.begin() + base, g_ev.end());
        pthread_mutex_unlock(&g_mx);
        for (size_t i = 0; i < ev.size(); ++i) {
            printf("  ev action=%d idx=%d n=%d", ev[i].action, ev[i].index, ev[i].n);
            for (int j = 0; j < ev[i].n; ++j) printf(" (%d:%d,%d)", ev[i].p[j].id, ev[i].p[j].x, ev[i].p[j].y);
            printf("\n");
        }
        // press, pointer down, two-finger moves, pointer up, release: nothing from the non-touch messages
        assert(ev.size() >= 5);
        assert(ev[0].action == 0 && ev[0].n == 1 && ev[0].p[0].x == 773 && ev[0].p[0].y == 82);
        size_t i = 1;
        while (i < ev.size() && ev[i].action == 2 && ev[i].n == 1) ++i;
        assert(i < ev.size() && ev[i].action == 5 && ev[i].index == 1 && ev[i].n == 2);
        assert(ev[i].p[1].x == 255 && ev[i].p[1].y == 424);
        ++i;
        int moves2 = 0;
        while (i < ev.size() && ev[i].action == 2 && ev[i].n == 2) { ++moves2; ++i; }
        assert(moves2 >= 2);                      // the fingers' moves reach the phone
        assert(i < ev.size() && ev[i].action == 6 && ev[i].index == 1 && ev[i].n == 2);
        assert(ev[i].p[1].x == 344 && ev[i].p[1].y == 361);
        ++i;
        while (i < ev.size() && ev[i].action == 2 && ev[i].n == 1) ++i;
        assert(i == ev.size() - 1 && ev[i].action == 1 && ev[i].n == 1);
        assert(ev[i].p[0].x == 620 && ev[i].p[0].y == 171);
    }
    printf("non-touch messages alone press nothing:\n");
    base = evCount();
    sendOther(0x6000); sendOther(0x5fc0);
    usleep(100000);
    assert(evCount() == base);

    printf("a new touch after a released one still works:\n");
    base = evCount();
    send3(1, 100, 100, 0, 0, 0);
    send3(3, 100, 100, 0, 0, 0);
    usleep(100000);
    countTaps(base, &downs, &ups);
    assert(downs == 1 && ups == 1);

    printf("touch whose down was lost after an idle release: still a tap\n");
    base = evCount();
    send3(1, 200, 100, 0, 0, 0);
    usleep(700000);                               // idle release ("up" lost)
    loseMessage();                                // ...and the next touch's "down" lost too
    send3(2, 250, 150, 0, 0, 0);
    send3(3, 250, 150, 0, 0, 0);
    usleep(100000);
    countTaps(base, &downs, &ups);
    assert(downs == 2 && ups == 2);

    printf("test_touch OK\n");
    {   // a finger whose "up" is lost while non-touch messages keep arriving (F30 retrofit): the idle release fires
        printf("lost up under non-touch traffic:\n");
        const size_t b = evCount();
        send3(1, 300, 200, 0, 0, 0);
        loseMessage();                                // its "up" never arrives
        for (int k = 0; k < 25; ++k) sendOther(0x5ec0u + (unsigned)k);   // ~750 ms of non-touch messages only
        pthread_mutex_lock(&g_mx);
        bool released = false;
        for (size_t k = b; k < g_ev.size(); ++k) if (g_ev[k].action == 1) released = true;
        pthread_mutex_unlock(&g_mx);
        assert(released);
    }

    return 0;
}
