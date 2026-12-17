// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include <stdint.h>

namespace nbt {
namespace kombinav {

// Callers have already read a complete 16-byte SOME/IP header.
inline bool isServerCookie(const uint8_t* header) {
    return header[0] == 0xff && header[1] == 0xff && header[2] == 0x80 && header[3] == 0;
}

inline bool matchesGuidanceRequest(const uint8_t* header, unsigned method,
                                   unsigned client, unsigned session) {
    return header[0] == 0xb0 && header[1] == 0x06 &&
           unsigned(header[2] << 8 | header[3]) == method &&
           unsigned(header[8] << 8 | header[9]) == client &&
           unsigned(header[10] << 8 | header[11]) == session;
}

inline bool guidanceReplyOk(const uint8_t* header) {
    return header[14] == 0x80 && header[15] == 0;
}

} // namespace kombinav
} // namespace nbt
