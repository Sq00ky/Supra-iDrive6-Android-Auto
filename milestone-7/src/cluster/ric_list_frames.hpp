// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// riclist_frames: the byte builders for OUR OWN instance of the KOMBI's list service (SOME/IP 0xB00E,
// REMOTEINSTRUMENTCLUSTER.RICServiceList:BMW.Kombi, TCP 160.48.199.96:30502). Header-only, no I/O: tools/riclist.cpp
// and the daemon's cluster/ric_list_client.cpp are the only code that opens a socket, tests/test_riclist_frames.cpp
// checks the bytes.
//
// Why an own instance: every RIC method is addressed by a server-allocated instance handle, and only ric_create
// (0x0001) hands one out. Writing into iDrive's handle with our own text index is what v1.9.59 did - the KOMBI
// answered E_OK and drew iDrive's list, because the models we named were iDrive's. A create gives us a handle and
// model ids of our own, so ownBody() below only ever lets reply-provided ids onto the wire.
//
// ---- ric_create: the string form, and why the flat 15-byte form is only the fallback ---------------------------
// HMIEmu (docs/SOMEIP.md §5, hmiemu/ports/someip_gate.py::RicSession) ran the real Supra/G30 cluster firmware and found
// the create to be three STRINGS and three u32, with NO length word around them:
//   string = u32 length | FEFF | UTF-16BE | 0000   (the length counts the marker and the terminator)
// The guidance create sends "BMW.IC.Guidance", "ICGuidanceControl", "" and 3, 3, 1 and is answered with handle 0xC8
// and the model list; 1,3,3 or a length word before the numbers is answered with error 22.
// For B00E the identity strings are the ones HmiMain3D registers for the list device:
// CDevRemoteInstrumentCluster::createInstance (0x23dcaf0) builds them from the two literals that sit next to each
// other in .rodata, "BMW.IC.List" (0x2fbf466) and "IC List Control" (0x2fbf472), and the same function puts 3, 2 and
// 0x10 on its stack (max ent rows, max ent columns, max text length - w2a §1.2). The third string is empty: there is
// no third identity literal next to those two, and the guidance create uses "" in the same slot.
// So createStringsBody() is the default. The 15-byte flat struct that w2a derived from the writer chain is kept as a
// flag (--variant legacy-a / legacy-b), because a boot capture is still the cheapest way to settle B00E for good.
//
// ---- every model frame ------------------------------------------------------------------------------------------
// 17-byte RIC head [handle u32][modelId u32][modelType u8][payloadLen u32][tag u32], then the model struct, big-endian,
// no padding (ricre_t1 §2, verified for all five serializers). Bodies below:
//  - text: byte for byte cluster/ric_list.hpp's textFrame (car capture 2026-11-10), reused, not rebuilt.
//  - list: byte for byte the 0x000B body of that capture (108 bytes) with four id slots parameterised. The two u32s
//    whose meaning is NOT recovered (kListAux, kListTailLead) are carried as the capture's constants and overridable.
//  - 0x2E state / 0x13 cursor: byte for byte the 0x0009 bodies of that capture (26 and 24 bytes).
//  - tag: not a version but a per-model-type data-type index - 1 focus, 2 select, 3 list state, 4 text, 0x0B list, as
//    the capture shows for every one of those types.
//
// ---- the create answer ------------------------------------------------------------------------------------------
// Measured on the real firmware (HMIEmu supra-mid, 2026-11-28): payload = u32 handle | u32 arrayLength (bytes) |
// entries, and one entry is
//   u32 length | u32 kind | u8 kind | u32 model id (type, 3-byte index) | u8 how many | u32 first id | parameters
// where length counts the bytes from the u8 kind to the entry's end, so an entry is 8 + length bytes. The model TYPE
// is the high byte of the model id (0x30 list, 0x03 text, 0x13 focus, 0x2C selection); the u8 kind is the config
// variant index (12 = the list config, 36 = a text, ...) and is NOT the model type. The 360-byte supra answer walks
// into 14 entries, the guidance one (0xC8, 470 bytes) into 22, both ending exactly on the last byte. The answer's
// APPLICATION errors live in the SOME/IP return code: 09 malformed, 21 unknown handle, 22 refused, 27 model id type
// does not match the frame's model type, 01 not ok (an unknown control name in a create), 08 wrong interface version.
#ifndef CLUSTER_RIC_LIST_FRAMES_HPP
#define CLUSTER_RIC_LIST_FRAMES_HPP

