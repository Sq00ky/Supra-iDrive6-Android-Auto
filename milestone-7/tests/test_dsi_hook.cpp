// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test for rhmiapp/dsi_hook.hpp: reading iDrive's DSI ProcessMessage stream the way libsys_dsi_base's DSIRead and
// HmiMain3D's parser (FUN_02b7adf8) do, and which messages are kept.
#include "../rhmiapp/key_hook.hpp"
#include "../rhmiapp/dsi_hook.hpp"
#include <assert.h>
#include <stdio.h>

using namespace nbt::dsihook;

// A writer that pads exactly like DSIRead reads: round the position up to `align` when it is not aligned.
struct Writer {
    uint8_t buf[256];
    int32_t pos;
    explicit Writer(int32_t start) : pos(start) { memset(buf, 0xAA, sizeof(buf)); }
    void put(const void* p, int32_t n, int32_t align) {
        if (align > 1 && (pos & (align - 1))) pos = (pos + align) & -align;
        memcpy(buf + pos, p, (size_t)n);
        pos += n;
    }
    void u8(uint8_t v) { put(&v, 1, 1); }
    void u16(uint16_t v) { put(&v, 2, 2); }
    void u32(uint32_t v) { put(&v, 4, 4); }
};

static int32_t build(Writer& w, uint32_t cmd, uint32_t id, uint32_t addrType, uint8_t fblock, uint8_t inst, uint16_t fkt,
                     uint8_t op, const uint8_t* data, int32_t n) {
    uint8_t hdr[16];
    memset(hdr, 0, sizeof(hdr));
    memcpy(hdr + 4, &cmd, 4);
    memcpy(hdr + 8, &id, 4);
    w.put(hdr, 16, 1);
    w.u32(0x11223344);            // handle
    w.u32(addrType);
    if (addrType == 1 || addrType == 2) w.u32(0x0000ffff);
    w.u16(0x0100);                // target
    w.u16(0x0161);                // source
    w.u8(fblock);
    w.u8(inst);
    w.u16(fkt);
    w.u8(op);
    w.u32(0);                     // the word after the op type (0 on the bench)
    w.u32((uint32_t)n);           // DSIReadBuffer: length, then the bytes
    w.put(data, n, 1);
    return w.pos;
}

// The turn message that makes iDrive restart its position: the last real one with counter FF and iDrive's own position.
static void testTurnCopy() {
    TurnCopy t(false);
    View out;
    assert(!t.invalid(0x8000, &out));                       // nothing to make it from yet
    const uint8_t c10[7] = { 0x01, 0x1d, 0x41, 0x80, 0x05, 0x1e, 0x00 };
    Writer w(8);                                         // the header does not have to start at 0
    const int32_t end = build(w, 0x200, kIdProcessMessage, 2, 0xE5, 0x01, 0xC10, 0x0C, c10, 7);
    View v = { w.buf, end + 40, 8 };                     // a buffer longer than the message
    Msg m;
    assert(parse(v, &m) == kOk && isC10(m));
    t.keep(v, m);
    memset(w.buf, 0, sizeof(w.buf));                     // the real buffer is gone by then
    assert(t.invalid(0x8001, &out));
    Msg r;
    assert(sane(out, 4096) && out.pos == 8 && parse(out, &r) == kOk && isC10(r));
    const uint8_t want[7] = { 0x01, 0x1d, 0xFF, 0x80, 0x01, 0x1e, 0x00 };
    assert(memcmp(r.data, want, 7) == 0);
    assert(r.handle == m.handle && r.target == m.target && r.source == m.source && r.cmd == m.cmd);
    assert(t.turn(0x8005, &out) && parse(out, &r) == kOk && isC10(r) && memcmp(r.data, c10, 7) == 0);   // the real counter
    // One that does not fit is not kept, and the older one is not used either.
    m.data = w.buf + TurnCopy::kMax - 6;
    View big = { w.buf, 4096, 0 };
    t.keep(big, m);
    assert(!t.invalid(0x8001, &out));
    // Our own hook must not count it as a turn, and knows the position iDrive has.
    nbt::keyhook::Turns turns;
    nbt::keyhook::Inputs in = { true, 1u << nbt::keyhook::kTurn };
    uint16_t pos;
    const uint8_t a[7] = { 1, 0x1d, 1, 0x80, 0x00, 0x1e, 0 }, b[7] = { 1, 0x1d, 2, 0x80, 0x03, 0x1e, 0 };
    turns.decide(a, in, true, &pos); turns.decide(b, in, true, &pos);
    assert(turns.shift() == 3 && turns.idrivePos() == 0x8000);
    turns.decide(want, in, true, &pos);
    assert(turns.shift() == 3 && turns.idrivePos() == 0x8000);
    // iDrive was given the real position: the next turn is passed as it is.
    assert(turns.realPos() == 0x8003);
    turns.caughtUp();
    in.ownMask = 0;
    const uint8_t c[7] = { 1, 0x1d, 3, 0x80, 0x04, 0x1e, 0 };
    turns.decide(c, in, true, &pos);
    assert(turns.shift() == 0 && pos == 0x8004);
}

