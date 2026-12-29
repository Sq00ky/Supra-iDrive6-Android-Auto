// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Key hook: pure logic, host-tested in tests/test_key_hook.cpp. The iDrive side is key_hook_idrive.hpp.
//
// Why: iDrive receives its own copy of every controller key (MOST E5/01 fkt C20). MEDIA, MAP and the other hard keys then
// open iDrive screens under the Android Auto picture, and the app has to ask iDrive back onto the blank state afterwards
// (the hold). Some screens refuse that (2026 after MEDIA, car 2026-12-16), so the picture flashes away. The hook keeps the
// inputs that go to the phone from reaching iDrive at all.
//
// How: the DSI-layer hook (dsi_hook.hpp) sees every MOST message before iDrive and drops the presses and turns that are
// Android Auto's. Whose they are comes from nbt-aad at the moment of the press (src/car/key_owner.hpp).
//
// It goes in by changing one pointer, the library's import table entry for the function that hands iDrive its messages, and
// comes out by putting the original back. No iDrive code is changed.
//
// Safety, in order:
//   - Installed only when nbt-aad asks (NBT_KEY_BLOCK, state file field 7), and only with a phone connected.
//   - Before the pointer is written, a marker file goes to flash; it is deleted when the hook is removed cleanly, has
//     been in for 5 minutes (MarkerRule), or passes everything because the phone or nbt-aad is gone (it can have to stay in
//     then, see Turns). Back from that within the 5 minutes: a new marker, and the 5 minutes start again. The app finding it at start means iDrive stopped soon after the hook went in (an
//     HmiMain3D crash, a reset, the power going off): the hook then stays off until the "keyhook-off" file is deleted by
//     hand. So with "Start automatically" on, a hook that crashes iDrive late can do it once more at most within 5
//     minutes of going in, and then stays out. A crash that always takes longer than that is not caught.
//   - Fail open: the hook passes every press unless the app's heartbeat and nbt-aad's ownership record are both fresh and
//     the record gives the key to Android Auto. A press keeps its first decision until its release, whatever happens in
//     between: iDrive acts on some releases (BACK, tilt), so it must never see half a press.
//     So the hook also stays in, passing every new press, until a kept press has been let go. Only the app being
//     finalized takes it out at once.
//   - Build check: two of iDrive's exported symbols, and the function and import table entry in the DSI library, must be
//     where they are in the one build it was tested on. Anything else: not installed, unless
//     nbt-aad.env has NBT_KEY_BLOCK_ALLOW_UNTESTED_FIRMWARE_VERSIONS=1. The hook works the same way there: it finds its place through the library's own symbol tables (elf_got.hpp).
//   - The app's library is kept loaded (one dlopen reference, never closed) before the first install, so a call already
//     inside the hook can finish after the app is gone. Cannot be kept: not installed.
#ifndef NBT_AAD_KEY_HOOK_HPP
#define NBT_AAD_KEY_HOOK_HPP

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace nbt {
namespace keyhook {

// ---- atomics -----------------------------------------------------------------------------------------------------------
// QNX GCC 4.4 turns the GCC fetch-and-add builtin into a call to an external helper (unresolved in HmiMain3D) and its
// full barrier into nothing (src/cluster/video/native/atomic.hpp, src/most/client.hpp). The hook runs on iDrive's own
// thread, so it uses the ARMv7 instructions directly; the host tests use the compiler's.
#if defined(__QNXNTO__) && defined(__arm__) && __GNUC__ == 4 && __GNUC_MINOR__ < 7
inline void barrier() { __asm__ __volatile__("dmb" : : : "memory"); }
inline uint32_t fetchAdd(volatile uint32_t* p, uint32_t v) {
    uint32_t old, tmp, status;
    __asm__ __volatile__("dmb\n1:\tldrex %0, [%3]\n\tadd %1, %0, %4\n\tstrex %2, %1, [%3]\n\t"
                         "cmp %2, #0\n\tbne 1b\n\tdmb"
                         : "=&r"(old), "=&r"(tmp), "=&r"(status)
                         : "r"(p), "r"(v)
                         : "cc", "memory");
    return old;
}
#else
inline void barrier() { __atomic_thread_fence(__ATOMIC_SEQ_CST); }
inline uint32_t fetchAdd(volatile uint32_t* p, uint32_t v) { return __atomic_fetch_add(p, v, __ATOMIC_SEQ_CST); }
#endif

// ---- C20 PushButton status (older CCS protocol, inst 1 = front controller) ------------------------------------------
// [0] sender [1] receiver [2] message counter (0xFF = ignore) [3] status 0 released / 1 pressed / 2 held / 3 no change
// [4] tilt [5] cluster 0x00 hard keys / 0x1D tilt / 0x1E knob [6] sensor: hard-key bit n = slot n
// (car/ccs_decoder.hpp; slots 0 MENU 1 BACK 2 OPTIONS 3 COM 4 MEDIA 5 NAV 6 MAP).
enum { kC20Len = 7, kSlots = 7 };
enum { kReleased = 0, kPressed = 1, kHeld = 2, kNoChange = 3 };

inline const char* slotName(int s) {
    static const char* const n[kSlots] = { "MENU", "BACK", "OPTIONS", "COM", "MEDIA", "NAV", "MAP" };
    return (s >= 0 && s < kSlots) ? n[s] : "-";
}

// The hard-key slot this message is about, or -1 (tilt, knob push, several bits, an unknown bit, counter 0xFF).
inline int hardKeySlot(const uint8_t* b) {
    if (b[2] == 0xFF || b[5] != 0x00) return -1;
    const uint8_t s = b[6];
    if (!s || (s & (s - 1))) return -1;                 // none or more than one key
    for (int i = 0; i < kSlots; ++i) if (s == (1u << i)) return i;
    return -1;
}

// What a message is about: a hard-key slot, a tilt, the knob push, or -1. Turns come in their own message (C10, Turns
// below); kTurn is only their bit in the ownership mask. Same numbers as src/car/key_owner.hpp.
enum { kTilt = kSlots, kPush, kTurn, kGroups };
inline int groupOf(const uint8_t* b) {
    if (b[2] == 0xFF) return -1;
    if (b[5] == 0x1D) return kTilt;                      // the release does not say which direction
    if (b[5] == 0x1E) return b[6] == 0x01 ? (int)kPush : -1;
    return hardKeySlot(b);
}

// ---- modes (nbt-aad's state file, field 7) -------------------------------------------------------------------------
// kModeLog logs what it would keep from iDrive, kModeBlock keeps it. kModeBench: also while no phone is connected.
// kModeUntestedOk: a firmware the hook was never tested on is allowed.
enum { kModeOff = 0, kModeLog = 1, kModeBlock = 2, kModeBench = 8, kModeUntestedOk = 32 };

inline int baseMode(int field) { return field & 7; }
inline bool benchMode(int field) { return (field & kModeBench) != 0; }
inline bool untestedOk(int field) { return (field & kModeUntestedOk) != 0; }

// ---- per-key decision ------------------------------------------------------------------------------------------------
struct Inputs {
    bool fresh;          // the app polls and nbt-aad's ownership record is recent
    uint32_t ownMask;    // bit n: slot n is Android Auto's right now (src/car/key_owner.hpp)
};

enum Verdict {
    kPassNotKey = 0,     // nothing we know
    kPassStale,          // the app or nbt-aad stopped refreshing: fail open
    kPassIdriveKey,      // iDrive's key right now
    kPassFollow,         // a held / release of a press that passed
    kPassNoChange,       // status 3, or a held / release with no press seen
    kBlock,              // the press is Android Auto's only
    kBlockFollow,        // the held / release of a blocked press
    kPassLearn,          // the first turn: iDrive's last position is not known yet
    kVerdicts
};

inline const char* verdictName(int v) {
    static const char* const n[kVerdicts] = { "not a key we know", "nbt-aad or the app went quiet",
        "iDrive's key now", "rest of a passed press", "no press seen", "Android Auto's key", "rest of a kept press",
        "first turn: learning the position" };
    return (v >= 0 && v < kVerdicts) ? n[v] : "?";
}
inline bool blocks(int v) { return v == kBlock || v == kBlockFollow; }

// Remembers who got each slot's press, so its held and release messages go the same way. Called from iDrive's MOST
// client thread only (one message at a time), except keptOpen().
class Tracker {
public:
    Tracker() { reset(); }
    void reset() { for (int i = 0; i < kTurn; ++i) press_[i] = -1; }

    // What should happen to this message. A new press is decided on the spot (stale inputs: iDrive's); the rest follows it.
    int decide(const uint8_t* b, const Inputs& in) {
        const int slot = groupOf(b);
        if (slot < 0) return kPassNotKey;
        const int st = b[3];
        // Tilting on to another direction without letting go is one gesture: iDrive gets all of it or nothing.
        if (st == kPressed && slot == kTilt && press_[slot] >= 0) return press_[slot] ? kBlockFollow : kPassFollow;
        if (st == kPressed) {
            const int v = !in.fresh ? kPassStale : (in.ownMask & (1u << slot)) ? kBlock : kPassIdriveKey;
            press_[slot] = blocks(v) ? 1 : 0;
            return v;
        }
        if (st == kHeld || st == kReleased) {
            const int p = press_[slot];
            if (st == kReleased) press_[slot] = -1;
            if (p < 0) return kPassNoChange;
            return p ? kBlockFollow : kPassFollow;
        }
        return kPassNoChange;
    }
    // A press iDrive was not shown is still held: taking the hook out now would give iDrive its release alone.
    bool keptOpen() const { for (int i = 0; i < kTurn; ++i) if (press_[i] == 1) return true; return false; }
private:
    volatile int8_t press_[kTurn];
};

// Knob turns (C10: [2] counter, [3..4] BE16 absolute position, [5] 0x1E, [6] overflow). iDrive moves by the difference
// from the last position it got (HmiMain3D 0x24a924), so after turns that were kept from it, it would jump by all of them.
// The positions it does get are therefore moved back by the kept turns. Its main menu sets the position to 0x7FFF (C30),
// and an overflow makes it do the same: both start afresh here. While iDrive is on our blank page the hook gives it the
// real position after every kept turn (settleTurns), so there is usually nothing left to correct. MOST client thread only, except shift().
class Turns {
public:
    Turns() { reset(); }
    void reset() { last_ = -1; shift_ = 0; }
    void restarted() { last_ = 0x7FFF; shift_ = 0; }     // C30
    // keep: really drop what is Android Auto's (false: log only). *pos: the position iDrive should get.
    int decide(const uint8_t* b, const Inputs& in, bool keep, uint16_t* pos) {
        const uint16_t p = (uint16_t)(b[3] << 8 | b[4]);
        *pos = p;
        if (b[2] == 0xFF || b[5] != 0x1E) return kPassNotKey;               // iDrive ignores it too
        if (b[6] != 0) { reset(); return kPassNoChange; }
        if (last_ < 0) { last_ = p; return kPassLearn; }
        const uint16_t delta = (uint16_t)(p - (uint16_t)last_);
        last_ = p;
        const int v = !in.fresh ? kPassStale : (in.ownMask & (1u << kTurn)) ? kBlock : kPassIdriveKey;
        if (v == kBlock && keep) shift_ = (int16_t)(uint16_t)(shift_ + delta);
        *pos = (uint16_t)(p - (uint16_t)shift_);
        return v;
    }
    // Detents iDrive does not know about. Not 0: taking the hook out now would make its next turn jump by that many.
    int shift() const { return shift_; }
    uint16_t realPos() const { return (uint16_t)last_; }                                    // the same
    void caughtUp() { shift_ = 0; }                      // iDrive was given realPos()
    uint16_t idrivePos() const { return (uint16_t)((uint16_t)last_ - (uint16_t)shift_); }   // only with shift() not 0
private:
    int32_t last_;       // the controller's last position, -1 = not known
    volatile int32_t shift_;
};

// ---- the newer controller, CCS35up (E5/03: C46 knob / push / tilt, C47 or C4F hard keys) -----------------------------
// NEVER TESTED ON A CAR: written from iDrive's own handler (HmiMain3D 007_051_002, CDevCCS35up at 0x7364fc..0x73f270)
// and one car's recording (tests/fixtures/controls_2026-10-22_e5.txt).
// These messages carry the whole state, not one key event, so none is dropped: what is Android Auto's is changed to "not
// pressed" / "not turned" in iDrive's copy. iDrive compares each key with its last state (0x73c0ac), so a press it was
// never shown does nothing, and neither does the release.
//   C46: [0] message counter [1..2] BE16 absolute position [3] push [4] tilt, 1..12 on a clock, 0 centred
//        [5] overflow [6..7] unused here
//   C47 / C4F: one byte per hard key, slot order as above. iDrive listens to one of the two; both carry the same state.
//   Keys and push: 0 up, 1 down, 2 held, anything else = as before (0x73c04c).
// Turns: iDrive moves by the difference from the last position it got (0x73dc54), as with C10. It starts that position at
// 0x7FFF when it activates the controller and after an overflow. The overflow is in the message. The activation
// is iDrive's own doing (power mode, for one): its request (C4A) goes out, which this hook does not see, and no answer to
// it is known. So that restart is a GUESS: a position of exactly 0x7FFF, more than one detent away, with a gap in the
// message counter. Guessed wrong, iDrive's focus jumps once by the kept turns. Seeing the request itself would need a
// second hook, on DSIClientSendRequest (HmiMain3D's import table).
enum { kC46Len = 8, kKeys35Len = 7 };

struct Change35 {
    uint16_t downKept, downPassed;       // groups pressed with this message
    uint16_t upKept, upPassed;           // groups let go
    int8_t press, turn;                  // Verdict of the last press / of the turn, -1 = none in this message
    int16_t shift;                       // C46: iDrive got the position minus this
};

// MOST client thread only, except shift() and keptOpen().
class State35 {
public:
    State35() { reset(); }
    void reset() { for (int i = 0; i < kTurn; ++i) press_[i] = -1; last_ = -1; idrive_ = 0; cnt_ = 0; shift_ = 0; }

    // d: the message as the controller sent it, out: iDrive's copy (n bytes, may differ only with keep).
    void knob(const uint8_t* d, const Inputs& in, bool keep, uint8_t* out, Change35* c) {
        begin(c);
        memcpy(out, d, kC46Len);
        one(kPush, d[3] == 0 ? 0 : d[3] <= 2 ? 1 : -1, in, keep, &out[3], c);
        one(kTilt, d[4] == 0 ? 0 : d[4] <= 12 ? 1 : -1, in, keep, &out[4], c);
        const uint16_t p = (uint16_t)(d[1] << 8 | d[2]);
        const int16_t delta = last_ < 0 ? 0 : (int16_t)(uint16_t)(p - (uint16_t)last_);
        const bool restarted = p == 0x7FFF && (delta > 1 || delta < -1) && d[0] != (uint8_t)(cnt_ + 1);
        if (last_ < 0 || restarted) {
            idrive_ = p;
            c->turn = kPassLearn;
        } else if (delta) {
            c->turn = (int8_t)owner(kTurn, in);
            if (!(c->turn == kBlock && keep)) idrive_ = (uint16_t)(idrive_ + delta);
        }
        last_ = p;
        cnt_ = d[0];
        c->shift = (int16_t)(uint16_t)(p - idrive_);
        out[1] = (uint8_t)(idrive_ >> 8);
        out[2] = (uint8_t)idrive_;
        if (d[5] == 1) {                                 // the controller starts afresh; iDrive follows only when it moved
            last_ = 0x7FFF;
            if (delta && !(c->turn == kBlock && keep)) idrive_ = 0x7FFF;
        }
        shift_ = (int16_t)(uint16_t)((uint16_t)last_ - idrive_);
    }
    // The first kKeys35Len bytes of a C47 or C4F.
    void keys(const uint8_t* d, const Inputs& in, bool keep, uint8_t* out, Change35* c) {
        begin(c);
        memcpy(out, d, kKeys35Len);
        for (int i = 0; i < kSlots; ++i) one(i, d[i] == 0 ? 0 : d[i] <= 2 ? 1 : -1, in, keep, &out[i], c);
    }
    int shift() const { return shift_; }                 // as Turns::shift()
    uint16_t realPos() const { return (uint16_t)last_; }
    void caughtUp() { idrive_ = (uint16_t)last_; shift_ = 0; }
    // A press iDrive was not shown is still held: taking the hook out now would give iDrive its release alone.
    bool keptOpen() const { for (int i = 0; i < kTurn; ++i) if (press_[i] == 1) return true; return false; }
private:
    static void begin(Change35* c) { memset(c, 0, sizeof(*c)); c->press = c->turn = -1; }
    static int owner(int group, const Inputs& in) {
        return !in.fresh ? kPassStale : (in.ownMask & (1u << group)) ? kBlock : kPassIdriveKey;
    }
    // st: 1 down, 0 up, -1 as before. A press keeps its first decision until the release; tilting on without letting go is
    // the same press.
    void one(int g, int st, const Inputs& in, bool keep, uint8_t* out, Change35* c) {
        const uint16_t bit = (uint16_t)(1u << g);
        if (st == 1 && press_[g] < 0) {
            c->press = (int8_t)owner(g, in);
            press_[g] = c->press == kBlock ? 1 : 0;
            if (press_[g]) c->downKept |= bit; else c->downPassed |= bit;
        }
        if (press_[g] == 1 && keep) *out = 0;
        if (st == 0 && press_[g] >= 0) {
            if (press_[g]) c->upKept |= bit; else c->upPassed |= bit;
            press_[g] = -1;
        }
    }
    volatile int8_t press_[kTurn];
    int32_t last_;                       // the controller's last position, -1 = not known
    uint16_t idrive_;                    // the last one iDrive has
    uint8_t cnt_;
    volatile int32_t shift_;
};

// ---- when the hook may be installed ----------------------------------------------------------------------------------
struct ArmIn {
    int modeField;       // state file field 8 (0 when the daemon is older or not running)
    bool daemonAlive;
    bool connected;      // a phone is connected
    bool disabled;       // keyhook-off exists (a marker was found at start)
};

// NULL = install (or keep) the hook; otherwise why not.
inline const char* armRefusal(const ArmIn& a) {
    if (a.disabled) return "turned off after an unclean end (delete keyhook-off in the data dir to allow it again)";
    if (!a.daemonAlive) return "nbt-aad is not running";
    if (baseMode(a.modeField) == kModeOff) return "nbt-aad does not ask for it (NBT_KEY_BLOCK)";
    if (!a.connected && !benchMode(a.modeField)) return "no phone connected";
    return NULL;
}

// The marker on flash: there from just before the hook goes in until it has worked for kProvenMs without a break. After
// that this run of iDrive does without one, also when the hook goes out and in again (the phone reconnects): a crash then
// restarts iDrive, and the next install writes it again.
#ifndef NBT_KEYHOOK_PROVEN_MS
#define NBT_KEYHOOK_PROVEN_MS (5 * 60 * 1000)   // the IDEmu bench library is built with a shorter one
#endif
const uint32_t kProvenMs = NBT_KEYHOOK_PROVEN_MS;
class MarkerRule {
public:
    MarkerRule() : proven_(false) {}
    bool wantedAtInstall() const { return !proven_; }
    // Once a second while the hook is in: true once, when the marker can go.
    bool tick(uint32_t inMs) {
        if (proven_ || inMs < kProvenMs) return false;
        proven_ = true;
        return true;
    }
private:
    bool proven_;
};

// ---- log ring: iDrive's MOST thread writes, the app's status poll reads ---------------------------------------------
// Rec has a uint32_t seq: index + 1 once complete, 0 = never written.
template <unsigned N, typename Rec>
class Ring {
public:
    Ring() : head_(0), tail_(0), lost_(0) { memset(rec_, 0, sizeof(rec_)); }
    // Producer side. Several producers are fine: each claims its own index.
    Rec* claim(uint32_t* idx) { *idx = fetchAdd(&head_, 1u); return &rec_[*idx % N]; }
    void publish(Rec* r, uint32_t idx) { barrier(); r->seq = idx + 1; }
    // Consumer side: the next complete record, or NULL. A writer that lapped the reader counts as lost records.
    bool next(Rec* out) {
        barrier();
        const uint32_t h = head_;
        if (h - tail_ > N) { lost_ += h - tail_ - N; tail_ = h - N; }
        if (tail_ == h) return false;
        const Rec& r = rec_[tail_ % N];
        if (r.seq != tail_ + 1) {
            if ((int32_t)(r.seq - (tail_ + 1)) > 0) { ++lost_; ++tail_; }   // overwritten by a later lap
            return false;                                                    // still being written: next poll
        }
        *out = r;
        barrier();
        if (rec_[tail_ % N].seq != tail_ + 1) { ++lost_; ++tail_; return false; }   // overwritten while copied
        ++tail_;
        return true;
    }
    uint32_t lost() const { return lost_; }
private:
    Rec rec_[N];
    volatile uint32_t head_;
    uint32_t tail_;
    uint32_t lost_;
};

}  // namespace keyhook
}  // namespace nbt

#endif
