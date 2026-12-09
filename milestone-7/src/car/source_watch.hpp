// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_SOURCE_WATCH_HPP
#define CAR_SOURCE_WATCH_HPP

// Pause Android Auto when the driver picks another car audio source (FM/DAB, USB, CD, Bluetooth, AUX).
//
// In browser mode the phone keeps streaming silently once the car hands the speakers to another source, which wastes
// mobile data (issue raised on PR #454 by a G30 owner). The ConnectionMaster (MOST FBlock 0x03) broadcasts its
// connection table on fkt 0xC03 after every source change, to all the HMI screens, naming the connection that is
// audible to the speakers. Our own Entertainment stream is ConnId 0x1d0 (BON_BROWSER_ENT, see audio/config.hpp); the
// car's other sources are different ConnIds (FM 0x0001, DAB 0x68, CD 0x24, USB 0xbe/0xc1, BT A2DP 0xc7, AUX 0xbb, from
// a G30 `audioconn -l`). So when the audible ConnId leaves 0x1d0 for a different real source while the phone is
// playing, we pause the phone once. No auto-resume: pressing Play in Android Auto already re-requests the source.
//
// Pure and host-tested (tests/test_source_watch.cpp). main.cpp feeds each C03 payload and whether the phone is
// playing, and does the actual key send; this header only decides when.

#include <stddef.h>
#include <stdint.h>

namespace nbt {

// C03 payload: a 2-byte header, then 3-byte entries (ConnId high, ConnId low, state); state 0x00 means audible to the
// speakers. Returns the first audible ConnId, or 0 if the table is empty/malformed or nothing is audible.
inline uint16_t audibleConnId(const uint8_t* p, size_t n) {
    if (!p || n < 2 || (n - 2) % 3 != 0) return 0;
    for (size_t i = 2; i + 3 <= n; i += 3)
        if (p[i + 2] == 0x00) return (uint16_t)(((uint16_t)p[i] << 8) | p[i + 1]);
    return 0;
}

// Follows which source owns the speakers across C03 updates and fires once per hand-away from Android Auto.
struct SourceWatch {
    uint16_t ours;   // our Android Auto Entertainment ConnId (0x1d0)
    bool owned;      // the last definite audible source was ours
    bool paused;     // we paused the phone and have not seen Android Auto regain the source since

    explicit SourceWatch(uint16_t oursConn) : ours(oursConn), owned(false), paused(false) {}
};

// Feed one C03 payload and whether the phone is playing right now. Returns true exactly once, on the update where a
// different real source takes the speakers from Android Auto while it was playing — the caller then pauses the phone.
// An empty/transitional table (nothing audible yet) is ignored so a momentary gap mid-switch does not count.
inline bool sourceWatchOnC03(SourceWatch& w, const uint8_t* p, size_t n, bool playing) {
    const uint16_t cur = audibleConnId(p, n);
    if (cur == 0) return false;                 // nothing audible yet: wait for a definite source
    if (cur == w.ours) {                        // Android Auto holds, or just regained, the speakers
        w.owned = true;
        w.paused = false;
        return false;
    }
    const bool pauseNow = w.owned && !w.paused && playing;
    w.owned = false;                            // a different source owns the speakers now
    if (pauseNow) {
        w.paused = true;
        return true;
    }
    return false;
}

}  // namespace nbt

#endif
