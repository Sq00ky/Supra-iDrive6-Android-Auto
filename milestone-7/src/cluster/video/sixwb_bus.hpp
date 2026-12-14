// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD
// (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include <stdint.h>

// The per-process MOST registration outlives display sessions because DSI owns its callbacks.
struct SixwbBusState {
    uint32_t generation, reply;
    uint16_t host, handle;
    uint8_t segment, error, window;
};

// The receiver acknowledges each segment separately. Publish only a complete
// window to the player, even if several replies arrive between polls.
struct SixwbReplies {
    unsigned handle, first, last, pending, generation;
    void submit(unsigned gen, unsigned h, unsigned index, unsigned total, unsigned width) {
        if (index == 1 || generation != gen || index > last || h != handle) {
            generation = gen;
            handle = h;
            first = index;
            last = index + width - 1;
            if (last > total) last = total;
            pending = (1u << (last - first + 1)) - 1;
        }
    }
    void ack(SixwbBusState& state, unsigned h, unsigned index, bool error) {
        if (!pending || state.generation != generation || h != handle) return;
        if (!error) {
            if (index < first || index > last) return;
            pending &= ~(1u << (index - first));
            if (pending) return;
        }
        pending = 0;
        state.handle = handle;
        state.error = error;
        if (error) state.window = 1;
        state.segment = last;
        ++state.reply;
    }
};
extern "C" bool sixwb_bus_open();
extern "C" void sixwb_bus_state(unsigned instance, SixwbBusState *state);
extern "C" bool sixwb_bus_send(unsigned instance, unsigned generation, unsigned method, const uint8_t *data,
                               unsigned size);
