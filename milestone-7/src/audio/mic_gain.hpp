// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AUDIO_MIC_GAIN_HPP
#define AUDIO_MIC_GAIN_HPP

// Car microphone -> phone uplink conditioning (issue #386).
//
// The factory uplink (Carplay_Siri_1mic -> /output_mono_AirPlayUL) delivers speech at roughly -37..-27 dBFS RMS
// on the car: the SSE/Siri tuning normalises for Siri, which expects a near-field phone mic, and the hands-free mic
// sits 60+ cm from the driver. Google's Assistant/Gemini ASR gets the same quiet PCM over AA channel 14 and its
// recognition collapses at normal talking volume (louder works, holding the phone - i.e. a near-field mic - works).
//
// This module lifts the uplink to a sane level without touching the routing:
//   * a per-chunk AGC towards NBT_MIC_TARGET (-20 dBFS RMS by default), boost only, capped by NBT_MIC_MAXGAIN and,
//     per chunk, by the headroom the chunk's own peak leaves under the ceiling (so the waveform is not squashed);
//   * NBT_MIC_GAIN, a fixed dB trim on top (may be negative);
//   * a soft limiter (rational knee, no look-ahead) as the safety net for inter-chunk overshoot: it never clips,
//     it bends the last few dB instead;
//   * below NBT_MIC_GATE (default -62 dBFS) the gain is held, so silence is not amplified into hiss.
// AGC off (NBT_MIC_AGC=0) leaves only the fixed trim; trim 0 + AGC off = the pre-#386 behaviour, bit-exact.
//
// Everything here is plain arithmetic on int16 samples so the host tests can drive it (tests/test_mic_gain.cpp).

#include <stddef.h>
#include <stdint.h>

namespace nbt {

struct MicGainConfig {
    bool  agc;
    float trim_db;       // NBT_MIC_GAIN
    float target_dbfs;   // NBT_MIC_TARGET
    float max_gain_db;   // NBT_MIC_MAXGAIN
    float gate_dbfs;     // NBT_MIC_GATE
    float ceiling;       // linear peak ceiling (0.891 = -1 dBFS)

    MicGainConfig();
};

// Reads NBT_MIC_AGC / NBT_MIC_GAIN / NBT_MIC_TARGET / NBT_MIC_MAXGAIN / NBT_MIC_GATE. Clamped, unparsable = default.
MicGainConfig micGainConfigFromEnv();

// One line for the start-up log: "AGC on, +0 dB trim, target -20 dBFS, max +18 dB".
const char* micGainSummary(char* buf, size_t n, const MicGainConfig& c);

// Per-chunk measurements, both before and after the gain/limiter.
struct MicChunkStats {
    uint32_t samples;
    uint32_t peak_in;        // |sample| max before the gain, 0..32767
    uint32_t peak_out;       // |sample| max after the gain and limiter
    uint32_t zero_samples;   // exact zeros in the chunk (digital silence: the car is not routing yet)
    uint32_t limited;        // samples the limiter bent
    float    rms_db_in;      // chunk RMS before the gain (-inf clamped to -120 dBFS)
    float    gain_db;        // gain applied to this chunk
};

class MicGain {
public:
    MicGain();

    void configure(const MicGainConfig& c);
    const MicGainConfig& config() const { return cfg_; }

    // Gain + soft limit in place. stats may be NULL. n is a sample count, not a byte count.
    void process(int16_t* s, size_t n, MicChunkStats* stats);

    float gainDb() const { return gain_db_; }
    void reset();   // forget the smoothed gain (a new mic open starts from the configured trim)

private:
    MicGainConfig cfg_;
    float gain_db_;
};

// ---- per-second level meter (what the users grep to confirm the uplink) -------------------------------------

struct MicLevel {
    uint32_t samples;
    uint32_t chunks;
    uint32_t zero_chunks;
    uint32_t peak_in;
    uint32_t peak_out;
    uint32_t limited;
    float    rms_db_in;
    float    gain_db;        // last chunk's gain
};

class MicLevelMeter {
public:
    MicLevelMeter();
    void reset();
    void add(const MicChunkStats& st);
    bool due() const { return acc_.samples >= 16000u; }   // one line per second of 16 kHz audio
    void take(MicLevel* out);                          // fills out and resets the accumulator

private:
    MicLevel acc_;
    double   sumsq_;
};

// "in peak 13691 (-7.6 dBFS) rms -30.3 dBFS, gain +7.4 dB, out peak 32112, limited 12, 0/63 chunks all-zero"
const char* micLevelLine(char* buf, size_t n, const MicLevel& l);

// True when the whole window was digital silence (no car mic audio at all, as opposed to a quiet cabin).
bool micLevelSilent(const MicLevel& l);

} // namespace nbt

#endif // AUDIO_MIC_GAIN_HPP
