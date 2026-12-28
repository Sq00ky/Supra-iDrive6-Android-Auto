// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef AUDIO_CONFIG_HPP
#define AUDIO_CONFIG_HPP

// The audio settings, read from the environment in one place (host-tested: tests/test_audio_config.cpp). main reads
// the mode and the selected mode's config once at start-up and hands it over. Every setting keeps the parsing,
// default and range it had where it used to be read. Not here: the per-session ack settings (NBT_AA_MAX_UNACKED,
// NBT_AA_ACK_FORCE_MS, NBT_AA_ACK_TIMES: AudioAcks reads them at each session start), NBT_MIC (mic_uplink),
// NBT_VOICE_SCENARIO, NBT_BT_PLAY, the audioconn wrapper's NBT_AUDIOCONN* and the A2I mode's own settings.

#include "nbt_env.hpp"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace nbt {

// Bluetooth audio mode (default ON since v1.7.5; car-verified 2026-10-23): leaves Android Auto media to the
// phone's Bluetooth A2DP link. The ServiceDiscovery omits the AA media sink (channel 9) so the phone plays
// media over A2DP, and the daemon asks the AudioManager for the car's Bluetooth audio
// source (`audioconn -b 0x3a 0x1`, car-verified to work from outside the HMI). The A2I pipeline is not
// opened in this mode. Overrides: NBT_BT_SRC (default 0x3a eSRC_A2DP), NBT_BT_SINK (default 0x1
// eSNK_SPEAKERS), NBT_BT_RELEASE=1 (release the source when the phone disconnects), NBT_SDR_DROP.
// Audio path for Android Auto sound. NBT_AUDIO_MODE picks it; when unset, the older NBT_AUDIO_BT switch decides
// (on = bt, 0/off = a2i) and with neither set the default is bt again (v1.8.66; browser was the default in
// v1.8.61..v1.8.65 and stays available with NBT_AUDIO_MODE=browser).
//   bt       (default) media, nav prompts and Assistant speech stay on the phone's Bluetooth A2DP link
//   browser  the AA media (ch 9), guidance (ch 8) and system-audio (ch 16) streams are mixed in the
//            daemon, with media ducked under guidance/system sounds, and played through the car's browser audio
//            source (dev-libasound -> A2I input_stereo_3, ConnectionMaster connection 0xb8). See browser_audio.hpp.
//   a2i      the old staged A2I pipeline (a2i_audio.cpp, NBT_AUDIO_STAGE); not audible on the car
enum AudioMode { AUDIO_MODE_BT = 0, AUDIO_MODE_BROWSER = 1, AUDIO_MODE_A2I = 2 };

// "Use Native Audio instead of Bluetooth" (iDrive Settings checkbox, rhmiapp-45; flag kNativeAudioFlagName, a
// hand-made one also counts, nbt_paths.hpp): browser mode, i.e. Android Auto sound over the Android Auto connection
// through the car's own audio instead of Bluetooth A2DP. Only when neither NBT_AUDIO_MODE nor NBT_AUDIO_BT is set in
// nbt-aad.env (those win). Read once per daemon run, so a change applies at the next Start / Restart.
static const char* const kNativeAudioFlagName = "native-audio";

// Pure part (host-tested): NBT_AUDIO_MODE's value (NULL = unset), envFlag("NBT_AUDIO_BT") (-1 = unset) and the flag file.
inline AudioMode audioModeSetting(const char* mode, int bt, bool nativeFlag) {
    if (mode && *mode) {
        if (strcmp(mode, "browser") == 0) return AUDIO_MODE_BROWSER;
        if (strcmp(mode, "a2i") == 0) return AUDIO_MODE_A2I;
        if (strcmp(mode, "bt") == 0) return AUDIO_MODE_BT;
    }
    if (bt >= 0) return bt == 0 ? AUDIO_MODE_A2I : AUDIO_MODE_BT;
    return nativeFlag ? AUDIO_MODE_BROWSER : AUDIO_MODE_BT;
}

// The checkbox is read once: every audioMode() caller in a run must see the same mode, even if the box is flipped.
inline bool nativeAudioFlagSet() {
    static int s = -1;
    if (s < 0) s = flagSet(kNativeAudioFlagName) ? 1 : 0;
    return s == 1;
}

// Nav prompts on their own channel unless the iDrive Settings checkbox "Nav prompts mixed into Music" is ticked (the
// marker below; off by default; NBT_SPEECH_OWN_CHANNEL=1 / 0 wins either way). Browser mode only: on, a nav prompt goes to the car's nav prompt
// channel (speech_out.hpp) also while Android Auto music plays on the browser source, so it uses the navigation volume
// like the factory nav; the car mutes the browser source for the prompt. Off = the v1.9.78..v1.9.116 behaviour: while
// music plays the prompt stays in the browser mix with the music ducked (sabifa, ddb5ad0). Read at every prompt.
static const char* const kNavPromptMixFlagName = "nav-prompt-mix";
inline bool navPromptOwnChannelSetting(const char* env, bool mixFlag) { return usbSettingOn(env, !mixFlag); }
inline bool navPromptOwnChannel() {
    return navPromptOwnChannelSetting(getenv("NBT_SPEECH_OWN_CHANNEL"), flagSet(kNavPromptMixFlagName));
}

