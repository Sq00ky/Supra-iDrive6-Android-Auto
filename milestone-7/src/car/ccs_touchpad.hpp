// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CCS_TOUCHPAD_HPP
#define CAR_CCS_TOUCHPAD_HPP

#include "touch_types.hpp"
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace nbt {
namespace car {

// I01 controller touch surface, E5/01 C44 Status: a counter, then two samples of one contact,
// each X(16) Y(16) and two flag bytes (0 1 = begin, 1 1 with X = Y = 0 = end, 0FFF/0FFF = no sample).
class CcsTouchpadDecoder {
public:
    enum Phase { kBegin, kMove, kEnd };
    enum { kFrameSize = 13, kSamples = 2, kNoSample = 0x0FFF };
    struct Sample { Phase phase; uint16_t x, y; };

    CcsTouchpadDecoder() : haveLast_(false) {}
    void reset() { haveLast_ = false; }

    size_t feed(const uint8_t* payload, size_t len, Sample (&out)[kSamples]) {
        if (!payload || len != kFrameSize) return 0;
        if (haveLast_ && memcmp(last_, payload, kFrameSize) == 0) return 0;   // a repeated frame
        memcpy(last_, payload, kFrameSize);
        haveLast_ = true;
        size_t count = 0;
        for (size_t i = 0; i < kSamples; ++i) {
            const uint8_t* p = payload + 1 + i * 6;
            const uint16_t x = (p[0] << 8) | p[1];
            const uint16_t y = (p[2] << 8) | p[3];
            if (x > kNoSample || y > kNoSample || (x == kNoSample && y == kNoSample)) continue;
            if (p[4] == 1 && p[5] == 1 && x == 0 && y == 0) out[count].phase = kEnd;
            else if (p[4] == 0 && p[5] <= 1) out[count].phase = p[5] ? kBegin : kMove;
            else continue;
            out[count].x = x;
            out[count++].y = y;
        }
        return count;
    }

private:
    uint8_t last_[kFrameSize];
    bool haveLast_;
};

// One finger's press / drag / release on the 240x240 touchpad the manifest declares, Y mirrored (away from the driver
// is up). The pad sends nothing when the finger lifts: a release comes from the end record, the next stroke's begin,
// the C45 handwriting result (onLift) or kSilenceMs without samples.
class TouchpadStroke {
public:
    enum { kPress = 0, kRelease = 1, kDrag = 2 };   // Android Auto TouchAction
    enum { kSize = 240, kRawMax = 4064, kSilenceMs = 2000, kMaxEvents = 2 * CcsTouchpadDecoder::kSamples };

    TouchpadStroke() { reset(); }
    void reset() { active_ = false; x_ = y_ = 0; lastMs_ = 0; }
    bool active() const { return active_; }

    // n <= CcsTouchpadDecoder::kSamples.
    size_t onSamples(const CcsTouchpadDecoder::Sample* s, size_t n, uint32_t nowMs, TouchEventOut (&out)[kMaxEvents]) {
        size_t count = 0;
        for (size_t i = 0; i < n; ++i) {
            if (s[i].phase == CcsTouchpadDecoder::kEnd) {
                if (active_) out[count++] = event(kRelease, x_, y_);
                continue;
            }
            const int x = mapX(s[i].x), y = mapY(s[i].y);
            if (active_ && s[i].phase == CcsTouchpadDecoder::kBegin) out[count++] = event(kRelease, x_, y_);
            if (!active_) out[count++] = event(kPress, x, y);   // also when the begin was missed
            else if (x != x_ || y != y_) out[count++] = event(kDrag, x, y);
            lastMs_ = nowMs;
        }
        return count;
    }
    bool onLift(TouchEventOut& out) { return release(out); }
    bool onTick(uint32_t nowMs, TouchEventOut& out) {
        return active_ && static_cast<uint32_t>(nowMs - lastMs_) >= kSilenceMs && release(out);
    }
    bool release(TouchEventOut& out) {
        if (!active_) return false;
        out = event(kRelease, x_, y_);
        return true;
    }

    static int mapX(uint16_t raw) { return scale(raw); }
    static int mapY(uint16_t raw) { return scale(raw > kRawMax ? 0 : kRawMax - raw); }

private:
    static int scale(unsigned raw) {
        if (raw > kRawMax) raw = kRawMax;
        return (raw * (kSize - 1) + kRawMax / 2) / kRawMax;
    }
    TouchEventOut event(int action, int x, int y) {
        active_ = action != kRelease;
        x_ = x;
        y_ = y;
        TouchEventOut e;
        e.n = 1;
        e.p[0].id = 0;
        e.p[0].x = x;
        e.p[0].y = y;
        e.action = action;
        e.index = 0;
        return e;
    }

    bool active_;
    int x_, y_;
    uint32_t lastMs_;
};

} // namespace car
} // namespace nbt

#endif
