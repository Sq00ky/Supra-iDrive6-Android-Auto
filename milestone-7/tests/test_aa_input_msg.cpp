// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// aaTouchInput: InputEventIndication bytes for the touchscreen (field 3) and the touchpad (field 7), written out by hand
// from the protobuf encoding rules. tests/test_schema.py decodes the same messages with protoc.
#include "aa_input_msg.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace nbt;

static void expectBytes(const std::vector<uint8_t>& got, const uint8_t* want, size_t n) {
    if (got.size() != n || memcmp(&got[0], want, n) != 0) {
        fprintf(stderr, "got ");
        for (size_t i = 0; i < got.size(); ++i) fprintf(stderr, "%02x ", got[i]);
        fprintf(stderr, "\n");
        assert(false);
    }
}

int main() {
    TouchEventOut pad;
    pad.n = 1;
    pad.p[0].id = 0;
    pad.p[0].x = 239;
    pad.p[0].y = 0;
    pad.action = 0;   // PRESS
    pad.index = 0;
    // 80 01                 InputEventIndication
    // 08 2a                 1: timestamp 42
    // 3a 0d                 7 (length-delimited): touchpad TouchEvent, 13 bytes
    //   0a 07               1: Pointer, 7 bytes
    //     08 ef 01          1: x 239 (varint: 0x6f | 0x80, 0x01)
    //     10 00             2: y 0
    //     18 00             3: pointer_id 0
    //   10 00               2: action_index 0
    //   18 00               3: action PRESS
    const uint8_t padPress[] = { 0x80, 0x01, 0x08, 0x2a, 0x3a, 0x0d, 0x0a, 0x07, 0x08, 0xef, 0x01, 0x10, 0x00, 0x18, 0x00,
                                 0x10, 0x00, 0x18, 0x00 };
    expectBytes(aaTouchInput(pad, 42, kTouchPadField), padPress, sizeof(padPress));

    // The same event from the touchscreen: only the field number differs (3, tag 0x1a), as the daemon always sent it.
    uint8_t screenPress[sizeof(padPress)];
    memcpy(screenPress, padPress, sizeof(padPress));
    screenPress[4] = 0x1a;
    expectBytes(aaTouchInput(pad, 42, kTouchScreenField), screenPress, sizeof(screenPress));

    // Two fingers, the second going down (POINTER_DOWN, index 1), a timestamp over one byte.
    TouchEventOut two;
    two.n = 2;
    two.p[0].id = 0; two.p[0].x = 1; two.p[0].y = 2;
    two.p[1].id = 1; two.p[1].x = 300; two.p[1].y = 4;
    two.action = 5;
    two.index = 1;
    const uint8_t twoDown[] = { 0x80, 0x01, 0x08, 0xac, 0x02,                     // timestamp 300
                                0x1a, 0x15,                                       // touch, 21 bytes
                                0x0a, 0x06, 0x08, 0x01, 0x10, 0x02, 0x18, 0x00,   // (1, 2) id 0
                                0x0a, 0x07, 0x08, 0xac, 0x02, 0x10, 0x04, 0x18, 0x01,   // (300, 4) id 1
                                0x10, 0x01, 0x18, 0x05 };
    expectBytes(aaTouchInput(two, 300, kTouchScreenField), twoDown, sizeof(twoDown));
    puts("test_aa_input_msg OK");
    return 0;
}