inline AudioMode audioMode() {
    return audioModeSetting(getenv("NBT_AUDIO_MODE"), envFlag("NBT_AUDIO_BT"), nativeAudioFlagSet());
}

inline const char* audioModeName(AudioMode m) {
    return m == AUDIO_MODE_BROWSER ? "browser" : (m == AUDIO_MODE_A2I ? "a2i" : "bt");
}

inline bool btAudioEnabled() {
    return audioMode() == AUDIO_MODE_BT;
}

inline bool browserAudioEnabled() {
    return audioMode() == AUDIO_MODE_BROWSER;
}

// The car's nav prompter and its focus source (eSRC_NAV_AUTO): browser mode's NBT_SPEECH_EP / NBT_SPEECH_SRC defaults.
const char* const kNavPromptEndpoint = "/input_mono_0";
const uint32_t kNavPromptSrc = 0x1a;

// Entertainment source, the default in browser mode: the music mix plays on the car's Entertainment source
// BON_BROWSER_ENT (ConnectionMaster connection 0x1d0, plugin AuxInOEStream1), written straight to the A2I input that
// feeds it (/input_stereo_0, car-verified with audioprobe 2026-11-28; sounds better than the browser source on the
// Supra) instead of the browser source 0xb8 through the libasound shim. The iDrive Settings checkbox
// "Disable Entertainment audio source" (the marker below, unticked by default) goes back to the browser source; NBT_BROWSER_ENT=1 /
// 0 wins either way; NBT_BROWSER_CONN and NBT_BROWSER_ENT_EP still override the two. If the A2I input does not open,
// the device falls back to the shim and the connection to 0xb8 (asound_device.cpp / browser_audio.cpp). Read once per
// daemon run (leaving Settings restarts nbt-aad).
static const char* const kBrowserEntOffFlagName = "no-browser-ent";
const uint32_t kBrowserEntConn = 0x1d0;
const uint32_t kBrowserConnDefault = 0xb8;
const char* const kBrowserEntEndpoint = "/input_stereo_0";
inline bool browserEntSetting(const char* env, bool offFlag) { return usbSettingOn(env, !offFlag); }
// Entertainment source sample rate: the A2I input opens at 44100 Hz by default (car-verified with audioprobe), and the
// phone's 48 kHz media is resampled to it. The iDrive Settings checkbox "Entertainment audio at 48 kHz" (the marker
// below, unticked by default) opens it at 48000 Hz instead, so the media plays without resampling (car-verified on an
// F30 2026-12-13..16: the input takes samples at 48000 Hz +-0.01 %). NBT_BROWSER_ENT_RATE=44100 / 48000 wins either
// way; any other value is ignored. If the input refuses 48000 it opens at 44100 (asound_device.cpp). No effect with
// "Disable Entertainment audio source" ticked. Read once per daemon run (leaving Settings restarts nbt-aad).
static const char* const kEnt48kFlagName = "ent-48k";
uint32_t entRateSetting(const char* env, bool flag48k);

// NBT_SPEECH (both audio modes, speech_out.hpp).
struct SpeechConfig {
    bool enabled;               // NBT_SPEECH (browser: on unless 0/off/no/false; BT: only "1" turns it on)
    const char* endpoint;       // NBT_SPEECH_EP (browser kNavPromptEndpoint; BT NULL = the factory alternate nav endpoint)
    uint32_t src;               // NBT_SPEECH_SRC (browser kNavPromptSrc; BT 0; 0 = no audioconn request)
    uint32_t sink;              // NBT_SPEECH_SINK (0x1)
    int hold_ms;                // NBT_SPEECH_HOLD_MS (500, 0..5000)
    SpeechConfig();
};

