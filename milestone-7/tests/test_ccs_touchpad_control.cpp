// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// CcsTouchpad on the fake DsiClient: C41 around a visit to Android Auto, recorded frames to the sink, and a finger never
// left pressed on the phone.
#include "car/ccs_touchpad_control.hpp"
#include "most_fixture.hpp"
#include "touchpad_fixture.hpp"
#include <assert.h>
#include <stdio.h>
#include <time.h>

using namespace nbt::most;
using nbt::TouchEventOut;
using nbt::car::CcsTouchpad;
using nbt::car::TouchpadStroke;

static std::vector<TouchEventOut> g_events;
static void sink(const TouchEventOut& e, void* user) {
    assert(user == &g_events);
    g_events.push_back(e);
}

static uint32_t now() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

static void padFrame(uint16_t fkt, const std::vector<uint8_t>& data, uint16_t src = 0x5000) {
    Msg m;
    m.txType = 0; m.varTag = 2; m.varVal = 0; m.dst = 0x2022; m.src = src;
    m.fblock = 0xE5; m.inst = 0x01; m.fkt = fkt; m.opType = kOpStatus; m.hdrTag = 0;
    m.data = data;
    const std::vector<uint8_t> f = buildMessage(m);
    fake_dsi::data(kInfoMessage, &f[0], (uint32_t)f.size());
}

template <size_t N> static std::vector<uint8_t> bytes(const uint8_t (&p)[N]) { return std::vector<uint8_t>(p, p + N); }

// C41 messages sent so far, and the last one's mode byte (0x0F on, 0 release).
static size_t c41Sent(uint8_t* lastMode = NULL) {
    size_t n = 0;
    for (size_t i = 0; i < fake_dsi::calls.size(); ++i) {
        const fake_dsi::Call& c = fake_dsi::calls[i];
        View v;
        if (c.kind == fake_dsi::Call::kRequest && c.id == kReqProcessMessage &&
            parseView(&c.payload[4], c.payload.size() - 4, v) && v.fkt == 0xC41 && v.dst == 0x5000) {
            ++n;
            if (lastMode) *lastMode = v.data[1];
        }
    }
    return n;
}

static bool balanced(unsigned* presses) {
    bool down = false;
    *presses = 0;
    for (size_t i = 0; i < g_events.size(); ++i) {
        const int a = g_events[i].action;
        if (a == TouchpadStroke::kPress) { if (down) return false; down = true; ++*presses; }
        else if (!down) return false;
        else if (a == TouchpadStroke::kRelease) down = false;
    }
    return !down;
}

static const uint8_t kBegin[] = { 0x01, 0x01, 0x98, 0x07, 0x68, 0x00, 0x01, 0x01, 0xa0, 0x07, 0x70, 0x00, 0x00 };
static const uint8_t kHeld[] = { 0x02, 0x01, 0xa0, 0x07, 0x60, 0x00, 0x00, 0x01, 0xa0, 0x07, 0x60, 0x00, 0x00 };
static const uint8_t kResult[] = { 0x06, 0x00, 0x55, 0x00, 0x20, 0x01, 0x52, 0x00, 0x2d, 0x09 };

static void start(Client& c, CcsTouchpad& pad) {
    fake_dsi::reset();
    g_events.clear();
    assert(pad.attach(c, &sink, &g_events));
    most_fixture::startClient(c);
}

static void testReplay() {
    Client c;
    CcsTouchpad pad;
    start(c, pad);
    padFrame(0xC44, bytes(kBegin));   // before Android Auto: not ours
    assert(g_events.empty());

    uint8_t mode = 0;
    pad.step(true, now());
    assert(c41Sent(&mode) == 1 && mode == 0x0F);
    const std::vector<touchpad_fixture::Session> s = touchpad_fixture::load();
    for (size_t i = 0; i < s[1].size(); ++i) padFrame(s[1][i].fkt, s[1][i].data);
    pad.step(false, now());
    assert(c41Sent(&mode) == 2 && mode == 0);
    unsigned presses = 0;
    assert(balanced(&presses) && presses == 8);

    const size_t n = g_events.size();
    padFrame(0xC44, bytes(kBegin));   // released: not ours any more
    assert(g_events.size() == n);
}

static void testRelease() {
    Client c;
    CcsTouchpad pad;
    start(c, pad);
    pad.step(true, now());

    padFrame(0xC44, bytes(kBegin));
    assert(g_events.size() == 1 && g_events[0].action == TouchpadStroke::kPress);
    padFrame(0xC45, bytes(kResult));   // lift
    assert(g_events.size() == 2 && g_events[1].action == TouchpadStroke::kRelease);
    padFrame(0xC44, bytes(kHeld), 0x2021);   // not from the controller
    assert(g_events.size() == 2);

    g_events.clear();
    padFrame(0xC44, bytes(kHeld));
    pad.step(true, now() + 1000);
    assert(g_events.size() == 1);
    pad.step(true, now() + TouchpadStroke::kSilenceMs + 100);
    assert(g_events.size() == 2 && g_events[1].action == TouchpadStroke::kRelease);

    // Leaving Android Auto with a finger down: released, then C41 release.
    g_events.clear();
    padFrame(0xC44, bytes(kBegin));
    pad.step(false, now());
    assert(g_events.size() == 2 && g_events[1].action == TouchpadStroke::kRelease);
    assert(c41Sent() == 2);

    // Back: a new C41; the daemon stopping releases as well.
    g_events.clear();
    pad.step(true, now());
    padFrame(0xC44, bytes(kHeld));
    pad.stop();
    assert(g_events.size() == 2 && g_events[1].action == TouchpadStroke::kRelease);
    assert(c41Sent() == 4);
}

static void testNoSink() {
    fake_dsi::reset();
    Client c;
    CcsTouchpad pad;
    assert(!pad.attach(c, NULL, NULL));
    pad.step(true, now());   // not attached: nothing sent
    assert(c41Sent() == 0);
}

int main() {
    testReplay();
    testRelease();
    testNoSink();
    puts("test_ccs_touchpad_control OK");
    return 0;
}
