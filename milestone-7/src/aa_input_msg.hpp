// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AA_INPUT_MSG_HPP
#define AA_INPUT_MSG_HPP

// Android Auto InputEventIndication (0x8001, input channel 7) with a touch event. Pure: tests/test_aa_input_msg.cpp.

#include "aa_proto.hpp"
#include "touch_types.hpp"

#include <stdint.h>
#include <vector>

namespace nbt {

// The InputEventIndication field the TouchEvent goes in.
enum TouchSurface { kTouchScreenField = 3, kTouchPadField = 7 };

//   {1: timestamp(us), 3|7: TouchEvent{1 (repeated): Pointer{1: x, 2: y, 3: pointer_id}, 2: action_index, 3: action}}
inline std::vector<uint8_t> aaTouchInput(const TouchEventOut& ev, uint64_t timestampUs, TouchSurface surface) {
    std::vector<uint8_t> te;
    for (int i = 0; i < ev.n; ++i) {
        std::vector<uint8_t> ptr;
        ptr.push_back(0x08); proto::putVarint(ptr, (uint32_t)ev.p[i].x);
        ptr.push_back(0x10); proto::putVarint(ptr, (uint32_t)ev.p[i].y);
        ptr.push_back(0x18); proto::putVarint(ptr, (uint32_t)ev.p[i].id);
        te.push_back(0x0A); proto::putVarint(te, ptr.size());
        te.insert(te.end(), ptr.begin(), ptr.end());
    }
    te.push_back(0x10); proto::putVarint(te, (uint32_t)ev.index);    // action_index
    te.push_back(0x18); proto::putVarint(te, (uint32_t)ev.action);
    std::vector<uint8_t> msg;
    msg.push_back(0x80); msg.push_back(0x01);          // InputEventIndication
    msg.push_back(0x08); proto::putVarint(msg, timestampUs);
    msg.push_back((uint8_t)((surface << 3) | 2)); proto::putVarint(msg, te.size());
    msg.insert(msg.end(), te.begin(), te.end());
    return msg;
}

} // namespace nbt

#endif
