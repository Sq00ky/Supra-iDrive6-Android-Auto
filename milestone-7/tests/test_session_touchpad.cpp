// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for the touchpad path in aa_session: postTouchpadEvent() to the InputEventIndication on channel 7, with the
// stub cryptor (frames go out as they are), next to the touchscreen and the knob on the same channel.
#include "stub_cryptor.hpp"
#include "aa_session.cpp"
#include <assert.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace nbt;

static uint32_t testNowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

static bool readAll(int fd, uint8_t* p, size_t n, int timeoutMs) {
    size_t got = 0;
    const uint32_t start = testNowMs();
    while (got < n) {
        const int left = timeoutMs - (int)(testNowMs() - start);
        if (left <= 0) return false;
        struct pollfd pf;
        pf.fd = fd;
        pf.events = POLLIN;
        pf.revents = 0;
        if (poll(&pf, 1, left) <= 0) return false;
        ssize_t r = read(fd, p + got, n - got);
        if (r <= 0) return false;
        got += (size_t)r;
    }
    return true;
}

static bool readFrame(int fd, int timeoutMs, uint8_t& channel, std::vector<uint8_t>& payload) {
    uint8_t h[4];
    if (!readAll(fd, h, 4, timeoutMs)) return false;
    channel = h[0];
    payload.resize((size_t)((h[2] << 8) | h[3]));
    return payload.empty() || readAll(fd, &payload[0], payload.size(), timeoutMs);
}

// The next InputEventIndication on channel 7, other frames skipped. False on a timeout.
static bool nextInput(int fd, int timeoutMs, std::vector<uint8_t>& p) {
    const uint32_t start = testNowMs();
    for (;;) {
        const int left = timeoutMs - (int)(testNowMs() - start);
        if (left <= 0) return false;
        uint8_t ch = 0;
        if (!readFrame(fd, left, ch, p)) return false;
        if (ch == 7 && p.size() >= 2 && p[0] == 0x80 && p[1] == 0x01) return true;
    }
}

static void bindInput(int fd) {
    const uint8_t frame[] = { 0x07, 0x03, 0x00, 0x02, 0x80, 0x02 };   // BindingRequest, no keycodes
    assert(write(fd, frame, sizeof(frame)) == (ssize_t)sizeof(frame));
    const uint32_t start = testNowMs();
    for (;;) {
        assert((int)(testNowMs() - start) < 2000);
        uint8_t ch = 0;
        std::vector<uint8_t> p;
        assert(readFrame(fd, 2000, ch, p));
        if (ch == 7 && p.size() == 4 && p[0] == 0x80 && p[1] == 0x03) return;
    }
}

static TouchEventOut padEvent(int action, int x, int y) {
    TouchEventOut e;
    e.n = 1;
    e.p[0].id = 0;
    e.p[0].x = x;
    e.p[0].y = y;
    e.action = action;
    e.index = 0;
    return e;
}

// The InputEventIndication's field number after the timestamp, and its body: 7 for the touchpad, 3 for the screen.
static unsigned touchField(const std::vector<uint8_t>& p, std::vector<uint8_t>& body) {
    size_t i = 2;
    assert(p[i++] == 0x08);
    while (p[i] & 0x80) ++i;   // timestamp varint
    ++i;
    const unsigned key = p[i++];
    assert((key & 7) == 2);
    const size_t len = p[i++];
    assert(len < 0x80 && i + len == p.size());
    body.assign(p.begin() + i, p.end());
    return key >> 3;
}

int main() {
    signal(SIGPIPE, SIG_IGN);
    AASession* s = new AASession();
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    assert(s->start(sv[0]));
    uint8_t ch = 0xFF;
    std::vector<uint8_t> p;
    assert(readFrame(sv[1], 2000, ch, p) && ch == 0);   // the VersionRequest

    // Before the phone binds the input channel nothing is sent.
    s->postTouchpadEvent(padEvent(0, 10, 20));
    assert(!nextInput(sv[1], 300, p));

    bindInput(sv[1]);
    s->postTouchpadEvent(padEvent(0, 239, 0));
    assert(nextInput(sv[1], 2000, p));
    std::vector<uint8_t> body;
    assert(touchField(p, body) == 7);
    const uint8_t press[] = { 0x0a, 0x07, 0x08, 0xef, 0x01, 0x10, 0x00, 0x18, 0x00, 0x10, 0x00, 0x18, 0x00 };
    assert(body.size() == sizeof(press) && memcmp(&body[0], press, sizeof(press)) == 0);

    // Press, two drags and a release, in order; drags may be merged, the press and release never are.
    s->postTouchpadEvent(padEvent(0, 5, 6));
    s->postTouchpadEvent(padEvent(2, 7, 8));
    s->postTouchpadEvent(padEvent(2, 9, 10));
    s->postTouchpadEvent(padEvent(1, 9, 10));
    std::vector<int> actions;
    while (actions.empty() || actions.back() != 1) {
        assert(nextInput(sv[1], 2000, p));
        assert(touchField(p, body) == 7);
        actions.push_back(body[body.size() - 1]);
    }
    assert(actions.front() == 0 && actions.back() == 1 && actions.size() >= 3 && actions.size() <= 4);

    // The touchscreen keeps its own field.
    TouchEventOut screen = padEvent(0, 100, 200);
    s->postTouchEvent(screen);
    assert(nextInput(sv[1], 2000, p));
    assert(touchField(p, body) == 3);

    s->stop();
    close(sv[1]);
    delete s;
    puts("test_session_touchpad OK");
    return 0;
}