#include <stdint.h>
#include <stddef.h>
#include <string>
#include <vector>

#include "cluster/ric_list.hpp"   // nbt::riclist: Bytes, put32, textFrame, someipRequest, replyProblem

namespace nbt {
namespace ricown {

typedef riclist::Bytes Bytes;

// ---- ids and constants -------------------------------------------------------------------------------------
static const uint16_t kService = 0xB00E;              // == riclist::kService, repeated so this header reads alone
static const uint16_t kClientId = 0x7E01;             // ours; iDrive is 0x0001 (car capture)

// Method ids: ricre_t1 §1, derived twice (client `mov r2,#N`, server jump table at 0x2770d10). 0x0006 is reserved.
static const uint16_t kMethodCreate = 0x0001, kMethodCheckResource = 0x0002, kMethodSetResource = 0x0003,
                      kMethodInitialize = 0x0004, kMethodSetProperty = 0x0005, kMethodDispose = 0x0007,
                      kMethodDisposeResource = 0x0008, kMethodSetListCtrlData = 0x0009,
                      kMethodUpdateListElements = 0x000A, kMethodSetListData = 0x000B;

// RIC model types (ricre_t5 §2.3, w2a §4.3-4.5). The TYPE of a model is the high byte of its model id, which is also
// what the create answer hands out (0x30000000, 0x03000000, 0x13000000, ...).
static const uint8_t kTypeText = 0x03, kTypeFocus = 0x13, kTypeListState = 0x2E, kTypeGenericList = 0x30,
                     kTypeSelect = 0x2C;

// The tag u32 of the head, per model type, as the capture has it (see the header comment).
static const uint32_t kTagText = 4, kTagFocus = 1, kTagListState = 3, kTagList = 0x0B;

// The geometry the factory client asks for: 3 rows, 2 columns, 16 UTF-16 units of text (0x23dcaf0, w2a §1.2).
static const uint32_t kRows = 3, kCols = 2, kMaxText = 0x10;

// The CDS-control identity HmiMain3D registers for the list device (0x2fbf466 / 0x2fbf472).
static const char* const kNameList = "BMW.IC.List";
static const char* const kNameListControl = "IC List Control";

// Row icons of the thumb-wheel popup: "previous title", none, "next title" (capture).
static const uint32_t kIconPrev = 0x07000005, kIconNext = 0x07000006, kNoIcon = 0xFFFFFFFFu;

// Two words of the list body reproduced from the capture untouched: the u32 between the dimensions and the row block's
// byte count (0x0700001D in every captured frame - it reads like a PreInstImageID, but nothing proves what the KOMBI
// does with it) and the first u32 of the tail (0x0A000000). Flags in the tool, constants here.
static const uint32_t kListAux = 0x0700001D, kListTailLead = 0x0A000000;

// Text resource indices we allocate. iDrive uses 1..6, so ours start at 0x20. The index must also stay inside the
// range the create answer offers for type 0x03 (the supra list instance offers 100, i.e. 0x00..0x63): a text id
// outside it is accepted with rc 0 and never drawn, which is worse than a refusal.
static const uint32_t kTextHeader = 0x20;

// The "which list is shown" model (type 0x2E) is NOT in the create answer of the list service: the firmware lists
// 0x13, 0x2C, 0x03, 0x30 and the other list configs, but no 0x2E entry. The id is the client's to pick, exactly like
// a text index - the cluster accepted 0x2E000000 and opened the pop-up with it (bench, 2026-11-28), while the list
// model id with a 0x2E head is answered rc 0x27 (the model id's type byte must equal the frame's model type).
static const uint32_t kStateModel = 0x2E000000;

// iDrive's ids in the 2026-11-10 capture. They are only refused when a create reply did NOT hand them to us: a reply
// that gives us one of these numbers makes it ours by definition.
static const uint32_t kIdriveHandle = 0x64, kIdriveListModel = 0x6B, kIdriveStateModel = 0x65,
                      kIdriveValueModel = 0x70, kIdriveCursorModel = 0x71;
// 0xC8 is the factory handle on the guidance service 0xB006; not ours on this one either.
static const uint32_t kIdriveGuidanceHandle = 0xC8;

// ---- the create body ----------------------------------------------------------------------------------------
// Which form goes on the wire. kCreateStrings is the default (HMIEmu had it accepted by the real firmware).
enum CreateForm { kCreateStrings = 0, kCreateLegacyBytes = 1, kCreateLegacyU32s = 2 };

// The two candidate readings of the 15-byte flat struct (w2a §1.4): geometry in the three u8s, or in the three u32s.
enum CreateEncoding { kGeoInBytes = 0, kGeoInU32s = 1 };

inline const char* createFormName(CreateForm f) {
    switch (f) {
        case kCreateLegacyBytes: return "legacy 15-byte flat, geometry in the u8s (w2a 'a')";
        case kCreateLegacyU32s: return "legacy 15-byte flat, geometry in the u32s (w2a 'b')";
        default: return "three strings + three u32 (HMIEmu, real firmware)";
    }
}

// Overwrite one big-endian u32 in place: the head's payload length lives at offset 9 and is only known once the
// struct is complete (cluster/ric_list.hpp does the same for the text frames).
inline void set32(Bytes& b, size_t off, uint32_t v) {
    b[off] = (uint8_t)(v >> 24); b[off + 1] = (uint8_t)(v >> 16);
    b[off + 2] = (uint8_t)(v >> 8); b[off + 3] = (uint8_t)v;
}

// Read one big-endian u32 back out of a body / reply payload (the writers live in cluster/ric_list.hpp).
inline uint32_t get32(const Bytes& b, size_t off) {
    return ((uint32_t)b[off] << 24) | ((uint32_t)b[off + 1] << 16) | ((uint32_t)b[off + 2] << 8) | b[off + 3];
}

// One RIC string: u32 length | FEFF | UTF-16BE | 0000, the length counting the marker and the terminator. Exactly the
// encoding hmiemu/ports/someip_gate.py::ric_string uses and the firmware accepted.
inline Bytes ricString(const std::string& text) {
    const Bytes enc = kombinav::utf16be(text);
    Bytes b;
    riclist::put32(b, (uint32_t)(2 + enc.size() + 2));
    b.push_back(0xFE);
    b.push_back(0xFF);
    b.insert(b.end(), enc.begin(), enc.end());
    b.push_back(0x00);
    b.push_back(0x00);
    return b;
}

// ric_create body, string form: name1, name2, name3, then rows, cols, maxText as three plain u32 (no length word, no
// count - that is what error 22 rejects). For B00E: "BMW.IC.List", "IC List Control", "" and 3, 2, 0x10; 88 bytes.
inline Bytes createStringsBody(const std::string& name1 = kNameList, const std::string& name2 = kNameListControl,
                               const std::string& name3 = std::string(), uint32_t rows = kRows,
                               uint32_t cols = kCols, uint32_t maxText = kMaxText) {
    Bytes b = ricString(name1);
    const Bytes b2 = ricString(name2), b3 = ricString(name3);
    b.insert(b.end(), b2.begin(), b2.end());
    b.insert(b.end(), b3.begin(), b3.end());
    riclist::put32(b, rows);
    riclist::put32(b, cols);
    riclist::put32(b, maxText);
    return b;
}

// ric_create body, the flat 15-byte struct of w2a §1.3: u32 u32 u32 u8 u8 u8, big-endian, no padding. Fallback only.
inline Bytes createFlatBody(CreateEncoding enc, uint32_t rows = kRows, uint32_t cols = kCols,
                            uint32_t maxText = kMaxText) {
    Bytes b;
    if (enc == kGeoInU32s) {
        riclist::put32(b, rows);
        riclist::put32(b, cols);
        riclist::put32(b, maxText);
        b.push_back(0);                       // the three u8s are zero in this reading - 3 bytes, not a u32
        b.push_back(0);
        b.push_back(0);
    } else {
        riclist::put32(b, 0);
        riclist::put32(b, 0);
        riclist::put32(b, 0);
        b.push_back((uint8_t)rows);
        b.push_back((uint8_t)cols);
        b.push_back((uint8_t)maxText);
    }
    return b;   // 15 bytes either way: the create body has no padding, see w2a §1.3
}

inline Bytes createBody(CreateForm f, const std::string& name1, const std::string& name2, const std::string& name3,
                        uint32_t rows, uint32_t cols, uint32_t maxText) {
    if (f == kCreateLegacyBytes) return createFlatBody(kGeoInBytes, rows, cols, maxText);
    if (f == kCreateLegacyU32s) return createFlatBody(kGeoInU32s, rows, cols, maxText);
    return createStringsBody(name1, name2, name3, rows, cols, maxText);
}

// ---- our ids ------------------------------------------------------------------------------------------------
// Everything the follow-up frames need. handle and the model ids come from OUR create reply; the text ids are ours to
// pick. Defaults for the model ids are 0 on purpose: a frame is never built on a guessed id.
struct OwnIds {
    uint32_t handle;
    uint32_t listModel;     // the reply's GenericListModel (type 0x30) entry
    uint32_t stateModel;    // the 0x2E "which list is shown" model (ours to pick, see kStateModel)
    uint32_t cursorModel;   // the 0x13 focus model (0 = do not send a cursor frame)
    uint32_t headerText;    // text id of the header line
    uint32_t rowText[3];
    uint16_t listRows;      // the reply's 0x30 entry: max rows (0 = unknown, the rows we send decide)
    uint16_t listCols;      // the reply's 0x30 entry: max columns
    uint16_t maxText;       // the reply's max text length in UTF-16 units (0 = unknown)
    unsigned textCount;     // how many 0x03 text models the reply offers (0 = unknown)

