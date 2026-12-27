// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for SourceTracker, on the real C03 frames from ivo1bg's G30 (#454) and araemo's F30 (#445/#466).
#include "car/source_tracker.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt;
#define ARR(a) a, sizeof(a)

// G30 (ivo1bg): 0x1c1 TEL_REF always present.
static const uint8_t g_aa[]  = {0x00,0x00, 0x01,0xc1,0x00, 0x01,0xd0,0x00};  // AA + TEL_REF
static const uint8_t g_fm[]  = {0x00,0x00, 0x00,0x01,0x00, 0x01,0xc1,0x00};  // FM + TEL_REF
static const uint8_t g_dab[] = {0x00,0x00, 0x00,0x68,0x00, 0x01,0xc1,0x00};  // DAB 0x68 + TEL_REF
static const uint8_t g_usb[] = {0x00,0x00, 0x01,0xc1,0x00, 0x03,0x12,0x00};  // TEL_REF + USB 0x312
static const uint8_t g_bt[]  = {0x00,0x00, 0x00,0xc7,0x00, 0x01,0xc1,0x00};  // BT 0xc7 + TEL_REF
static const uint8_t g_cd[]  = {0x00,0x00, 0x01,0xc1,0x00};                  // TEL_REF only (CD no disc / our release)
static const uint8_t g_none[]= {0x00,0x00};                                  // empty

// F30 araemo (6WA, NBTevo_Y24073J), from his #445 reference: these are byte-identical to g_aa / g_bt / g_cd above.
static const uint8_t a_aa[]   = {0x00,0x00, 0x01,0xc1,0x00, 0x01,0xd0,0x00};  // Android Auto playing
static const uint8_t a_bt[]   = {0x00,0x00, 0x00,0xc7,0x00, 0x01,0xc1,0x00};  // Bluetooth
static const uint8_t a_down[] = {0x00,0x00, 0x01,0xc1,0x00};                  // nbt-aad shut down (only TEL_REF)

// F30 user (6WB, NBTevo_Y21432J), from the earlier pcap: a SIMPLE table, NO always-on 0x1c1.
static const uint8_t u_aa[] = {0x00,0x00, 0x01,0xd0,0x00};   // Android Auto only
static const uint8_t u_fm[] = {0x00,0x00, 0x00,0x01,0x00};   // FM only

// F30 with Entertainment source disabled (conn = 0xb8): AA would carry 0xb8 instead of 0x1d0. (Synthetic: no capture.)
static const uint8_t f_aa_b8[] = {0x00,0x00, 0x01,0xc1,0x00, 0x00,0xb8,0x00};
// araemo F30 volume mute (#4 review): a mute press adds 0x008 and drops 0x1d0 to state 01 (suspended, not gone).
static const uint8_t a_mute[] = {0x00,0x00, 0x00,0x08,0x00, 0x01,0xc1,0x00, 0x01,0xd0,0x01};

// Every source switch away from AA pauses once, each re-arms on return. The G30 case ivo car-tested.
static void testAllSourcesPauseOnce() {
    SourceTracker t(0x1d0);
    assert(t.onC03(ARR(g_aa),  true) == SourceTracker::kNone); assert(t.owned());
    assert(t.onC03(ARR(g_fm),  true) == SourceTracker::kHandAway);   // FM
    assert(t.onC03(ARR(g_fm),  true) == SourceTracker::kNone);       // no repeat (4 HMI recipients)
    assert(!t.owned());
    assert(t.onC03(ARR(g_aa),  true) == SourceTracker::kNone); assert(t.owned());
    assert(t.onC03(ARR(g_dab), true) == SourceTracker::kHandAway);   // DAB
    assert(t.onC03(ARR(g_aa),  true) == SourceTracker::kNone);
    assert(t.onC03(ARR(g_usb), true) == SourceTracker::kHandAway);   // USB
    assert(t.onC03(ARR(g_aa),  true) == SourceTracker::kNone);
    assert(t.onC03(ARR(g_bt),  true) == SourceTracker::kHandAway);   // BT
    assert(t.onC03(ARR(g_aa),  true) == SourceTracker::kNone);
    assert(t.onC03(ARR(g_cd),  true) == SourceTracker::kHandAway);   // CD no disc: car took it, we did NOT release
}

