// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Policy state machine for bt-drop-a2dp / NBT_BT_DROP_A2DP (Issues #277 and #480).
// In Native Audio (browser) mode, Android Auto audio travels over AA's own TCP/USB channel rather than Bluetooth A2DP,
// while NBT Evo's Connectivity requires A2DP_SOURCE to be connected to accept wireless AA's Bluetooth SPP setup (#480).
// Keeping A2DP connected during a Native Audio session lets third-party navigation/alert apps with Bluetooth audio output
// hold BT media routing on the phone and deafen Gemini / Google Assistant (#277).
//
// Ring-fenced opt-in behaviour (only active when bt-drop-a2dp / NBT_BT_DROP_A2DP=1 AND audio mode is browser/native):
//   - Wait `settleDelaySec` (default 0 s, so A2DP disconnects before Android Auto media autoplay starts and Android's
//     ACTION_AUDIO_BECOMING_NOISY does not pause playback) after an AA session starts, then disconnect ONLY A2DP via
//     Connectivity's MOST FBlock 0x54 BTDDisconnectAs (HFPGW stays up, UserInitiatedDisconnect=1 stops auto-reconnect,
//     persisted iDrive Audio checkbox is untouched).
//   - At most one disconnect attempt per AA session (never fight Connectivity or the user if A2DP reconnects mid-session).
//   - Reconnect A2DP via BTDConnectAs when the AA session ends or the daemon shuts down cleanly, so wireless AA can
//     reconnect (#480).
//   - Disable for the rest of this daemon run if MOST rejects the request.
//
// Pure C++98, host-tested (tests/test_bt_a2dp_policy.cpp).
#ifndef NBT_BT_A2DP_POLICY_HPP
#define NBT_BT_A2DP_POLICY_HPP

#include <stdint.h>
#include <string>

namespace nbt {

class BtA2dpPolicy {
public:
    enum State {
        DISABLED = 0,
        IDLE,
        ARMED,
        DISCONNECT_SENT,
        DROPPED,
        RECONNECT_SENT
    };

    enum Action {
        ACTION_NONE = 0,
        ACTION_DISCONNECT,
        ACTION_RECONNECT
    };

    // GapErrorCode::INVALID_PARAM in libbssservice.so (table @0x1f526c).
    static const uint32_t kGapErrInvalidParam = 10u;

    BtA2dpPolicy()
        : state_(DISABLED), settleDelaySec_(0u), sessionStartSec_(0),
          sessionActive_(false), attemptedThisSession_(false), reconnectPending_(false) {}

    // Configure once at startup. Hard-gated to Native Audio (browser) mode: enabling in Bluetooth Audio mode would
    // silence Android Auto audio.
    void configure(bool optIn, bool nativeAudio, uint32_t settleDelaySec = 0u) {
        settleDelaySec_ = settleDelaySec;
        state_ = (optIn && nativeAudio) ? IDLE : DISABLED;
        sessionStartSec_ = 0;
        sessionActive_ = false;
        attemptedThisSession_ = false;
        reconnectPending_ = false;
        targetAddr_.clear();
    }

    State state() const { return state_; }
    bool enabled() const { return state_ != DISABLED; }
    bool inFlight() const { return state_ == DISCONNECT_SENT || state_ == RECONNECT_SENT; }
    // True while A2DP is intentionally disconnected (or transitioning) by this policy: suppresses false-positive
    // #480 / coding warnings from Connectivity refusing background SPP probes while an AA session is already running.
    bool a2dpDroppedByUs() const {
        return state_ == DISCONNECT_SENT || state_ == DROPPED || state_ == RECONNECT_SENT;
    }
    const std::string& targetAddr() const { return targetAddr_; }

    void onSessionStarted(uint32_t nowSec) {
        if (state_ == DISABLED) return;
        sessionActive_ = true;
        reconnectPending_ = false;
        sessionStartSec_ = nowSec;
        if (state_ == DROPPED) {
            // Already dropped from an uninterrupted handover; keep ownership until the new session ends.
            attemptedThisSession_ = true;
            return;
        }
        attemptedThisSession_ = false;
        state_ = ARMED;
    }

