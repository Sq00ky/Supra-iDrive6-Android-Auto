// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "audio/mic_gain.hpp"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace nbt {

namespace {

const float kFullScale = 32768.0f;
const float kSilenceDb = -120.0f;   // floor for log(0)

// Fast gain reduction, slow gain increase (dB per chunk), 16 ms chunks: 50 %/100 % of the step.
const float kAttack  = 0.5f;
const float kRelease = 0.08f;

float dbOfAmp(double amp) {
    if (amp <= 0.5) return kSilenceDb;
    double db = 20.0 * log10(amp / (double)kFullScale);
    return (float)(db < kSilenceDb ? kSilenceDb : db);
}

float envFloat(const char* name, float def, float lo, float hi) {
    const char* e = getenv(name);
    if (!e || !*e) return def;
    char* end = NULL;
    double v = strtod(e, &end);
    if (!end || end == e) return def;
    if (v < (double)lo) v = (double)lo;
    if (v > (double)hi) v = (double)hi;
    return (float)v;
}

int envOn(const char* name, int def) {
    const char* e = getenv(name);
    if (!e || !*e) return def;
    if (strcmp(e, "0") == 0 || strcmp(e, "off") == 0 || strcmp(e, "no") == 0 || strcmp(e, "false") == 0) return 0;
    if (strcmp(e, "1") == 0 || strcmp(e, "on") == 0 || strcmp(e, "yes") == 0 || strcmp(e, "true") == 0) return 1;
    return def;
}

inline int16_t clamp16(double v) {
    if (v > 32767.0) return 32767;
    if (v < -32768.0) return -32768;
    return (int16_t)v;
}

} // namespace

MicGainConfig::MicGainConfig()
    : agc(true), trim_db(0.0f), target_dbfs(-20.0f), max_gain_db(18.0f), gate_dbfs(-62.0f), ceiling(0.891f) {}

MicGainConfig micGainConfigFromEnv() {
    MicGainConfig c;
    c.agc         = envOn("NBT_MIC_AGC", 1) != 0;
    c.trim_db     = envFloat("NBT_MIC_GAIN", 0.0f, -24.0f, 24.0f);
    c.target_dbfs = envFloat("NBT_MIC_TARGET", -20.0f, -40.0f, -6.0f);
    c.max_gain_db = envFloat("NBT_MIC_MAXGAIN", 18.0f, 0.0f, 30.0f);
    c.gate_dbfs   = envFloat("NBT_MIC_GATE", -62.0f, -90.0f, -30.0f);
    c.ceiling     = 0.891f;
    return c;
}

const char* micGainSummary(char* buf, size_t n, const MicGainConfig& c) {
    if (!buf || !n) return "";
    if (!c.agc) snprintf(buf, n, "AGC off, %.1f dB trim, limiter at %.1f dBFS", (double)c.trim_db, (double)dbOfAmp(c.ceiling * kFullScale));
    else snprintf(buf, n, "AGC on, %.1f dB trim, target %.1f dBFS rms, max +%.1f dB, limiter at %.1f dBFS",
                  (double)c.trim_db, (double)c.target_dbfs, (double)c.max_gain_db,
                  (double)dbOfAmp(c.ceiling * kFullScale));
    return buf;
}

MicGain::MicGain() : cfg_(), gain_db_(0.0f) {}

void MicGain::configure(const MicGainConfig& c) {
    cfg_ = c;
    gain_db_ = c.trim_db;
}

void MicGain::reset() { gain_db_ = cfg_.trim_db; }

