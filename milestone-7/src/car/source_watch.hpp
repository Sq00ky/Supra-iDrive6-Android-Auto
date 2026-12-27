// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CAR_SOURCE_WATCH_HPP
#define CAR_SOURCE_WATCH_HPP

// Pause Android Auto when the driver picks another car audio source (FM/DAB, USB, CD, Bluetooth, AUX).
//
// In browser mode the phone keeps streaming silently once the car hands the speakers to another source, which wastes
// mobile data (issue raised on PR #454 by a G30 owner). The ConnectionMaster (MOST FBlock 0x03) broadcasts its
// connection table on fkt 0xC03 after every source change, to all the HMI screens. The payload is a 2-byte header
// then 3-byte entries (ConnId high, ConnId low, state); state 0x00 means the connection is up.
//
// Our own Entertainment stream is ConnId 0x1d0 (BON_BROWSER_ENT, see audio/config.hpp). We do NOT try to read "which
// single ConnId owns the speakers": a G30 capture (ivo1bg, PR #454) showed the table carries unrelated always-on
// connections too (e.g. 0x1c1 eSRC_TEL_REF, a phone reference, often listed first), so "the first entry that is up"
// is not the audible source. The other sources' ConnIds also vary by car (that G30 had USB on 0x312, not the
// 0xbe/0xc1 from its audioconn -l), so hard-coding per-source handles is fragile.
//
// Instead: Android Auto owns the speakers as long as 0x1d0 appears anywhere in the table. When 0x1d0 leaves the table
// while some other connection is still up (so it is a real hand-away, not a momentary empty frame mid-switch) and the
// phone is playing, we pause the phone once. This needs no per-source handles and also covers a switch that adds no
// new entry (e.g. CD with no disc). No auto-resume: pressing Play in Android Auto already re-requests the source.
//
// Pure and host-tested (tests/test_source_watch.cpp) against the real C03 frames from the G30 capture. main.cpp feeds
// each C03 payload and whether the phone is playing, and does the actual key send; this header only decides when.

#include <stddef.h>
#include <stdint.h>

namespace nbt {

// True if the table carries ConnId `conn` as an up (state 0x00) entry.
inline bool tableHasConn(const uint8_t* p, size_t n, uint16_t conn) {
    if (!p || n < 2 || (n - 2) % 3 != 0) return false;
    for (size_t i = 2; i + 3 <= n; i += 3)
        if (p[i + 2] == 0x00 && (uint16_t)(((uint16_t)p[i] << 8) | p[i + 1]) == conn) return true;
    return false;
}

// True if any connection is up (state 0x00) in the table. An empty or transitional table (just the header, nothing
// up) has none; we use this to tell a real source hand-away from a momentary gap during a switch.
inline bool tableHasAudible(const uint8_t* p, size_t n) {
    if (!p || n < 2 || (n - 2) % 3 != 0) return false;
    for (size_t i = 2; i + 3 <= n; i += 3)
        if (p[i + 2] == 0x00) return true;
    return false;
}

// Follows whether Android Auto's ConnId is still in the connection table across C03 updates, and fires once per
// hand-away from Android Auto.
struct SourceWatch {
    uint16_t ours;   // our Android Auto Entertainment ConnId (0x1d0)
    bool owned;      // the last table that showed any source had ours in it
    bool paused;     // we paused the phone and have not seen Android Auto back in the table since

    explicit SourceWatch(uint16_t oursConn) : ours(oursConn), owned(false), paused(false) {}
};

// Feed one C03 payload and whether the phone is playing right now. Returns true exactly once, on the update where
// Android Auto's ConnId leaves the table while another connection is still up and the phone was playing — the caller
// then pauses the phone. An empty/transitional table (nothing up yet) is ignored so a momentary gap mid-switch does
// not count.
inline bool sourceWatchOnC03(SourceWatch& w, const uint8_t* p, size_t n, bool playing) {
    if (tableHasConn(p, n, w.ours)) {           // Android Auto holds, or just regained, the speakers
        w.owned = true;
        w.paused = false;
        return false;
    }
    if (!tableHasAudible(p, n)) return false;   // nothing up: transitional gap, keep ownership and wait
    const bool pauseNow = w.owned && !w.paused && playing;
    w.owned = false;                            // another source holds the speakers now
    if (pauseNow) {
        w.paused = true;
        return true;
    }
    return false;
}

}  // namespace nbt

#endif
