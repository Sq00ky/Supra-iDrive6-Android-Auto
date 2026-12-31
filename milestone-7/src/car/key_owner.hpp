// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Who owns each controller input right now: Android Auto or iDrive. Decided in one place (nbt-aad, which knows the
// phone, the picture and the camera) and read by the iDrive app's key hook at the moment of the press, so the two never
// answer differently. State only: nothing here depends on how long ago something happened, except that a record nbt-aad
// stopped refreshing no longer counts (it hung or died: iDrive gets its keys back).
//
//   COM / MEDIA / NAV / MAP   Android Auto's whenever a phone is connected, iDrive screens included, but not while a
//                             camera / reverse / park-assist view is up, or while CarPlay has the screen. During a
//                             phone call as well.
//   OPTION                    while Android Auto is on screen: its Settings page in iDrive (Android Auto has no key for
//                             it). Given a function on the Controller buttons page it is one more key like COM.
//   BACK, tilt, push, turn    Android Auto's while it is on screen, also during a call, iDrive's otherwise. BACK held:
//                             nbt-aad then gives iDrive the screen itself (NBT_BACK_HOLD_MS).
//   MENU                      the same, except with "MENU key opens iDrive" ticked: then always iDrive's.
//
// Pure logic, host-tested in tests/test_key_owner.cpp. The iDrive app compiles with -I./plugin only: no other includes.
#ifndef CAR_KEY_OWNER_HPP
#define CAR_KEY_OWNER_HPP

#include <stdint.h>
#include <string.h>

namespace nbt {
namespace keyown {

// Hard-key slots in CcsDecoder's order, then the knob's own inputs.
enum { kMenu = 0, kBack, kOption, kCom, kMedia, kNav, kMap, kSlots, kTilt = kSlots, kPush, kTurn, kGroups };
inline const char* groupName(int g) {
    static const char* const n[kGroups] = { "MENU", "BACK", "OPTIONS", "COM", "MEDIA", "NAV", "MAP", "TILT", "PUSH", "TURN" };
    return (g >= 0 && g < kGroups) ? n[g] : "-";
}

struct In {
    bool connected;      // an Android Auto session is running
    bool shown;          // its picture is on screen
    bool carView;        // reverse / camera / park-assist view has the screen
    bool knob;           // nbt-aad sends the controller to the phone at all (NBT_KNOB)
    bool menuIdrive;     // "MENU key opens iDrive"
    bool carPlay;        // CarPlay took the screen while the phone stayed connected, and Android Auto was not picked since
    uint32_t phoneMask;  // bit n: slot n has an Android Auto key (Controller buttons page, NBT_KEY_x)
};

enum { kOptionOpensSettings = 1 };

// The key the phone gets for a hard key. During a call Android Auto did nothing with CALL (four COM presses, car
// 2026-12-28), while MEDIA switched pages; so then it gets TEL, the "open the phone page" key next to MEDIA and NAVIGATION.
// Android Auto then opens its phone page. While a call only rings, it does nothing with TEL (car 2026-12-29), so it gets CALL
// there, as without a call: inCall is false then. A release always matches its press.
class CallKey {
public:
    CallKey() { for (int s = 0; s < kSlots; ++s) sent_[s] = 0; }
    uint32_t toSend(int slot, uint32_t key, bool down, bool inCall) {
        const uint32_t kCall = 5, kTel = 65540;             // AAK_CALL, AAK_TEL (aa_keys.hpp)
        if (slot < 0 || slot >= kSlots) return key;
        if (down) sent_[slot] = key == kCall && inCall ? kTel : key;
        const uint32_t k = sent_[slot] ? sent_[slot] : key;
        if (!down) sent_[slot] = 0;
        return k;
    }
private:
    uint32_t sent_[kSlots];
};

// What the app tells nbt-aad while the hook keeps inputs from iDrive ("keyhook N"): the controllers it does that for.
// kKeepsCcs35 was never tested on a car.
enum { kKeepsCcs = 1, kKeepsCcs35 = 2 };

struct Owner {
    uint32_t mask;       // bit n: slot / group n is Android Auto's; iDrive must not see it
    uint32_t flags;      // kOptionOpensSettings: the owned OPTION press opens our Settings page
};

inline Owner decide(const In& in) {
    Owner o = { 0, 0 };
    if (!in.connected || in.carView || in.carPlay) return o;
    for (int s = kOption; s < kSlots; ++s) {
        const uint32_t bit = 1u << s;
        if (in.phoneMask & bit) o.mask |= bit;
    }
    if (in.shown) {
        o.mask |= in.phoneMask & (1u << kBack);
        if (!in.menuIdrive) o.mask |= in.phoneMask & (1u << kMenu);
        if (in.knob) o.mask |= 1u << kTilt | 1u << kPush | 1u << kTurn;
    }
    if (in.shown && !(in.phoneMask & (1u << kOption))) {
        o.mask |= 1u << kOption;
        o.flags |= kOptionOpensSettings;
    }
    return o;
}

// ---- the record nbt-aad publishes ----------------------------------------------------------------------------------
// One fixed-size record at offset 0 of a RAM file that is never truncated or removed. The hook reads it with pread():
// a mapping would fault inside iDrive if the file ever shrank.
static const char* const kPath = "/dev/shmem/nbt-aad-keyown";
const uint32_t kMagic = 0x4f4b414eu;     // "NAKO"
const uint32_t kFreshMs = 2500;          // nbt-aad rewrites it every main-loop pass (250 ms). The app's heartbeat: the same

struct Rec {
    uint32_t magic, ms, mask, flags, sum;
};

inline uint32_t sumOf(const Rec& r) { return r.magic ^ (r.ms * 31u) ^ (r.mask * 131u) ^ (r.flags * 1031u) ^ 0x5a5a5a5au; }

inline Rec pack(const Owner& o, uint32_t nowMs) {
    Rec r;
    r.magic = kMagic; r.ms = nowMs; r.mask = o.mask; r.flags = o.flags; r.sum = 0;
    r.sum = sumOf(r);
    return r;
}

// False (iDrive keeps every key) for a short, torn, foreign or old record. nowMs: the same monotonic clock.
inline bool unpack(const Rec& r, int32_t got, uint32_t nowMs, Owner* o) {
    o->mask = 0; o->flags = 0;
    if (got != (int32_t)sizeof(Rec) || r.magic != kMagic || r.sum != sumOf(r)) return false;
    const int32_t age = (int32_t)(nowMs - r.ms);
    if (age < -1000 || age > (int32_t)kFreshMs) return false;   // slightly negative: written between the two clock reads
    o->mask = r.mask; o->flags = r.flags;
    return true;
}

}  // namespace keyown
}  // namespace nbt

#endif
