// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD
// (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "sixwb_bitmap.hpp"
#include "sixwb_bus.hpp"
#include <stdio.h>

namespace aa_cluster {
namespace sixwb {
class Hud {
    Layout layout_;
    Bitmap image_;
    uint32_t generation_, reply_, sentAt_, next_, started_, shownAt_;
    unsigned segment_, count_, writing_, shown_;
    bool enabled_, waiting_, dirty_;

    bool visibility(unsigned handle, bool on) {
        const uint8_t payload[] = {0, uint8_t(handle), uint8_t(on)};
        return sixwb_bus_send(layout_.instance, generation_, 0x204, payload, sizeof(payload));
    }
    bool show() {
        const uint8_t step[] = {0, 0, 0, uint8_t(layout_.frame), 1};
        if (!visibility(writing_, true))
            return false;
        const unsigned old = shown_;
        shown_ = writing_;
        if ((old && old != shown_ && !visibility(old, false)) || !visibility(layout_.frame, true) ||
            !sixwb_bus_send(layout_.instance, generation_, 0xc07, step, sizeof(step)))
            return false;
        return true;
    }
    void restart(uint32_t now) {
        segment_ = count_ = 0;
        waiting_ = false;
        dirty_ = true;
        // A delayed ACK from an abandoned bitmap must not advance the new transfer.
        next_ = now + 10000;
    }

  public:
    Hud()
        : generation_(0), reply_(0), sentAt_(0), next_(0), started_(0), shownAt_(0),
          segment_(0), count_(0), writing_(0), shown_(0),
          enabled_(false), waiting_(false), dirty_(false) {}
    bool open(nbt::cluster::MapProfile profile) {
        layout_ = layout(profile);
        enabled_ = sixwb_bus_open();
        return enabled_;
    }
    bool close() {
        bool ok = true;
        if (enabled_ && shown_) {
            SixwbBusState s = {};
            sixwb_bus_state(layout_.instance, &s);
            if (s.host && s.generation == generation_) {
                ok = visibility(shown_, false);
                ok = visibility(layout_.frame, false) && ok;
            }
        }
        enabled_ = waiting_ = dirty_ = false;
        generation_ = segment_ = count_ = shown_ = next_ = 0;
        return ok;
    }
    void changed() { dirty_ = true; }

    unsigned pollMs() const { return waiting_ ? 2 : 20; }
    // One in-flight window. An unchanged AA frame still progresses through poll();
    // when a new frame arrives during transfer, only its newest decoded pixels are retained.
    bool poll(const uint8_t *pixels, bool have, uint32_t now) {
        if (!enabled_ || !have)
            return true;
        SixwbBusState state = {};
        sixwb_bus_state(layout_.instance, &state);
        if (state.generation != generation_) {
            generation_ = state.generation;
            segment_ = count_ = shown_ = 0;
            waiting_ = false;
            dirty_ = true;
            next_ = now;
        }
        if (!state.host)
            return true;
        // A static phone map is valid indefinitely. Once replacement pixels
        // exist, never leave an old position displayed through a transport stall.
        if (shown_ && (dirty_ || count_) && uint32_t(now - shownAt_) > 6000) {
            if (!visibility(shown_, false) || !visibility(layout_.frame, false)) return false;
            shown_ = 0;
        }
        if (waiting_) {
            if (state.reply != reply_ && state.handle == writing_ &&
                (state.error || state.segment == segment_)) {
                if (state.error) {
                    restart(now);
                    return true;
                }
                waiting_ = false;
                if (++segment_ > count_) {
                    const unsigned elapsed = now - started_;
                    if (dirty_ && elapsed > 3000) {
                        printf("AA_CLUSTER_MOST_STALE segments=%u elapsed_ms=%u\n", count_, elapsed);
                    } else {
                        if (!show()) return false;
                        shownAt_ = started_;
                        printf("AA_CLUSTER_MOST_PRESENT content=%ux%u segments=%u elapsed_ms=%u window=%u\n",
                               layout_.width, layout_.height, count_, elapsed, unsigned(state.window));
                    }
                    count_ = 0;
                    next_ = started_ + 500;
                }
            } else {
                if (uint32_t(now - sentAt_) >= 10000)
                    restart(now);
                return true;
            }
        }
        if (int32_t(now - next_) < 0)
            return true;
        if (!count_) {
            if (!dirty_)
                return true;
            if (!image_.encode(pixels, layout_))
                return false;
            dirty_ = false;
            started_ = now;
            segment_ = 1;
            count_ = (image_.size + Bitmap::Segment - 1) / Bitmap::Segment;
            writing_ = shown_ == layout_.first ? layout_.first + 1 : layout_.first;
        }
        reply_ = state.reply;
        const unsigned width = state.window == 8 ? 8 : 1;
        unsigned last = segment_ + width - 1;
        if (last > count_) last = count_;
        for (unsigned i = segment_; i <= last; ++i) {
            uint8_t p[10 + Bitmap::Segment] = {
                0, uint8_t(writing_), 0, 0, 0, 0, 0x81, uint8_t(i), uint8_t(count_), 0};
            const unsigned offset = (i - 1) * Bitmap::Segment;
            unsigned n = image_.size - offset;
            if (n > Bitmap::Segment) n = Bitmap::Segment;
            memcpy(p + 10, image_.bytes + offset, n);
            if (!sixwb_bus_send(layout_.instance, generation_, 0xc05, p, n + 10)) {
                restart(now);
                return true;
            }
        }
        segment_ = last;
        sentAt_ = now;
        waiting_ = true;
        return true;
    }
};
} // namespace sixwb
} // namespace aa_cluster