    OwnIds() : handle(0), listModel(0), stateModel(0), cursorModel(0), headerText(kTextHeader), listRows(0),
               listCols((uint16_t)kCols), maxText(0), textCount(0) {
        for (int i = 0; i < 3; ++i) rowText[i] = kTextHeader + 1 + (uint32_t)i;
    }
};

inline uint32_t textId(uint32_t index) { return 0x03000000u | (index & 0xFFFFFFu); }

// ---- guards -------------------------------------------------------------------------------------------------
inline bool isIdriveId(uint32_t id) {
    return id == kIdriveHandle || id == kIdriveGuidanceHandle || id == kIdriveListModel ||
           id == kIdriveStateModel || id == kIdriveValueModel || id == kIdriveCursorModel;
}

// iDrive's text range: 0x03000001 .. 0x03000006 in the capture. Overwriting one of those is what the old probe did.
inline bool isIdriveText(uint32_t id) {
    return (id >> 24) == kTypeText && (id & 0xFFFFFFu) <= 0x0F;
}

// True when a request body addresses only our own instance: the handle is the one our create reply returned and every
// model id in the head is one of ours (our models, or a text index we allocated). The tool calls this before every
// send, so neither a bug nor a flag can put a frame on iDrive's handle or models. *why = the reason, when false.
// A numeric collision with iDrive's ids is not an error here: if the cluster handed us that number it is ours, and the
// tool says so at create time; nothing else can produce that handle.
inline bool ownBody(uint16_t method, const Bytes& body, const OwnIds& ids, const char** why) {
    if (why) *why = "";
    if (body.size() < 4) { if (why) *why = "body shorter than a handle"; return false; }
    if (ids.handle == 0 || ids.handle == 0xFFFFFFFFu) { if (why) *why = "we have no handle from a create reply"; return false; }
    const uint32_t h = get32(body, 0);
    if (h != ids.handle) { if (why) *why = "handle is not the one our create reply returned"; return false; }
    if (body.size() < 8) return method == kMethodInitialize || method == kMethodDispose;
    if (body.size() < 17) { if (why) *why = "body shorter than a RIC model head"; return false; }
    const uint32_t mid = get32(body, 4);
    const uint8_t mtype = body[8];
    // The KOMBI checks that the model id's type byte equals the head's model type and answers rc 0x27 when they differ
    // (bench: a 0x2E frame naming the 0x30 list model). Enforce the same rule here so a wrong id never goes out.
    if ((uint8_t)(mid >> 24) != mtype) {
        if (why) *why = "the model id's type byte and the frame's model type differ (the cluster answers 0x27)";
        return false;
    }
    if (method == kMethodSetResource) {
        if (mtype != kTypeText) { if (why) *why = "a text resource id must be type 0x03"; return false; }
        const uint32_t index = mid & 0xFFFFFFu;
        if (index < kTextHeader) { if (why) *why = "that text index is iDrive's"; return false; }
        if (ids.textCount && index >= ids.textCount) {
            if (why) *why = "that text index is outside the range the create reply offered";
            return false;
        }
        return true;
    }
    if (mid != ids.listModel && mid != ids.stateModel && mid != ids.cursorModel) {
        if (why) *why = "model id is not one the create reply handed us";
        return false;
    }
    return true;
}

// ---- the frames ----------------------------------------------------------------------------------------------
// 0x0004 ric_initialize and 0x0007 ric_dispose both carry the handle alone (ricre_t1 §2, HMIEmu §5: 4 bytes).
inline Bytes handleBody(uint32_t handle) {
    Bytes b;
    riclist::put32(b, handle);
    return b;
}

// 0x000B ric_setListData: our three rows. Byte for byte the capture's body with the ids swapped (108 bytes, 3 rows,
// 2 columns). textIds and icons must be the same size; the row flag byte is 0 exactly when the row has no icon, which
// is what the capture shows (row 1 is 0xFFFFFFFF + 0). cols is the second of the two dimension pairs - the first is
// always the row count.
inline Bytes listBody(uint32_t handle, uint32_t listModel, uint32_t headerTextId, uint32_t stateModel,
                      uint32_t cursorModel, const std::vector<uint32_t>& textIds,
                      const std::vector<uint32_t>& icons, uint32_t auxId = kListAux,
                      uint32_t tailLead = kListTailLead, uint16_t cols = (uint16_t)kCols) {
    Bytes b;
    const uint16_t rows = (uint16_t)textIds.size();
    riclist::put32(b, handle);
    riclist::put32(b, listModel);
    b.push_back(kTypeGenericList);
    riclist::put32(b, 0);                    // payload length, set below
    riclist::put32(b, kTagList);
    riclist::put32(b, listModel);            // the struct repeats the model id and its own type
    b.push_back(kTypeGenericList);
    riclist::put32(b, 0);                    // four zero bytes, as captured
    b.push_back((uint8_t)(rows >> 8)); b.push_back((uint8_t)rows);
    b.push_back((uint8_t)(cols >> 8)); b.push_back((uint8_t)cols);
    b.push_back((uint8_t)(rows >> 8)); b.push_back((uint8_t)rows);
    b.push_back((uint8_t)(cols >> 8)); b.push_back((uint8_t)cols);
    riclist::put32(b, auxId);
    riclist::put32(b, (uint32_t)(rows * 14));
    for (size_t i = 0; i < textIds.size(); ++i) {
        riclist::put32(b, 10);                                   // the row's own byte length
        riclist::put32(b, icons[i]);                             // icon model id, 0xFFFFFFFF = none
        b.push_back(0x01);                                       // the cell count? (capture, unproven)
        riclist::put32(b, textIds[i]);                           // the row's text model
        b.push_back(icons[i] == kNoIcon ? 0x00 : 0x01);          // the capture's flag byte
    }
    riclist::put32(b, tailLead);
    riclist::put32(b, headerTextId);         // the header line's text model
    riclist::put32(b, stateModel);           // the two value models the list names (iDrive: 0x70, 0x71)
    riclist::put32(b, cursorModel);
    riclist::put32(b, 4);                    // byte length of the inline string that follows
    b.push_back(0xFE); b.push_back(0xFF); b.push_back(0x00); b.push_back(0x00);   // an empty UTF-16BE string
    set32(b, 9, (uint32_t)(b.size() - 17));
    return b;
}

inline Bytes listBody(const OwnIds& ids) {
    std::vector<uint32_t> texts, icons;
    texts.push_back(textId(ids.rowText[0])); icons.push_back(kIconPrev);
    texts.push_back(textId(ids.rowText[1])); icons.push_back(kNoIcon);
    texts.push_back(textId(ids.rowText[2])); icons.push_back(kIconNext);
    const uint16_t cols = ids.listCols ? ids.listCols : (uint16_t)kCols;
    return listBody(ids.handle, ids.listModel, textId(ids.headerText), ids.stateModel, ids.cursorModel, texts, icons,
                    kListAux, kListTailLead, cols);
}

// 0x0009 ric_setListCtrlData, model 0x2E: which list is the active one. listed = our list model (shown) or 0xFFFFFFFF
// (closed) - iDrive's own values for its 0x65 state model. 26 bytes.
inline Bytes stateBody(uint32_t handle, uint32_t stateModel, uint32_t listed) {
    Bytes b;
    riclist::put32(b, handle);
    riclist::put32(b, stateModel);
    b.push_back(kTypeListState);
    riclist::put32(b, 0);
    riclist::put32(b, kTagListState);
    riclist::put32(b, stateModel);
    b.push_back(kTypeListState);
    riclist::put32(b, listed);
    set32(b, 9, (uint32_t)(b.size() - 17));
    return b;
}

// 0x0009 ric_setListCtrlData, model 0x13: the cursor row - 0 = previous, 2 = next; the middle row (our own text) is
// not selectable, which is why the capture never has 1. 24 bytes.
inline Bytes cursorBody(uint32_t handle, uint32_t cursorModel, uint16_t row) {
    Bytes b;
    riclist::put32(b, handle);
    riclist::put32(b, cursorModel);
    b.push_back(kTypeFocus);
    riclist::put32(b, 0);
    riclist::put32(b, kTagFocus);
    riclist::put32(b, cursorModel);
    b.push_back(kTypeFocus);
    b.push_back((uint8_t)(row >> 8));
    b.push_back((uint8_t)row);
    set32(b, 9, (uint32_t)(b.size() - 17));
    return b;
}

// ---- the create answer ---------------------------------------------------------------------------------------------
// One entry of the model list (layout measured on the firmware, see the header comment):
//   u32 length | u32 kind | u8 kind | u32 model id | u8 how many | u32 first id | parameters[length - 10]
struct ReplyEntry {
    enum { kMaxParams = 16 };