    // Called periodically (~250 ms) while an AA session is active.
    // phoneConn: GAP device connection state (2 = ACL connected, 3 = service connected).
    // a2dpState: last known A2DP_SOURCE state (-1 = unknown, 0 = disconnected, >= 1 = connected).
    Action tick(uint32_t nowSec, const std::string& phoneAddr, uint32_t phoneConn, int a2dpState,
                std::string* outAddr) {
        if (state_ != ARMED || !sessionActive_ || attemptedThisSession_) return ACTION_NONE;
        if ((uint32_t)(nowSec - sessionStartSec_) < settleDelaySec_) return ACTION_NONE;
        if (phoneAddr.empty() || phoneConn < 2u) return ACTION_NONE;
        if (a2dpState == 0) {
            // Already off (e.g. user disabled Media audio manually): do not send disconnect and do not reconnect later.
            attemptedThisSession_ = true;
            state_ = IDLE;
            return ACTION_NONE;
        }
        attemptedThisSession_ = true;
        targetAddr_ = phoneAddr;
        state_ = DISCONNECT_SENT;
        if (outAddr) *outAddr = targetAddr_;
        return ACTION_DISCONNECT;
    }

    // Called when BTDDisconnectAs ResultAck / ErrorAck arrives (err == 0 on success).
    // May return ACTION_RECONNECT if the AA session already ended while the disconnect was in flight.
    Action onDisconnectResponse(uint32_t gapError, std::string* outAddr) {
        if (state_ != DISCONNECT_SENT) return ACTION_NONE;
        if (gapError == 0u) {
            state_ = DROPPED;
            if (reconnectPending_ || !sessionActive_) {
                reconnectPending_ = false;
                if (!targetAddr_.empty()) {
                    state_ = RECONNECT_SENT;
                    if (outAddr) *outAddr = targetAddr_;
                    return ACTION_RECONNECT;
                }
                state_ = IDLE;
            }
            return ACTION_NONE;
        }
        reconnectPending_ = false;
        targetAddr_.clear();
        state_ = (gapError == kGapErrInvalidParam) ? DISABLED : IDLE;
        return ACTION_NONE;
    }

    // Called when the AA session ends.
    Action onSessionEnded(std::string* outAddr) {
        sessionActive_ = false;
        if (state_ == DISABLED) return ACTION_NONE;
        if (state_ == ARMED) {
            state_ = IDLE;
            return ACTION_NONE;
        }
        if (state_ == DISCONNECT_SENT) {
            // Wait for the disconnect response so we do not race ServiceConnect against an in-flight ServiceDisconnect.
            reconnectPending_ = true;
            return ACTION_NONE;
        }
        if (state_ == DROPPED && !targetAddr_.empty()) {
            state_ = RECONNECT_SENT;
            if (outAddr) *outAddr = targetAddr_;
            return ACTION_RECONNECT;
        }
        return ACTION_NONE;
    }

    // Called once on clean daemon shutdown before tearing down BluetoothManager.
    Action onShutdown(std::string* outAddr) {
        sessionActive_ = false;
        reconnectPending_ = false;
        if ((state_ == DROPPED || state_ == DISCONNECT_SENT) && !targetAddr_.empty()) {
            state_ = RECONNECT_SENT;
            if (outAddr) *outAddr = targetAddr_;
            return ACTION_RECONNECT;
        }
        if (state_ == ARMED) state_ = IDLE;
        return ACTION_NONE;
    }

    // Called when BTDConnectAs ResultAck / ErrorAck arrives.
    void onConnectResponse(uint32_t gapError) {
        (void)gapError;
        if (state_ != RECONNECT_SENT) return;
        targetAddr_.clear();
        state_ = (sessionActive_ && !attemptedThisSession_) ? ARMED : IDLE;
    }

    // Called when MOST cannot attach or returns an unrecoverable ErrorAck.
    void onRejected() {
        state_ = DISABLED;
        reconnectPending_ = false;
        targetAddr_.clear();
    }

private:
    State state_;
    uint32_t settleDelaySec_;
    uint32_t sessionStartSec_;
    bool sessionActive_;
    bool attemptedThisSession_;
    bool reconnectPending_;
    std::string targetAddr_;
};

} // namespace nbt

#endif // NBT_BT_A2DP_POLICY_HPP
