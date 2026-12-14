// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD
// (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "sixwb_bus.hpp"
#include "cluster/hudterm.hpp"
#include "most/client.hpp"
#include <pthread.h>
#include <stdlib.h>
#include <time.h>

namespace {
using namespace nbt;
struct Terminal {
    SixwbBusState state;
    SixwbReplies replies;
    uint32_t lastSend;
    bool flushDisabled;
    unsigned factoryFrames;
};
uint32_t busMillis() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return uint32_t(ts.tv_sec) * 1000u + ts.tv_nsec / 1000000u;
}
struct Bus {
    most::Client client;
    pthread_mutex_t mutex;
    Terminal terminal[2];
    unsigned tag;
    uint16_t self;
    bool up, started;
    Bus() : tag(0), self(0), up(false), started(false) {
        pthread_mutex_init(&mutex, 0);
        memset(terminal, 0, sizeof(terminal));
    }
};
Bus &bus() {
    static Bus *b = new Bus;
    return *b;
}

void link(most::LinkState s, void *arg) {
    Bus &b = *static_cast<Bus *>(arg);
    bool up = s == most::kUp;
    uint16_t self = up ? b.client.selfAddress() : 0;
    pthread_mutex_lock(&b.mutex);
    if (up != b.up || self != b.self) {
        for (unsigned i = 0; i < 2; ++i) {
            ++b.terminal[i].state.generation;
            if (!up)
                b.terminal[i].state.host = 0;
            b.terminal[i].factoryFrames = 0;
        }
    }
    b.self = self;
    b.up = up;
    pthread_mutex_unlock(&b.mutex);
}
void registry(const std::vector<most::RegistryEntry> &entries, void *arg) {
    Bus &b = *static_cast<Bus *>(arg);
    pthread_mutex_lock(&b.mutex);
    for (unsigned i = 0; i < 2; ++i) {
        const most::RegistryEntry *entry = most::findRegistryEntry(entries, most::registryKey(0x82, 2 * i));
        uint16_t host = entry && hudterm::isRingNode(entry->address) ? entry->address : 0;
        Terminal &t = b.terminal[i];
        if (host != t.state.host) {
            t.state.host = host;
            ++t.state.generation;
            t.factoryFrames = 0;
        }
    }
    pthread_mutex_unlock(&b.mutex);
}
unsigned frameBit(unsigned h) {
    const uint8_t frames[] = {1, 11, 16, 0x17, 0x26, 0x2f};
    for (unsigned i = 0; i < sizeof(frames); ++i)
        if (frames[i] == h)
            return 1u << i;
    return 0;
}
void message(const most::View &m, void *arg) {
    if ((m.inst != 0 && m.inst != 2) || m.len < 2)
        return;
    Bus &b = *static_cast<Bus *>(arg);
    pthread_mutex_lock(&b.mutex);
    Terminal &t = b.terminal[m.inst / 2];
    const unsigned handle = hudterm::rdBe16(m.data);
    if (b.up && m.src == t.state.host && m.dst == b.self && m.fkt == 0xc05 &&
        ((m.op == most::kOpResultAck && m.len == 4) || m.op == most::kOpErrorAck)) {
        t.replies.ack(t.state, handle, m.len >= 4 ? m.data[3] : 0,
                      m.op == most::kOpErrorAck || m.data[2] != 0);
    } else if (m.dst == t.state.host && m.src != b.self && m.fkt == 0x204 &&
               m.op == most::kOpStartResultAck && m.len == 3) {
        unsigned before = t.factoryFrames;
        if (m.data[2])
            t.factoryFrames |= frameBit(handle);
        else
            t.factoryFrames &= ~frameBit(handle);
        if (bool(before) != bool(t.factoryFrames))
            ++t.state.generation;
    }
    pthread_mutex_unlock(&b.mutex);
}
} // namespace
extern "C" bool sixwb_bus_open() {
    Bus &b = bus();
    if (b.started)
        return true;
    // Keep the classic terminal on its existing serial transport.
    const char* serial = getenv("NBT_KOMBI_MOST_SERIAL");
    b.terminal[0].state.window = 1;
    b.terminal[1].state.window = serial && !strcmp(serial, "1") ? 1 : 8;
    for (unsigned i = 0; i <= 2; i += 2) {
        if (!b.client.allowSend(0x82, i) ||
            !b.client.addRoute(0x82, i, nbt::most::kAny, nbt::most::kAny, message, &b))
            return false;
    }
    b.started = b.client.addLinkListener(link, &b) && b.client.addRegistryListener(registry, &b) &&
                b.client.start("NbtAadKombiMap");
    return b.started;
}
extern "C" void sixwb_bus_state(unsigned inst, SixwbBusState *out) {
    Bus &b = bus();
    pthread_mutex_lock(&b.mutex);
    Terminal &t = b.terminal[inst == 2];
    if (t.replies.pending && t.replies.generation == t.state.generation &&
        t.state.window > 1 && uint32_t(busMillis() - t.lastSend) > 1500) {
        t.replies.ack(t.state, t.replies.handle, 0, true);
        printf("AA_CLUSTER_MOST_TIMEOUT falling back to serial transfers\n");
    }
    *out = t.state;
    if (!b.up || t.factoryFrames)
        out->host = 0;
    pthread_mutex_unlock(&b.mutex);
}
extern "C" bool sixwb_bus_send(unsigned inst, unsigned generation, unsigned method, const uint8_t *data,
                               unsigned size) {
    if ((inst != 0 && inst != 2) || !data || size < 2)
        return false;
    const unsigned panel = inst ? 0x26 : 0x10, first = inst ? 0x2c : 0x13;
    const unsigned h = nbt::hudterm::rdBe16(data);
    const bool image = h == first || h == first + 1;
    if (method == 0xc05) {
        if (!image || size <= 10 || size > 210 || data[6] != 0x81 || !data[7] || data[7] > data[8])
            return false;
    } else if (method == 0x204) {
        if ((!image && h != panel) || size != 3 || data[2] > 1)
            return false;
    } else if (method == 0xc07) {
        if (size != 5 || h || nbt::hudterm::rdBe16(data + 2) != panel || data[4] != 1)
            return false;
    } else
        return false;
    Bus &b = bus();
    // Serialize the destination and generation check with registry changes.
    pthread_mutex_lock(&b.mutex);
    Terminal &t = b.terminal[inst / 2];
    if (!b.up || t.factoryFrames || t.state.generation != generation || !t.state.host) {
        pthread_mutex_unlock(&b.mutex);
        return false;
    }
    nbt::most::Msg m = {};
    m.dst = t.state.host;
    m.fblock = 0x82;
    m.inst = inst;
    m.fkt = method;
    m.opType = nbt::most::kOpStartResultAck;
    m.varTag = 1;
    m.hdrTag = ++b.tag;
    bool flush = false;
    if (method == 0xc05) {
        t.replies.submit(generation, h, data[7], data[8], t.state.window);
        t.lastSend = busMillis();
        if (t.state.window > 1) {
            m.txType = 4;
            flush = !t.flushDisabled && data[7] == t.replies.last;
        }
    }
    pthread_mutex_unlock(&b.mutex);
    m.data.assign(data, data + size);
    if (!b.client.send(m)) return false;
    if (flush) {
        // The local MOST packetizer's end-of-batch message (st1ng, #176).
        m.opType = nbt::most::kOpStatus;
        m.varVal = 0x100;
        m.data.clear();
        if (!b.client.send(m)) {
            pthread_mutex_lock(&b.mutex);
            t.flushDisabled = true;
            pthread_mutex_unlock(&b.mutex);
        }
    }
    return true;
}
