// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once

#include <stddef.h>
#include <stdint.h>

extern "C" {

typedef void (*ClusterSetup)(void* session, unsigned channel);
typedef void (*ClusterFocus)(void* session, unsigned channel, bool focused, bool unsolicited);
typedef void (*ClusterAck)(void* session, unsigned channel);

void idriver_cluster_configure_acks(ClusterAck callback);
void idriver_cluster_drain_acks(void* session);
void idriver_cluster_tick(void* session);
unsigned idriver_cluster_ack_window();
void idriver_cluster_init(ClusterSetup setup, ClusterFocus focus);
// Result: 1 consumes setup/focus; 2 defers a queued media ACK; 0 uses stock dispatch.
int idriver_cluster_receive(void* session, unsigned channel, const uint8_t* bytes, size_t size);
void idriver_cluster_end();
const uint8_t* idriver_cluster_manifest(const uint8_t* bytes, size_t size);
// Media card (media_card.hpp): what the phone plays (state 2 = playing, times in seconds), the album art from
// MediaPlaybackMetadata field 4 (NULL / 0 = none), and whether an Android Auto route is up. Any thread.
void idriver_cluster_card_media(const char* title, const char* artist, const char* album, unsigned state,
                                unsigned position_s, unsigned duration_s);
void idriver_cluster_card_art(const uint8_t* bytes, size_t size);
void idriver_cluster_card_guidance(bool active);
// The temperatures page (temps_card.hpp): tenths of a degree C, -32768 = no value (car/engine_temps.hpp). Any thread.
void idriver_cluster_card_temps(int oil, int coolant, int outside);
// The factory navigation has the cluster (cluster/nav_core.cpp): the picture steps back (picture_priority.hpp).
void idriver_cluster_card_oem(bool active);

} // extern "C"