    uint32_t at;          // offset of the entry's length word in the payload
    uint32_t length;      // its length word: bytes from the u8 kind to the entry's end (entry = 8 + length)
    uint32_t kind;        // the u32 kind: the config variant index (12 = the list config, 36 = a text, ...)
    uint8_t kindByte;     // the same index as a u8 (the firmware writes it twice)
    uint32_t modelId;     // <model type><index24> - our id for this model
    uint8_t count;        // how many models of this type the instance gets
    uint32_t firstId;     // the first of them (== modelId when count is 1)
    uint16_t paramLen;    // length - 10: bytes of config payload
    uint8_t param[kMaxParams];
    // the parameters read out for the shapes that are known
    uint16_t maxRows, maxCols, maxText;   // the list models: 4 zeros, u8 rows, u8 cols, u16 maxText, 4 zeros
    uint16_t width, height;               // a bitmap: u16 width, u16 height, u8 colourDepth, u8 packaging
    uint8_t colourDepth, packaging;

    uint8_t type() const { return (uint8_t)(modelId >> 24); }

    ReplyEntry() : at(0), length(0), kind(0), kindByte(0), modelId(0), count(0), firstId(0), paramLen(0),
                   maxRows(0), maxCols(0), maxText(0), width(0), height(0), colourDepth(0), packaging(0) {
        for (int i = 0; i < kMaxParams; ++i) param[i] = 0;
    }
};

struct CreateReply {
    enum { kMaxEntries = 32, kMaxWords = 160 };

