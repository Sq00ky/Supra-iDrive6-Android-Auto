// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Exercise the real guidance worker and settings with video support compiled in.
#include "cluster/nav_core.hpp"
#include "cluster/video/guidance_owner.hpp"
#include "cluster/video_settings.hpp"
#include "kombi_nav_test_util.hpp"
#include "fake_kombi.hpp"
#include <stdio.h>
#include <stdlib.h>

using namespace aa_cluster;
using nbt::kombinav::KombiNav;
using namespace kntest;

// Isolate the navigation worker from the independent media-card worker.
extern "C" void idriver_cluster_card_guidance(bool) {}
extern "C" void idriver_cluster_card_oem(bool) {}

static void sendNav(KombiNav& nav, unsigned id, const Bytes& packet) {
    KombiNav::navStatusCallback(id, packet.data(), packet.size(), &nav);
}

template <class Predicate> static void eventually(Predicate done) {
    double deadline = fakeKombiMonoS() + 5.0;
    while (!done() && fakeKombiMonoS() < deadline) usleep(10000);
    assert(done());
}

int main() {
    char dir[] = "/tmp/aa-guidance-XXXXXX";
    assert(mkdtemp(dir));
    std::string base(dir), map = base+"/map", flag = base+"/nav", shown = base+"/shown";
    setenv("NBT_CLUSTER_SETTING", map.c_str(), 1);
    setenv("NBT_CLUSTER", "j29", 1);
    setenv("NBT_KOMBI_NAV_YIELD", "0", 1);
    setenv("NBT_KOMBI_NAV_APPROACH_MI", "0", 1);
    GuidanceOwner& owner = guidance_owner();
    unsigned combinations = 0;
    for (MapProfile p : {MapOff, MapAutomatic, MapJ29, MapG30, MapRollsHud, MapSixwb, MapSixwbNbt}) {
        assert(setting_write(p));
        for (unsigned flags = 0; flags < 8; ++flags) {
            setenv("NBT_KOMBI_NAV", flags & 1 ? "1" : "0", 1);
            setenv("NBT_KOMBI_MEDIA", flags & 2 ? "1" : "0", 1);
            setenv("NBT_KOMBI_CLOCK", flags & 4 ? "1" : "0", 1);
            for (unsigned phase = 0; phase < 3; ++phase) {
                if (phase == 1) owner.claim(); else owner.release();
                assert(KombiNav::settingOn() == (phase != 1 && (flags & 1)));
                assert(KombiNav::mediaSettingOn() == (phase != 1 && (flags & 2)));
                assert(KombiNav::clockSettingOn() == (phase != 1 && (flags & 4)));
                assert(map_setting() == p);
                ++combinations;
            }
        }
    }

    FakeKombi peer;
    char port[16];
    snprintf(port, sizeof(port), "%u", unsigned(peer.port()));
    setenv("NBT_KOMBI_NAV_HOST", "127.0.0.1", 1);
    setenv("NBT_KOMBI_NAV_PORT", port, 1);
    unsetenv("NBT_KOMBI_NAV");
    setenv("NBT_KOMBI_MEDIA", "0", 1);
    setenv("NBT_KOMBI_CLOCK", "0", 1);
    KombiNav::kFlagFile = flag.c_str();
    KombiNav::kManualFile = "/nonexistent/kombi-nav";
    KombiNav::kShownFile = shown.c_str();
    assert(setting_write(MapJ29));
    FILE* f = fopen(flag.c_str(), "w"); assert(f); fclose(f);
    KombiNav nav;
    nav.start();
    sendNav(nav, 0x8003, status(1));
    sendNav(nav, 0x8006, navState(7, "Oak"));
    sendNav(nav, 0x8007, curPos(180, "180", 1));
    // With no player, the saved profile alone cannot block the fallback.
    eventually([&]{ return peer.count() == 97 && !access(shown.c_str(), F_OK); });
    owner.claim();
    eventually([&]{ return peer.count() == 103 && access(shown.c_str(), F_OK) && owner.turn() == 6; });
    sendNav(nav, 0x8006, navState(8, "Lake"));
    eventually([&]{ return owner.turn() == 0; }); // don't reuse the last turn's position
    sendNav(nav, 0x8007, curPos(90, "90", 1));
    eventually([&]{ return owner.turn() == 7; });
    assert(setting_write(MapG30));
    eventually([&]{ return owner.turn() == 0; });
    assert(setting_write(MapJ29));
    eventually([&]{ return owner.turn() == 7; });
    assert(unlink(flag.c_str()) == 0);
    eventually([&]{ return owner.turn() == 0; });
    f = fopen(flag.c_str(), "w"); assert(f); fclose(f);
    eventually([&]{ return owner.turn() == 7; });
    sendNav(nav, 0x8003, status(2));
    eventually([&]{ return owner.turn() == 0; });
    assert(peer.count() == 103); // no second vector writer
    nav.onSessionEnded();
    owner.release();
    nav.stop();
    unlink(shown.c_str()); unlink(flag.c_str()); unlink(map.c_str()); rmdir(dir);
    printf("test_map_guidance OK (%u setting/ownership cases plus live route)\n", combinations);
}
