// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for src/car/key_owner.hpp: whose key it is, and the record the iDrive app reads.
#include "../src/car/key_owner.hpp"
#include "../src/car/ccs_decoder.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt::keyown;

int main() {
    // Slot order is CcsDecoder's.
    assert((int)kSlots == (int)nbt::car::CCS_SLOTS);
    assert(nbt::car::CcsDecoder::slotByName("OPTIONS") == kOption && nbt::car::CcsDecoder::slotByName("COM") == kCom);
    assert(nbt::car::CcsDecoder::slotByName("MEDIA") == kMedia && nbt::car::CcsDecoder::slotByName("NAV") == kNav);
    assert(nbt::car::CcsDecoder::slotByName("MAP") == kMap);

    const uint32_t four = 1u << kCom | 1u << kMedia | 1u << kNav | 1u << kMap, opt = 1u << kOption;
    const uint32_t back = 1u << kBack, menu = 1u << kMenu, knob = 1u << kTilt | 1u << kPush | 1u << kTurn;
    const In base = { true, true, false, true, false, false, 0x7Bu };   // defaults: all but OPTION have a key
    for (int i = 0; i < kSlots; ++i) assert(!strcmp(groupName(i), nbt::car::CcsDecoder::slotName(i)));
    const uint32_t all = four | opt | back | menu | knob;

    Owner o = decide(base);                                               // Android Auto on screen
    assert(o.mask == all && o.flags == kOptionOpensSettings);
    In in = base; in.shown = false;                                       // an iDrive screen: only the four
    o = decide(in); assert(o.mask == four && o.flags == 0);
    in = base; in.connected = false;  o = decide(in); assert(o.mask == 0 && o.flags == 0);
    in = base; in.carView = true;     o = decide(in); assert(o.mask == 0 && o.flags == 0);
    in = base; in.shown = false; in.carView = true; assert(decide(in).mask == 0);
    in = base; in.carPlay = true;     o = decide(in); assert(o.mask == 0 && o.flags == 0);
    in = base; in.shown = false; in.carPlay = true; assert(decide(in).mask == 0);   // CarPlay on screen: its own keys
    in = base; in.phoneMask &= ~(1u << kNav);                             // NAV is "iDrive only"
    assert(decide(in).mask == (all & ~(1u << kNav)));
    in = base; in.menuIdrive = true;                                      // "MENU key opens iDrive"
    assert(decide(in).mask == (all & ~menu));
    in = base; in.phoneMask &= ~(back | menu);                            // NBT_KEY_BACK / _MENU=0
    assert(decide(in).mask == (all & ~(back | menu)));
    in = base; in.knob = false; in.phoneMask = 0;                         // NBT_KNOB=0: only OPTION, for our Settings page
    assert(decide(in).mask == opt);
    in = base; in.phoneMask |= opt;                                       // OPTION given a function: a key like COM
    o = decide(in); assert(o.mask == all && o.flags == 0);
    in.shown = false; assert(decide(in).mask == (four | opt));

    // CALL becomes TEL during a call; the release goes with its press.
    CallKey ck;
    assert(ck.toSend(kCom, 5, true, false) == 5 && ck.toSend(kCom, 5, false, true) == 5);
    assert(ck.toSend(kCom, 5, true, true) == 65540 && ck.toSend(kCom, 5, false, false) == 65540);
    assert(ck.toSend(kCom, 5, false, true) == 5);                         // no press seen
    assert(ck.toSend(kMedia, 65537, true, true) == 65537 && ck.toSend(kMedia, 65537, false, true) == 65537);
    assert(ck.toSend(kMap, 5, true, true) == 65540 && ck.toSend(kMap, 5, false, true) == 65540);   // CALL on another key

    // The record.
    Owner r;
    Rec rec = pack(decide(base), 5000);
    assert(unpack(rec, sizeof(rec), 5100, &r) && r.mask == all && r.flags == kOptionOpensSettings);
    assert(unpack(rec, sizeof(rec), 4999, &r));                           // clock read just before the write
    assert(unpack(rec, sizeof(rec), 5000 + kFreshMs, &r));
    assert(!unpack(rec, sizeof(rec), 5001 + kFreshMs, &r) && r.mask == 0);  // nbt-aad stopped writing
    assert(!unpack(rec, sizeof(rec) - 1, 5100, &r) && !unpack(rec, 0, 5100, &r) && !unpack(rec, -1, 5100, &r));
    Rec bad = rec; bad.mask ^= 2u; assert(!unpack(bad, sizeof(bad), 5100, &r));   // torn
    bad = rec; bad.magic = 0;      assert(!unpack(bad, sizeof(bad), 5100, &r));
    rec = pack(decide(base), 0xFFFFFF00u);                                // the clock wraps
    assert(unpack(rec, sizeof(rec), 0x10u, &r));

    printf("test_key_owner: all passed\n");
    return 0;
}
