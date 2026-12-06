// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Test independent street and distance updates. / Проверка независимого обновления улицы и расстояния.
#include "cluster/6wb_display.hpp"
#include "cluster/nav_core.hpp"
#include "kombi_nav_test_util.hpp"
#include <cassert>

using namespace nbt::kombinav;
using namespace nbt::hudterm;

namespace {
bool scrollSetting = true;
bool readScrollSetting() { return scrollSetting; }

class TestPort : public Port {
public:
    Batch batch;
    Status status() const { return kReady; }
    uint32_t epoch() const { return 1; }
    bool waiting(int) const { return false; }
    bool waitIdle(uint32_t) { return true; }
    void reset() {}
    SubmitResult submit(const Batch& next) {
        const Config config = Display6wb::config();
        assert(next.calls.size() <= config.maxBatch);
        for (size_t i = 0; i < next.calls.size(); ++i) assert(callOk(next.calls[i], config.handles));
        batch = next;
        return kQueued;
    }
    bool sent(uint16_t method, const std::vector<uint8_t>& payload) const {
        for (size_t i = 0; i < batch.calls.size(); ++i)
            if (batch.calls[i].fkt == method && batch.calls[i].payload == payload) return true;
        return false;
    }
    size_t polygonsIn(uint16_t first, uint16_t last) const {
        size_t count = 0;
        for (size_t i = 0; i < batch.calls.size(); ++i) {
            const Call& call = batch.calls[i];
            if (call.fkt == kAddPolygon && call.handle() >= first && call.handle() <= last) ++count;
        }
        return count;
    }
};

void checkTransition(Approach approach) {
    using namespace kntest;
    TestPort port;
    Display6wb display(port, false);
    Settings settings;
    settings.approach = approach;
    settings.hud_bar = true;
    nbt::kombinav::Core core(display, settings);
    NavMessages messages;
    NavView view;
    const auto feed = [&](uint16_t id, const Bytes& packet, double now) {
        assert(messages.store(id, &packet[0], packet.size()));
        assert(viewFromMessages(messages, view));
        port.batch.calls.clear();
        core.step(&view, now);
    };

    feed(0x8006, navState(7, "First Road"), 0);
    assert(core.shown());
    assert(port.sent(kTextareaSetText, setText(0x1B, "")));
    feed(0x8007, curPos(10, "10", 1, 1), 0.1);
    assert(port.sent(kTextareaSetText, setText(0x1B, "10")));
    feed(0x8006, navStateLanes(7, "First Road", std::vector<TLane>(1, lane(1, true))), 0.15);
    assert(!port.sent(kTextareaSetText, setText(0x1B, "")));
    feed(0x8007, curPos(0, "0", 1, 0), 0.2);
    assert(port.sent(kTextareaSetText, setText(0x1B, "0")));
    assert(!port.sent(kTextareaSetText, setText(0x1A, "")));

    feed(0x8006, navState(8, ""), 0.3);
    assert(port.sent(kTextareaSetText, setText(0x1A, "")));
    assert(port.sent(kSetVisibility, setVisibility(0x1A, false)));
    assert(port.sent(kTextareaSetText, setText(0x1B, "")));
    assert(port.sent(kSetVisibility, setVisibility(0x35, false)));
    feed(0x8007, curPos(140, "140", 1, 15), 0.4);
    assert(port.sent(kTextareaSetText, setText(0x1B, "140")));

    feed(0x8006, navState(7, "Common Road"), 0.5);
    feed(0x8007, curPos(130, "130", 1, 14), 0.6);
    assert(core.current().road == "Common Road");
    feed(0x8006, navState(8, "Common Road"), 0.7);
    assert(!port.sent(kTextareaSetText, setText(0x1A, "")));
    assert(!port.sent(kSetVisibility, setVisibility(0x1A, false)));
    assert(port.sent(kTextareaSetText, setText(0x1B, "")));
    feed(0x8007, curPos(120, "", 1, 13), 0.8);
    assert(port.sent(kTextareaSetText, setText(0x1B, "100")));
}

void checkStreetScroll() {
    using namespace kntest;
    TestPort port;
    Display6wb display(port, false, readScrollSetting);
    Settings settings;
    nbt::kombinav::Core core(display, settings);
    NavMessages messages;
    const auto tick = [&](double now) {
        NavView view;
        assert(viewFromMessages(messages, view));
        port.batch.calls.clear();
        core.step(&view, now);
    };
    const std::string road = "Большая Краснопресненская набережная";
    const Bytes step = navState(7, road);
    assert(messages.store(0x8006, &step[0], step.size()));
    tick(0);
    const std::string first = utf8Prefix(road, 24);
    assert(port.sent(kTextareaSetText, setText(0x1A, first.c_str())));
    tick(1.25);
    assert(port.batch.calls.empty());
    const Bytes position = curPos(400, "400", 1, 15);
    assert(messages.store(0x8007, &position[0], position.size()));
    tick(1.5);
    const size_t second = utf8Prefix(road, 1).size();
    assert(port.sent(kTextareaSetText, setText(0x1A, utf8Prefix(road.substr(second), 24).c_str())));
    assert(port.sent(kTextareaSetText, setText(0x1B, "400")));
    assert(messages.store(0x8006, &step[0], step.size()));
    tick(2);
    const size_t third = utf8Prefix(road, 2).size();
    assert(port.sent(kTextareaSetText, setText(0x1A, utf8Prefix(road.substr(third), 24).c_str())));
    assert(port.batch.calls.size() == 1);

    scrollSetting = false;
    tick(3);
    assert(port.sent(kTextareaSetText, setText(0x1A, first.c_str())));
    tick(3.75);
    assert(port.batch.calls.empty());
    scrollSetting = true;
    tick(4);
    assert(port.batch.calls.empty());
    tick(5.5);
    assert(port.sent(kTextareaSetText, setText(0x1A, utf8Prefix(road.substr(second), 24).c_str())));

    const Bytes unnamed = navState(8, "");
    assert(messages.store(0x8006, &unnamed[0], unnamed.size()));
    tick(5.75);
    assert(port.sent(kTextareaSetText, setText(0x1A, "")));
    assert(port.sent(kSetVisibility, setVisibility(0x1A, false)));
    assert(port.sent(kTextareaSetText, setText(0x1B, "")));
    tick(6.5);
    assert(port.batch.calls.empty());
    assert(messages.store(0x8007, &position[0], position.size()));
    tick(6.75);
    assert(port.sent(kTextareaSetText, setText(0x1B, "400")));
    assert(!port.sent(kSetVisibility, setVisibility(0x1A, true)));

    const std::string fullRoad(260, 'A');
    const Bytes longStep = navState(8, fullRoad);
    assert(messages.store(0x8006, &longStep[0], longStep.size()));
    tick(7);
    assert(messages.store(0x8007, &position[0], position.size()));
    tick(7.25);
    assert(core.current().road == fullRoad.substr(0, 255));
    const Bytes nextStep = navState(8, fullRoad.substr(0, 50) + "B");
    assert(messages.store(0x8006, &nextStep[0], nextStep.size()));
    tick(7.5);
    assert(port.sent(kTextareaSetText, setText(0x1B, "")));
}

void checkTextWindow() {
    nbt::TextWindow window(24, 1.5, 0.5);
    const std::string fits(24, 'A');
    assert(window.view(fits, true, 0) == fits);
    assert(window.view(fits, true, 3) == fits);
    const std::string longText = fits + "BC";
    assert(window.view(longText, true, 4) == fits);
    assert(window.view(longText, true, 5.5) == fits.substr(1) + "B");
    assert(window.view(longText, true, 6) == fits.substr(2) + "BC");
    assert(window.view(longText, true, 7.25) == fits.substr(2) + "BC");
    assert(window.view(longText, true, 7.5) == fits);

    nbt::TextWindow unicode(3, 1.5, 0.5);
    const std::string supplementary = "\xF0\x9F\x93\x8D";
    const std::string mixed = "AB" + supplementary + "C";
    assert(unicode.view(mixed, true, 0) == "AB");
    assert(unicode.view(mixed, true, 1.5) == "B" + supplementary);
    assert(unicode.view(mixed, true, 2.0) == supplementary + "C");
}

// The distance redraws the main picture, and perspective lanes can share its batch.
// Расстояние переключает вид манёвра, перспективные полосы помещаются в тот же пакет.
void checkArtwork() {
    TestPort port;
    Display6wb display(port, false);
    NavView view;
    view.aa_type = 7;
    view.has_step_m = true;
    view.aa_unit = 1;
    view.step_m = 700;
    assert(display.showManeuver(view, 0, true, true) == ClusterDisplay::kOk);
    size_t farCount = port.polygonsIn(0x1F, 0x20);
    assert(farCount > 0);

    view.step_m = 100;
    assert(display.updateDistance(view, 1) == ClusterDisplay::kOk);
    const size_t nearCount = port.polygonsIn(0x1F, 0x20);
    assert(nearCount > 0 && farCount != nearCount);
    assert(port.sent(kSetFillColor, setFillColor(0x20, 3)));
    assert(port.sent(kSetFillColor, setFillColor(0x20, 4)));

    view.aa_type = 34;
    view.has_exit_angle = view.has_exit_number = true;
    view.exit_angle = 315;
    view.exit_number = 22;
    view.lanes.assign(8, AaLane());
    for (size_t lane = 0; lane < view.lanes.size(); ++lane)
        for (int shape = 1; shape <= 8; ++shape)
            view.lanes[lane].push_back(LaneDirection(shape, lane == 3));
    assert(display.showManeuver(view, 2, true, false) == ClusterDisplay::kOk);
    assert(port.polygonsIn(0x23, 0x24) == 1 + 2 + 7 * 3 + 64);
    view.exit_number = 33;
    assert(display.keepUp(view, 3) == ClusterDisplay::kOk);
    assert(port.polygonsIn(0x1F, 0x20) > 0);
    assert(port.polygonsIn(0x23, 0x24) == 0);
}
}

int main() {
    checkTransition(kApproachOff);
    checkTransition(kApproachTime);
    checkTransition(kApproachIdrive);
    checkStreetScroll();
    checkTextWindow();
    checkArtwork();
    puts("test_6wb OK");
}
