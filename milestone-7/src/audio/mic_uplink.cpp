// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "audio/mic_uplink.hpp"
#include "nbt_env.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace nbt {

bool micEnabled() {
    if (envFlag("NBT_MIC") == 0) return false;
    return access(appFile(kMicDisableName).c_str(), F_OK) != 0;
}

bool MicUplink::start() {
    if (mic_.isRunning()) return true;
    if (!mic_.isOpen()) {
        A2IStreamConfig cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.endpoint          = A2I_ENDPOINT_MIC_UL;
        cfg.fallback_endpoint = NULL;
        cfg.sample_rate       = 16000;
        cfg.channels          = A2I_CHANNELS_MONO;
        cfg.buffer_size       = A2I_BUFFER_SIZE_MONO;
        cfg.cookie_primary    = A2I_COOKIE_LEGACY_CAPTURE;
        cfg.cookie_alternate  = A2I_COOKIE_FACTORY;
        cfg.timeout_ms        = 2000;
        if (!mic_.open(cfg)) {
            printf("[Mic] could not open %s\n", A2I_ENDPOINT_MIC_UL);
            return false;
        }
    }
    return mic_.start(cb_, user_);
}

// Once per second of open mic: what the car sent and what the phone gets. Samples are already conditioned by
// MicGain (audio/mic_gain.hpp), so "in" is the raw uplink and "out" is the PCM in the AA frames.
void micLevelMeter(const MicChunkStats& st, const uint8_t* pcm_data, size_t size) {
    static MicLevelMeter meter;
    static FILE* dump = NULL;
    static int dump_state = -1;              // -1 unknown, 0 off, 1 on, 2 full
    static uint32_t dumped = 0;
    static uint32_t silent_runs = 0;

    meter.add(st);
    if (meter.due()) {
        MicLevel lv;
        meter.take(&lv);
        char line[256];
        printf("[Mic] level: %s\n", micLevelLine(line, sizeof(line), lv));
        // Digital silence for a whole second is not a quiet cabin, it is no audio at all: the AudioMatrix has not
        // routed the car mic into /output_mono_AirPlayUL (yet), or the capture endpoint is not fed. Gemini then
        // hears nothing while this line repeats - that is the state a "phone microphone" report looks like.
        if (micLevelSilent(lv)) {
            if (++silent_runs == 1 || (silent_runs % 5) == 0)
                printf("[Mic] WARNING: %u s of digital silence on the uplink - no car mic audio reached the phone "
                       "(AudioMatrix scenario not routing, or %s is not fed)\n",
                       (unsigned)silent_runs, A2I_ENDPOINT_MIC_UL);
        } else {
            silent_runs = 0;
        }
    }
    if (dump_state < 0) dump_state = getenv("NBT_MIC_DUMP") ? 1 : 0;
    if (dump_state == 1) {
        if (!dump) dump = fopen("/dev/shmem/nbt-aad-mic.raw", "wb");
        if (dump) {
            fwrite(pcm_data, 1, size, dump);
            dumped += (uint32_t)size;
            if (dumped >= 30u * 32000u) { fclose(dump); dump = NULL; dump_state = 2; printf("[Mic] dump complete (/dev/shmem/nbt-aad-mic.raw)\n"); }
            else fflush(dump);
        }
    }
}

} // namespace nbt