    bool parsed;          // the payload carried at least the handle word
    uint32_t handle;      // the instance handle the cluster allocated
    uint32_t arrayLen;    // the u32 after the handle: bytes of the entry array
    bool walked;          // the entry walk used up the array exactly
    unsigned entries;
    ReplyEntry entry[kMaxEntries];
    unsigned words;       // the payload as u32s, for the printout and for --list-model by hand
    uint32_t word[kMaxWords];

    bool ok() const { return parsed && handle != 0 && handle != 0xFFFFFFFFu; }

    CreateReply() : parsed(false), handle(0), arrayLen(0), walked(false), entries(0), words(0) {
        for (unsigned i = 0; i < (unsigned)kMaxWords; ++i) word[i] = 0;
    }
};

inline CreateReply parseCreateReply(const Bytes& payload) {
    CreateReply r;
    if (payload.size() < 4) return r;
    r.parsed = true;
    r.handle = get32(payload, 0);
    const unsigned nw = (unsigned)(payload.size() / 4);
    r.words = nw < (unsigned)CreateReply::kMaxWords ? nw : (unsigned)CreateReply::kMaxWords;
    for (unsigned i = 0; i < r.words; ++i) r.word[i] = get32(payload, 4 * (size_t)i);
    if (payload.size() < 8) return r;

    r.arrayLen = get32(payload, 4);
    // the array has to fit the payload; a longer one is a different reply, not something to guess at
    const size_t end = (size_t)8 + (size_t)r.arrayLen;
    if (end > payload.size()) return r;

    size_t o = 8;
    while (r.entries < (unsigned)CreateReply::kMaxEntries && o + 8 <= end) {
        ReplyEntry e;
        e.at = (uint32_t)o;
        e.length = get32(payload, o);
        if (e.length < 10 || o + 8 + (size_t)e.length > end) break;     // not an entry: stop, keep what we have
        e.kind = get32(payload, o + 4);
        e.kindByte = payload[o + 8];
        e.modelId = get32(payload, o + 9);
        e.count = payload[o + 13];
        e.firstId = get32(payload, o + 14);
        e.paramLen = (uint16_t)(e.length - 10);
        const uint16_t keep = e.paramLen < (uint16_t)ReplyEntry::kMaxParams ? e.paramLen : (uint16_t)ReplyEntry::kMaxParams;
        for (uint16_t i = 0; i < keep; ++i) e.param[i] = payload[o + 18 + i];
        if (e.paramLen >= 12) {                                          // a list model's geometry
            e.maxRows = e.param[4];
            e.maxCols = e.param[5];
            e.maxText = (uint16_t)(((uint16_t)e.param[6] << 8) | e.param[7]);
        } else if (e.paramLen == 2) {                                    // a text model: its max length
            e.maxRows = e.maxCols = 0;
            e.maxText = (uint16_t)(((uint16_t)e.param[0] << 8) | e.param[1]);
        } else if (e.paramLen >= 6) {                                    // a bitmap: size, depth, packaging
            e.width = (uint16_t)(((uint16_t)e.param[0] << 8) | e.param[1]);
            e.height = (uint16_t)(((uint16_t)e.param[2] << 8) | e.param[3]);
            e.colourDepth = e.param[4];
            e.packaging = e.param[5];
        }
        r.entry[r.entries++] = e;
        o += 8 + (size_t)e.length;
    }
    r.walked = r.entries > 0 && o == end;
    return r;
}

// The first entry of one model type. The type is the high byte of the model id; kindByte is a config index and must
// not be compared with it (the 0x30 list entry has kind 12).
inline bool replyModelOfType(const CreateReply& r, uint8_t type, uint32_t* model) {
    for (unsigned i = 0; i < r.entries; ++i) {
        if (r.entry[i].type() != type) continue;
        *model = r.entry[i].modelId;
        return true;
    }
    return false;
}

// The entry of a model type, or 0 when the reply does not have one (the list service has no 0x2E entry).
inline const ReplyEntry* replyEntryOfType(const CreateReply& r, uint8_t type) {
    for (unsigned i = 0; i < r.entries; ++i)
        if (r.entry[i].type() == type) return &r.entry[i];
    return 0;
}

// The text range the reply offers: *base = the first text model id, *count = how many. False when there is no 0x03
// entry (then the text ids are unconstrained - the guidance service lists none).
inline bool replyTextRange(const CreateReply& r, uint32_t* base, unsigned* count) {
    const ReplyEntry* e = replyEntryOfType(r, kTypeText);
    if (!e) return false;
    *base = e->modelId;
    *count = e->count;
    return true;
}

// Did the reply hand us this id (as an entry's model or the first id of its range)? That is what tells "an id the
// cluster gave us" from "one we typed", the only case where a numeric collision with iDrive's ids is harmless.
inline bool replyHanded(const CreateReply& r, uint32_t id) {
    for (unsigned i = 0; i < r.entries; ++i) {
        if (r.entry[i].modelId == id || r.entry[i].firstId == id) return true;
        if (r.entry[i].count > 1) {
            const uint32_t first = r.entry[i].firstId & 0xFFFFFFu, idx = id & 0xFFFFFFu;
            if ((r.entry[i].firstId >> 24) == (id >> 24) && idx >= first && idx < first + r.entry[i].count) return true;
        }
    }
    return false;
}

}  // namespace ricown
}  // namespace nbt

#endif // CLUSTER_RIC_LIST_FRAMES_HPP