// The fix for C: our own idle release (only 0x1c1 left, and we said so) must NOT look like a hand-away, and the pop-up
// must stay owned. Then if a real source appears afterwards, it IS a hand-away.
static void testSelfReleaseKeepsOwned() {
    SourceTracker t(0x1d0);
    t.onC03(ARR(g_aa), false); assert(t.owned());
    t.noteReleasedByUs();                              // browser_audio dropped its route after NBT_BROWSER_IDLE_S
    assert(t.onC03(ARR(g_cd), false) == SourceTracker::kNone);   // only backdrop (0x1c1) remains
    assert(t.owned());                                 // still ours: pop-up stays up through the pause
    // Now the driver picks FM while still paused: a new source appears -> no longer ours.
    assert(t.onC03(ARR(g_fm), false) == SourceTracker::kNone);   // not playing: no pause, but ...
    assert(!t.owned());                                // ... ownership flips (pop-up steps aside for FM)
}

// CD-no-disc vs self-release are the SAME table (0x1c1 only); only the self-release signal tells them apart.
static void testCdVsSelfRelease() {
    { SourceTracker t(0x1d0); t.onC03(ARR(g_aa), true);
      assert(t.onC03(ARR(g_cd), true) == SourceTracker::kHandAway); }   // playing, no self-release -> pause
    { SourceTracker t(0x1d0); t.onC03(ARR(g_aa), true); t.noteReleasedByUs();
      assert(t.onC03(ARR(g_cd), true) == SourceTracker::kNone); assert(t.owned()); }  // we released -> not a pause
}

// B: the connection is taken from the config, not hard-coded. With Entertainment disabled the browser plays on 0xb8.
static void testConfigurableConn() {
    SourceTracker t(0x1d0);
    t.setMediaConn(0xb8);                              // "Disable Entertainment audio source" / NBT_BROWSER_CONN
    assert(t.onC03(ARR(f_aa_b8), true) == SourceTracker::kNone); assert(t.owned());   // AA seen via 0xb8
    assert(t.onC03(ARR(g_fm),    true) == SourceTracker::kHandAway);                  // and the switch still fires
    // A tracker left on the default 0x1d0 would never see AA here -> the old bug:
    SourceTracker bad(0x1d0);
    assert(bad.onC03(ARR(f_aa_b8), true) == SourceTracker::kNone);
    assert(!bad.owned());                              // never owned -> pop-up never shows, pause never fires
}

// Review #2: a connection nbt-aad opens itself (nav prompt / voice mic) must NOT look like a new source. AA paused,
// we self-released the media route, then a nav prompt opens 0x1a: the pop-up must stay owned and no pause fires.
static void testOwnAuxConnNotASource() {
    const uint8_t with_nav[] = {0x00,0x00, 0x01,0xc1,0x00, 0x00,0x1a,0x00};   // TEL_REF + our nav prompt 0x1a
    SourceTracker t(0x1d0);
    t.addOwnConn(0x1a);                                // nbt-aad tells the tracker the nav route is ours
    t.onC03(ARR(g_aa), true); assert(t.owned());
    t.noteReleasedByUs();                              // idle release during a pause
    assert(t.onC03(ARR(g_cd),     false) == SourceTracker::kNone); assert(t.owned());   // only backdrop left
    assert(t.onC03(ARR(with_nav), false) == SourceTracker::kNone); assert(t.owned());   // our nav conn: not a source
    // Without telling the tracker it is ours, 0x1a would read as a takeover:
    SourceTracker bad(0x1d0);
    bad.onC03(ARR(g_aa), true); bad.noteReleasedByUs();
    bad.onC03(ARR(g_cd), false);
    assert(bad.onC03(ARR(with_nav), false) == SourceTracker::kNone);   // not playing: no pause, but ...
    assert(!bad.owned());                              // ... it wrongly drops ownership (the #2 failure)
}

// Review #5: before the first usable C03 the caller must fall back to play-state (some cars send no C03 if AA was the
// source from boot and nothing switched). haveSignal() is false until a non-empty frame arrives.
static void testHaveSignalFallback() {
    SourceTracker t(0x1d0);
    assert(!t.haveSignal());                           // nothing yet -> caller uses play-state
    const uint8_t empty[] = {0x00,0x00};
    assert(t.onC03(ARR(empty), true) == SourceTracker::kNone);
    assert(!t.haveSignal());                           // an empty/transitional frame is not a usable signal
    t.onC03(ARR(g_aa), true);
    assert(t.haveSignal() && t.owned());               // first real frame -> signal is live
}

// Only while playing does a hand-away pause; a momentary empty frame keeps ownership.
static void testPlayingGateAndGap() {
    SourceTracker t(0x1d0);
    t.onC03(ARR(g_aa), true); assert(t.owned());
    assert(t.onC03(ARR(g_none), true) == SourceTracker::kNone); assert(t.owned());    // gap ignored
    assert(t.onC03(ARR(g_fm),   false) == SourceTracker::kNone);                      // paused: no pause ...
    assert(!t.owned());                                                               // ... but FM owns now
}

