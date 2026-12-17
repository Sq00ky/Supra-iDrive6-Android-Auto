// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the own-list byte builders (src/cluster/ric_list_frames.hpp), byte for byte against what the reports specify,
// against HMIEmu's real-firmware create encoding and against the car capture of 2026-11-10 (GR Supra, Bluetooth
// audio), so a wrong offset or a wrong constant fails here instead of on the cluster.
// The create-answer fixture at the end is the real 360-byte payload of a ric_create on the emulated supra-mid cluster
// (2026-11-28): it is the only place the entry layout is pinned down, so the walk is checked against it entry by
// entry instead of against a made-up payload.
#include "cluster/ric_list_frames.hpp"

#include <assert.h>
#include <stdio.h>
#include <string.h>

using namespace nbt;
using namespace nbt::ricown;

static Bytes hex(const char* s) {
    Bytes b;
    for (; s[0] && s[1]; s += 2) {
        unsigned v = 0;
        sscanf(s, "%2x", &v);
        b.push_back((uint8_t)v);
    }
    return b;
}

int main() {
    // ---- ric_create, string form: three RIC strings then three u32, no length word (HMIEmu §5, real firmware) ------
    // string = u32 length | FEFF | UTF-16BE | 0000, the length counting the marker and the terminator.
    assert(ricString("BMW.IC.List") ==
           hex("0000001a" "feff" "0042004d0057002e00490043002e004c006900730074" "0000"));
    assert(ricString("") == hex("00000004" "feff" "0000"));
    const Bytes cs = createStringsBody();
    assert(cs.size() == 88);
    assert(cs == hex("0000001afeff0042004d0057002e00490043002e004c0069007300740000"
                     "00000022feff004900430020004c00690073007400200043006f006e00740072006f006c0000"
                     "00000004feff0000"
                     "00000003" "00000002" "00000010"));
    // the three numbers are plain u32 in the order rows, cols, maxText (0x23dcaf0: 3, 2, 0x10)
    assert(createStringsBody(kNameList, kNameListControl, "", 5, 4, 0x20) ==
           hex("0000001afeff0042004d0057002e00490043002e004c0069007300740000"
               "00000022feff004900430020004c00690073007400200043006f006e00740072006f006c0000"
               "00000004feff0000"
               "00000005" "00000004" "00000020"));
    // createBody() defaults to that form; the flat 15-byte structs are the fallback variants
    assert(createBody(kCreateStrings, kNameList, kNameListControl, "", kRows, kCols, kMaxText) == cs);
    assert(createBody(kCreateLegacyBytes, kNameList, kNameListControl, "", kRows, kCols, kMaxText) ==
           hex("00000000" "00000000" "00000000" "03" "02" "10"));
    assert(createBody(kCreateLegacyU32s, kNameList, kNameListControl, "", kRows, kCols, kMaxText) ==
           hex("00000003" "00000002" "00000010" "00" "00" "00"));       // the u8s are 3 bytes, not a u32
    assert(createFlatBody(kGeoInBytes).size() == 15 && createFlatBody(kGeoInU32s).size() == 15);

    // the whole request as it must go out: 0B 0E 00 01 | 00 00 00 60 | 7E 01 | 00 01 | 01 01 00 00 | 88 bytes
    assert(riclist::someipRequest(kMethodCreate, cs, kClientId, 0x0001) ==
           hex("b00e0001" "00000060" "7e01" "0001" "01010000"
               "0000001afeff0042004d0057002e00490043002e004c0069007300740000"
               "00000022feff004900430020004c00690073007400200043006f006e00740072006f006c0000"
               "00000004feff0000" "00000003" "00000002" "00000010"));
    assert(riclist::someipRequest(kMethodCreate, createFlatBody(kGeoInBytes), kClientId, 0x0001) ==
           hex("b00e0001" "00000017" "7e01" "0001" "01010000" "000000000000000000000000030210"));

    // ---- ric_setListData: our builder against iDrive's captured body (108 bytes), same body, iDrive's ids ---------
    const Bytes capture =
        hex("000000640000006b300000005b0000000b" "0000006b30" "00000000" "0003000200030002"
            "0700001d" "0000002a"
            "0000000a0700000501" "03000002" "01"
            "0000000affffffff01" "03000003" "00"
            "0000000a0700000601" "03000004" "01"
            "0a000000" "03000001" "00000070" "00000071" "00000004" "feff0000");
    std::vector<uint32_t> capTexts, capIcons;
    capTexts.push_back(0x03000002); capIcons.push_back(kIconPrev);
    capTexts.push_back(0x03000003); capIcons.push_back(kNoIcon);
    capTexts.push_back(0x03000004); capIcons.push_back(kIconNext);
    const Bytes body = listBody(0x64, 0x6B, 0x03000001, 0x70, 0x71, capTexts, capIcons);
    assert(body.size() == 108);
    assert(body == capture);
    assert(get32(body, 9) == 91 && get32(body, 13) == kTagList);      // payload length = 108 - 17, tag 0x0B
    assert(body[8] == 0x30 && body[21] == 0x30);                      // the type byte, twice, as captured
    assert(get32(body, 34) == kListAux && get32(body, 38) == 42);     // 0x0700001D, then 3 rows * 14 bytes
    for (int r = 0; r < 3; ++r) {
        const size_t at = 42 + (size_t)r * 14;
        assert(get32(body, at) == 10);                                // the row's own byte length
        assert(get32(body, at + 9) == capTexts[r]);                   // the row's text model
    }
    assert(body[42 + 8] == 0x01 && body[42 + 14 + 8] == 0x01 && body[42 + 28 + 8] == 0x01);

    // ---- the same list with OUR ids ------------------------------------------------------------------------------
    OwnIds ids;
    ids.handle = 0x64;
    ids.listModel = 0x30000000;          // what the supra reply hands out for type 0x30
    ids.stateModel = kStateModel;        // ours to pick, type 0x2E
    ids.cursorModel = 0x13000000;        // the reply's 0x13 entry
    const Bytes ours = listBody(ids);
    assert(ours.size() == 108 && get32(ours, 9) == 91);
    assert(get32(ours, 0) == 0x64 && get32(ours, 4) == 0x30000000);
    assert(get32(ours, 17) == 0x30000000 && ours[21] == 0x30);
    assert(get32(ours, 42 + 9) == textId(kTextHeader + 1));            // row 0 -> our first row text
    assert(get32(ours, 42 + 14 + 9) == textId(kTextHeader + 2));
    assert(get32(ours, 42 + 28 + 9) == textId(kTextHeader + 3));
    assert(get32(ours, 84) == kListTailLead && get32(ours, 88) == textId(kTextHeader));
    assert(get32(ours, 92) == kStateModel && get32(ours, 96) == 0x13000000);   // the tail names our 0x2E and 0x13
    // kTextHeader sits inside the supra reply's 100 text ids and above iDrive's 1..6
    assert(kTextHeader > 0x0F && kTextHeader + 3 < 100);

    // ---- ric_setListCtrlData, 0x2E (26 bytes) and 0x13 (24 bytes), iDrive's exact bodies ------------------------
    assert(stateBody(0x64, 0x65, 0x6B) ==
           hex("00000064" "00000065" "2e" "00000009" "00000003" "00000065" "2e" "0000006b"));
    assert(stateBody(0x64, 0x65, 0xFFFFFFFFu) ==
           hex("00000064" "00000065" "2e" "00000009" "00000003" "00000065" "2e" "ffffffff"));
    assert(stateBody(0x64, 0x65, 0x6B).size() == 26 && get32(stateBody(0x64, 0x65, 0x6B), 9) == 9);
    assert(stateBody(0x64, kStateModel, 0x30000000) ==
           hex("00000064" "2e000000" "2e" "00000009" "00000003" "2e000000" "2e" "30000000"));
    assert(cursorBody(0x64, 0x71, 2) ==
           hex("00000064" "00000071" "13" "00000007" "00000001" "00000071" "13" "0002"));
    assert(cursorBody(0x64, 0x71, 0).size() == 24 && get32(cursorBody(0x64, 0x71, 0), 9) == 7);

    // ---- text bodies: cluster/ric_list.hpp's verified builder, our indices from 0x20 ------------------------------
    Bytes t;
    assert(riclist::textFrame(0x64, 2, "Previous title", t));
    assert(t == hex("0000006403000002030000002b000000040300000203000300000020feff"
                    "00500072006500760069006f007500730020007400690074006c00650000"));
    assert(riclist::textFrame(0x64, kTextHeader, "RIC", t));
    assert(t == hex("00000064" "03000020" "03" "00000015" "00000004" "03000020" "030003000000" "0a"
                    "feff" "005200490043" "0000"));
    assert(get32(t, 9) == t.size() - 17);

    // ---- initialize and dispose carry the handle alone -----------------------------------------------------------
    assert(handleBody(0x40) == hex("00000040") && handleBody(0x40).size() == 4);

    // ---- the create answer, against the real 360-byte supra payload -----------------------------------------------
    // handle 0x64, array length 352, 14 entries: type 0x07 x114, type 0x01 x10 (128x128, kind 0x21), type 0x03 x100
    // (text, kind 0x24, 30 chars), type 0x0A x8, 0x13 x6 (focus), 0x2C x6 (select), 0x1C, 0x2F, 0x16 (30x5),
    // 0x30 (3x2 - the list!, kind 12), 0x19 (4x1),
    // 0x1A (5x2), 0x17 (3x2), 0x2D (30x5). No 0x2E entry: the state model is ours to pick (kStateModel).
    const Bytes real = hex(
        "00000064000001600000000a0000002020070000007207000000000000120000002121010000000a0100000000800080"
        "000100000000000c0000002424030000006403000000001e0000000e00000025250a000000080a000000001e00030000"
        "000a00000001011300000006130000000000000a00000001012c000000062c000000000000110000000f0f1c00000001"
        "1c0000000080008004001e0000001100000010102f000000012f0000000000000004001e000000160000000707160000"
        "000116000000000000001e05001e00000000000000160000000c0c300000000130000000000000000302001e00000000"
        "000000160000000a0a190000000119000000000000000401001e00000000000000160000000b0b1a000000011a000000"
        "000000000502001e00000000000000160000000808170000000117000000000000000302001e00000000000000160000"
        "000d0d2d000000012d000000000000001e05001e00000000");
    assert(real.size() == 360);
    const CreateReply r = parseCreateReply(real);
    assert(r.parsed && r.ok() && r.handle == 0x64);
    assert(r.arrayLen == real.size() - 8);
    assert(r.entries == 14 && r.walked);                 // the walk has to end exactly on the array's last byte
    assert(r.entry[0].at == 8 && r.entry[0].length == 10 && r.entry[0].kind == 0x20 && r.entry[0].kindByte == 0x20);
    assert(r.entry[0].type() == 0x07 && r.entry[0].modelId == 0x07000000 && r.entry[0].count == 114);
    assert(r.entry[1].type() == 0x01 && r.entry[1].kind == 0x21 && r.entry[1].count == 10);
    assert(r.entry[1].width == 128 && r.entry[1].height == 128);
    assert(r.entry[1].packaging == 1 && r.entry[1].colourDepth == 0);
    assert(r.entry[2].type() == 0x03 && r.entry[2].modelId == 0x03000000 && r.entry[2].count == 100);
    assert(r.entry[2].maxText == 30 && r.entry[2].kind == 0x24);     // 0x24 = 36: a text config, NOT the type
    assert(r.entry[9].at == 210 && r.entry[9].length == 22 && r.entry[9].kind == 12 && r.entry[9].kindByte == 12);
    assert(r.entry[9].type() == 0x30 && r.entry[9].modelId == 0x30000000 && r.entry[9].count == 1);
    assert(r.entry[9].firstId == 0x30000000 && r.entry[9].paramLen == 12);
    assert(r.entry[9].maxRows == 3 && r.entry[9].maxCols == 2 && r.entry[9].maxText == 30);
    assert(r.entry[10].type() == 0x19 && r.entry[10].maxRows == 4 && r.entry[10].maxCols == 1);
    assert(r.entry[11].type() == 0x1A && r.entry[11].maxRows == 5 && r.entry[11].maxCols == 2);
    assert(r.entry[12].type() == 0x17 && r.entry[12].maxRows == 3 && r.entry[12].maxCols == 2);
    assert(r.entry[13].type() == 0x2D && r.entry[13].maxRows == 30 && r.entry[13].maxCols == 5);
    assert(r.entry[13].at + 8 + r.entry[13].length == real.size());

    uint32_t m = 0;
    assert(replyModelOfType(r, 0x30, &m) && m == 0x30000000);        // our list model
    assert(!replyModelOfType(r, 0x2E, &m));                          // the list service lists no state model
    assert(replyModelOfType(r, 0x13, &m) && m == 0x13000000);        // focus / cursor
    assert(replyModelOfType(r, 0x2C, &m) && m == 0x2C000000);        // selection
    assert(replyEntryOfType(r, 0x30) && replyEntryOfType(r, 0x30)->maxCols == 2);
    uint32_t tbase = 0;
    unsigned tcount = 0;
    assert(replyTextRange(r, &tbase, &tcount) && tbase == 0x03000000 && tcount == 100);
    assert(replyHanded(r, 0x30000000) && replyHanded(r, 0x13000000) && replyHanded(r, 0x2C000000));
    assert(replyHanded(r, 0x03000000) && replyHanded(r, 0x03000063) && !replyHanded(r, 0x03000064));
    assert(!replyHanded(r, 0x2E000000) && !replyHanded(r, 0x6B));

    // a wrong array length, a truncated entry and a non-entry stop the walk without inventing entries
    Bytes bad = real;
    bad[7] = 0xF0;                                                   // array length longer than the payload
    const CreateReply rb = parseCreateReply(bad);
    assert(rb.parsed && rb.entries == 0 && !rb.walked);
    Bytes cut(real.begin(), real.begin() + 40);                      // one whole entry, then a cut
    cut[4] = 0; cut[5] = 0; cut[6] = 0; cut[7] = 32;                 // the array length it really has
    const CreateReply rc2 = parseCreateReply(cut);
    assert(rc2.parsed && rc2.entries == 1 && !rc2.walked);
    // a refused create: the factory treats handle 0xFFFFFFFF as "no instance"
    assert(!parseCreateReply(hex("ffffffff")).ok() && parseCreateReply(hex("ffffffff")).parsed);
    assert(!parseCreateReply(hex("000000")).parsed);                  // not even a handle
    assert(!parseCreateReply(Bytes()).parsed);

    // ---- the guard: only our own handle and reply-given model ids ever leave this tool --------------------------
    const char* why = "";
    assert(ownBody(kMethodSetListData, ours, ids, &why));
    assert(ownBody(kMethodInitialize, handleBody(0x64), ids, &why));
    assert(ownBody(kMethodDispose, handleBody(0x64), ids, &why));
    assert(ownBody(kMethodSetListCtrlData, stateBody(0x64, kStateModel, 0x30000000), ids, &why));
    assert(ownBody(kMethodSetListCtrlData, cursorBody(0x64, 0x13000000, 2), ids, &why));
    assert(!ownBody(kMethodInitialize, handleBody(0x40), ids, &why));                      // not our handle
    assert(!ownBody(kMethodInitialize, handleBody(0), ids, &why));                         // no handle at all
    assert(!ownBody(kMethodSetListData, listBody(0x64, 0x6B, 0x03000001, 0x70, 0x71, capTexts, capIcons), ids, &why));
    // the trap the bench found: a 0x2E frame naming the 0x30 list model is answered rc 0x27 by the cluster
    assert(!ownBody(kMethodSetListCtrlData, stateBody(0x64, 0x30000000, 0x30000000), ids, &why));
    assert(strstr(why, "0x27") != NULL);
    assert(!ownBody(kMethodSetResource, hex("00000064" "03000002" "03" "00000000" "00000004"), ids, &why));       // iDrive's text index
    assert(ownBody(kMethodSetResource, hex("00000064" "03000020" "03" "00000000" "00000004"), ids, &why));
    OwnIds ranged = ids;
    ranged.textCount = 100;                                          // the reply's range...
    assert(ownBody(kMethodSetResource, hex("00000064" "03000063" "03" "00000000" "00000004"), ranged, &why));
    assert(!ownBody(kMethodSetResource, hex("00000064" "03000101" "03" "00000000" "00000004"), ranged, &why));    // ...and outside it
    OwnIds none;                                                      // before a create: nothing may go out
    assert(!ownBody(kMethodSetListData, ours, none, &why));
    assert(isIdriveId(0x64) && isIdriveId(0x6B) && isIdriveId(0x65) && isIdriveId(0x70) && isIdriveId(0x71));
    assert(isIdriveId(0xC8) && !isIdriveId(0x40) && !isIdriveId(0x30000000));
    assert(isIdriveText(0x03000001) && isIdriveText(0x03000006) && !isIdriveText(0x03000020));
    assert(textId(0x101) == 0x03000101 && textId(kTextHeader) == 0x03000020);

    printf("test_riclist_frames OK\n");
    return 0;
}
