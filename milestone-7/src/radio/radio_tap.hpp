// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#pragma once
// Follows the DAB and FM tuners and the audible source on the observe-only MOST client; sends nothing.
#include "radio/cds_tuner.hpp"
#include "radio/radio_state.hpp"
#include "radio/radio_text_log.hpp"
#include "radio/wall_time.hpp"

#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <string>

namespace nbt {

namespace most {
class Client;
}

class RadioTap {
public:
    typedef void (*ChangeCb)(void* user);   // DSI, control or main thread; must not block

    RadioTap() : cb_(NULL), user_(NULL) { pthread_mutex_init(&mu_, NULL); }
    ~RadioTap() { pthread_mutex_destroy(&mu_); }

    // Before the client's start(). False: a route could not be added.
    bool attach(most::Client& c, ChangeCb cb, void* user);

    void setCallback(ChangeCb cb, void* user) {
        pthread_mutex_lock(&mu_);
        cb_ = cb;
        user_ = user;
        pthread_mutex_unlock(&mu_);
    }

    // nowMs: CLOCK_MONOTONIC ms, the session's clock. One [RadioText] line per changed text; on a visible change (or a
    // DL+ that ends a wait) one [RadioTap] line unless it repeats the last printed one, then the callback.
    void apply(uint8_t fblock, uint16_t fkt, const uint8_t* p, size_t n, uint32_t nowMs) {
        char desc[512];
        std::string textBody, idTag;
        bool printTap = false;
        pthread_mutex_lock(&mu_);
        const bool textCh = radioTextLogBody(textLog_, fblock, fkt, p, n, textBody);
        const bool ch = applyMost(state_, fblock, fkt, p, n, nowMs);
        if (textCh) {
            idTag = stationId(fblock == kMostFBlockDabTuner ? state_.dab : state_.fm, fblock == kMostFBlockFmTuner);
            lastTap_.clear();
        }
        if (ch) printTap = tapLine(fblock, desc, sizeof(desc));
        const ChangeCb cb = cb_;
        void* const user = user_;
        pthread_mutex_unlock(&mu_);
        if (textCh) printf("[RadioText] %s %s %s\n", WallTime().hmsMs, idTag.c_str(), textBody.c_str());
        if (!ch) return;
        if (printTap) printf("[RadioTap] %s %s", WallTime().hms, desc);
        if (cb) cb(user);
    }

    // iDrive's CDS record (from: "app" or "file"). One [RadioCds] line per record; a visible change then prints the
    // [RadioTap] line (same repeat guard) and calls the callback.
    void applyCds(const CdsTuner& c, const char* from) {
        char desc[512];
        bool printTap = false;
        pthread_mutex_lock(&mu_);
        const unsigned most = state_.dab.stationFromMost ? (unsigned)state_.dab.id : 0u;
        const bool ch = nbt::applyCds(state_, c);
        if (ch) printTap = tapLine(kFBlockCds, desc, sizeof(desc));
        const ChangeCb cb = cb_;
        void* const user = user_;
        pthread_mutex_unlock(&mu_);
        char sid[16], mo[16];
        snprintf(sid, sizeof(sid), c.sid ? "%X" : "-", (unsigned)c.sid);
        snprintf(mo, sizeof(mo), most ? "%X" : "-", most);
        printf("[RadioCds] %s from %s src %s sid %s most %s name \"%s\" title \"%s\" artist \"%s\"\n", WallTime().hms,
               from, c.src.empty() ? "-" : c.src.c_str(), sid, mo, c.station.c_str(), c.title.c_str(),
               c.artist.c_str());
        if (!ch) return;
        if (printTap) printf("[RadioTap] %s %s", WallTime().hms, desc);
        if (cb) cb(user);
    }

    // The record text as sent by the app; nothing happens unless it parses.
    void applyCdsRecord(const char* text, const char* from) {
        CdsTuner c;
        if (parseCdsTunerRecord(text, c)) applyCds(c, from);
    }

    RadioState snapshot() {
        pthread_mutex_lock(&mu_);
        RadioState s = state_;
        pthread_mutex_unlock(&mu_);
        return s;
    }

private:
    RadioTap(const RadioTap&);
    RadioTap& operator=(const RadioTap&);

    enum { kFBlockCds = 0 };   // describe()'s sender for a CDS record; no tuner FBlock

    // Under mu_: the [RadioTap] body of a visible change; true unless it repeats the last printed one.
    bool tapLine(uint8_t fblock, char* desc, size_t size) {
        describe(fblock, desc, size);
        const bool print = lastTap_ != desc;
        lastTap_ = desc;
        return print;
    }

    // About the first 60 bytes of s: already escaped, so pure ASCII - a plain cut cannot split a UTF-8 sequence.
    static int logTextLen(const std::string& s) { return (int)(s.size() < 60 ? s.size() : 60); }

    static const char* kindName(int kind) { return kind == kTunerDab ? "dab" : (kind == kTunerFm ? "fm" : "?"); }

    // DAB "sid D001"; FM "pi D001" or "freq 100000" (kHz); "-" while unknown.
    static std::string stationId(const TunerContent& t, bool fm) {
        if (t.id == 0) return "-";
        char b[32];
        if (!fm) snprintf(b, sizeof(b), "sid %X", (unsigned)t.id);
        else if (t.idIsFreq) snprintf(b, sizeof(b), "freq %u", (unsigned)t.id);
        else snprintf(b, sizeof(b), "pi %X", (unsigned)t.id);
        return b;
    }

    // Under mu_: who sent (cm = connection master, cds = iDrive's CDS), the shown tuner, the sender's content (for C03
    // and cds the shown one's).
    void describe(uint8_t fblock, char* line, size_t size) const {
        const int shown = shownTuner(state_);
        const int kind = fblock == kMostFBlockDabTuner ? kTunerDab : fblock == kMostFBlockFmTuner ? kTunerFm : shown;
        const TunerContent none;
        const TunerContent& t = kind == kTunerDab ? state_.dab : (kind == kTunerFm ? state_.fm : none);
        // The text goes through radio_detail::logEscaped() like [RadioText] does: DAB texts really do carry 0x0A / 0x0B
        // line breaks and 0x1F soft hyphens, which used to split the [RadioTap] line in two.
        const std::string text = radio_detail::logEscaped(t.text);
        const int k = snprintf(line, size, "from %s shown %s audible %d name \"%s\" title \"%s\" "
                               "artist \"%s\" text \"%.*s\" slide %u logo %u\n",
                               fblock == kFBlockCds ? "cds" : fblock == kMostFBlockConnectionMaster ? "cm" : kindName(kind),
                               kindName(shown),
                               state_.audible, t.name.c_str(), t.title.c_str(), t.artist.c_str(), logTextLen(text),
                               text.c_str(), (unsigned)t.slide.size(), (unsigned)t.logo.size());
        if (k < 0 || k >= (int)size) {   // cut: keep the line end
            line[size - 2] = '\n';
            line[size - 1] = '\0';
        }
    }

    pthread_mutex_t mu_;
    RadioState state_;
    RadioTextLog textLog_;
    std::string lastTap_;   // [RadioTap] body printed last, cleared by a [RadioText] line
    ChangeCb cb_;
    void* user_;
};

}  // namespace nbt
