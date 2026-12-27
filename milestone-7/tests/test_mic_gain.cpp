// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for the AA mic uplink conditioning (issue #386): gain, AGC, limiter, level meter. -DNBT_HOST_TEST build.
#include "audio/mic_gain.hpp"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_fail = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++g_fail; } } while (0)

// A steady tone at a given peak amplitude: crest factor 3 dB, like a voiced vowel.
static void tone(int16_t* s, size_t n, int amp, double hz, double* phase) {
    for (size_t i = 0; i < n; ++i) {
        *phase += 2.0 * 3.14159265358979 * hz / 16000.0;
        s[i] = (int16_t)(sin(*phase) * amp);
    }
}

int main() {
    // ---- 1. fixed trim, AGC off: +6 dB doubles, -6 dB halves, nothing is limited -----------------------------
    {
        nbt::MicGainConfig c;
        c.agc = false;
        c.trim_db = 6.0f;
        nbt::MicGain g;
        g.configure(c);
        CHECK(g.gainDb() == 6.0f);                              // configure starts at the trim
        int16_t s[256];
        double ph = 0;
        tone(s, 256, 4000, 200.0, &ph);
        nbt::MicChunkStats st;
        g.process(s, 256, &st);
        CHECK(st.samples == 256);
        CHECK(st.gain_db > 5.99f && st.gain_db < 6.01f);         // agc off: no smoothing, the trim applies as is
        CHECK(st.peak_in == 4000 || st.peak_in == 3999);
        CHECK(st.peak_out > 7900 && st.peak_out < 8100);         // 4000 * 2.0
        CHECK(st.limited == 0);
        CHECK(st.zero_samples < 20);                             // zero crossings only
        CHECK(st.rms_db_in > -23.0f && st.rms_db_in < -20.5f);   // sine at peak 4000: rms ~ -21.3 dBFS

        nbt::MicGain m;
        c.trim_db = -6.0f;
        m.configure(c);
        tone(s, 256, 4000, 200.0, &ph);
        m.process(s, 256, &st);
        CHECK(st.gain_db < -5.99f && st.gain_db > -6.01f);
        CHECK(st.peak_out > 1950 && st.peak_out < 2100);         // 4000 * 0.501
        CHECK(st.limited == 0);
    }

    // ---- 2. AGC off + trim 0 is exactly the pre-#386 path (a hot signal is not reshaped either) -------------
    {
        nbt::MicGainConfig c;
        c.agc = false;
        c.trim_db = 0.0f;
        nbt::MicGain g;
        g.configure(c);
        int16_t s[512], ref[512];
        double ph = 0;
        tone(s, 512, 32000, 300.0, &ph);                         // deliberately near full scale
        memcpy(ref, s, sizeof(s));
        nbt::MicChunkStats st;
        g.process(s, 512, &st);
        CHECK(memcmp(s, ref, sizeof(s)) == 0);                   // bit-exact
        CHECK(st.limited == 0);
        CHECK(st.peak_out >= 31900);
        CHECK(st.gain_db == 0.0f);
    }

    // ---- 3. AGC lifts a quiet uplink towards the target ----------------------------------------------------
    {
        nbt::MicGainConfig c;                                    // defaults: target -20, max +18, trim 0
        nbt::MicGain g;
        g.configure(c);
        int16_t s[256];
        double ph = 0;
        nbt::MicChunkStats st;
        tone(s, 256, 1000, 250.0, &ph);                          // peak 1000: rms ~ -33 dBFS, like the car
        g.process(s, 256, &st);
        CHECK(st.gain_db > 0.5f && st.gain_db < 3.0f);            // starts at 0 dB, one slow release step
        for (int b = 0; b < 60; ++b) { tone(s, 256, 1000, 250.0, &ph); g.process(s, 256, NULL); }
        tone(s, 256, 1000, 250.0, &ph);
        g.process(s, 256, &st);
        CHECK(st.gain_db > 12.5f && st.gain_db < 13.5f);          // -33.2 dBFS + 13.2 dB = the -20 dBFS target
        CHECK(st.limited == 0);                                   // 1000 * 4.6 stays under the knee
        CHECK(st.peak_out > 4300 && st.peak_out < 4800);
    }

    // ---- 4. A loud uplink is never attenuated (boost only) -------------------------------------------------
    {
        nbt::MicGainConfig c;
        nbt::MicGain g;
        g.configure(c);
        int16_t s[256];
        double ph = 0;
        for (int b = 0; b < 10; ++b) {
            tone(s, 256, 20000, 250.0, &ph);                     // rms ~ -9 dBFS: already above the target
            nbt::MicChunkStats st;
            g.process(s, 256, &st);
            CHECK(st.gain_db >= 0.0f);
            CHECK(st.peak_out == st.peak_in);
        }
    }

    // ---- 5. Silence is never amplified (gate) --------------------------------------------------------------
    {
        nbt::MicGainConfig c;
        nbt::MicGain g;
        g.configure(c);
        int16_t s[256];
        memset(s, 0, sizeof(s));
        nbt::MicChunkStats st;
        g.process(s, 256, &st);
        CHECK(st.gain_db == 0.0f);                               // held at the trim, not driven to +18
        CHECK(st.zero_samples == 256);
        CHECK(st.peak_in == 0 && st.peak_out == 0);
        CHECK(st.rms_db_in <= -119.0f);
    }

    // ---- 6. Limiter: a boost that would clip bends the peaks instead (sign kept, ceiling respected) ---------
    {
        nbt::MicGainConfig c;
        c.agc = false;
        c.trim_db = 18.0f;
        nbt::MicGain g;
        g.configure(c);
        int16_t s[1024], ref[1024];
        nbt::MicChunkStats st;
        double ph = 0;
        tone(s, 1024, 12000, 400.0, &ph);
        memcpy(ref, s, sizeof(ref));
        g.process(s, 1024, &st);
        CHECK(st.gain_db > 17.99f);
        CHECK(st.limited > 700);                                 // every sample past the knee (not the zero crossings)
        CHECK(st.peak_out <= 29192);
        CHECK(st.peak_out > 27500);                              // the knee bends 12000*7.9 down to ~-1.3 dBFS
        int sign_ok = 1;
        for (size_t i = 0; i < 1024; ++i)
            if ((ref[i] > 200 && s[i] < -200) || (ref[i] < -200 && s[i] > 200)) sign_ok = 0;   // no wrap-around
        CHECK(sign_ok);
    }

    // ---- 7. Gain falls fast and rises slowly (no pumping on a loud syllable) --------------------------------
    {
        nbt::MicGainConfig c;                                    // AGC on
        nbt::MicGain g;
        g.configure(c);
        int16_t s[256];
        double ph = 0;
        nbt::MicChunkStats st;
        tone(s, 256, 300, 250.0, &ph);                           // quiet: rms ~ -43 dBFS -> wants +18 dB
        g.process(s, 256, &st);
        const float rise = st.gain_db;                           // one 8 % release step of 18 dB
        CHECK(rise > 0.5f && rise < 3.0f);
        tone(s, 256, 20000, 250.0, &ph);                         // loud: wants 0 dB
        g.process(s, 256, &st);
        const float fall = st.gain_db;
        CHECK(fall < rise * 0.6f);                               // 50 % attack step, not 8 %
        CHECK(fall >= 0.0f);
    }

    // ---- 8. level meter: one line per 16000 samples, silence detection, line format -------------------------
    {
        nbt::MicLevelMeter meter;
        nbt::MicChunkStats st;
        memset(&st, 0, sizeof(st));
        st.samples = 1600;
        st.peak_in = 3000;
        st.peak_out = 3000;
        st.rms_db_in = -30.0f;
        st.gain_db = 6.0f;
        st.zero_samples = 10;
        for (int i = 0; i < 9; ++i) meter.add(st);
        CHECK(!meter.due());                                     // 14400 samples
        meter.add(st);
        CHECK(meter.due());                                      // 16000
        nbt::MicLevel lv;
        meter.take(&lv);
        CHECK(lv.chunks == 10 && lv.samples == 16000);
        CHECK(lv.peak_in == 3000);
        CHECK(lv.zero_chunks == 0);
        CHECK(lv.rms_db_in > -30.5f && lv.rms_db_in < -29.5f);
        CHECK(lv.gain_db == 6.0f);
        CHECK(!nbt::micLevelSilent(lv));
        CHECK(!meter.due());                                     // take() resets

        for (int i = 0; i < 10; ++i) {
            memset(&st, 0, sizeof(st));
            st.samples = 1600;
            st.zero_samples = 1600;
            st.rms_db_in = -120.0f;
            meter.add(st);
        }
        meter.take(&lv);
        CHECK(nbt::micLevelSilent(lv));
        CHECK(lv.zero_chunks == 10 && lv.peak_in == 0);

        char line[256];
        CHECK(strstr(nbt::micLevelLine(line, sizeof(line), lv), "in peak 0") != NULL);
        CHECK(strstr(line, "dBFS") != NULL);
        CHECK(strstr(line, "chunks all-zero") != NULL);
        memset(&lv, 0, sizeof(lv));
        lv.samples = 16000; lv.chunks = 63; lv.peak_in = 13691; lv.peak_out = 29191; lv.rms_db_in = -30.3f;
        lv.gain_db = 7.4f; lv.limited = 4;
        nbt::micLevelLine(line, sizeof(line), lv);
        CHECK(strstr(line, "in peak 13691") != NULL);
        CHECK(strstr(line, "rms -30.3 dBFS") != NULL);
        CHECK(strstr(line, "gain +7.4 dB") != NULL);
        CHECK(strstr(line, "out peak 29191") != NULL);
        CHECK(strstr(line, "0/63 chunks all-zero") != NULL);
    }

    // ---- 9. environment -----------------------------------------------------------------------------------
    {
        unsetenv("NBT_MIC_AGC"); unsetenv("NBT_MIC_GAIN"); unsetenv("NBT_MIC_TARGET");
        unsetenv("NBT_MIC_MAXGAIN"); unsetenv("NBT_MIC_GATE");
        nbt::MicGainConfig c = nbt::micGainConfigFromEnv();
        CHECK(c.agc);
        CHECK(c.trim_db == 0.0f && c.target_dbfs == -20.0f && c.max_gain_db == 18.0f);
        CHECK(c.ceiling > 0.88f && c.ceiling < 0.90f);

        setenv("NBT_MIC_AGC", "0", 1);
        setenv("NBT_MIC_GAIN", "6.5", 1);
        setenv("NBT_MIC_TARGET", "-14", 1);
        setenv("NBT_MIC_MAXGAIN", "12", 1);
        c = nbt::micGainConfigFromEnv();
        CHECK(!c.agc);
        CHECK(c.trim_db == 6.5f && c.target_dbfs == -14.0f && c.max_gain_db == 12.0f);

        setenv("NBT_MIC_GAIN", "100", 1);                        // clamped to +24 dB
        CHECK(nbt::micGainConfigFromEnv().trim_db == 24.0f);
        setenv("NBT_MIC_GAIN", "loud", 1);                       // unparsable: default
        CHECK(nbt::micGainConfigFromEnv().trim_db == 0.0f);
        setenv("NBT_MIC_AGC", "maybe", 1);                       // unrecognised: default (on)
        CHECK(nbt::micGainConfigFromEnv().agc);
        setenv("NBT_MIC_AGC", "off", 1);
        CHECK(!nbt::micGainConfigFromEnv().agc);

        char sum[160];
        c = nbt::micGainConfigFromEnv();
        CHECK(strstr(nbt::micGainSummary(sum, sizeof(sum), c), "AGC off") != NULL);
        unsetenv("NBT_MIC_TARGET"); unsetenv("NBT_MIC_MAXGAIN");
        c = nbt::micGainConfigFromEnv();
        c.agc = true;
        CHECK(strstr(nbt::micGainSummary(sum, sizeof(sum), c), "target -20.0 dBFS") != NULL);
        CHECK(strstr(nbt::micGainSummary(sum, sizeof(sum), c), "max +18.0 dB") != NULL);
    }

    if (g_fail) { printf("%d FAILED\n", g_fail); return 1; }
    printf("test_mic_gain: all checks passed\n");
    return 0;
}
