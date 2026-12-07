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

void captureLog(const char* line, void* user) {
    static_cast<std::vector<std::string>*>(user)->push_back(line);
}

class TestPort : public Port {
public:
    Batch batch;
    Status state = kReady;
    uint32_t generation = 1;
    int width = 0, height = 0;
    Status status() const { return state; }
    uint32_t epoch() const { return generation; }
    bool measuredSize(int& w, int& h) const { w = width; h = height; return (w > 0 && h > 0); }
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

void checkHudProjection() {
    using namespace nbt;
    assert(hud6wbMode(k6wbHudAuto, "F30-NBTEvo-0716") == k6wbHudF30);
    assert(hud6wbMode(k6wbHudAuto, "F10-NBTEvo") == k6wbHudF11);
    assert(hud6wbMode(k6wbHudAuto, "F11") == k6wbHudF11);
    assert(hud6wbMode(k6wbHudAuto, "F110") == k6wbHudOff);
    assert(hud6wbMode(k6wbHudF30, "F11") == k6wbHudF30);

    TestPort primary, secondary;
    Display6wb f30(primary, false, readScrollSetting, k6wbHudF30);
    NavView v;
    v.aa_type = 8; v.road = "First Road"; v.aa_unit = 1; v.dist_text = "700";
    primary.width = 221; primary.height = 158;
    assert(f30.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(primary.sent(kSetVisibility, setVisibility(0x35, false)));
    primary.width = 126; primary.height = 77;
    assert(f30.keepUp(v, 1) == ClusterDisplay::kOk);
    assert(!primary.sent(kSetVisibility, setVisibility(0x35, false)));
    assert(primary.polygonsIn(0x1F, 0x20) > 0);
    for (const Call& call : primary.batch.calls) if (call.fkt == kAddPolygon)
        for (size_t i = 6; i < call.payload.size(); i += 4) {
            assert(rdBe16(&call.payload[i]) < 126);
            assert(rdBe16(&call.payload[i+2]) < 77);
        }
    primary.width = 221; primary.height = 158;
    assert(f30.keepUp(v, 1.5) == ClusterDisplay::kOk);
    assert(primary.sent(kSetVisibility, setVisibility(0x35, false)));

    Display6wb f11(primary, false, readScrollSetting, k6wbHudF11, &secondary);
    assert(f11.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(primary.polygonsIn(0x1F, 0x20) > 0 && secondary.polygonsIn(0x1F, 0x20) > 0);
    for (const Call& call : secondary.batch.calls) if (call.fkt == kAddPolygon)
        for (size_t i = 6; i < call.payload.size(); i += 4) {
            assert(rdBe16(&call.payload[i]) >= 88 && rdBe16(&call.payload[i]) <= 144);
            assert(rdBe16(&call.payload[i+2]) >= 12 && rdBe16(&call.payload[i+2]) <= 82);
        }
    v.road.clear();
    assert(f11.stepHeld(v, NULL, 0.1) == ClusterDisplay::kOk);
    assert(primary.sent(kTextareaSetText, setText(0x1A, "")));
    assert(secondary.sent(kTextareaSetText, setText(0x1A, "")));

    secondary.state = kOffline;
    ++secondary.generation;
    secondary.batch.calls.clear();
    v.road = "Second Road"; v.dist_text = "90";
    assert(f11.showManeuver(v, 1, true, false) == ClusterDisplay::kOk);
    assert(primary.sent(kTextareaSetText, setText(0x1A, "Second Road")));
    assert(secondary.batch.calls.empty());
    secondary.state = kReady;
    assert(f11.keepUp(v, 2) == ClusterDisplay::kOk);
    assert(secondary.sent(kTextareaSetText, setText(0x1A, "Second Road")));
    assert(f11.clear(NULL));
    assert(secondary.sent(kSetVisibility, setVisibility(0x17, false)));
}

void checkHudInstances() {
    nbt::hudterm::Core cluster(Display6wb::config(nbt::k6wbHudF30));
    nbt::hudterm::Core projection(Display6wb::config(nbt::k6wbHudF11, true));
    const uint16_t host = 0x0102, self = 0x2077;
    cluster.setLink(true, self, 0); cluster.setHost(host, 0);
    projection.setLink(true, self, 0); projection.setHost(host, 0);
    nbt::most::Msg sent;
    assert(cluster.next(0, sent) && sent.inst == 0 && sent.fkt == kGetSize);
    assert(projection.next(0, sent) && sent.inst == 2 && sent.fkt == kGetSize);
    const uint8_t size[] = {0, 0x1F, 0, 221, 0, 90};
    nbt::most::View ack = {};
    ack.src = host; ack.dst = self; ack.fblock = kFBlock; ack.inst = 2;
    ack.fkt = kGetSize; ack.op = nbt::most::kOpResultAck; ack.data = size; ack.len = sizeof(size);
    cluster.onMessage(ack, 1); projection.onMessage(ack, 1);
    int w, h;
    assert(!cluster.measuredSize(w, h));
    assert(projection.measuredSize(w, h) && w == 221 && h == 90);
    ack.inst = 0;
    cluster.onMessage(ack, 2);
    assert(cluster.measuredSize(w, h) && cluster.stats().answers == 1);
    ack.fkt = kGuidanceMovedFkt;
    cluster.guidanceMoved(ack);
    assert(cluster.next(3, sent) && sent.inst == 0 && sent.fkt == kGetSize);
    assert(!projection.measuring());
}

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
    std::vector<std::string> logs;
    nbt::kombinav::Core core(display, settings, captureLog, &logs);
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
    const std::string first = utf8Prefix(road, 32);
    assert(port.sent(kTextareaSetText, setText(0x1A, first.c_str())));
    assert(logs.size() == 2 && logs[0].find(road) != std::string::npos);
    assert(logs[1].find("6WB street set field=0x1A") == 0);
    tick(1.25);
    assert(port.batch.calls.empty());
    const Bytes position = curPos(400, "400", 1, 15);
    assert(messages.store(0x8007, &position[0], position.size()));
    tick(1.5);
    const size_t second = utf8Prefix(road, 1).size();
    assert(port.sent(kTextareaSetText, setText(0x1A, utf8Prefix(road.substr(second), 32).c_str())));
    assert(port.sent(kTextareaSetText, setText(0x1B, "400")));
    assert(messages.store(0x8006, &step[0], step.size()));
    const size_t logCount = logs.size();
    tick(2);
    const size_t third = utf8Prefix(road, 2).size();
    assert(port.sent(kTextareaSetText, setText(0x1A, utf8Prefix(road.substr(third), 32).c_str())));
    assert(port.batch.calls.size() == 1);
    assert(logs.size() == logCount);

    scrollSetting = false;
    tick(3);
    assert(port.sent(kTextareaSetText, setText(0x1A, first.c_str())));
    tick(3.75);
    assert(port.batch.calls.empty());
    scrollSetting = true;
    tick(4);
    assert(port.batch.calls.empty());
    tick(5.5);
    assert(port.sent(kTextareaSetText, setText(0x1A, utf8Prefix(road.substr(second), 32).c_str())));

    const Bytes unnamed = navState(8, "");
    assert(messages.store(0x8006, &unnamed[0], unnamed.size()));
    tick(5.75);
    assert(port.sent(kTextareaSetText, setText(0x1A, "")));
    assert(port.sent(kSetVisibility, setVisibility(0x1A, false)));
    assert(port.sent(kTextareaSetText, setText(0x1B, "")));
    assert(logs.size() == logCount + 2);
    assert(logs.back().find("6WB street clear field=0x1A step_seq=2 pos_seq=1 step_pos_seq=1 type=8") == 0);
    assert(logs.back().find("stage=waiting_pos epoch=1 result=queued terminal=82/00") != std::string::npos);
    assert(logs.back().find("previous=\"" + road + "\" road=\"\" window=\"\"") != std::string::npos);
    tick(6.5);
    assert(port.batch.calls.empty());
    assert(logs.size() == logCount + 2);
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
    nbt::TextWindow window(32, 1.5, 0.5);
    const std::string fits(32, 'A');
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
    checkHudProjection();
    checkHudInstances();
    checkArtwork();
    puts("test_6wb OK");
}