// The same for the newer controller: push and tilt stay as iDrive knows them.
static void testTurnCopy35() {
    nbt::keyhook::State35 st;
    nbt::keyhook::Inputs in = { true, 1u << nbt::keyhook::kTurn | 1u << nbt::keyhook::kPush };
    nbt::keyhook::Change35 ch;
    uint8_t copy[8];
    const uint8_t a[8] = { 0x10, 0x80, 0x00, 0, 0, 0, 0, 0xff }, b[8] = { 0x11, 0x80, 0x03, 1, 0, 0, 0, 0xff };
    st.knob(a, in, true, copy, &ch);
    st.knob(b, in, true, copy, &ch);
    assert(st.shift() == 3 && st.realPos() == 0x8003 && copy[3] == 0);
    Writer w(0);
    const int32_t end = build(w, 0x200, kIdProcessMessage, 2, 0xE5, 0x03, 0xC46, 0x0C, copy, 8);
    View v = { w.buf, end, 0 }, out;
    Msg m;
    assert(parse(v, &m) == kOk && isC46(m));
    TurnCopy t(true);
    t.keep(v, m);
    assert(t.turn(st.realPos(), &out) && parse(out, &m) == kOk && isC46(m));
    const uint8_t want[8] = { 0x11, 0x80, 0x03, 0, 0, 0, 0, 0xff };
    assert(memcmp(m.data, want, 8) == 0);
    st.caughtUp();
    in.ownMask = 0;
    const uint8_t c[8] = { 0x12, 0x80, 0x04, 0, 0, 0, 0, 0xff };
    st.knob(c, in, true, copy, &ch);
    assert(st.shift() == 0 && memcmp(copy, c, 8) == 0);
}

