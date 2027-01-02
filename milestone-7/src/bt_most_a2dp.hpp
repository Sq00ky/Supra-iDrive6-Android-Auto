// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// MOST FBlock 0x54 (Bluetooth) frame helpers for NBT_BT_DROP_A2DP=1 (Issues #277 + #480).
// Verified against BMW NBT Evo Connectivity binary (FBlock 0x54 dispatch table @0x8059d0, whichService table
// @0x2b7e64) and live F20 NBTevo_S19322I MOST captures (2027-01-01):
//   Registry entry: key 0x5400 (FBlock 0x54, Inst 0x00), e.g. dst 0x2033 on F20
//   BTDDisconnectAs: FktID 0x0C12, OpType StartResultAck (0x06), 9 bytes: [handle_hi, handle_lo, mac[0..5], 0x03]
//   BTDConnectAs:    FktID 0x0C11, OpType StartResultAck (0x06), 9 bytes: [handle_hi, handle_lo, mac[0..5], 0x03]
//   ResultAck (0x0D): 9 bytes: [handle_hi, handle_lo, mac[0..5], err] (err 0x00 = OK)
// Going through Connectivity's MOST interface (rather than low-level BSS_GAP::ServiceDisconnect) sets
// InitiatedByMost=1 -> UserInitiatedDisconnect=1 so Connectivity does not auto-reconnect A2DP_SOURCE 800 ms later,
// while leaving the persisted iDrive Audio checkbox untouched (no FktID 0x0C13 BTDCustomerSelection sent).
//
// Pure C++98, host-tested (tests/test_bt_a2dp_policy.cpp).
#ifndef NBT_BT_MOST_A2DP_HPP
#define NBT_BT_MOST_A2DP_HPP

#include "most/ids.hpp"
#include "most/msg.hpp"
#include <stdint.h>
#include <stddef.h>
#include <string>

namespace nbt {

static const uint8_t  kBtMostFBlock          = 0x54;
static const uint8_t  kBtMostInst            = 0x00;
static const uint16_t kBtMostRegKey          = 0x5400; // (0x54 << 8) | 0x00
static const uint16_t kBtMostFktConnectAs    = 0x0c11; // BTDConnectAs
static const uint16_t kBtMostFktDisconnectAs = 0x0c12; // BTDDisconnectAs
static const uint8_t  kBtMostSvcA2dp         = 0x03;   // A2DP (Connectivity @0x2b7e64 / @0x28ce80)

inline int btHexNibble(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

// Parse "AA:BB:CC:DD:EE:FF" (or "AA-BB-CC-DD-EE-FF") into 6 raw bytes.
inline bool btParseMacBytes(const std::string& s, uint8_t out[6]) {
    if (s.size() != 17) return false;
    for (int i = 0; i < 6; ++i) {
        int hi = btHexNibble(s[i * 3]);
        int lo = btHexNibble(s[i * 3 + 1]);
        if (hi < 0 || lo < 0) return false;
        if (i < 5 && s[i * 3 + 2] != ':' && s[i * 3 + 2] != '-') return false;
        out[i] = (uint8_t)((hi << 4) | lo);
    }
    return true;
}

// Build a MOST FBlock 0x54 BTDDisconnectAs (0x0C12) or BTDConnectAs (0x0C11) StartResultAck command for A2DP (0x03).
inline most::Msg buildBtMostA2dpCmd(uint16_t dst, uint16_t fkt, uint16_t senderHandle, uint32_t hdrTag,
                                    const uint8_t mac[6]) {
    most::Msg m;
    m.txType = 0;
    m.varTag = 1;
    m.varVal = 0;
    m.dst = dst;
    m.src = 0; // filled by most::Client::send() with selfAddress()
    m.fblock = kBtMostFBlock;
    m.inst = kBtMostInst;
    m.fkt = fkt;
    m.opType = most::kOpStartResultAck;
    m.hdrTag = hdrTag;
    m.data.resize(9);
    m.data[0] = (uint8_t)((senderHandle >> 8) & 0xff);
    m.data[1] = (uint8_t)(senderHandle & 0xff);
    for (int i = 0; i < 6; ++i) m.data[2 + i] = mac[i];
    m.data[8] = kBtMostSvcA2dp;
    return m;
}

// Parse ResultAck (0x0D) from FBlock 0x54 FktID 0x0C11 / 0x0C12: [handle_hi, handle_lo, mac[0..5], err].
inline bool parseBtMostA2dpResultAck(const uint8_t* data, size_t len, uint16_t* outHandle, uint8_t* outErr) {
    if (!data || len < 9) return false;
    if (outHandle) *outHandle = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
    if (outErr) *outErr = data[8];
    return true;
}

// Parse ErrorAck (0x09) from FBlock 0x54 FktID 0x0C11 / 0x0C12: [handle_hi, handle_lo, errCode...].
inline bool parseBtMostA2dpErrorAck(const uint8_t* data, size_t len, uint16_t* outHandle, uint8_t* outErr) {
    if (!data || len < 3) return false;
    if (outHandle) *outHandle = (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
    if (outErr) *outErr = data[2];
    return true;
}

} // namespace nbt

#endif // NBT_BT_MOST_A2DP_HPP
