// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "audio/backlog_trim.hpp"
#include <assert.h>
#include <stdio.h>
using namespace nbt;
int main() {
    const uint64_t bps = 48000u * 2u * 2u;   // AA media: 48 kHz stereo 16-bit = 192 bytes per ms
    // Healthy: the 0xb8 run (379 ms against 377/486) and anything up to target + slack is left alone.
    assert(mediaBacklogTrimBytes(379.0, 486, 200, bps, 384000, 4) == 0);
    assert(mediaBacklogTrimBytes(686.0, 486, 200, bps, 384000, 4) == 0);
    // The 0x1d0 run: 1153 ms against 486 -> drop 667 ms, whole frames.
    size_t d = mediaBacklogTrimBytes(1153.0, 486, 200, bps, 384000, 4);
    assert(d % 4 == 0);
    assert(d >= 667u * 192u - 4u && d <= 667u * 192u + 4u);
    // Only what the ring holds can go (the rest is already converted).
    assert(mediaBacklogTrimBytes(1718.0, 486, 200, bps, 1000, 4) == 1000);
    assert(mediaBacklogTrimBytes(1718.0, 486, 200, bps, 1003, 4) == 1000);
    // Degenerate inputs never drop.
    assert(mediaBacklogTrimBytes(1718.0, 486, 200, 0, 384000, 4) == 0);
    assert(mediaBacklogTrimBytes(1718.0, 486, 200, bps, 384000, 0) == 0);
    assert(mediaBacklogTrimBytes(1718.0, 486, 200, bps, 0, 4) == 0);
    printf("test_audio_backlog: ok\n");
    return 0;
}
