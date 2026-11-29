// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The Bluetooth channel (15) answers the phone's BluetoothPairingRequest (issue #385). Android Auto carries call audio
// only over Bluetooth HFP, so this answer is what makes the phone connect HFP to the car instead of keeping the call
// on the handset. Built with stub_cryptor.hpp (tests/Makefile): frames are plain text, so no TLS handshake is needed.
#include "aa_session.hpp"
#include <assert.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
using namespace nbt;

static void readN(int fd, uint8_t* out, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, out + got, n - got);
        assert(r > 0);
        got += (size_t)r;
    }
}

int main() {
    alarm(20);
    signal(SIGPIPE, SIG_IGN);
    int sv[2];
    assert(socketpair(AF_UNIX, SOCK_STREAM, 0, sv) == 0);
    AASession session;
    assert(session.start(sv[0]));
    const int phone = sv[1];
    uint8_t version[12];
    readN(phone, version, sizeof(version));          // VersionRequest, unencrypted
    const uint8_t hello[6] = { 0, 0x0B, 0, 2, 0x7F, 0x7F };   // an established session
    assert(write(phone, hello, sizeof(hello)) == (ssize_t)sizeof(hello));

    // BluetoothPairingRequest as the phone sends it: ch 15, id 0x8001, {1: phone address, 2: pairing method 2}.
    const char* const addr = "11:22:33:44:55:66";
    const uint8_t body[] = {
        0x80, 0x01,
        0x0A, 17, '1', '1', ':', '2', '2', ':', '3', '3', ':', '4', '4', ':', '5', '5', ':', '6', '6',
        0x10, 0x02
    };
    const size_t n = sizeof(body);
    const uint8_t head[4] = { 15, 0x03, 0, (uint8_t)n };
    assert(write(phone, head, sizeof(head)) == (ssize_t)sizeof(head));
    assert(write(phone, body, n) == (ssize_t)n);
    (void)addr;

    // The answer: ch 15, id 0x8002, {1: status OK = 0, 2: already_paired = true}. Same channel flag (0x0B) as every
    // other message this session sends; the fields are what makes the phone skip pairing and connect HFP.
    uint8_t got[4 + 6];
    readN(phone, got, sizeof(got));
    const uint8_t want[4 + 6] = { 15, 0x0B, 0, 6, 0x80, 0x02, 0x08, 0x00, 0x10, 0x01 };
    assert(memcmp(got, want, sizeof(want)) == 0);

    session.stop();
    close(phone);
    printf("test_bt_pairing OK (BluetoothPairingRequest answered with already_paired=1)\n");
    return 0;
}
