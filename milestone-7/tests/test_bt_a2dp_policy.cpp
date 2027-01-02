// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host tests for BtA2dpPolicy (bt-drop-a2dp / NBT_BT_DROP_A2DP, Issues #277 + #480),
// MOST FBlock 0x54 BTDDisconnectAs / BTDConnectAs framing, and btDropA2dpSetting precedence.
#include "bt_a2dp_policy.hpp"
#include "bt_most_a2dp.hpp"
#include "nbt_env.hpp"
#include <stdio.h>
#include <string.h>
#include <string>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main() {
    using nbt::BtA2dpPolicy;
    const std::string kPhone = "AA:BB:CC:DD:EE:FF";

    // 1. Default off, and hard-gated to Native Audio (browser) mode.
    {
        BtA2dpPolicy p;
        std::string addr;
        CHECK(!p.enabled());
        p.onSessionStarted(10);
        CHECK(p.tick(20, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);

        // Opt-in set, but BT audio mode (nativeAudio == false): MUST stay disabled.
        p.configure(true, false, 3);
        CHECK(!p.enabled());
        p.onSessionStarted(10);
        CHECK(p.tick(20, kPhone, 3, 3, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_NONE);
    }

    // 2. Default settleDelaySec = 0: disconnects immediately on the first tick once AA starts (before autoplay).
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true);
        CHECK(p.enabled() && p.state() == BtA2dpPolicy::IDLE);
        p.onSessionStarted(100);
        CHECK(p.state() == BtA2dpPolicy::ARMED);
        CHECK(p.tick(100, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(addr == kPhone && p.state() == BtA2dpPolicy::DISCONNECT_SENT);
        CHECK(p.onDisconnectResponse(0, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.state() == BtA2dpPolicy::DROPPED);
        addr.clear();
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_RECONNECT);
        CHECK(addr == kPhone && p.state() == BtA2dpPolicy::RECONNECT_SENT);
        p.onConnectResponse(0);
        CHECK(p.state() == BtA2dpPolicy::IDLE);
    }

    // 2b. Explicit non-zero settle delay across two consecutive sessions: single attempt/session, reconnect on end.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        CHECK(p.enabled() && p.state() == BtA2dpPolicy::IDLE);

        p.onSessionStarted(100);
        CHECK(p.state() == BtA2dpPolicy::ARMED);
        CHECK(p.tick(100, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.tick(102, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.tick(103, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(addr == kPhone);
        CHECK(p.state() == BtA2dpPolicy::DISCONNECT_SENT && p.inFlight() && p.a2dpDroppedByUs());

        // No duplicate disconnect while in flight or after dropped.
        CHECK(p.tick(104, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.onDisconnectResponse(0, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.state() == BtA2dpPolicy::DROPPED && !p.inFlight() && p.a2dpDroppedByUs());
        CHECK(p.tick(200, kPhone, 3, 3, &addr) == BtA2dpPolicy::ACTION_NONE);

        // Session ends -> reconnect A2DP for wireless AA reconnect (#480).
        addr.clear();
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_RECONNECT);
        CHECK(addr == kPhone && p.state() == BtA2dpPolicy::RECONNECT_SENT && p.inFlight() && p.a2dpDroppedByUs());
        p.onConnectResponse(0);
        CHECK(p.state() == BtA2dpPolicy::IDLE && !p.inFlight() && !p.a2dpDroppedByUs());

        // Second session works again cleanly.
        p.onSessionStarted(300);
        CHECK(p.tick(303, kPhone, 2, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(p.onDisconnectResponse(0, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.state() == BtA2dpPolicy::DROPPED);
    }

    // 3. Waits for phone BT address & ACL connection >= 2.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.tick(15, "", 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.tick(15, kPhone, 1, -1, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.state() == BtA2dpPolicy::ARMED);
        CHECK(p.tick(16, kPhone, 2, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(addr == kPhone);
    }

    // 4. A2DP already disconnected (state == 0): do not disconnect and do not reconnect on end.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.tick(13, kPhone, 3, 0, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.state() == BtA2dpPolicy::IDLE);
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_NONE);
    }

    // 5. Short session ends before settle delay: never disconnects, never reconnects.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.tick(12, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.state() == BtA2dpPolicy::IDLE);
        CHECK(p.tick(20, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);
    }

    // 6. Session ends while ServiceDisconnect is in flight -> immediately reconnect once disconnect confirms OK.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.tick(13, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_NONE);
        addr.clear();
        CHECK(p.onDisconnectResponse(0, &addr) == BtA2dpPolicy::ACTION_RECONNECT);
        CHECK(addr == kPhone && p.state() == BtA2dpPolicy::RECONNECT_SENT);
        p.onConnectResponse(0);
        CHECK(p.state() == BtA2dpPolicy::IDLE);
    }

    // 7. Session ends while ServiceDisconnect is in flight, but disconnect failed -> no bogus reconnect.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.tick(13, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(p.onDisconnectResponse(3, &addr) == BtA2dpPolicy::ACTION_NONE); // STATE / NO_CONNECTION
        CHECK(p.state() == BtA2dpPolicy::IDLE && p.enabled());
    }

    // 8. Transient disconnect error: does not retry in same session, works on next session.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.tick(13, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(p.onDisconnectResponse(2, &addr) == BtA2dpPolicy::ACTION_NONE); // BUSY
        CHECK(p.state() == BtA2dpPolicy::IDLE && p.enabled());
        CHECK(p.tick(20, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE); // max 1 attempt per session
        CHECK(p.onSessionEnded(&addr) == BtA2dpPolicy::ACTION_NONE);

        p.onSessionStarted(50);
        CHECK(p.tick(53, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
    }

    // 9. INVALID_PARAM or stub/server rejection permanently disables policy for the run.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.tick(13, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(p.onDisconnectResponse(BtA2dpPolicy::kGapErrInvalidParam, &addr) == BtA2dpPolicy::ACTION_NONE);
        CHECK(!p.enabled() && p.state() == BtA2dpPolicy::DISABLED);
        p.onSessionStarted(50);
        CHECK(p.tick(60, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_NONE);

        BtA2dpPolicy p2;
        p2.configure(true, true, 3);
        p2.onSessionStarted(10);
        CHECK(p2.tick(13, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        p2.onRejected();
        CHECK(!p2.enabled() && p2.state() == BtA2dpPolicy::DISABLED);
    }

    // 10. Clean daemon shutdown restores A2DP if dropped (or disconnect in flight), no-op if idle/armed.
    {
        BtA2dpPolicy p;
        std::string addr;
        p.configure(true, true, 3);
        p.onSessionStarted(10);
        CHECK(p.onShutdown(&addr) == BtA2dpPolicy::ACTION_NONE);

        p.onSessionStarted(20);
        CHECK(p.tick(23, kPhone, 3, -1, &addr) == BtA2dpPolicy::ACTION_DISCONNECT);
        CHECK(p.onDisconnectResponse(0, &addr) == BtA2dpPolicy::ACTION_NONE);
        addr.clear();
        CHECK(p.onShutdown(&addr) == BtA2dpPolicy::ACTION_RECONNECT);
        CHECK(addr == kPhone);
    }

    // 11. Flag file & env override precedence: default off, flag file turns on, NBT_BT_DROP_A2DP=0/1 always wins.
    {
        CHECK(!nbt::btDropA2dpSetting(-1, false));
        CHECK( nbt::btDropA2dpSetting(-1, true));
        CHECK(!nbt::btDropA2dpSetting(0,  false));
        CHECK(!nbt::btDropA2dpSetting(0,  true));
        CHECK( nbt::btDropA2dpSetting(1,  false));
        CHECK( nbt::btDropA2dpSetting(1,  true));
    }

    // 12. MOST FBlock 0x54 BTDDisconnectAs / BTDConnectAs framing (matches live F20 NBTevo_S19322I capture).
    {
        uint8_t mac[6];
        CHECK(nbt::btParseMacBytes("B8:F4:A4:D6:06:AE", mac));
        CHECK(mac[0] == 0xb8 && mac[1] == 0xf4 && mac[2] == 0xa4 && mac[3] == 0xd6 && mac[4] == 0x06 && mac[5] == 0xae);
        CHECK(nbt::btParseMacBytes("b8-f4-a4-d6-06-ae", mac));
        CHECK(!nbt::btParseMacBytes("B8:F4:A4:D6:06", mac));
        CHECK(!nbt::btParseMacBytes("ZZ:F4:A4:D6:06:AE", mac));

        nbt::most::Msg d = nbt::buildBtMostA2dpCmd(0x2033, nbt::kBtMostFktDisconnectAs, 0x0100, 1, mac);
        CHECK(d.dst == 0x2033 && d.fblock == 0x54 && d.inst == 0x00 && d.fkt == 0x0c12);
        CHECK(d.opType == nbt::most::kOpStartResultAck && d.varTag == 1 && d.txType == 0);
        const uint8_t wantDisc[9] = { 0x01, 0x00, 0xb8, 0xf4, 0xa4, 0xd6, 0x06, 0xae, 0x03 };
        CHECK(d.data.size() == 9 && memcmp(&d.data[0], wantDisc, 9) == 0);

        nbt::most::Msg c = nbt::buildBtMostA2dpCmd(0x2033, nbt::kBtMostFktConnectAs, 0x0101, 2, mac);
        CHECK(c.fkt == 0x0c11 && c.data.size() == 9 && c.data[0] == 0x01 && c.data[1] == 0x01 && c.data[8] == 0x03);

        // Live F20 ResultAck: 01 00 b8 f4 a4 d6 06 ae 00
        const uint8_t okAck[9] = { 0x01, 0x00, 0xb8, 0xf4, 0xa4, 0xd6, 0x06, 0xae, 0x00 };
        uint16_t h = 0; uint8_t e = 99;
        CHECK(nbt::parseBtMostA2dpResultAck(okAck, sizeof(okAck), &h, &e));
        CHECK(h == 0x0100 && e == 0x00);
        CHECK(!nbt::parseBtMostA2dpResultAck(okAck, 8, &h, &e));

        const uint8_t errAck[3] = { 0x01, 0x02, 0x41 };
        CHECK(nbt::parseBtMostA2dpErrorAck(errAck, sizeof(errAck), &h, &e));
        CHECK(h == 0x0102 && e == 0x41);
        CHECK(!nbt::parseBtMostA2dpErrorAck(errAck, 2, &h, &e));
    }

    printf("test_bt_a2dp_policy: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