void MicGain::process(int16_t* s, size_t n, MicChunkStats* stats) {
    if (!s || n == 0) {
        if (stats) memset(stats, 0, sizeof(*stats));
        return;
    }

    // ---- measure the chunk ---------------------------------------------------------------------------------
    uint32_t peak = 0, zeros = 0;
    double sumsq = 0;
    for (size_t i = 0; i < n; ++i) {
        int v = s[i];
        if (v == 0) ++zeros;
        uint32_t a = (uint32_t)(v < 0 ? -v : v);
        if (a > peak) peak = a;
        sumsq += (double)v * (double)v;
    }
    const float rms_db = dbOfAmp(sqrt(sumsq / (double)n));

    // ---- decide the chunk's gain ---------------------------------------------------------------------------
    const float floor_db = cfg_.trim_db < 0.0f ? cfg_.trim_db : 0.0f;   // never attenuate further than the trim
    float desired = cfg_.trim_db;
    if (cfg_.agc && rms_db > cfg_.gate_dbfs) {
        desired = cfg_.trim_db + (cfg_.target_dbfs - rms_db);
    }
    if (desired < floor_db) desired = floor_db;
    if (desired > cfg_.max_gain_db) desired = cfg_.max_gain_db;
    if (cfg_.agc && peak > 0) {
        // Keep this chunk's own peak under the ceiling: no squashing of the waveform when the boost is asking for
        // more than the crest factor allows. Chunks whose peak is already above the ceiling get no boost at all.
        // A fixed trim (AGC off) is honoured as asked; the limiter covers that case.
        const float head = (float)(20.0 * log10((double)(cfg_.ceiling * kFullScale) / (double)peak));
        if (desired > head) desired = head;
    }
    if (desired < floor_db) desired = floor_db;

    const float coef = desired < gain_db_ ? kAttack : kRelease;
    gain_db_ += (desired - gain_db_) * coef;

    // ---- apply gain + soft limiter ------------------------------------------------------------------------
    // No boost (0 dB or a negative trim): the samples are passed through untouched. The limiter exists to catch
    // what the boost overshoots, not to reshape a car whose uplink is already hot.
    const double g = pow(10.0, (double)gain_db_ / 20.0);
    const double ceil_ = (double)cfg_.ceiling * (double)kFullScale;
    const double knee = 0.70 * ceil_;
    const double room = ceil_ - knee;
    uint32_t limited = 0, peak_out = 0;
    for (size_t i = 0; i < n; ++i) {
        double v = (double)s[i];
        if (g > 1.0001) {
            v *= g;
            double a = v < 0 ? -v : v;
            if (a > knee && room > 0.5) {
                double over = a - knee;
                a = knee + room * (over / (over + room));   // slope 1 at the knee, asymptote at the ceiling
                if (a > ceil_) a = ceil_;
                v = v < 0 ? -a : a;
                ++limited;
            }
        } else if (g != 1.0) {
            v *= g;
        }
        int16_t out = clamp16(v);
        s[i] = out;
        uint32_t oa = (uint32_t)(out < 0 ? -out : out);
        if (oa > peak_out) peak_out = oa;
    }

    if (stats) {
        stats->samples = (uint32_t)n;
        stats->peak_in = peak;
        stats->peak_out = peak_out;
        stats->zero_samples = zeros;
        stats->limited = limited;
        stats->rms_db_in = rms_db;
        stats->gain_db = gain_db_;
    }
}

MicLevelMeter::MicLevelMeter() : sumsq_(0) { reset(); }

void MicLevelMeter::reset() {
    memset(&acc_, 0, sizeof(acc_));
    acc_.rms_db_in = kSilenceDb;
    acc_.gain_db = 0.0f;
    sumsq_ = 0;
}

void MicLevelMeter::add(const MicChunkStats& st) {
    if (st.samples == 0) return;
    ++acc_.chunks;
    if (st.peak_in == 0) ++acc_.zero_chunks;   // peak 0 means every sample was 0: digital silence
    if (st.peak_in > acc_.peak_in) acc_.peak_in = st.peak_in;
    if (st.peak_out > acc_.peak_out) acc_.peak_out = st.peak_out;
    acc_.limited += st.limited;
    acc_.gain_db = st.gain_db;
    // st.rms_db_in is a dB value; keep the window RMS by re-linearising it into the sum of squares.
    double r = pow(10.0, (double)st.rms_db_in / 20.0) * (double)kFullScale;
    sumsq_ += r * r * (double)st.samples;
    acc_.samples += st.samples;
}

void MicLevelMeter::take(MicLevel* out) {
    if (!out) return;
    *out = acc_;
    out->rms_db_in = acc_.samples ? dbOfAmp(sqrt(sumsq_ / (double)acc_.samples)) : kSilenceDb;
    reset();
}

const char* micLevelLine(char* buf, size_t n, const MicLevel& l) {
    if (!buf || !n) return "";
    snprintf(buf, n,
             "in peak %u (%.1f dBFS) rms %.1f dBFS, gain %+.1f dB, out peak %u, limited %u, %u/%u chunks all-zero",
             (unsigned)l.peak_in, (double)dbOfAmp((double)l.peak_in), (double)l.rms_db_in, (double)l.gain_db,
             (unsigned)l.peak_out, (unsigned)l.limited, (unsigned)l.zero_chunks, (unsigned)l.chunks);
    return buf;
}

bool micLevelSilent(const MicLevel& l) {
    return l.samples > 0 && l.peak_in == 0 && l.zero_chunks == l.chunks;
}

} // namespace nbt