int main() {
    testTurnCopy();
    testTurnCopy35();
    const uint8_t c20[7] = { 0x01, 0x1d, 0x03, 0x01, 0x00, 0x00, 0x10 };   // MEDIA down (car 2026-12-16)

    // 1. A C20 status at position 0, address type 1: every field where FUN_02b7a558 puts it.
    {
        Writer w(0);
        const int32_t end = build(w, 0x203, kIdProcessMessage, 1, 0xE5, 0x01, 0xC20, 0x0C, c20, 7);
        View v = { w.buf, end, 0 };
        Msg m;
        assert(sane(v, 4096));
        assert(parse(v, &m) == kOk);
        assert(m.cmd == 0x203 && m.handle == 0x11223344 && m.addrType == 1 && m.addr == 0xffff);
        assert(m.target == 0x0100 && m.source == 0x0161);
        assert(m.fblock == 0xE5 && m.inst == 0x01 && m.fkt == 0xC20 && m.op == 0x0C && m.word == 0);
        assert(m.dataLen == 7 && !memcmp(m.data, c20, 7));
        assert(isInput(m) && isC20(m));
        // the u32 length after the u8 op is padded from 37 to 40 (header at 0: 16+4+4+4, then 2+2+1+1+2+1)
        assert(m.data == w.buf + 48);
        // one byte short of the data: refused, not read past the bound
        View s = { w.buf, end - 1, 0 };
        assert(parse(s, &m) == kShort);
        // A length near INT32_MAX must not overflow the check (63110 with UBSan, #561). Refused without data to read.
        const int32_t huge[3] = { 8, 0x7FFFFFF0, 0x7FFFFFFF };
        for (int i = 0; i < 3; ++i) {
            memcpy(w.buf + 44, &huge[i], 4);
            assert(parse(v, &m) == kShort && !m.data);
        }
    }

    // 1b. A C20 exactly as the IDEmu bench logged it (raw from the header, 2026-12-18).
    {
        const uint8_t raw[55] = { 0x00,0x00,0x00,0x00, 0x00,0x02,0x00,0x00, 0x01,0x00,0x00,0x80, 0x06,0x00,0x00,0x00,
                                  0x02,0x00,0x00,0x00, 0x02,0x00,0x00,0x00, 0x00,0x00,0x00,0x00, 0x03,0x20,0x01,0x20,
                                  0xe5,0x01,0x20,0x0c, 0x0c,0x20,0x03,0x15, 0x00,0x00,0x00,0x00, 0x07,0x00,0x00,0x00,
                                  0x01,0x1d,0x03,0x01,0x00,0x00,0x10 };
        View v = { raw, 55, 0 };
        Msg m;
        assert(parse(v, &m) == kOk && m.cmd == 0x200 && m.addrType == 2 && m.target == 0x2003 && m.source == 0x2001);
        assert(isC20(m) && m.word == 0 && m.dataLen == 7 && !memcmp(m.data, c20, 7));
    }

    // 2. Address type 3: no address word, so everything after moves up by 4.
    {
        Writer w(0);
        const int32_t end = build(w, 0x203, kIdProcessMessage, 3, 0xE5, 0x01, 0xC20, 0x0C, c20, 7);
        View v = { w.buf, end, 0 };
        Msg m;
        assert(parse(v, &m) == kOk && m.addr == 0 && m.fkt == 0xC20 && m.data == w.buf + 44);
    }

    // 3. Alignment is of the absolute position, as in DSIRead: a header at 2 pads differently than one at 0.
    {
        Writer w(2);
        const int32_t end = build(w, 0x203, kIdProcessMessage, 1, 0x15, 0x0C, 0xC02, 0x0C, c20, 7);
        View v = { w.buf, end, 2 };
        Msg m;
        assert(parse(v, &m) == kOk && m.fblock == 0x15 && m.inst == 0x0C && m.fkt == 0xC02);
        assert(isInput(m) && !isC20(m));
    }

    // 4. Not a ProcessMessage: replies (0, 0x201, 0x204, 0x205) and other ids are left alone.
    {
        const uint32_t replies[4] = { 0, 0x201, 0x204, 0x205 };
        for (int i = 0; i < 4; ++i) {
            Writer w(0);
            const int32_t end = build(w, replies[i], kIdProcessMessage, 1, 0xE5, 1, 0xC20, 0x0C, c20, 7);
            View v = { w.buf, end, 0 };
            Msg m;
            assert(parse(v, &m) == kNotProcessMessage);
        }
        Writer w(0);
        const int32_t end = build(w, 0x203, 0x80000003, 1, 0xE5, 1, 0xC20, 0x0C, c20, 7);
        View v = { w.buf, end, 0 };
        Msg m;
        assert(parse(v, &m) == kNotProcessMessage);
        View tiny = { w.buf, 10, 0 };
        assert(parse(tiny, &m) == kNoHeader);
    }

    // 5. Other FBlocks are only counted; a zero-length buffer is fine.
    {
        Writer w(0);
        const int32_t end = build(w, 0x203, kIdProcessMessage, 1, 0x40, 0x01, 0xC03, 0x0C, c20, 0);
        View v = { w.buf, end, 0 };
        Msg m;
        assert(parse(v, &m) == kOk && m.dataLen == 0 && !m.data && !isInput(m));
    }

    // 6. sane(): the view itself.
    {
        uint8_t b[4];
        View ok = { b, 4, 0 }, nobuf = { NULL, 4, 0 }, neg = { b, -1, 0 }, past = { b, 4, 5 }, big = { b, 5000, 0 };
        assert(sane(ok, 4096) && !sane(nobuf, 4096) && !sane(neg, 4096) && !sane(past, 4096) && !sane(big, 4096));
    }

    // 7. The record: data and the raw header bytes kept.
    {
        Writer w(0);
        const int32_t end = build(w, 0x203, kIdProcessMessage, 1, 0xE5, 0x01, 0xC20, 0x0C, c20, 7);
        View v = { w.buf, end, 0 };
        Msg m;
        const int res = parse(v, &m);
        Record r;
        fill(&r, v, m, res, true);
        assert(r.result == kOk && r.fkt == 0xC20 && r.dataKept == 7 && !memcmp(r.data, c20, 7));
        assert(end == 55 && r.raw && r.rawLen == end && !memcmp(r.rawBytes, w.buf, (size_t)end));   // never past the bound
        fill(&r, v, m, res, false);
        assert(!r.raw && r.rawLen == 0);
        nbt::keyhook::Ring<4, Record> ring;      // key_hook.hpp's ring with this record type
        uint32_t idx;
        Record* p = ring.claim(&idx);
        *p = r;
        ring.publish(p, idx);
        Record out;
        assert(ring.next(&out) && out.fkt == 0xC20 && !ring.next(&out));
    }

    // 7b. The newer controller's messages: instance 3 and the full length only.
    {
        Msg m;
        memset(&m, 0, sizeof(m));
        m.fblock = 0xE5; m.inst = 3; m.op = 0x0C; m.addrType = 2;
        m.fkt = 0xC46; m.dataLen = 8; assert(isC46(m) && !isKeys35(m) && isControllerStatus(m) && isInput(m));
        m.dataLen = 7; assert(!isC46(m) && !isControllerStatus(m));
        m.fkt = 0xC47; assert(isKeys35(m) && isControllerStatus(m));
        m.fkt = 0xC4F; assert(!isKeys35(m)); m.dataLen = 8; assert(isKeys35(m) && !isC46(m) && isControllerStatus(m));
        m.inst = 5; assert(!isKeys35(m));
        m.inst = 3; m.op = 0x0F; assert(!isKeys35(m) && !isControllerStatus(m));
    }

    printf("test_dsi_hook: all passed\n");
    return 0;
}
