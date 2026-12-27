// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/video/sixwb_hud.hpp"
#include <assert.h>
#include <vector>

using namespace aa_cluster::sixwb;
using namespace nbt::cluster;
static SixwbBusState bus = {1, 0, 0x101, 0, 0, 0};
struct Command {
    unsigned method;
    std::vector<uint8_t> data;
};
static std::vector<Command> commands;
extern "C" bool sixwb_bus_open() { return true; }
extern "C" void sixwb_bus_state(unsigned, SixwbBusState *out) { *out = bus; }
extern "C" bool sixwb_bus_send(unsigned, unsigned gen, unsigned method, const uint8_t *p, unsigned n) {
    assert(gen == bus.generation && bus.host);
    commands.push_back({method, std::vector<uint8_t>(p, p + n)});
    return true;
}
static void image_test(Layout dst) {
    std::vector<uint8_t> pixels(VideoProfile::ContentWidth * VideoProfile::ContentHeight * 4, 255);
    Bitmap b;
    for (unsigned y = 0; y < VideoProfile::ContentHeight; ++y) {
        const unsigned row = ((y + 1) * dst.height - 1) / VideoProfile::ContentHeight;
        for (unsigned x = VideoProfile::PaddingX; x < VideoProfile::PaddingX + VideoProfile::FittedWidth; ++x)
            pixels[4 * (y * VideoProfile::ContentWidth + x)] = row;
    }
    assert(b.encode(pixels.data(), dst));
    assert(256 * b.bytes[0] + b.bytes[1] == dst.width && 256 * b.bytes[2] + b.bytes[3] == dst.height);
    unsigned off = 4;
    for (unsigned y = 0; y < dst.height; ++y) {
        unsigned x = 0;
        while (x < dst.width) {
            assert(off < b.size);
            unsigned code = b.bytes[off++], count = code & 127;
            assert(count && x + count <= dst.width);
            for (unsigned n = 0; n < count; ++n) {
                const uint8_t *color = b.bytes + off + ((code & 128) ? 0 : 4 * n);
                assert(color[0] == 255);
                if (x + n == dst.width / 2)
                    assert(color[1] == y && color[2] == 255 && color[3] == 255);
            }
            x += count;
            off += (code & 128) ? 4 : 4 * count;
        }
    }
    assert(b.size - off < 8);
    unsigned noise = 7;
    for (auto &v : pixels) {
        noise = noise * 1664525u + 1013904223u;
        v = noise >> 24;
    }
    assert(b.encode(pixels.data(), dst) && b.size <= Bitmap::Capacity);
}
static void windows() {
    bus = {2, 0, 0x101, 0, 0, 0, 8};
    SixwbReplies replies = {};
    for (unsigned i = 1; i <= 8; ++i) replies.submit(2, 44, i, 9, 8);
    for (unsigned i = 8; i >= 2; --i) replies.ack(bus, 44, i, false);
    replies.ack(bus, 44, 2, false);
    replies.ack(bus, 45, 1, false);
    replies.ack(bus, 44, 9, false);
    assert(!bus.reply);
    replies.ack(bus, 44, 1, false);
    assert(bus.reply == 1 && bus.segment == 8);
    replies.submit(2, 44, 9, 9, 8);
    ++bus.generation;
    replies.ack(bus, 44, 9, false);
    assert(bus.reply == 1);
    replies.submit(3, 44, 1, 9, 8);
    replies.ack(bus, 44, 1, true);
    assert(bus.reply == 2 && bus.error && bus.window == 1);
}
static void slow_peer(unsigned width, unsigned delay, bool expect_stale) {
    commands.clear();
    bus = {4, 0, 0x101, 0, 0, 0, uint8_t(width)};
    Hud hud;
    assert(hud.open(MapSixwbNbt));
    std::vector<uint8_t> pixels(VideoProfile::ContentWidth * VideoProfile::ContentHeight * 4);
    unsigned seed = 41;
    for (auto& b : pixels) { seed = seed * 1664525u + 1013904223u; b = seed >> 24; }
    hud.changed();
    unsigned now = 0xffffff80u;
    assert(hud.poll(pixels.data(), true, now));
    unsigned count = commands.front().data[8];
    assert(count > 80);
    hud.changed();  // newer pixels while the first bitmap is in flight
    for (unsigned i=0; i<count; i+=width) {
        unsigned upto = i + width < count ? i + width : count;
        assert(commands.size() == upto && commands.back().data[7] == upto);
        bus.handle = 0x2c;
        bus.segment = upto;
        ++bus.reply;
        now += delay;
        assert(hud.poll(pixels.data(), true, now));
    }
    unsigned shown = 0;
    for (const auto& cmd : commands) if (cmd.method == 0xc07) ++shown;
    assert(shown == unsigned(!expect_stale));
    if (shown) {
        assert(hud.poll(pixels.data(), true, now + 6500));
        assert(commands.back().method == 0x204 && !commands.back().data[2]);
    }
    assert(hud.close());
}
int main() {
    windows();
    slow_peer(1, 100, true);
    slow_peer(8, 100, false);
    slow_peer(8, 400, true);
    commands.clear();
    bus = {1, 0, 0x101, 0, 0, 0, 1};
    image_test(layout(MapSixwb));
    image_test(layout(MapSixwbNbt));
    Hud hud;
    std::vector<uint8_t> pixels(VideoProfile::ContentWidth * VideoProfile::ContentHeight * 4);
    assert(hud.open(MapSixwb));
    hud.changed();
    assert(hud.poll(pixels.data(), true, 1));
    assert(commands.size() == 1 && commands[0].method == 0xc05);
    const unsigned count = commands[0].data[8];
    unsigned now = 2;
    bus.reply++;
    bus.handle = 0x13;
    bus.segment = 2;
    hud.poll(pixels.data(), true, now += 20);
    assert(commands.size() == 1);
    for (unsigned i = 1; i <= count; ++i) {
        assert(commands.back().method == 0xc05 && commands.back().data[7] == i);
        bus.reply++;
        bus.segment = i;
        hud.poll(pixels.data(), true, now += 20);
    }
    assert(commands.back().method == 0xc07);
    hud.changed();
    hud.poll(pixels.data(), true, now += 2000);
    assert(commands.back().data[1] == 0x14 && commands.back().data[7] == 1);
    assert(hud.close());
    assert(commands.back().method == 0x204 && commands.back().data[1] == 0x10 && !commands.back().data[2]);
}