// User's F30 6WB: the table has no 0x1c1, so when AA leaves it is a single-entry table. A switch still pauses once and
// re-arms; a self-release leaves an empty table (ignored), so the pop-up keeps ownership.
static void testUserF30SimpleTable() {
    SourceTracker t(0x1d0);
    assert(t.onC03(ARR(u_aa), true) == SourceTracker::kNone); assert(t.owned());
    assert(t.onC03(ARR(u_fm), true) == SourceTracker::kHandAway);   // FM only -> foreign -> pause
    assert(t.onC03(ARR(u_fm), true) == SourceTracker::kNone);       // no repeat
    assert(!t.owned());
    assert(t.onC03(ARR(u_aa), true) == SourceTracker::kNone); assert(t.owned());
    assert(t.onC03(ARR(u_fm), true) == SourceTracker::kHandAway);   // again
    // Self-release on this car: only our 0x1d0 was up, so the table goes empty -> ignored, ownership kept.
    SourceTracker t2(0x1d0);
    t2.onC03(ARR(u_aa), false); assert(t2.owned());
    t2.noteReleasedByUs();
    const uint8_t empty[] = {0x00,0x00};
    assert(t2.onC03(ARR(empty), false) == SourceTracker::kNone); assert(t2.owned());   // pop-up stays
}

// araemo's F30 6WA reference frames explicitly: AA owns, Bluetooth is a hand-away, shut-down table alone keeps owned
// after a self-release (same {0x1c1}-only shape as CD-no-disc / our idle release).
static void testAraemoF30() {
    SourceTracker t(0x1d0);
    assert(t.onC03(ARR(a_aa), true) == SourceTracker::kNone); assert(t.owned());
    assert(t.onC03(ARR(a_bt), true) == SourceTracker::kHandAway);   // Bluetooth 0xc7 -> pause
    assert(t.onC03(ARR(a_aa), true) == SourceTracker::kNone);
    t.noteReleasedByUs();
    assert(t.onC03(ARR(a_down), true) == SourceTracker::kNone); assert(t.owned());  // our release, not a hand-away
}

// Log replay: the exact event ORDER is from araemo's #466 nbt-aad.log, "Defaults: focus lost after both answers"
// (an Assistant answer around 302-313 s), driven the way main.cpp drives the tracker — noteReleasedByUs/noteHeldByUs
// at each releaseRoute/requestRoute, onC03 at each ConnectionMaster broadcast. The C03 frame CONTENTS are inferred
// from araemo's #445 reference (the daemon log does not carry C03 bytes; those are MOST-level). The point: through
// the release+rebuild churn of a voice answer, the tracker must keep owned() == true, so the cluster pop-up does not
// blink and nothing reads as a hand-away. Today (raw tableHasConn, no self-release signal) the -r would drop it.
static void testLogReplayVoiceAnswer() {
    SourceTracker t(0x1d0);
    // 293.05  audioconn -b 0x1d0 (music starts)  -> grant, then C03 shows us
    t.noteHeldByUs();
    assert(t.onC03(ARR(a_aa), true) == SourceTracker::kNone); assert(t.owned() && t.haveSignal());
    // 302.71  mic closed: audioconn -b 0x1d0 again (we never left the table here)
    t.noteHeldByUs();
    assert(t.onC03(ARR(a_aa), true) == SourceTracker::kNone); assert(t.owned());
    // 309.37  audioconn -r 0x1d0 (prompt over, no AA media) -> our release; the next C03 drops 0x1d0 to {0x1c1}
    t.noteReleasedByUs();
    assert(t.onC03(ARR(a_down), false) == SourceTracker::kNone);
    assert(t.owned());                          // <-- still ours: pop-up stays, no hand-away (the #466/C fix)
    // 312.58  audioconn -b 0x1d0 (music resumes after the answer) -> grant, C03 shows us again
    t.noteHeldByUs();
    assert(t.onC03(ARR(a_aa), true) == SourceTracker::kNone); assert(t.owned());
}

// Log replay: ivo1bg's G30 NBT_MOST_LOG switch sequence from #454 (AA -> FM/DAB/USB/CD/BT -> AA, music playing). These
// C03 frames ARE from his capture. Each switch is a real hand-away (pause fires once); each return re-arms. This is
// the sequence he car-tested as pausing on every source.
static void testLogReplayG30Switches() {
    SourceTracker t(0x1d0);
    t.noteHeldByUs();
    assert(t.onC03(ARR(g_aa),  true) == SourceTracker::kNone);     assert(t.owned());
    assert(t.onC03(ARR(g_fm),  true) == SourceTracker::kHandAway); assert(!t.owned());
    t.noteHeldByUs(); assert(t.onC03(ARR(g_aa), true) == SourceTracker::kNone);
    assert(t.onC03(ARR(g_usb), true) == SourceTracker::kHandAway);
    t.noteHeldByUs(); assert(t.onC03(ARR(g_aa), true) == SourceTracker::kNone);
    assert(t.onC03(ARR(g_cd),  true) == SourceTracker::kHandAway); // CD no disc: car took it, we did not release
}