// Browser audio mode (browser_audio.hpp has what each setting does).
struct BrowserConfig {
    bool ent;                   // Entertainment source (browserEntSetting: NBT_BROWSER_ENT / the browser-ent flag)
    const char* a2i_ep;         // NBT_BROWSER_ENT_EP: its A2I input (kBrowserEntEndpoint; NULL = the libasound shim)
    uint32_t ent_rate;          // its rate (entRateSetting: NBT_BROWSER_ENT_RATE / the ent-48k flag; 44100 or 48000)
    uint32_t conn;              // NBT_BROWSER_CONN: connection id (0xb8, Entertainment 0x1d0; 0 = do not route)
    uint32_t want_rate;         // NBT_BROWSER_RATE: device rate to ask for (48000)
    uint32_t force_rate;        // NBT_BROWSER_FORCE_RATE: experiment, ask for this rate whatever (0 = off)
    int idle_s;                 // NBT_BROWSER_IDLE_S: release after this long without sound once media played (10)
    int prompt_idle_ms;         // NBT_BROWSER_PROMPT_IDLE_MS: release this long after a prompt alone (1000)
    uint32_t wait_ms;           // NBT_BROWSER_WAIT_MS: late-input wait per block (30, 0..60)
    uint32_t preroll_ms;        // NBT_BROWSER_PREROLL_MS: pre-roll per stream (60, 0..200)
    uint32_t media_preroll_ms;  // NBT_BROWSER_MEDIA_PREROLL_MS: cushion to build after a media START (350, 0..600;
                                // 0 = the normal pre-roll). Not after a dry-out (playout.hpp PrerollGate)
    bool drift;                 // NBT_BROWSER_DRIFT: media clock-drift correction (on; off with the input at 48 kHz)
    bool drift_auto;            // NBT_BROWSER_DRIFT unset: drift follows the rate the device really opens at
    bool drift_pi;              // NBT_BROWSER_DRIFT_LOOP: proportional-integral (default) or p
    int prio;                   // NBT_BROWSER_PRIO: mixer thread priority (15, 0..63; 0 = leave alone)
    bool resampler_linear;      // NBT_BROWSER_RESAMPLER=linear (default speexdsp)
    int speex_q;                // NBT_BROWSER_SPEEX_Q (5, 0..10)
    const char* resampler_file; // NBT_BROWSER_RESAMPLER_FILE: run-time engine switch (/tmp/nbt_resampler; "" = off)
    bool refocus;               // NBT_BROWSER_REFOCUS: build the connection again when the mic closes (on)
    const char* shim_path;      // NBT_BROWSER_ASOUND (/opt/mm/lib/libasound/libasound.so)
    const char* pcm;            // NBT_BROWSER_PCM: "card:device" instead of snd_pcm_open_preferred (NULL = unset)
    int frag;                   // NBT_BROWSER_FRAG: fragment bytes (4096; the device rounds and clamps it)
    int frags;                  // NBT_BROWSER_FRAGS: fragments (5; clamped to 1..256)
    int duck_db;                // NBT_DUCK_DB: media level while ducked (-12)
    uint32_t duck_attack_ms;    // NBT_DUCK_ATTACK_MS (80)
    uint32_t duck_release_ms;   // NBT_DUCK_RELEASE_MS (500)
    uint32_t duck_hold_ms;      // NBT_DUCK_HOLD_MS (600)
    int media_gain_db;          // NBT_MEDIA_GAIN_DB (0)
    int guidance_gain_db;       // NBT_GUIDANCE_GAIN_DB (0)
    int system_gain_db;         // NBT_SYSTEM_GAIN_DB (0)
    bool defer_acks;            // NBT_AA_DEFER_ACKS: ack AA audio once played (on)
    bool underflow_reports;     // NBT_AA_UNDERFLOW_REPORT: AudioUnderflowNotification to the phone (on)
    bool backlog_trim;          // NBT_BROWSER_BACKLOG_TRIM: drop a media backlog a slow route build left (on); with
                                // drift correction off it is the catch-up instead (audio/media_catchup.hpp)
    int catchup_ppm;            // NBT_BROWSER_CATCHUP_PPM: how much faster the catch-up plays (5000 = 0.5 %, 0..20000;
                                // 0 = hard drops only)
    uint32_t catchup_floor_ms;  // NBT_BROWSER_CATCHUP_FLOOR_MS: the catch-up never aims below this queue (400,
                                // 100..900): a level learned low after a restart is not trimmed back to
    SpeechConfig speech;
    BrowserConfig();            // the defaults
};
BrowserConfig readBrowserConfig();
// Unset, empty or unparsable NBT_SPEECH / NBT_SPEECH_EP / NBT_SPEECH_SRC take the given defaults.
SpeechConfig readSpeechConfig(bool def_enabled, const char* def_endpoint, uint32_t def_src);

// Bluetooth audio mode (bt_audio.hpp).
struct BtConfig {
    uint32_t src;               // NBT_BT_SRC: focus-form source (0x3a eSRC_A2DP)
    uint32_t sink;              // NBT_BT_SINK: focus-form sink (0x1 eSNK_SPEAKERS)
    uint32_t conn;              // NBT_BT_CONN: ConnectionMaster connection (0xc7; 0 = focus form)
    int route_delay_ms;         // NBT_BT_ROUTE_DELAY_MS (1500, 0..10000)
    bool auto_source;           // NBT_BT_AUTO_SOURCE; default on, never disables factory HFP calls
    bool refocus;               // NBT_BT_REFOCUS: request the source again when the mic closes (on)
    bool release;               // NBT_BT_RELEASE=1: release the source when the session ends
    const char* sdr_drop;       // NBT_SDR_DROP as given, for the start-up line ("9" when unset)
    SpeechConfig speech;
    BtConfig();
};
BtConfig readBtConfig();

} // namespace nbt

#endif // AUDIO_CONFIG_HPP
