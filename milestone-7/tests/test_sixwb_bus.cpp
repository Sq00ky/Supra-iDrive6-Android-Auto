// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/video/sixwb_bus.hpp"
#include "most_fixture.hpp"
#include <stdio.h>
using namespace nbt::most;

static void reply(unsigned segment, bool refused = false) {
    Msg m = {};
    m.dst = 0x205d; m.src = 0x101; m.fblock = 0x82;
    m.inst = 2; m.fkt = 0xc05; m.varTag = 2;
    m.opType = refused ? kOpErrorAck : kOpResultAck;
    uint8_t bytes[] = {0, 0x2c, 0, uint8_t(segment)};
    m.data.assign(bytes, bytes + sizeof(bytes));
    std::vector<uint8_t> body = buildMessage(m);
    fake_dsi::data(kInfoMessage, body.data(), body.size());
}
static View sent() {
    const fake_dsi::Call& r = fake_dsi::calls.back();
    View m = {};
    assert(r.id == kReqProcessMessage && parseView(&r.payload[4], r.payload.size()-4, m));
    return m;
}
int main() {
    unsetenv("NBT_KOMBI_MOST_SERIAL");
    assert(sixwb_bus_open());
    fake_dsi::attach();
    most_fixture::registered();
    std::vector<uint8_t> reg;
    putLe32(reg, 1); putLe16(reg, 0x101); putLe16(reg, registryKey(0x82, 2));
    fake_dsi::data(kAttrRegistry, reg.data(), reg.size());
    SixwbBusState s = {};
    sixwb_bus_state(0, &s);
    assert(s.window == 8);
    sixwb_bus_state(2, &s);
    assert(s.host == 0x101 && s.window == 8);
    uint8_t data[] = {0, 0x2c, 0, 0, 0, 0, 0x81, 1, 9, 0, 7};
    for (unsigned i=1; i<=8; ++i) {
        data[7] = i;
        assert(sixwb_bus_send(2, s.generation, 0xc05, data, sizeof(data)));
        assert(sent().txType == 4 && sent().op == (i==8 ? kOpStatus : kOpStartResultAck));
    }
    assert(!sent().len && sent().varVal == 0x100);
    for (unsigned i=8; i>1; --i) reply(i);
    reply(2);
    sixwb_bus_state(2, &s);
    assert(!s.reply);
    reply(1);
    sixwb_bus_state(2, &s);
    assert(s.reply == 1 && s.segment == 8);
    data[7] = 9;
    assert(sixwb_bus_send(2, s.generation, 0xc05, data, sizeof(data)));
    reply(9,true);
    sixwb_bus_state(2, &s);
    assert(s.reply == 2 && s.error && s.window == 1);
    SixwbBusState classic = {};
    sixwb_bus_state(0, &classic);
    assert(classic.window == 8);  // one terminal's fallback does not affect the other
    data[7] = 1;
    assert(sixwb_bus_send(2, s.generation, 0xc05, data, sizeof(data)));
    assert(sent().txType == 0);
    puts("6WB bitmap transport OK");
}