// Review #1 (araemo F30): a volume mute keeps our conn in the table at state 01. It is not a source switch, so owned()
// must stay and no hand-away fires. Unmute (01d0 01 -> 01d0 00) is likewise still ours.
static void testMuteStaysOwned() {
    SourceTracker t(0x1d0);
    assert(t.onC03(ARR(a_aa),   true) == SourceTracker::kNone); assert(t.owned());
    assert(t.onC03(ARR(a_mute), true) == SourceTracker::kNone); assert(t.owned());   // 0x1d0 at state 01: still ours
    assert(t.onC03(ARR(a_aa),   true) == SourceTracker::kNone); assert(t.owned());   // unmute
}

// Review #3 (araemo): reset() at session end drops ownership and the signal, so nothing carries into the next session.
static void testResetOnSessionEnd() {
    SourceTracker t(0x1d0);
    t.onC03(ARR(a_aa), true); t.noteReleasedByUs();   // own, then our own release (0x1d0 would mask as still owned)
    assert(t.owned() && t.haveSignal());
    t.reset();
    assert(!t.owned() && !t.haveSignal());            // forgotten: the pop-up falls back to play-state next session
    const uint8_t empty[] = {0x00,0x00};
    assert(t.onC03(ARR(empty), true) == SourceTracker::kNone); assert(!t.haveSignal());
}

// Review #4 (araemo): a shim fallback moves our conn 0x1d0 -> 0xb8 after start-up; main re-points the tracker on the
// grant. After that the 0xb8 frame reads as owned, and a switch still fires.
static void testShimFallbackConn() {
    SourceTracker t(0x1d0);
    t.setMediaConn(0xb8);                              // grant callback carried the fallen-back conn
    assert(t.onC03(ARR(f_aa_b8), true) == SourceTracker::kNone); assert(t.owned());
    assert(t.onC03(ARR(g_fm),    true) == SourceTracker::kHandAway);
}

// Review follow-up 3a: a C03 landing between releaseRoute() and the -r completing (e.g. a nav prompt starting, with
// 0x1d0 still in the table) must NOT clear the "released by us" mark, or the frame after the remove reads as the car
// taking the source. The clear belongs to noteHeldByUs() alone.
static void testReleaseRaceKeepsMark() {
    const uint8_t aa_nav[]   = {0x00,0x00, 0x00,0x58,0x00, 0x01,0xc1,0x00, 0x01,0xd0,0x00};  // nav up, 0x1d0 still here
    const uint8_t backdrop[] = {0x00,0x00, 0x00,0x58,0x00, 0x01,0xc1,0x00};                  // after -r: 0x1d0 gone
    SourceTracker t(0x1d0);
    t.onC03(ARR(a_aa), true); assert(t.owned());
    t.noteReleasedByUs();                                              // decided to release, -r not done yet
    assert(t.onC03(ARR(aa_nav),   true) == SourceTracker::kNone); assert(t.owned());   // still held: mark must survive
    assert(t.onC03(ARR(backdrop), true) == SourceTracker::kNone); assert(t.owned());   // our release, not a switch
}

// Review follow-up 3b: the 0xb8 build's C03 can land before the grant re-points the tracker. setMediaConn() must
// re-evaluate the cached frame so owned() is right without waiting for the next table change.
static void testShimFallbackC03BeforeGrant() {
    SourceTracker t(0x1d0);
    assert(t.onC03(ARR(f_aa_b8), true) == SourceTracker::kNone);
    assert(!t.owned());                          // read against the old 0x1d0: not held yet
    t.setMediaConn(0xb8);                        // grant re-points us; it re-checks the last frame
    assert(t.owned());                           // owned now, no need to wait for the next C03
}

int main() {
    testAllSourcesPauseOnce();
    testSelfReleaseKeepsOwned();
    testCdVsSelfRelease();
    testConfigurableConn();
    testPlayingGateAndGap();
    testUserF30SimpleTable();
    testAraemoF30();
    testOwnAuxConnNotASource();
    testHaveSignalFallback();
    testLogReplayVoiceAnswer();
    testLogReplayG30Switches();
    testMuteStaysOwned();
    testResetOnSessionEnd();
    testShimFallbackConn();
    testReleaseRaceKeepsMark();
    testShimFallbackC03BeforeGrant();
    printf("test_source_tracker: OK\n");
    return 0;
}
