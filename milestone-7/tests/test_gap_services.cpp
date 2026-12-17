// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// The phone's service list (0x8000002d) as the car reports it, and the one question we ask it: is the phone's
// Bluetooth audio (A2DP_SOURCE) connected? That decides whether a refused Android Auto link is the phone's Audio
// setting or a coding problem (#480).
#include "gap_parse.hpp"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

namespace {
void putU32(std::vector<uint8_t>& v, uint32_t x) {
    v.push_back((uint8_t)(x & 0xff));
    v.push_back((uint8_t)((x >> 8) & 0xff));
    v.push_back((uint8_t)((x >> 16) & 0xff));
    v.push_back((uint8_t)((x >> 24) & 0xff));
}
void putStr(std::vector<uint8_t>& v, const char* s) {
    uint32_t n = (uint32_t)strlen(s) + 1;          // the length includes the NUL
    putU32(v, n);
    for (uint32_t i = 0; i < n; ++i) v.push_back((uint8_t)s[i]);
    while (v.size() % 4) v.push_back(0);
}
// The #480 log's own list (v1.9.131, G01 Q18491I, S24+), shortened to the profiles that matter here.
std::vector<uint8_t> serviceList(uint32_t a2dpState, bool withA2dp) {
    const char* svc[] = { "GATT", "GAP", "A2DP_SOURCE", "AVRCP", "HSPGW", "HFPGW", "SPP" };
    const uint32_t st[] = { 0, 0, a2dpState, 0, 0, 1, 0 };
    std::vector<uint8_t> v;
    putU32(v, 0);                                  // response error
    putStr(v, "XX:XX:XX:XX:61:07");
    putU32(v, withA2dp ? 7u : 6u);
    for (int i = 0; i < 7; ++i) if (withA2dp || i != 2) putStr(v, svc[i]);
    putU32(v, withA2dp ? 7u : 6u);
    for (int i = 0; i < 7; ++i) if (withA2dp || i != 2) putU32(v, st[i]);
    putU32(v, 0);                                  // profiles
    putU32(v, 0);                                  // versions
    return v;
}
}  // namespace

int main() {
    nbt::GapServiceList L;
    uint32_t err = 99;

    // Bluetooth audio off, as in the #480 log: A2DP_SOURCE(0), HFPGW(1), the phone is there for calls only.
    std::vector<uint8_t> off = serviceList(0, true);
    CHECK(nbt::gapParseServiceList(&off[0], (uint32_t)off.size(), true, L, &err));
    CHECK(err == 0);
    CHECK(nbt::gapServiceState(L, "A2DP_SOURCE") == 0);
    CHECK(nbt::gapServiceState(L, "HFPGW") == 1);
    CHECK(nbt::gapServiceState(L, "SPP") == 0);
    CHECK(nbt::gapServiceState(L, "AVRCP") == 0);
    CHECK(nbt::gapServiceState(L, "NOPE") == -1);          // not listed: -1, not 0
    CHECK(L.services.size() == 7 && L.states.size() == 7);

    // Bluetooth audio connected (2 = CONNECTED): the same question must say so, or a working car reads as refused.
    std::vector<uint8_t> on = serviceList(2, true);
    CHECK(nbt::gapParseServiceList(&on[0], (uint32_t)on.size(), true, L, &err));
    CHECK(nbt::gapServiceState(L, "A2DP_SOURCE") == 2);

    // A phone that does not list A2DP at all (older Android, or the profile hidden): -1, never 0.
    std::vector<uint8_t> none = serviceList(0, false);
    CHECK(nbt::gapParseServiceList(&none[0], (uint32_t)none.size(), true, L, &err));
    CHECK(nbt::gapServiceState(L, "A2DP_SOURCE") == -1);

    // States shorter than the service list (the car truncates): a listed service reads as 0, not as absent.
    std::vector<uint8_t> trunc;
    putU32(trunc, 0);
    putStr(trunc, "addr");
    putU32(trunc, 2);
    putStr(trunc, "A2DP_SOURCE");
    putStr(trunc, "HFPGW");
    putU32(trunc, 0);
    putU32(trunc, 0);
    putU32(trunc, 0);
    CHECK(nbt::gapParseServiceList(&trunc[0], (uint32_t)trunc.size(), true, L, &err));
    CHECK(nbt::gapServiceState(L, "HFPGW") == 0);

    printf("test_gap_services: %s\n", fails ? "FAILED" : "all passed");
    return fails ? 1 : 0;
}
