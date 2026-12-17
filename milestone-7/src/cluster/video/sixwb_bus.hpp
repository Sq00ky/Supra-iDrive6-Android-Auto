// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD
// (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include <stdint.h>

// The per-process MOST registration outlives display sessions because DSI owns its callbacks.
struct SixwbBusState {
    uint32_t generation, reply;
    uint16_t host, handle;
    uint8_t segment, error;
};
extern "C" bool sixwb_bus_open();
extern "C" void sixwb_bus_state(unsigned instance, SixwbBusState *state);
extern "C" bool sixwb_bus_send(unsigned instance, unsigned generation, unsigned method, const uint8_t *data,
                               unsigned size);
