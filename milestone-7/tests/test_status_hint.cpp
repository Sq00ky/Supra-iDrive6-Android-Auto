// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "status_hint.hpp"
#include <stdio.h>
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)
#define SAME(a, b) CHECK(!strcmp((a), (b)))
int main() {
    using namespace nbt;
    const int unknown = -1;
    // hints
    SAME(statusHint(0, 1000, 0, 0, unknown), "-");           // device list not in yet: no advice
    SAME(statusHint(4, 1000, 0, 0, unknown), "-");           // a few refusals are normal
    SAME(statusHint(5, 1000, 0, 0, unknown), "coding");
    // #480: the car refuses the link while the phone has no Bluetooth audio -> say that, not "check the coding".
    SAME(statusHint(5, 1000, 0, 0, 3, kHintWifiOk, 0), "btaudio");
    SAME(statusHint(5, 1000, 0, 0, 3, kHintWifiOk, 2), "coding");       // Bluetooth audio up: coding/re-pair advice
    SAME(statusHint(5, 1000, 0, 0, 3, kHintWifiOk, -1), "coding");      // service list not read yet
    SAME(statusHint(5, 1000, 0, 0, 3, kHintWifiOk, -1), "coding");      // a phone that does not list A2DP
    SAME(statusHint(4, 1000, 0, 0, 3, kHintWifiOk, 0), "-");            // a few refusals are normal
    SAME(statusHint(5, 1000, 990, 100, 3), "coding");        // coding wins over the others
    SAME(statusHint(5, 1000, 0, 0, 0), "coding");
    SAME(statusHint(0, 1000, 990, 0, unknown), "nojoin");
    SAME(statusHint(0, 1000, 1000 - kHintNoJoinS, 0, unknown), "-");   // expired
    SAME(statusHint(0, 1000, 990, 100, 3), "nojoin");
    SAME(statusHint(0, 1000, 0, 1000 - kHintNoBtS, 2), "bt");
    SAME(statusHint(0, 1000, 0, 1000 - kHintNoBtS + 1, 2), "-"); // not long enough
    SAME(statusHint(0, 1000, 0, 0, 3), "-");                 // phone connected, not waiting for the link
    SAME(statusHint(0, 1000, 0, 0, 0), "nophone");           // no phone connected over Bluetooth
    SAME(statusHint(0, 1000, 0, 100, 1), "nophone");         // paired and in range, not connected
    // Wi-Fi: below coding and re-pair, above "connect phone"
    SAME(statusHint(5, 1000, 0, 0, 0, kHintWifiNone), "coding");
    SAME(statusHint(0, 1000, 990, 0, 3, kHintWifiNone), "nojoin");
    SAME(statusHint(0, 1000, 0, 1000 - kHintNoBtS, 2, kHintWifiNoSsid), "bt");
    SAME(statusHint(0, 1000, 0, 0, 0, kHintWifiNone), "nowifi");
    SAME(statusHint(0, 1000, 0, 0, unknown, kHintWifiNone), "nowifi");
    SAME(statusHint(0, 1000, 0, 0, 3, kHintWifiNoSsid), "nossid");
    SAME(statusHint(0, 1000, 0, 0, 0, kHintWifiNoSsid), "nossid");
    SAME(statusHint(0, 1000, 0, 0, 0, kHintWifiOk), "nophone");
    // connecting
    SAME(connectingHint(1000, 0), "-");
    SAME(connectingHint(1000, 990), "nojoin");
    SAME(connectingHint(1000, 1000 - kHintNoJoinS), "-");
    // texts
    CHECK(waitingKind(true, "wfd", "nophone", true, true) == kWaitUsb);
    CHECK(waitingKind(false, "wfd", "coding", true, true) == kWaitCoding);
    CHECK(waitingKind(false, "cp", "nojoin", true, true) == kWaitNoJoin);
    CHECK(waitingKind(false, "cp", "bt", true, true) == kWaitNoBt);
    CHECK(waitingKind(false, "cp", "nophone", true, true) == kWaitNoPhone);   // not "Waiting: CarPlay Wi-Fi"
    CHECK(waitingKind(false, "cp", "nowifi", true, true) == kWaitNoWifi);
    CHECK(waitingKind(false, "wfd", "btaudio", true, true) == kWaitBtAudio);
    CHECK(waitingKind(true, "wfd", "btaudio", true, true) == kWaitUsb);         // USB-only setting still wins
    CHECK(waitingKind(false, "wfd", "nossid", false, true) == kWaitNoSsid);
    CHECK(waitingKind(true, "wfd", "nossid", false, true) == kWaitUsb);      // USB-only setting still wins
    CHECK(waitingKind(false, "wfd", "-", true, true) == kWaitWfdNet);
    CHECK(waitingKind(false, "cp", "-", true, false) == kWaitCarplay);
    CHECK(waitingKind(false, "", "", true, false) == kWaitCarplay);     // older daemon: old chain
    CHECK(waitingKind(false, "", "", false, true) == kWaitEnableWfd);
    CHECK(waitingKind(false, "-", "-", false, false) == kWaitUsbOnly);
    printf("test_status_hint: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
