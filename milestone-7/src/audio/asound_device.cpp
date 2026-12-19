// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "audio/asound_device.hpp"
#include "audio/a2i_stream.hpp"
#include <dlfcn.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/asoundlib.h>   // types and constants only: every function comes from the dlopen'ed shim

namespace nbt {

namespace {

// Shim entry points, in fn_[] order.
enum {
    F_OPEN = 0, F_OPEN_PREFERRED, F_CLOSE, F_INFO, F_PARAMS, F_SETUP, F_STATUS, F_PREPARE, F_WRITE, F_FLUSH,
    F_STRERROR, F_COUNT
};
const char* const kFnNames[F_COUNT] = {
    "snd_pcm_open", "snd_pcm_open_preferred", "snd_pcm_close", "snd_pcm_plugin_info", "snd_pcm_plugin_params",
    "snd_pcm_plugin_setup", "snd_pcm_plugin_status", "snd_pcm_plugin_prepare", "snd_pcm_plugin_write",
    "snd_pcm_plugin_flush", "snd_strerror"
};
typedef int (*FnOpen)(snd_pcm_t**, int, int, int);
typedef int (*FnOpenPreferred)(snd_pcm_t**, int*, int*, int);
typedef int (*FnClose)(snd_pcm_t*);
typedef int (*FnInfo)(snd_pcm_t*, snd_pcm_channel_info_t*);
typedef int (*FnParams)(snd_pcm_t*, snd_pcm_channel_params_t*);
typedef int (*FnSetup)(snd_pcm_t*, snd_pcm_channel_setup_t*);
typedef int (*FnStatus)(snd_pcm_t*, snd_pcm_channel_status_t*);
typedef int (*FnPrepare)(snd_pcm_t*, int);
typedef ssize_t (*FnWrite)(snd_pcm_t*, const void*, size_t);
typedef int (*FnFlush)(snd_pcm_t*, int);
typedef const char* (*FnStrerror)(int);

} // namespace

const uint32_t AsoundDevice::kChannels;

AsoundDevice::AsoundDevice()
    : shim_path_(NULL), want_rate_(48000), force_rate_(0), pcm_sel_(NULL), frag_cfg_(4096), frags_cfg_(5),
      a2i_ep_(NULL), a2i_(NULL), a2i_fallback_(false), a2i_rate_(A2I_SAMPLE_RATE_44K),
      pace_writes_(0), pace_ms_(0), pace_sum_writes_(0), pace_sum_ms_(0), pace_seen_(false), pace_done_(false), lib_(NULL),
      pcm_(NULL), rate_(0), frag_bytes_(0),
      write_errors_(0), prepares_(0), writes_(0), writes_blocked_(0), lead_min_(0), lead_max_(0), lead_seen_(false) {
    memset(fn_, 0, sizeof(fn_));
}

AsoundDevice::~AsoundDevice() {}

void AsoundDevice::configure(const char* shim_path, uint32_t want_rate, uint32_t force_rate, const char* pcm, int frag,
                             int frags) {
    shim_path_ = shim_path;
    want_rate_ = want_rate;
    force_rate_ = force_rate;
    pcm_sel_ = pcm;
    frag_cfg_ = frag;
    frags_cfg_ = frags;
}

bool AsoundDevice::load() {
    if (a2i_ep_) {
        printf("[Browser] output: A2I input %s (Entertainment source), the libasound shim is not used\n", a2i_ep_);
        return true;
    }
    if (lib_) return true;
    lib_ = dlopen(shim_path_, RTLD_NOW | RTLD_LOCAL);
    if (!lib_) {
        printf("[Browser] could not load %s: %s\n", shim_path_, dlerror());
        return false;
    }
    for (int i = 0; i < F_COUNT; ++i) {
        fn_[i] = dlsym(lib_, kFnNames[i]);
        if (!fn_[i] && i != F_STRERROR && i != F_FLUSH) {
            printf("[Browser] %s has no %s\n", shim_path_, kFnNames[i]);
            dlclose(lib_);
            lib_ = NULL;
            return false;
        }
    }
    printf("[Browser] libasound shim loaded: %s\n", shim_path_);
    return true;
}

void AsoundDevice::unload() {
    if (lib_) { dlclose(lib_); lib_ = NULL; }
}

// The shim hands our parameters to A2I_Client_Open (liba2i_client check_parameter), which only takes a package
// (= fragment) size that is a power of two of at least 32 bytes, 1..256 packages, and a whole buffer of at least twice
// the device period. Car log 2026-11-01: "check_parameter: Invalid uSizeOfPackage: 3528" (20 ms at 44.1 kHz), which
// snd_pcm_plugin_params reports as -22. A refused open can leave the handle half set up, so every try reopens it.
// Entertainment source: 4096-byte mixer blocks (23 ms) into a 24 KiB queue (139 ms), drained by the A2I worker in
// 1 KiB buffers at the input's pace. About the shim's 4096 x5 (116 ms), so the video lip sync stays where it was.
static const uint32_t kA2iFragBytes = 4096;
static const size_t kA2iQueueBytes = 24576;
static const int kA2iWriteWaitMs = 500;   // longer = the worker is stuck: the write fails (50 in a row reopen)

bool AsoundDevice::openA2i() {
    if (a2i_) return true;
    if (openA2iAt(a2i_rate_)) return true;
    if (a2i_rate_ == A2I_SAMPLE_RATE_44K) return false;
    printf("[Browser] the A2I input %s refused %u Hz: trying 44100 Hz\n", a2i_ep_, (unsigned)a2i_rate_);
    a2i_rate_ = A2I_SAMPLE_RATE_44K;   // for the rest of the run
    return openA2iAt(a2i_rate_);
}

// The A2I worker writes one buffer whenever the input takes one (silence when it runs short), so buffers written
// over time is the rate the input really plays at - but only while the car is taking buffers. Paused, before the
// source is granted, or with the car holding off buffers, the worker waits and the count would read low. So only the
// intervals between two calls with AA media playing throughout count; they are added up and judged once they make
// kPaceCheckMs: a short window can be off by a few tenths of a percent from scheduling alone.
static const uint64_t kPaceCheckMs = 30000;
static const double kPaceTolerance = 0.005;   // 0.5 %; 48000 played at 44100 is 8 % off

bool AsoundDevice::a2iPaceOff(uint64_t now_ms, bool playing, double* fps) {
    if (!a2i_ || pace_done_) return false;
    const uint32_t w = a2i_->writes();
    if (pace_seen_ && playing && w >= pace_writes_ && now_ms > pace_ms_) {
        pace_sum_writes_ += w - pace_writes_;
        pace_sum_ms_ += now_ms - pace_ms_;
    }
    pace_writes_ = w;   // the next interval starts here, counted or not
    pace_ms_ = now_ms;
    pace_seen_ = true;
    if (pace_sum_ms_ < kPaceCheckMs) return false;
    pace_done_ = true;
    const double f = (double)pace_sum_writes_ * (A2I_BUFFER_SIZE_STEREO / (kChannels * 2u)) * 1000.0 /
                     (double)pace_sum_ms_;
    *fps = f;
    const double off = rate_ ? f / (double)rate_ - 1.0 : 0.0;
    return off > kPaceTolerance || off < -kPaceTolerance;
}

bool AsoundDevice::openA2iAt(uint32_t rate) {
    A2IPlaybackStream* s = new A2IPlaybackStream("BrowserA2I", kA2iQueueBytes);
    A2IStreamConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.endpoint = a2i_ep_;
    cfg.fallback_endpoint = NULL;
    cfg.sample_rate = rate;
    cfg.channels = A2I_CHANNELS_STEREO;
    cfg.buffer_size = A2I_BUFFER_SIZE_STEREO;
    cfg.cookie_primary = A2I_COOKIE_LEGACY_PLAYBACK;   // what audioprobe opened /input_stereo_0 with on the car
    cfg.cookie_alternate = A2I_COOKIE_FACTORY;
    cfg.timeout_ms = 2000;
    if (!s->open(cfg)) {
        printf("[Browser] could not open the A2I input %s (Entertainment source)\n", a2i_ep_);
        delete s;
        return false;
    }
    if (!s->start(true)) {
        printf("[Browser] the A2I input %s opened but did not start\n", a2i_ep_);
        s->stop();
        delete s;
        return false;
    }
    a2i_ = s;
    rate_ = rate;
    frag_bytes_ = kA2iFragBytes;
    pace_seen_ = pace_done_ = false;
    pace_sum_writes_ = 0;
    pace_sum_ms_ = 0;
    printf("[Browser] device setup: A2I input %s, %u Hz x%u, %u-byte blocks, %u-byte queue (Entertainment source)\n",
           a2i_ep_, (unsigned)rate_, (unsigned)kChannels, (unsigned)frag_bytes_, (unsigned)kA2iQueueBytes);
    return true;
}

bool AsoundDevice::open() {
    if (a2i_ep_) {
        if (openA2i()) return true;
        printf("[Browser] Entertainment source unavailable (%s did not open): falling back to the browser source "
               "through the libasound shim for this run\n", a2i_ep_);
        a2i_ep_ = NULL;
        a2i_fallback_ = true;
        if (!load()) return false;
    }
    if (pcm_) return true;
    if (!lib_ && !load()) return false;
    int frag = frag_cfg_;     // NBT_BROWSER_FRAG
    int frags = frags_cfg_;   // NBT_BROWSER_FRAGS
    if (frag < 32) frag = 32;
    if (frags < 1) frags = 1;
    if (frags > 256) frags = 256;
    while (frag & (frag - 1)) frag &= frag - 1;   // round down to a power of two
    // First the configured size, then a deeper and a larger buffer in case the device period is long.
    const int tries[3][2] = { { frag, frags }, { frag, frags * 2 > 256 ? 256 : frags * 2 }, { frag * 2, 8 } };
    for (int t = 0; t < 3; ++t) {
        if (t > 0 && tries[t][0] == tries[t - 1][0] && tries[t][1] == tries[t - 1][1]) continue;
        if (t > 0) printf("[Browser] trying again with %d-byte fragments x%d\n", tries[t][0], tries[t][1]);
        if (openWith(tries[t][0], tries[t][1])) return true;
    }
    return false;
}

bool AsoundDevice::openWith(int frag, int frags) {
    snd_pcm_t* h = NULL;
    int card = -1, dev = -1, rc;
    const char* sel = pcm_sel_;   // NBT_BROWSER_PCM
    if (sel && *sel && sscanf(sel, "%d:%d", &card, &dev) == 2) {
        rc = ((FnOpen)fn_[F_OPEN])(&h, card, dev, SND_PCM_OPEN_PLAYBACK);
    } else {
        rc = ((FnOpenPreferred)fn_[F_OPEN_PREFERRED])(&h, &card, &dev, SND_PCM_OPEN_PLAYBACK);
    }
    const char* (*err)(int) = (FnStrerror)fn_[F_STRERROR];
    if (rc < 0 || !h) {
        printf("[Browser] PCM open failed (card %d device %d): %d %s\n", card, dev, rc, err ? err(rc) : "");
        return false;
    }
    printf("[Browser] PCM open: card %d device %d\n", card, dev);

    snd_pcm_channel_info_t info;
    memset(&info, 0, sizeof(info));
    info.channel = SND_PCM_CHANNEL_PLAYBACK;
    uint32_t rate = pickDeviceRate(want_rate_, force_rate_, 0, 0);
    int frag_min = 0, frag_max = 0;
    if (((FnInfo)fn_[F_INFO])(h, &info) == 0) {
        printf("[Browser] device info: rates %d..%d Hz, voices %d..%d, fragment %d..%d bytes, max buffer %d\n",
               info.min_rate, info.max_rate, info.min_voices, info.max_voices, info.min_fragment_size,
               info.max_fragment_size, info.max_buffer_size);
        rate = pickDeviceRate(want_rate_, force_rate_, info.min_rate, info.max_rate);
        if (force_rate_ && info.max_rate > 0 && ((int)force_rate_ > info.max_rate || (int)force_rate_ < info.min_rate))
            printf("[Browser] NBT_BROWSER_FORCE_RATE: asking for %u Hz, outside the reported %d..%d Hz\n", force_rate_,
                   info.min_rate, info.max_rate);
        frag_min = info.min_fragment_size;
        frag_max = info.max_fragment_size;
    } else {
        printf("[Browser] snd_pcm_plugin_info failed: asking for %u Hz anyway\n", rate);
    }

    // Keep the fragment a power of two inside the device's range (4096 bytes = 1024 frames = 23 ms at 44.1 kHz).
    while (frag_max > 0 && frag > frag_max && frag > 32) frag >>= 1;
    while (frag_min > 0 && frag < frag_min) frag <<= 1;

    snd_pcm_channel_params_t p;
    memset(&p, 0, sizeof(p));
    p.channel = SND_PCM_CHANNEL_PLAYBACK;
    p.mode = SND_PCM_MODE_BLOCK;
    p.start_mode = SND_PCM_START_FULL;
    p.stop_mode = SND_PCM_STOP_STOP;
    p.buf.block.frag_size = frag;
    p.buf.block.frags_min = 1;
    p.buf.block.frags_max = frags;
    p.format.interleave = 1;
    p.format.format = SND_PCM_SFMT_S16_LE;
    p.format.rate = (int32_t)rate;
    p.format.voices = (int32_t)kChannels;
    rc = ((FnParams)fn_[F_PARAMS])(h, &p);
    if (rc < 0) {
        printf("[Browser] snd_pcm_plugin_params failed: %d %s (%u Hz, %d-byte fragments x%d; the reason is in "
               "sloginfo: dev-libasound / check_parameter)\n", rc, err ? err(rc) : "", rate, frag, frags);
        ((FnClose)fn_[F_CLOSE])(h);
        return false;
    }
    snd_pcm_channel_setup_t su;
    memset(&su, 0, sizeof(su));
    su.channel = SND_PCM_CHANNEL_PLAYBACK;
    if (((FnSetup)fn_[F_SETUP])(h, &su) == 0) {
        if (su.format.rate > 0) rate = (uint32_t)su.format.rate;
        if (su.buf.block.frag_size > 0) frag = su.buf.block.frag_size;
        printf("[Browser] device setup: %d Hz x%d, format %d, fragment %d bytes x%d\n", su.format.rate,
               su.format.voices, su.format.format, su.buf.block.frag_size, su.buf.block.frags);
        if (su.format.voices > 0 && su.format.voices != (int)kChannels)
            printf("[Browser] WARNING: device gave %d voices, the mixer writes %u\n", su.format.voices, kChannels);
        if (force_rate_)
            printf("[Browser] NBT_BROWSER_FORCE_RATE: the device %s %u Hz (got %u Hz)\n",
                   rate == force_rate_ ? "accepted" : "did not take", force_rate_, rate);
    }
    rc = ((FnPrepare)fn_[F_PREPARE])(h, SND_PCM_CHANNEL_PLAYBACK);
    if (rc < 0) {
        printf("[Browser] snd_pcm_plugin_prepare failed: %d %s\n", rc, err ? err(rc) : "");
        ((FnClose)fn_[F_CLOSE])(h);
        return false;
    }
    pcm_ = h;
    rate_ = rate;
    frag_bytes_ = (uint32_t)frag;
    return true;
}

void AsoundDevice::close() {
    if (a2i_) {
        a2i_->stop();
        printf("[Browser] A2I input %s closed (%u buffers written, %u underruns)\n", a2i_ep_, (unsigned)a2i_->writes(),
               (unsigned)a2i_->underruns());
        delete a2i_;
        a2i_ = NULL;
        return;
    }
    if (!pcm_) return;
    snd_pcm_t* h = (snd_pcm_t*)pcm_;
    if (fn_[F_FLUSH]) ((FnFlush)fn_[F_FLUSH])(h, SND_PCM_CHANNEL_PLAYBACK);
    ((FnClose)fn_[F_CLOSE])(h);
    pcm_ = NULL;
    printf("[Browser] PCM closed\n");
}

bool AsoundDevice::write(const int16_t* buf, size_t frames) {
    if (a2i_) {
        const size_t bytes = frames * kChannels * 2;
        // Wait for room: the A2I worker drains the queue at the input's pace, so this blocks like the shim's write.
        for (int waited = 0; a2i_->queued() + bytes > a2i_->ringCapacity(); waited += 2) {
            if (waited >= kA2iWriteWaitMs || !a2i_->isRunning()) { ++write_errors_; return false; }
            usleep(2000);
        }
        a2i_->write(reinterpret_cast<const uint8_t*>(buf), bytes);
        return true;
    }
    snd_pcm_t* h = (snd_pcm_t*)pcm_;
    const uint8_t* p = reinterpret_cast<const uint8_t*>(buf);
    size_t left = frames * kChannels * 2;
    for (int attempt = 0; left > 0 && attempt < 3; ++attempt) {
        ssize_t n = ((FnWrite)fn_[F_WRITE])(h, p, left);
        if (n > 0) { p += n; left -= (size_t)n; if (left == 0) break; }
        // Short write: underrun or the channel stopped. Re-prepare and carry on.
        snd_pcm_channel_status_t st;
        memset(&st, 0, sizeof(st));
        st.channel = SND_PCM_CHANNEL_PLAYBACK;
        if (((FnStatus)fn_[F_STATUS])(h, &st) == 0 &&
            (st.status == SND_PCM_STATUS_UNDERRUN || st.status == SND_PCM_STATUS_READY)) {
            ((FnPrepare)fn_[F_PREPARE])(h, SND_PCM_CHANNEL_PLAYBACK);
            ++prepares_;
        } else if (n < 0) {
            ++write_errors_;
            return false;
        }
    }
    return left == 0;
}

} // namespace nbt
