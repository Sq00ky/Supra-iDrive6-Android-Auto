// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_ENGINE_TEMPS_OBSERVER_HPP
#define CAR_ENGINE_TEMPS_OBSERVER_HPP

// Reads the three temperatures of the cluster's temperatures page (car/engine_temps.hpp) while that page is switched
// on, and hands them on every 2 s. Its own client on the MOST server, like the ambient colour observer
// (ambient_colour_observer.hpp), opened only the first time the setting is on: nothing changes for anyone who never
// ticks the box.
//
// It sends exactly two kinds of message, both read-only Gets of a status property, to the same virtual address the
// ambient observer's car-validated Get uses (0x5000, which also is where 05/00 status comes from on the car):
//   Get 05/00 fkt CB8 (EngineTemperature) and Get 71/00 fkt 256 (TemperatureExterior), every 2 s while the page is on.
// The answers (and any status the car sends on its own) arrive as ordinary messages to this client. No Set, no
// notification registration, no device keys.

#include "car/engine_temps.hpp"
#include "dsi_client.hpp"
#include "most/ids.hpp"
#include "most/msg.hpp"

#include <pthread.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

namespace nbt {
namespace car {

class EngineTempsObserver {
public:
    typedef void (*TempsCb)(const EngineTemps& t, bool fahrenheit, bool on, void* user);

    EngineTempsObserver()
        : cb_(NULL), user_(NULL), opened_(false), clientId_(0), self_(0), registered_(false), gets_(0), answers_(0),
          loggedEngine_(false), loggedOutside_(false), loggedBad_(false), lastLogMs_(0) {
        pthread_mutex_init(&lock_, NULL);
        pthread_mutex_init(&sendLock_, NULL);
    }

    // Starts the thread that follows the setting. The callback runs on that thread, every 2 s, also while the page is
    // off (on = false), so the display side can let go of it.
    bool start(TempsCb cb, void* user) {
        cb_ = cb;
        user_ = user;
        pthread_t t;
        if (pthread_create(&t, NULL, &EngineTempsObserver::threadMain, this) != 0) {
            printf("[Temps] could not start the reader thread: no temperatures page this run\n");
            return false;
        }
        pthread_detach(t);
        return true;
    }

private:
    static uint32_t nowMs() {
        struct timespec t;
        clock_gettime(CLOCK_MONOTONIC, &t);
        return (uint32_t)t.tv_sec * 1000u + (uint32_t)(t.tv_nsec / 1000000u);
    }

    static void attachedTramp(DsiClient* c, void* self) {
        EngineTempsObserver* o = (EngineTempsObserver*)self;
        pthread_mutex_lock(&o->lock_);
        o->registered_ = false;
        pthread_mutex_unlock(&o->lock_);
        std::vector<uint8_t> p;
        DsiClient::putString(p, "NBTAAD_TEMPS");
        pthread_mutex_lock(&o->sendLock_);
        c->sendRequest(most::kReqRegisterClient, p);
        for (unsigned i = 0; i < most::kClientSubscriptionCount; ++i) c->setNotification(most::kClientSubscriptions[i]);
        pthread_mutex_unlock(&o->sendLock_);
    }

    static void dataTramp(DsiClient* c, uint32_t, uint32_t id, uint32_t, const uint8_t* p, uint32_t len, void* self) {
        ((EngineTempsObserver*)self)->onData(c, id, p, len);
    }

    void onData(DsiClient*, uint32_t id, const uint8_t* p, uint32_t len) {
        if (id == most::kInfoClientResponse && len >= 6) {
            const uint32_t client = most::rdLe32(p);
            if (client == most::kClientRefused) {
                printf("[Temps] the MOST server refused the reader's registration: no temperatures\n");
                return;
            }
            pthread_mutex_lock(&lock_);
            clientId_ = client;
            self_ = most::rdLe16(p + 4);
            registered_ = true;
            pthread_mutex_unlock(&lock_);
            printf("[Temps] MOST reader registered (address %04X): asking 05/00 fkt %03X and %02X/00 fkt %03X every 2 s\n",
                   most::rdLe16(p + 4), kEngineTempFkt, kClimateFBlock, kOutsideTempFkt);
            sendGets();
            return;
        }
        if (id != most::kInfoMessage) return;
        most::View m;
        if (!most::parseView(p, len, m) || m.op != most::kOpStatus) return;
        const uint32_t now = nowMs();
        if (m.fblock == kEngineTempFBlock && m.inst == kEngineTempInst && m.fkt == kEngineTempFkt) {
            int16_t coolant, oil;
            if (!decodeEngineTemperature(m.data, m.len, coolant, oil)) {
                if (!loggedBad_) printf("[Temps] 05/00 fkt %03X: %u-byte status, expected 2\n", kEngineTempFkt, (unsigned)m.len);
                loggedBad_ = true;
                return;
            }
            pthread_mutex_lock(&lock_);
            state_.setEngine(coolant, oil, now);
            ++answers_;
            pthread_mutex_unlock(&lock_);
            if (!loggedEngine_) {
                printf("[Temps] first engine reading: coolant %d C, oil %d C (05/00 fkt %03X raw %02X %02X)\n",
                       displayDegrees(coolant, false), displayDegrees(oil, false), kEngineTempFkt, m.data[0], m.data[1]);
                loggedEngine_ = true;
            }
        } else if (m.fblock == kClimateFBlock && m.inst == kClimateInst && m.fkt == kOutsideTempFkt) {
            int16_t outside;
            if (!decodeOutsideTemperature(m.data, m.len, outside)) return;
            pthread_mutex_lock(&lock_);
            state_.setOutside(outside, now);
            ++answers_;
            pthread_mutex_unlock(&lock_);
            if (!loggedOutside_) {
                printf("[Temps] first outside reading: %d C (%02X/00 fkt %03X raw %02X)\n", displayDegrees(outside, false),
                       kClimateFBlock, kOutsideTempFkt, m.data[0]);
                loggedOutside_ = true;
            }
        }
    }

