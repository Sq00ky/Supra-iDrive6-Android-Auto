// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_SOURCE_TRACKER_HPP
#define CAR_SOURCE_TRACKER_HPP

// Who owns the car's audio source, from the ConnectionMaster table (MOST 0x03/C03) plus nbt-aad's own route changes.
// The F-series cluster pop-up reads owned() to show the Android Auto track only while AA actually holds the speakers,
// instead of guessing from the phone's play-state (which cannot tell a pause from a source switch). Pure decode
// helpers below; the stateful SourceTracker is thread-safe (the C03 route runs on the MOST thread, the release/grab
// hooks on the audio thread, and owned()/haveSignal() are read by the pop-up worker on a third thread).

#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

namespace nbt {

// C03 payload: a 2-byte header, then 3-byte entries (ConnId hi, ConnId lo, state); state 0x00 means the connection
// is up to the speakers.
inline bool tableHasConn(const uint8_t* p, size_t n, uint16_t conn) {
    if (!p || n < 2 || (n - 2) % 3 != 0) return false;
    for (size_t i = 2; i + 3 <= n; i += 3)
        if (p[i + 2] == 0x00 && (uint16_t)(((uint16_t)p[i] << 8) | p[i + 1]) == conn) return true;
    return false;
}
inline bool tableHasAudible(const uint8_t* p, size_t n) {
    if (!p || n < 2 || (n - 2) % 3 != 0) return false;
    for (size_t i = 2; i + 3 <= n; i += 3)
        if (p[i + 2] == 0x00) return true;
    return false;
}
// Our connection present in ANY state (0x00 up, or 0x01 suspended: a volume mute drops the state to 01 but keeps the
// connection, which is not a source switch). Used to decide "still ours".
inline bool tableHasConnAnyState(const uint8_t* p, size_t n, uint16_t conn) {
    if (!p || n < 2 || (n - 2) % 3 != 0) return false;
    for (size_t i = 2; i + 3 <= n; i += 3)
        if ((uint16_t)(((uint16_t)p[i] << 8) | p[i + 1]) == conn) return true;
    return false;
}

// A tiny bounded set of ConnIds (a C03 table carries only a handful of up connections).
struct ConnSet {
    enum { kMax = 16 };
    uint16_t a[kMax];
    size_t n;
    ConnSet() : n(0) {}
    void clear() { n = 0; }
    void add(uint16_t c) { for (size_t i = 0; i < n; ++i) if (a[i] == c) return; if (n < kMax) a[n++] = c; }
    void remove(uint16_t c) { for (size_t i = 0; i < n; ++i) if (a[i] == c) { a[i] = a[--n]; return; } }
    bool has(uint16_t c) const { for (size_t i = 0; i < n; ++i) if (a[i] == c) return true; return false; }
};
inline ConnSet upConns(const uint8_t* p, size_t n) {
    ConnSet s;
    if (!p || n < 2 || (n - 2) % 3 != 0) return s;
    for (size_t i = 2; i + 3 <= n; i += 3)
        if (p[i + 2] == 0x00) s.add((uint16_t)(((uint16_t)p[i] << 8) | p[i + 1]));
    return s;
}

// The single authority on "is Android Auto the car's audio source", from ground-truth only (no per-source ConnId
// list, which varies by car).
//
// Inputs:
//   setMediaConn(c)      our browser audio connection, from BrowserConfig::conn (set when the route is (re)built, so a
//                        shim fallback 0x1d0 -> 0xb8 is reflected at the same moment). Presence of this = we hold it.
//   addOwnConn/removeOwn every OTHER connection nbt-aad opens (nav prompt, the voice mic): so one of ours turning up
//                        after a release is never mistaken for a new source.
//   noteReleasedByUs()   called the moment nbt-aad DECIDES to drop its route (releaseRoute), before audioconn -r runs,
//                        so the C03 that follows is not read as a switch. noteHeldByUs() when the route is back (grant).
//   reset()              session ended: forget everything, so ownership does not carry into the next session.
//   onC03(p,n,playing)   one C03 frame, from one shared route (MOST thread).
// Outputs:
//   haveSignal()         a usable C03 has been seen; until then the caller falls back to play-state (some cars send
//                        no C03 if AA was the source from boot and nothing switched).
//   owned()              AA holds the source now -> the pop-up shows (even paused).
//   onC03 -> kHandAway   once, on the transition where another real source takes over while playing (for a pause
//                        consumer; the cluster pop-up ignores the return value and reads owned()).
class SourceTracker {
public:
    enum Event { kNone = 0, kHandAway = 1 };

    explicit SourceTracker(uint16_t mediaConn)
        : mediaConn_(mediaConn), owned_(false), selfReleased_(false), haveSignal_(false), lastN_(0) {
        pthread_mutex_init(&mu_, NULL);
        own_.add(mediaConn);
    }
    ~SourceTracker() { pthread_mutex_destroy(&mu_); }

