// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_CCS_TOUCHPAD_CONTROL_HPP
#define CAR_CCS_TOUCHPAD_CONTROL_HPP

#include "car/ccs_touchpad.hpp"
#include "most/client.hpp"
#include <pthread.h>
#include <stdio.h>

namespace nbt {
namespace car {

// Settings checkbox "iDrive touchpad (i3, beta)".
static const char kTouchpadFlag[] = "idrive-touchpad";

typedef void (*TouchpadSink)(const TouchEventOut& ev, void* user);

// I01: while step(true), the controller reports touches to us (E5/01 C41 with iDrive's handwriting-mode bytes) and each
// finger goes to the sink, which runs on the MOST thread and must not block. step(false) and stop() release a pressed
// finger and give the pad back to iDrive.
class CcsTouchpad {
public:
    CcsTouchpad() : client_(NULL), sink_(NULL), user_(NULL), on_(false), blocked_(false), seq_(0) {
        pthread_mutex_init(&lock_, NULL);
    }
    bool attach(most::Client& client, TouchpadSink sink, void* user) {
        if (!sink || !client.allowSend(0xE5, 0x01) ||
            !client.addRoute(0xE5, 0x01, 0xC44, most::kOpStatus, &onSamples, this) ||
            !client.addRoute(0xE5, 0x01, 0xC45, most::kOpStatus, &onLift, this))
            return false;
        client_ = &client;
        sink_ = sink;
        user_ = user;
        return true;
    }
    void step(bool want, uint32_t now) {
        if (!client_) return;
        if (!want) {
            stop();
            return;
        }
        if (!on_ && !blocked_ && client_->state() == most::kUp) {
            setOn(true);
            configure(true);   // even if this send fails, stop() sends the release
        }
        pthread_mutex_lock(&lock_);
        TouchEventOut e;
        if (on_ && stroke_.onTick(now, e)) sink_(e, user_);
        pthread_mutex_unlock(&lock_);
    }
    void stop() {
        if (!on_) return;
        setOn(false);
        if (!configure(false)) {
            blocked_ = true;   // never switch the pad on again without a way to give it back
            puts("[Touchpad] C41 release not sent: touchpad off until nbt-aad restarts");
        }
    }

private:
    CcsTouchpad(const CcsTouchpad&);
    CcsTouchpad& operator=(const CcsTouchpad&);
    enum { kController = 0x5000 };

    void setOn(bool on) {
        pthread_mutex_lock(&lock_);
        TouchEventOut e;
        if (!on && stroke_.release(e)) sink_(e, user_);
        on_ = on;
        decoder_.reset();
        stroke_.reset();
        pthread_mutex_unlock(&lock_);
    }
    bool configure(bool on) {
        const uint8_t payload[] = { ++seq_, uint8_t(on ? 0x0F : 0), uint8_t(on ? 0x12 : 0xFF),
                                   0, 0, 0, 0, uint8_t(on ? 1 : 0) };
        most::Msg m;
        m.txType = 0; m.varTag = 1; m.varVal = 0; m.dst = kController; m.src = 0;
        m.fblock = 0xE5; m.inst = 0x01; m.fkt = 0xC41; m.opType = most::kOpSet; m.hdrTag = 34;
        m.data.assign(payload, payload + sizeof(payload));
        const bool ok = client_->send(m);
        printf("[Touchpad] C41 %s: %s\n", on ? "on" : "release", ok ? "sent" : "NOT SENT");
        return ok;
    }
    static void onSamples(const most::View& m, void* user) {
        if (m.src != kController) return;
        CcsTouchpad& t = *static_cast<CcsTouchpad*>(user);
        pthread_mutex_lock(&t.lock_);
        if (t.on_) {
            CcsTouchpadDecoder::Sample s[CcsTouchpadDecoder::kSamples];
            TouchEventOut ev[TouchpadStroke::kMaxEvents];
            const size_t n = t.stroke_.onSamples(s, t.decoder_.feed(m.data, m.len, s), m.rxMs, ev);
            for (size_t i = 0; i < n; ++i) t.sink_(ev[i], t.user_);
        }
        pthread_mutex_unlock(&t.lock_);
    }
    static void onLift(const most::View& m, void* user) {
        if (m.src != kController) return;
        CcsTouchpad& t = *static_cast<CcsTouchpad*>(user);
        pthread_mutex_lock(&t.lock_);
        TouchEventOut e;
        if (t.on_ && t.stroke_.onLift(e)) t.sink_(e, t.user_);
        pthread_mutex_unlock(&t.lock_);
    }

    most::Client* client_;
    TouchpadSink sink_;
    void* user_;
    bool on_;          // written by the main thread under lock_
    bool blocked_;
    uint8_t seq_;
    pthread_mutex_t lock_;
    CcsTouchpadDecoder decoder_;
    TouchpadStroke stroke_;
};

} // namespace car
} // namespace nbt
#endif
