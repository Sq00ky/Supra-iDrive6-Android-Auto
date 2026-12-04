// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Exercise the existing J29 transport with the measured G30 resource on loopback.
#include "../fake_kombi.hpp"
#include "cluster/j29_client.hpp"
#include "cluster/video/native/presentation.hpp"

int main() {
    using namespace nbt::kombinav;
    using namespace kombi::pip::detail;
    const uint32_t handle = 0x01234567; // fixture's existing handle
    const NativePipResource measured = {800, 480, 0, 1};
    uint8_t descriptor[PipDescriptorBytes];
    encodePipResource(descriptor, handle, measured);
    const uint8_t expected[] = {1, 0x23, 0x45, 0x67, 2, 0, 0, 0, 2, 0, 0, 0, 11,
                                0, 0, 0, 3, 2, 0, 0, 0, 2, 3, 0x20, 1, 0xe0, 0, 1};
    assert(sizeof(expected) == sizeof(descriptor) && !memcmp(descriptor, expected, sizeof(expected)));

    FakeKombi peer;
    peer.cookies(10);
    KombiClient client("127.0.0.1", peer.port());
    Graph graph(handle);
    std::vector<Frame> frames;
    assert(graph.start(7, "", "", -1, frames));
    std::vector<Frame> attach;
    attach.push_back(Frame{2, Bytes(descriptor, descriptor + PipCheckBytes)});
    attach.push_back(Frame{3, Bytes(descriptor, descriptor + PipDescriptorBytes)});
    for (size_t i = 0; i < frames.size(); ++i) {
        if (frames[i].method == 11 && frames[i].body.size() == 71 && frames[i].body[8] == 7) {
            attach.push_back(frames[i]);
            putU32(attach.back().body, 35, PipResourceId);
            break;
        }
    }
    assert(attach.size() == 3);
    assert(client.send(attach) == KombiClient::kOk);
    // A model with the unset reference is the detach observed in native navigation.
    peer.dropAll();
    Frame detach = attach.back();
    putU32(detach.body, 35, 0xffffffffu);
    assert(client.send(std::vector<Frame>(1, detach)) == KombiClient::kOk);
    assert(client.cancel(graph));
    std::vector<Frame> cancel;
    graph.cancel(cancel);
    const std::vector<Seen> sent = peer.seen();
    std::vector<Frame> expected_calls(attach);
    expected_calls.push_back(detach);
    expected_calls.insert(expected_calls.end(), cancel.begin(), cancel.end());
    assert(sent.size() == expected_calls.size());
    assert(sent[3].conn != sent[2].conn);
    for (size_t i = 0; i < sent.size(); ++i) {
        const Frame& f = expected_calls[i];
        assert(sent[i].method == f.method && sent[i].body == f.body);
        assert(methodAllowed(f.method) && get32(&f.body[0]) == handle);
        assert(get16(&sent[i].header[8]) == KombiClient::kClientId);
    }
}
