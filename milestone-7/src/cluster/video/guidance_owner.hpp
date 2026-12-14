// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
#include "atomic.hpp"
#include <pthread.h>

namespace aa_cluster {
// One instance in nbt-aad. Only the two output workers enter this lock, never
// the phone session. The player also waits for the vector marker to clear.
struct GuidanceOwner {
    pthread_mutex_t writing;
    unsigned reserved, factory;

    bool claimed() const { return atomic_load(&reserved) != 0; }

    void claim() {
        if (claimed()) return;
        atomic_store(&reserved, 1);
        // A vector draw already in progress must finish publishing its marker
        // before the player can check it. Future draws see the reservation.
        pthread_mutex_lock(&writing);
        pthread_mutex_unlock(&writing);
    }
    void release() { atomic_store(&reserved, 0); }
    void setFactory(bool active) { atomic_store(&factory, unsigned(active)); }
    bool factoryActive() const { return atomic_load(&factory) != 0; }

    struct Draw {
        pthread_mutex_t& mutex;
        explicit Draw(GuidanceOwner& owner) : mutex(owner.writing) { pthread_mutex_lock(&mutex); }
        ~Draw() { pthread_mutex_unlock(&mutex); }
    };
};
inline GuidanceOwner& guidance_owner() {
    static GuidanceOwner owner = {PTHREAD_MUTEX_INITIALIZER, 0, 0};
    return owner;
}
} // namespace aa_cluster
