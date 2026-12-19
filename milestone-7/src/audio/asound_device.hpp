// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AUDIO_ASOUND_DEVICE_HPP
#define AUDIO_ASOUND_DEVICE_HPP

// The browser mode's output device: the car's libasound shim (/opt/mm/lib/libasound/libasound.so, dlopen'ed: a
// multi-client front end of dev-libasound feeding A2I input_stereo_3, see browser_audio.hpp), opened for 16-bit
// stereo playback. Its log lines keep the [Browser] prefix. Used by the mixer thread only (load() also at init).
// The asound types stay in asound_device.cpp, so this header builds on the host too.
//
// Entertainment source (setA2iEndpoint, iDrive "Play music via Entertainment source (beta)"): instead of the shim, the mix
// goes straight to an A2I input (/input_stereo_0, which feeds ConnectionMaster connection 0x1d0 BON_BROWSER_ENT:
// car-verified with tools/audioprobe 2026-11-28, the only input audible on 0x1d0; input_stereo_3 is held by
// dev-libasound). 44.1 kHz stereo through A2IPlaybackStream, the class the nav prompts use; write() waits for room
// in its queue, so the mixer is paced by the input the way the shim's blocking write paces it.

#include <stdint.h>
#include <stddef.h>

namespace nbt {

class A2IPlaybackStream;

// The output device rate to ask for. want = the configured rate, kept if the device's reported range allows it, else
// its maximum (this car's browser device reports 22050..44100, so 48000 becomes 44100). force (non-zero) is asked for
// as is, whatever the device reports (NBT_BROWSER_FORCE_RATE experiment). min/max <= 0 = range unknown.
inline uint32_t pickDeviceRate(uint32_t want, uint32_t force, int min_rate, int max_rate) {
    if (force) return force;
    if (max_rate > 0 && ((int64_t)want > max_rate || (min_rate > 0 && (int64_t)want < min_rate)))
        return (uint32_t)max_rate;
    return want;
}

class AsoundDevice {
public:
    static const uint32_t kChannels = 2;   // stereo, interleaved

    AsoundDevice();
    ~AsoundDevice();

    // shim_path: the library to dlopen; want_rate / force_rate: see pickDeviceRate; pcm: "card:device" to open instead
    // of the preferred device (NULL / empty = preferred); frag / frags: fragment size and count as configured (open()
    // rounds and clamps them).
    void configure(const char* shim_path, uint32_t want_rate, uint32_t force_rate, const char* pcm, int frag,
                   int frags);
    // NULL / empty = the shim (default); else the A2I input to write to (Entertainment source). Before load().
    void setA2iEndpoint(const char* ep) { a2i_ep_ = (ep && *ep) ? ep : NULL; }
    const char* a2iEndpoint() const { return a2i_ep_; }
    // The rate to open the A2I input at (BrowserConfig::ent_rate, 44100 by default). 48000 that does not open is
    // retried at 44100 for the rest of the run. Before open().
    void setA2iRate(uint32_t rate) { a2i_rate_ = rate; }
    // Once per A2I open, after 30 s of AA media playing (call it every few seconds; playing = AA media played
    // throughout since the last call): true when the input takes samples more than 0.5 % off the rate it was opened
    // at, *fps = the measured frames/s. An input that accepts 48000 but plays at 44100 would sound low and run the
    // media queue full. False otherwise, and with no A2I input.
    bool a2iPaceOff(uint64_t now_ms, bool playing, double* fps);
    // The A2I input is open (Entertainment source), not the shim.
    bool usesA2i() const { return a2i_ != NULL; }
    // The A2I input did not open and open() fell back to the shim (the caller moves the route back to 0xb8).
    bool fellBackToShim() const { return a2i_fallback_; }
    bool load();     // dlopen the shim and look up its entry points (already loaded: true)
    void unload();   // dlclose (shutdown)

    // Opens the device: the configured fragment size first, then a deeper and a larger buffer. Already open: true.
    bool open();
    void close();
    bool isOpen() const { return pcm_ != NULL || a2i_ != NULL; }
    uint32_t rate() const { return rate_; }             // the rate actually set up
    uint32_t fragBytes() const { return frag_bytes_; }  // one device fragment = one mixer block

    // Writes frames of interleaved stereo; a short write (underrun, channel stopped) re-prepares and carries on.
    bool write(const int16_t* buf, size_t frames);
    uint32_t writeErrors() const { return write_errors_; }
    uint32_t prepares() const { return prepares_; }

    // Wait room per stats interval (whether waitIsSafe lets the mixer wait for late input): device writes, the ones
    // that blocked (the device was full), and the lowest / highest lead over real time seen before a block.
    void noteWrite(bool blocked) { ++writes_; if (blocked) ++writes_blocked_; }
    void noteLead(int64_t lead_ms) {
        if (!lead_seen_ || lead_ms < lead_min_) lead_min_ = lead_ms;
        if (!lead_seen_ || lead_ms > lead_max_) lead_max_ = lead_ms;
        lead_seen_ = true;
    }
    uint32_t writes() const { return writes_; }
    uint32_t writesBlocked() const { return writes_blocked_; }
    bool leadSeen() const { return lead_seen_; }
    int64_t leadMin() const { return lead_min_; }
    int64_t leadMax() const { return lead_max_; }
    void resetWaitRoom() { writes_ = writes_blocked_ = 0; lead_seen_ = false; }

private:
    AsoundDevice(const AsoundDevice&);
    AsoundDevice& operator=(const AsoundDevice&);

    bool openWith(int frag, int frags);
    bool openA2i();
    bool openA2iAt(uint32_t rate);

    const char* shim_path_;
    uint32_t want_rate_;
    uint32_t force_rate_;    // NBT_BROWSER_FORCE_RATE: ask the device for this rate whatever it reports (0 = off)
    const char* pcm_sel_;    // NBT_BROWSER_PCM
    int frag_cfg_, frags_cfg_;   // NBT_BROWSER_FRAG / NBT_BROWSER_FRAGS
    const char* a2i_ep_;         // Entertainment source: the A2I input (NULL = the shim)
    A2IPlaybackStream* a2i_;     // open A2I stream (Entertainment source)
    bool a2i_fallback_;          // the A2I input failed to open: the shim is used for the rest of the run
    uint32_t a2i_rate_;          // the rate the A2I input is opened at (44100; 48000 from the settings)
    uint32_t pace_writes_;       // a2iPaceOff: A2I buffers written at the previous call
    uint64_t pace_ms_;
    uint32_t pace_sum_writes_;   // buffers written over the intervals that count (media playing throughout)
    uint64_t pace_sum_ms_;       // and their length
    bool pace_seen_, pace_done_;

    // libasound shim (dlopen'ed, function pointers held as void* to keep the asound types out of this header)
    void* lib_;
    void* fn_[11];
    void* pcm_;
    uint32_t rate_;          // device rate actually set up
    uint32_t frag_bytes_;

    uint32_t write_errors_;
    uint32_t prepares_;
    uint32_t writes_, writes_blocked_;
    int64_t lead_min_, lead_max_;
    bool lead_seen_;
};

} // namespace nbt

#endif // AUDIO_ASOUND_DEVICE_HPP
