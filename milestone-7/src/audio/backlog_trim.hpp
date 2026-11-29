// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AUDIO_BACKLOG_TRIM_HPP
#define AUDIO_BACKLOG_TRIM_HPP

#include <stdint.h>
#include <stddef.h>

namespace nbt {

// A media backlog the drift loop cannot remove. Building the Entertainment connection (0x1d0) stalls the mixer for
// ~0.9 s while the phone keeps sending, and acks still unplayed after 1000 ms are forced (AASession). Once the queue is
// past that limit every ack is forced, the deferred-ack window no longer holds the phone back, and the queue stays
// where the stall left it: the drift trim moves it by at most 0.5 ms per second. Car 2026-11-28 (v1.9.124-ent): 1153 ms
// queued against a 486 ms target 20 s in, and an older session sat at 1718 ms with the trim pinned at +500 ppm, so
// music ran 1-1.7 s behind the phone. The cure is to drop the oldest media once, back to the target.
//
// Returns the bytes of the oldest queued media to drop so fill_ms comes back to target_ms, or 0 while the queue is
// within target_ms + slack_ms. Only what is still in the input ring (ring_bytes) can go; the result is whole frames.
inline size_t mediaBacklogTrimBytes(double fill_ms, uint32_t target_ms, uint32_t slack_ms, uint64_t bytes_per_s,
                                    size_t ring_bytes, unsigned frame_bytes) {
    if (!bytes_per_s || !frame_bytes || fill_ms <= (double)target_ms + (double)slack_ms) return 0;
    const double excess_ms = fill_ms - (double)target_ms;
    size_t drop = (size_t)(excess_ms * (double)bytes_per_s / 1000.0);
    if (drop > ring_bytes) drop = ring_bytes;
    return drop - drop % frame_bytes;
}

} // namespace nbt

#endif // AUDIO_BACKLOG_TRIM_HPP
