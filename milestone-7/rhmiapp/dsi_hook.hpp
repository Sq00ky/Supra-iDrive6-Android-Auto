// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// Key hook, DSI layer (where keys are kept from iDrive): pure logic, host-tested in tests/test_dsi_hook.cpp. The
// in-process part is in key_hook_idrive.hpp ("DSI layer").
//
// Why here: every MOST message for iDrive passes one place, with all FBlocks: libsys_dsi_base's DSIClientRun replies to each DSI data message and then calls
// DSIClientDataResponse(client, stream) through its import table (PLT stub 8, GOT slot 0x9ff8). The library has no
// RELRO, so that one GOT word can be pointed at our function while iDrive runs, and back again. Another project
// (NBTFoundry manager, docs/input-capture.md) interposes the same function with LD_PRELOAD; its doc's Y21432J hashes
// match our libsys_dsi_base.gpp.so.4 byte for byte.
//
// Stream layout (libsys_dsi_base DSIOpen / DSIRead): word 0 = the bound DSIRead checks against, 3 = read position,
// 4 = buffer, 5 = error flag. DSIRead(stream, dst, size, align) first rounds the read position (an offset into the buffer)
// up to `align`, then copies. At the call the read position is at the 16-byte DSI header.
//
// What follows the header, for HmiMain3D's DSYSMOSTServer client (its data callback, client+0xd4 = 0x2b787d0, Y24073J):
//   header: +4 command / result code (0, 0x201, 0x204, 0x205 = replies; others = informations), +8 information id
//   id 0x80000001 (InformationProcessMessage), parsed by FUN_02b7adf8:
//     u32/4                       (+0x00 of iDrive's struct)
//     u32/4 address type; then u32/4 address only when the type is 1 or 2     (FUN_02b7a7ec)
//     u16/2 u16/2 u8/1 u8/1 u16/2 u8/1 u32/4                                     (FUN_02b7a558)
//     buffer: u32/4 length, then that many bytes/1                               (DSIReadBuffer)
// Confirmed on the IDEmu bench (2026-12-18, f30-bmw-2): FBlock, instance, function, op type and the data are where this
// reads them (E5/01 C20 data = the 7 bytes iDrive's own push-button handler reads, there and in the car). cmd was 0x200, address type 2. The two u16
// before the FBlock are named target / source by guess (0x2003 / 0x2001 there); the u32 after the op type was 0 in all
// 113 messages, so it is kept as `word`, not taken for a length. The hook logs the raw bytes of its first messages.
#ifndef NBT_AAD_DSI_HOOK_HPP
#define NBT_AAD_DSI_HOOK_HPP

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace nbt {
namespace dsihook {

const uint32_t kIdProcessMessage = 0x80000001u;

// A read-only copy of what DSIRead would see. Nothing here moves iDrive's read position.
struct View {
    const uint8_t* buf;
    int32_t bound;       // stream word 0
    int32_t pos;         // stream word 3: the header's offset in buf
};

struct Msg {
    uint32_t cmd, id;                // DSI header +4, +8
    uint32_t handle;                 // first u32
    uint32_t addrType, addr;         // addr only for types 1 and 2
    uint16_t target, source;
    uint8_t fblock, inst;
    uint16_t fkt;
    uint8_t op;
    uint32_t word;                   // the u32 after the op type (0 on the bench)
    int32_t dataLen;                 // DSIReadBuffer's length (<= 0: no data)
    const uint8_t* data;             // into View::buf, dataLen bytes
};

enum Result { kOk = 0, kNotProcessMessage, kNoHeader, kShort, kResults };
inline const char* resultName(int r) {
    static const char* const n[kResults] = { "ok", "not a ProcessMessage", "no header", "message shorter than its fields" };
    return (r >= 0 && r < kResults) ? n[r] : "?";
}

// Reads like DSIRead: align the position first (only when it is not aligned already), then the bound check.
class Reader {
public:
    explicit Reader(const View& v) : v_(v), pos_(v.pos) {}
    bool read(void* out, int32_t size, int32_t align) {
        int32_t p = pos_;
        if (align > 1 && (p & (align - 1))) p = (p + align) & -align;
        pos_ = p;
        if (p < 0 || v_.bound < p + size) return false;
        memcpy(out, v_.buf + p, (size_t)size);
        pos_ = p + size;
        return true;
    }
    const uint8_t* at() const { return v_.buf + pos_; }
    int32_t pos() const { return pos_; }
private:
    View v_;
    int32_t pos_;
};

// True when the view itself is safe to read: the caller checked the stream's error flag and buffer pointer.
inline bool sane(const View& v, int32_t maxBound) {
    return v.buf && v.bound >= 0 && v.bound <= maxBound && v.pos >= 0 && v.pos <= v.bound;
}

inline int parse(const View& v, Msg* m) {
    memset(m, 0, sizeof(*m));
    Reader r(v);
    uint8_t hdr[16];
    if (!r.read(hdr, 16, 1)) return kNoHeader;
    memcpy(&m->cmd, hdr + 4, 4);
    memcpy(&m->id, hdr + 8, 4);
    if (m->id != kIdProcessMessage || m->cmd == 0 || m->cmd == 0x201 || m->cmd == 0x204 || m->cmd == 0x205)
        return kNotProcessMessage;   // the dispatcher handles these codes before it looks at the id
    if (!r.read(&m->handle, 4, 4) || !r.read(&m->addrType, 4, 4)) return kShort;
    if ((m->addrType == 1 || m->addrType == 2) && !r.read(&m->addr, 4, 4)) return kShort;
    if (!r.read(&m->target, 2, 2) || !r.read(&m->source, 2, 2) || !r.read(&m->fblock, 1, 1) ||
        !r.read(&m->inst, 1, 1) || !r.read(&m->fkt, 2, 2) || !r.read(&m->op, 1, 1) || !r.read(&m->word, 4, 4))
        return kShort;
    int32_t n = 0;
    if (!r.read(&n, 4, 4)) return kShort;
    m->dataLen = n;
    if (n > 0) {
        if (n > v.bound - r.pos()) return kShort;     // not pos + n: a huge n would overflow
        m->data = r.at();
    }
    return kOk;
}

// The messages the hook records: the controller (E5, any instance; not C06, a counter every 2 s) and the favourite keys
// (15/C02). Everything else is only counted.
inline bool isInput(const Msg& m) {
    return (m.fblock == 0xE5 && m.fkt != 0xC06) || (m.fblock == 0x15 && m.fkt == 0xC02);
}
// A controller status with every field as the car sends it: this picks out the MOST client.
inline bool isControllerStatus(const Msg& m) {
    return m.fblock == 0xE5 && m.op == 0x0C && m.addrType == 2 &&
           ((m.fkt == 0xC06 && m.dataLen == 4) || (m.fkt == 0xC10 && m.dataLen == 7) || (m.fkt == 0xC20 && m.dataLen == 7) ||
            (m.fkt == 0xC46 && m.dataLen == 8) || (m.fkt == 0xC47 && m.dataLen == 7) || (m.fkt == 0xC4F && m.dataLen == 8));
}
// Keys, tilts and push of the older controller: E5/01 C20 status, 7 bytes.
inline bool isC20(const Msg& m) {
    return m.fblock == 0xE5 && m.inst == 0x01 && m.fkt == 0xC20 && m.op == 0x0C && m.dataLen >= 7;
}

// Knob turns: E5/01 C10 status, 7 bytes; C30 is the answer to iDrive setting the position back to 0x7FFF.
inline bool isC10(const Msg& m) {
    return m.fblock == 0xE5 && m.inst == 0x01 && m.fkt == 0xC10 && m.op == 0x0C && m.dataLen == 7;
}
inline bool isC30(const Msg& m) { return m.fblock == 0xE5 && m.inst == 0x01 && m.fkt == 0xC30 && m.op == 0x0C; }

// Turn messages of our own for iDrive, made from the last real one (what iDrive got of it), for when turns were kept from it:
//   turn()     an ordinary one with the controller's real position: iDrive moves by the kept turns and is up to date.
//              Only while it is on our blank page, where moving does nothing (IDEmu 2026-12-28).
//   invalid()  older controller only: message counter 0xFF, which the controller never uses (it goes from FE to 00).
//              iDrive then does not move; it has the controller restart the position at 0x7FFF (C30), as its main menu does
//              (HmiMain3D 007_051_002, onCCSRotaryEncoder and sendRotaryEncoderConfig 0x246500; IDEmu 2026-12-28).
//              It carries the position iDrive has already, so an iDrive that took it for a turn would not move either.
// MOST client thread only.
class TurnCopy {
public:
    enum { kMax = 256 };
    explicit TurnCopy(bool ccs35) : cntAt_(ccs35 ? 0 : 2), posAt_(ccs35 ? 1 : 3), ovfAt_(ccs35 ? 5 : 6), n_(ccs35 ? 8 : 7),
                                    len_(0), pos_(0), data_(0), cnt_(0) {}
    void keep(const View& v, const Msg& m) {             // m: parsed from v, isC10 / isC46
        const int32_t at = (int32_t)(m.data - v.buf);
        len_ = 0;
        if (at < 0 || at + n_ > v.bound || at + n_ > kMax) return;
        memcpy(buf_, v.buf, (size_t)(at + n_));
        data_ = at; pos_ = v.pos; len_ = at + n_;
        cnt_ = ((uint8_t*)buf_ + data_)[cntAt_];
    }
    // False: no turn seen yet. The view stays valid until the next call.
    bool turn(uint16_t realPos, View* out) { return make(cnt_, realPos, out); }
    bool invalid(uint16_t idrivePos, View* out) { return make(0xFF, idrivePos, out); }
private:
    bool make(uint8_t cnt, uint16_t p, View* out) {
        if (!len_) return false;
        uint8_t* d = (uint8_t*)buf_ + data_;
        d[cntAt_] = cnt; d[posAt_] = (uint8_t)(p >> 8); d[posAt_ + 1] = (uint8_t)p; d[ovfAt_] = 0;
        out->buf = (const uint8_t*)buf_; out->bound = len_; out->pos = pos_;
        return true;
    }
    const int cntAt_, posAt_, ovfAt_, n_;
    uint32_t buf_[kMax / 4];
    int32_t len_, pos_, data_;
    uint8_t cnt_;
};

// The newer front controller, CCS35up (key_hook.hpp State35; never tested on a car): knob state, hard-key state.
inline bool isC46(const Msg& m) {
    return m.fblock == 0xE5 && m.inst == 0x03 && m.fkt == 0xC46 && m.op == 0x0C && m.dataLen == 8;
}
inline bool isKeys35(const Msg& m) {
    return m.fblock == 0xE5 && m.inst == 0x03 && m.op == 0x0C &&
           ((m.fkt == 0xC47 && m.dataLen == 7) || (m.fkt == 0xC4F && m.dataLen == 8));
}

// ---- log record (key_hook.hpp's Ring) --------------------------------------------------------------------------------
enum { kRawKeep = 64, kDataKeep = 16 };
struct Record {
    uint32_t seq;
    uint32_t ms;
    int8_t result;
    int8_t verdict;                  // key_hook.hpp Verdict for a C20 / C10, -1 for anything else
    int16_t shift;                   // C10: iDrive got the position minus this
    uint8_t dropped;                 // 1: iDrive never got it
    uint8_t ccs35;                   // 1: C46 / C47 / C4F, what became of it is in the next five (key_hook.hpp Change35)
    uint8_t edited;                  // iDrive got a changed copy
    uint16_t downKept, downPassed, upKept, upPassed;
    int8_t turn;
    uint8_t raw;                     // 1: one of the first messages, kept whole for checking the layout
    uint8_t fblock, inst;
    uint16_t fkt, target, source;
    uint8_t op;
    uint8_t dataKept;
    uint32_t cmd, id, addrType, word;
    int32_t dataLen;
    uint8_t data[kDataKeep];
    uint16_t rawLen;
    uint8_t rawBytes[kRawKeep];      // from the header on
};

inline void fill(Record* r, const View& v, const Msg& m, int result, bool keepRaw) {
    r->result = (int8_t)result;
    r->verdict = -1;
    r->shift = 0;
    r->dropped = 0;
    r->ccs35 = r->edited = 0;
    r->downKept = r->downPassed = r->upKept = r->upPassed = 0;
    r->turn = -1;
    r->cmd = m.cmd; r->id = m.id; r->addrType = m.addrType; r->word = m.word;
    r->fblock = m.fblock; r->inst = m.inst; r->fkt = m.fkt; r->target = m.target; r->source = m.source; r->op = m.op;
    r->dataLen = m.dataLen;
    r->dataKept = 0;
    if (m.data && m.dataLen > 0) {
        r->dataKept = (uint8_t)(m.dataLen < kDataKeep ? m.dataLen : kDataKeep);
        memcpy(r->data, m.data, r->dataKept);
    }
    r->raw = keepRaw ? 1 : 0;
    r->rawLen = 0;
    if (keepRaw) {
        const int32_t n = v.bound - v.pos;
        r->rawLen = (uint16_t)(n < kRawKeep ? n : kRawKeep);
        memcpy(r->rawBytes, v.buf + v.pos, r->rawLen);
    }
}

}  // namespace dsihook
}  // namespace nbt

#endif