    void sendGet(uint32_t client, uint16_t self, uint8_t fblock, uint8_t inst, uint16_t fkt, uint32_t tag) {
        most::Msg m;
        m.txType = 0;
        m.varTag = 1;
        m.varVal = 0;
        m.dst = 0x5000;
        m.src = self;
        m.fblock = fblock;
        m.inst = inst;
        m.fkt = fkt;
        m.opType = most::kOpGet;
        m.hdrTag = tag;
        std::vector<uint8_t> req;
        most::putLe32(req, client);
        const std::vector<uint8_t> body = most::buildMessage(m);
        req.insert(req.end(), body.begin(), body.end());
        pthread_mutex_lock(&sendLock_);
        client_.sendRequest(most::kReqProcessMessage, req);
        pthread_mutex_unlock(&sendLock_);
    }

    void sendGets() {
        pthread_mutex_lock(&lock_);
        const bool ok = registered_;
        const uint32_t client = clientId_;
        const uint16_t self = self_;
        const uint32_t n = ++gets_;
        pthread_mutex_unlock(&lock_);
        if (!ok) return;
        sendGet(client, self, kEngineTempFBlock, kEngineTempInst, kEngineTempFkt, 0x54450000u | (n & 0x7FFFu) << 1);
        sendGet(client, self, kClimateFBlock, kClimateInst, kOutsideTempFkt, 0x54450001u | (n & 0x7FFFu) << 1);
    }

    bool open() {
        client_.setQuiet(true);
        client_.setQuietTx(true);
        client_.setCallbacks(&EngineTempsObserver::attachedTramp, &EngineTempsObserver::dataTramp, this);
        return client_.open(most::kServerInterface, most::kServerRole, most::kInterfaceMajor, most::kInterfaceMinor);
    }

    static void* threadMain(void* self) {
        ((EngineTempsObserver*)self)->run();
        return NULL;
    }

    void run() {
        bool wasOn = false;
        for (;;) {
            bool fahrenheit = false;
            const bool on = kombiTempsSetting(&fahrenheit);
            if (on && !opened_) {
                opened_ = open();
                printf("[Temps] temperatures page on (%s): MOST reader %s\n", fahrenheit ? "F" : "C",
                       opened_ ? "opened" : "failed to open, retrying");
            } else if (on && !wasOn) {
                printf("[Temps] temperatures page on (%s)\n", fahrenheit ? "F" : "C");
            } else if (!on && wasOn) {
                printf("[Temps] temperatures page off\n");
            }
            wasOn = on;
            const uint32_t now = nowMs();
            if (on && opened_) sendGets();
            pthread_mutex_lock(&lock_);
            const EngineTemps t = state_.snapshot(now);
            const uint32_t gets = gets_, answers = answers_;
            pthread_mutex_unlock(&lock_);
            // One line a minute while on, so a log shows whether the car answers at all.
            if (on && (uint32_t)(now - lastLogMs_) >= 60000u) {
                lastLogMs_ = now;
                char oil[16], coolant[16], outside[16];
                fmt(oil, t.oil);
                fmt(coolant, t.coolant);
                fmt(outside, t.outside);
                printf("[Temps] oil %s, coolant %s, outside %s (C; %u asks, %u answers)\n", oil, coolant, outside, gets,
                       answers);
            }
            if (cb_) cb_(t, fahrenheit, on, user_);
            sleep(2);
        }
    }

    static void fmt(char* out, int16_t v) {
        if (v == kTempNone) snprintf(out, 16, "--");
        else snprintf(out, 16, "%d", displayDegrees(v, false));
    }

    DsiClient client_;
    TempsCb cb_;
    void* user_;
    bool opened_;                   // reader thread only
    pthread_mutex_t lock_;          // guards the fields below
    uint32_t clientId_;
    uint16_t self_;
    bool registered_;
    uint32_t gets_, answers_;
    EngineTempsState state_;
    pthread_mutex_t sendLock_;      // every send on client_, from either thread
    bool loggedEngine_, loggedOutside_, loggedBad_;   // DSI callback thread only
    uint32_t lastLogMs_;            // reader thread only
};

} // namespace car
} // namespace nbt

#endif