    void setMediaConn(uint16_t c) {
        pthread_mutex_lock(&mu_);
        if (c != mediaConn_) {
            own_.remove(mediaConn_); mediaConn_ = c; own_.add(c);
            // The conn just changed (a shim fallback 0x1d0 -> 0xb8). Re-evaluate the last C03 against it, in case that
            // frame already arrived and was read against the old conn, so owned() does not stay wrong until the next.
            if (lastN_) evalLocked(last_, lastN_, false);
        }
        pthread_mutex_unlock(&mu_);
    }
    void addOwnConn(uint16_t c)    { pthread_mutex_lock(&mu_); own_.add(c);    pthread_mutex_unlock(&mu_); }
    void removeOwnConn(uint16_t c) { pthread_mutex_lock(&mu_); if (c != mediaConn_) own_.remove(c); pthread_mutex_unlock(&mu_); }
    void noteReleasedByUs()        { pthread_mutex_lock(&mu_); selfReleased_ = true;  pthread_mutex_unlock(&mu_); }
    void noteHeldByUs()            { pthread_mutex_lock(&mu_); selfReleased_ = false; pthread_mutex_unlock(&mu_); }
    void reset()                   { pthread_mutex_lock(&mu_); owned_ = false; selfReleased_ = false; haveSignal_ = false; base_.clear(); pthread_mutex_unlock(&mu_); }

    bool haveSignal() const { pthread_mutex_lock(&mu_); bool v = haveSignal_; pthread_mutex_unlock(&mu_); return v; }
    bool owned() const      { pthread_mutex_lock(&mu_); bool v = owned_;      pthread_mutex_unlock(&mu_); return v; }

    Event onC03(const uint8_t* p, size_t n, bool playing) {
        pthread_mutex_lock(&mu_);
        if (p && n && n <= sizeof(last_)) { for (size_t i = 0; i < n; ++i) last_[i] = p[i]; lastN_ = n; }
        else lastN_ = 0;                            // too big to cache: setMediaConn just won't re-evaluate it
        const Event ev = evalLocked(p, n, playing);
        pthread_mutex_unlock(&mu_);
        return ev;
    }

private:
    SourceTracker(const SourceTracker&);             // holds a mutex: not copyable
    SourceTracker& operator=(const SourceTracker&);

    // The decision, with mu_ held. selfReleased_ is NOT cleared here even when we see our conn: a C03 can land between
    // releaseRoute() and the audioconn -r completing, and clearing then would make the frame after the remove read as
    // the car taking the source. Only noteHeldByUs() (the grant) and reset() clear it.
    Event evalLocked(const uint8_t* p, size_t n, bool playing) {
        const bool held = tableHasConnAnyState(p, n, mediaConn_);   // present in any state = still ours (even muted)
        const ConnSet s = upConns(p, n);                            // audible (state 0x00) entries, for backdrop/foreign
        Event ev = kNone;
        if (held) {                                 // Android Auto still holds the source (playing or suspended/muted)
            haveSignal_ = true;
            base_.clear();                          // backdrop = what is up that is neither ours nor a real source
            for (size_t i = 0; i < s.n; ++i) if (!own_.has(s.a[i])) base_.add(s.a[i]);
            owned_ = true;
        } else if (s.n != 0) {                      // our conn truly gone and something else is up
            haveSignal_ = true;
            bool foreign = false;                   // a conn that is not ours and not backdrop = a real new source
            for (size_t i = 0; i < s.n; ++i) if (!own_.has(s.a[i]) && !base_.has(s.a[i])) { foreign = true; break; }
            const bool takeover = foreign || !selfReleased_;   // new source, or the car took it (not our own release)
            if (takeover) {
                const bool wasOwned = owned_;
                owned_ = false;
                if (wasOwned && playing) ev = kHandAway;        // fire once, on the transition, while playing
            }
            // else: only backdrop / our own conns left and we released it -> still owned, nothing to do
        }
        // else: empty/transitional frame (nothing up, and we are not in it) -> keep state, wait
        return ev;
    }

    mutable pthread_mutex_t mu_;
    uint16_t mediaConn_;   // the connection whose presence means we hold the audio source (0x1d0 / 0xb8 / ...)
    ConnSet own_;          // every connection nbt-aad opens (media + nav prompt + voice mic): never a "new source"
    ConnSet base_;         // non-ours, non-source backdrop up while we last held (e.g. 0x1c1 eSRC_TEL_REF)
    bool owned_;
    bool selfReleased_;
    bool haveSignal_;
    uint8_t last_[64];     // the last C03 payload, so setMediaConn() can re-evaluate it when a shim fallback changes conn
    size_t lastN_;
    // NOTE: base_ is captured from each held frame as S \ own_. A real source momentarily up together with us on a
    // single handover frame would poison base_; not seen on any real capture (switches are clean), left as a known
    // theoretical edge rather than tracked across frames.
};

}  // namespace nbt

#endif
