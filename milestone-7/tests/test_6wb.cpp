// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Test independent street and distance updates. / Проверка независимого обновления улицы и расстояния.
#include "cluster/6wb/6wb_display.hpp"
#include "cluster/6wb/6wb_road_shield.hpp"
#include "cluster/6wb/6wb_shield_bitmap.hpp"
#include "cluster/6wb/6wb_street.hpp"
#include "cluster/nav_core.hpp"
#include "kombi_nav_test_util.hpp"
#include <cassert>
#include "cluster/6wb/6wb_then.hpp"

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
    int followingBatches = 0;
    Status state = kReady;
    uint32_t generation = 1;
    uint32_t failures = 0;
    uint32_t refusals = 0;
    uint16_t refusedHandle = 0;
    int width = 0, height = 0;
    Status status() const { return state; }
    uint32_t epoch() const { return generation; }
    uint32_t bitmapFailures() const { return failures; }
    uint32_t textRefusals(uint16_t* lastHandle) const {
        if (lastHandle) *lastHandle = refusedHandle;
        return refusals;
    }
    bool measuredSize(int& w, int& h) const { w = width; h = height; return (w > 0 && h > 0); }
    bool waiting(int) const { return false; }
    bool waitIdle(uint32_t) { return true; }
    void reset() {}
    SubmitResult submit(const Batch& next) {
        const Config config = Display6wb::config();
        assert(next.calls.size() <= config.maxBatch);
        for (size_t i = 0; i < next.calls.size(); ++i) assert(callOk(next.calls[i], config.handles));
        if (next.slot == kSlotThen) ++followingBatches;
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
    std::vector<uint8_t> streetWrite() const {
        for (const Call& call : batch.calls)
            if (call.fkt == kTextareaSetText && call.handle() == 0x1A) return call.payload;
        return std::vector<uint8_t>();
    }
    std::string streetText() const {
        const std::vector<uint8_t> p = streetWrite();
        std::string s;
        for (size_t i = 3; i + 1 < p.size(); i += 2) {
            uint32_t cp = (uint32_t)((p[i] << 8) | p[i + 1]);
            if (!cp) break;
            if (cp < 0x80) s += (char)cp;
            else if (cp < 0x800) {
                s += (char)(0xC0 | (cp >> 6));
                s += (char)(0x80 | (cp & 0x3F));
            } else {
                s += (char)(0xE0 | (cp >> 12));
                s += (char)(0x80 | ((cp >> 6) & 0x3F));
                s += (char)(0x80 | (cp & 0x3F));
            }
        }
        while (!s.empty() && s[s.size() - 1] == ' ') s.resize(s.size() - 1);
        return s;
    }
    bool drewShield() const {
        for (const Call& call : batch.calls)
            if (call.fkt == kAddBitmap && (call.handle() == wb::ShieldA || call.handle() == wb::ShieldB)) return true;
        return false;
    }
    bool hidShield() const {
        return sent(kSetVisibility, setVisibility(wb::ShieldA, false)) &&
               sent(kSetVisibility, setVisibility(wb::ShieldB, false));
    }
};

void checkLatinClusterText() {
    const std::string polish = "\xc4\x85\xc4\x99\xc3\xb3\xc5\xba\xc5\xbc\xc4\x87\xc5\x84";  // ???????
    TestPort p;
    Display6wb d(p, false, readScrollSetting);
    std::vector<std::string> logs;
    d.setLog(captureLog, &logs);
    NavView v;
    v.aa_type = 8;
    v.road = polish;
    assert(d.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(p.streetText() == polish);
    assert(wb::nativeStreetAdvance(0x0105, 1) == 11 && wb::nativeStreetAdvance(0x0104, 1) == 14);

    // A cluster that refuses the non-ASCII text gets the plain Latin letters instead.
    p.refusals = 1;
    p.refusedHandle = 0x1A;
    assert(d.keepUp(v, 0.5) == ClusterDisplay::kOk);
    assert(p.streetText() == "aeozzcn");
    bool loggedFallback = false;
    for (size_t i = 0; i < logs.size(); ++i)
        if (logs[i].find("Latin letters only from now on") != std::string::npos) loggedFallback = true;
    assert(loggedFallback);

    TestPort p2;
    Display6wb d2(p2, false, readScrollSetting);
    NavView v2;
    v2.aa_type = 8;
    const std::string german = "\xc3\x9c" "berm\xc3\xa4" "\xc3\x9f" "ig gro\xc3\x9f";
    v2.road = german;
    assert(d2.showManeuver(v2, 0, true, true) == ClusterDisplay::kOk);
    assert(p2.streetText() == german);
    const std::string spanish = "Espa\xc3\xb1" "a ping\xc3\xbc" "ino";
    v2.road = spanish;
    assert(d2.keepUp(v2, 0.5) == ClusterDisplay::kOk);
    assert(p2.streetText() == spanish);
    assert(wb::nativeStreetAdvance(0x00DC, 1) == 14 && wb::nativeStreetAdvance(0x00FC, 1) == 11);
    assert(wb::nativeStreetAdvance(0x00DF, 1) == 11 && wb::nativeStreetAdvance(0x00C4, 1) == 14);
    assert(wb::nativeStreetAdvance(0x00D1, 1) == 14 && wb::nativeStreetAdvance(0x00F1, 1) == 11);
}

void checkFollowingManeuver() {
    TestPort port;
    Display6wb display(port, false);
    NavMessages navigation;
    NavView view;
    auto read = [&](const kntest::Bytes& body) {
        assert(navigation.store(0x8006, body.data(), body.size()));
        assert(viewFromMessages(navigation, view));
    };
    read(kntest::navState(8, "Road"));
    assert(display.keepUp(view, 1) == ClusterDisplay::kOk);
    assert(port.polygonsIn(wb::ThenA, wb::ThenB) == 0);

    read(kntest::navState(8, "Road", -1, {{7, "Next"}, {11, "Later"}}));
    assert(view.aa_type == 8 && view.following.type == 7);
    assert(display.keepUp(view, 1) == ClusterDisplay::kOk);
    assert(port.polygonsIn(wb::ThenA, wb::ThenA) > 0);
    const auto position = kntest::curPos(250, "250", 1);
    assert(navigation.store(0x8007, position.data(), position.size()));
    assert(viewFromMessages(navigation, view) && view.following.type == 7);
    assert(display.keepUp(view, 1) == ClusterDisplay::kOk);
    assert(port.followingBatches == 1);
    assert(port.sent(kTextareaSetText, setText(0x1B, "250")));

    read(kntest::navState(8, "Road", -1, {{9, "Next"}}));
    assert(display.keepUp(view, 1) == ClusterDisplay::kOk);
    assert(port.polygonsIn(wb::ThenB, wb::ThenB) > 0);
    assert(port.sent(kSetVisibility, setVisibility(wb::ThenA, false)));

    read(kntest::navState(8, "Road"));
    assert(display.keepUp(view, 1) == ClusterDisplay::kOk);
    assert(port.sent(kSetVisibility, setVisibility(wb::ThenA, false)));
    assert(port.sent(kSetVisibility, setVisibility(wb::ThenB, false)));
    assert(port.followingBatches == 3);

    read(kntest::navState(8, "Road", -1, {{7, "Next"}}));
    assert(display.keepUp(view, 2) == ClusterDisplay::kOk);
    assert(display.clear(NULL));
    assert(port.sent(kSetVisibility, setVisibility(wb::ThenA, false)));
    assert(port.sent(kSetVisibility, setVisibility(wb::ThenB, false)));
    assert(!Display6wb::config(nbt::k6wbHudF11, true).handles.has(wb::ThenA));
}

void checkHudProjection() {
    using namespace nbt;
    assert(hud6wbMode(k6wbHudAuto, "F30-NBTEvo-0716") == k6wbHudF30);
    assert(hud6wbMode(k6wbHudAuto, "F31") == k6wbHudF30);
    assert(hud6wbMode(k6wbHudAuto, "F10-NBTEvo") == k6wbHudF11);
    assert(hud6wbMode(k6wbHudAuto, "F11") == k6wbHudF11);
    assert(hud6wbMode(k6wbHudAuto, "F110") == k6wbHudOff);
    assert(hud6wbMode(k6wbHudF30, "F11") == k6wbHudF30);

    TestPort primary, secondary;
    Display6wb f30(primary, false, readScrollSetting, k6wbHudF30);
    NavView v;
    v.aa_type = 8; v.road = "М-11 First Road"; v.aa_unit = 1; v.dist_text = "700";
    primary.width = 221; primary.height = 158;
    assert(f30.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(primary.sent(kSetVisibility, setVisibility(0x35, false)));
    assert(primary.drewShield());
    assert(primary.streetWrite() == setText(0x1A, "First Road            "));
    assert(primary.sent(kSetVisibility, setVisibility(0x1A, true)));
    primary.width = 126; primary.height = 77;
    assert(f30.keepUp(v, 1) == ClusterDisplay::kOk);
    assert(!primary.sent(kSetVisibility, setVisibility(0x35, false)));
    assert(!primary.drewShield());
    assert(primary.streetWrite() == setText(0x1A, v.road.c_str()));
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
    assert(primary.hidShield());
    assert(primary.streetWrite() == setText(0x1A, ""));
    assert(secondary.sent(kTextareaSetText, setText(0x1A, "")));

    secondary.state = kOffline;
    ++secondary.generation;
    secondary.batch.calls.clear();
    v.road = "Second Road"; v.dist_text = "90";
    assert(f11.showManeuver(v, 1, true, false) == ClusterDisplay::kOk);
    assert(!primary.drewShield() && !primary.streetWrite().empty());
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
    assert(port.streetWrite() == setText(0x1A, ""));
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
    port.batch.calls.clear();
    core.yieldToFactory();
    assert(!core.shown() && !display.sentAny() && port.batch.calls.empty());
    feed(0x8006, navState(7, "Return Road"), 1);
    const bool drewOnStep = port.polygonsIn(0x1F, 0x20) > 0;
    feed(0x8007, curPos(50, "50", 1, 5), 1.1);
    assert(core.shown() && (drewOnStep || port.polygonsIn(0x1F, 0x20) > 0));
    assert(core.current().road == "Return Road");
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
    const std::vector<uint8_t> first = port.streetWrite();
    assert(!first.empty() && !port.drewShield());
    assert(logs.size() == 2 && logs[0].find(road) != std::string::npos);
    assert(logs[1].find("6WB street set field=0x1A") == 0);
    tick(1.25);
    assert(port.batch.calls.empty());
    const Bytes position = curPos(400, "400", 1, 15);
    assert(messages.store(0x8007, &position[0], position.size()));
    tick(1.5);
    const std::vector<uint8_t> second = port.streetWrite();
    assert(!second.empty() && second != first && !port.drewShield());
    assert(port.sent(kTextareaSetText, setText(0x1B, "400")));
    assert(messages.store(0x8006, &step[0], step.size()));
    const size_t logCount = logs.size();
    tick(2);
    assert(!port.streetWrite().empty() && port.streetWrite() != second);
    assert(!port.sent(kTextareaSetText, setText(0x1B, "400")));
    assert(logs.size() == logCount);

    scrollSetting = false;
    tick(3);
    assert(port.streetWrite() == first);
    tick(3.75);
    assert(port.batch.calls.empty());
    scrollSetting = true;
    tick(4);
    assert(port.batch.calls.empty());
    tick(5.5);
    assert(port.streetWrite() == second);

    const Bytes unnamed = navState(8, "");
    assert(messages.store(0x8006, &unnamed[0], unnamed.size()));
    tick(5.75);
    assert(port.streetWrite() == setText(0x1A, ""));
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

void checkStreetLayout() {
    nbt::TextWindow window(wb::NativeStreetWidth, 1.5, 0.5, wb::nativeStreetAdvance);
    size_t width = 0;
    const std::string narrow(33, 'i');
    const std::string clipped = window.view(narrow, false, 0, &width);
    assert(clipped.size() == kMaxTextChars && width == wb::NativeStreetWidth);
    assert(wb::nativeStreetPadding(width, false) == 0);
    assert(wb::nativeStreetPadding(0, true) == 0);
    assert(wb::nativeStreetPadding(48, false) == 12);
    assert(wb::nativeStreetPadding(48, true) == 22);
    window.setWidth(wb::nativeStreetLimit(true));
    assert(window.view(narrow, false, 1, &width).size() == 30 && width == 180);

    const std::string road = "М-11 Нева";
    const nbt::signs::Shield shield = wb::streetShield(road, "RU");
    assert(shield.label == "М-11" && wb::streetWithoutShield(road, shield) == "Нева");
    const std::string namedFirst = "Нева (М-11)";
    assert(wb::streetWithoutShield(namedFirst, wb::streetShield(namedFirst, "RU")) == "Нева");
    const Raster image = wb::paintShield(shield);
    Batch imageBatch;
    assert(wb::drawRoadShield(imageBatch, 0, shield) == wb::ShieldA);
    Raster decoded(image.width, image.height);
    const unsigned originY = (wb::ShieldPlaneHeight - wb::ShieldHeight)/2;
    for (const Call& call : imageBatch.calls) {
        if (call.fkt != kAddBitmap) continue;
        const std::vector<uint8_t>& p = call.payload;
        const unsigned x = rdBe16(&p[2]), y = rdBe16(&p[4]);
        const unsigned w = rdBe16(&p[10]), h = rdBe16(&p[12]);
        assert(p.size() <= 10 + kBitmapDataLimit && x + w <= wb::ShieldWidth);
        assert(y == originY && h == wb::ShieldHeight);
        size_t in = 14, out = 0;
        while (out < w*h) {
            const uint8_t run = p.at(in++);
            const unsigned n = run & 127;
            assert(n != 0 && out + n <= w*h);
            for (unsigned i = 0; i < n; ++i, ++out) {
                const size_t j = in + (run & 128 ? 0 : 4*i);
                const uint32_t color = uint32_t(p.at(j)) << 24 | uint32_t(p.at(j+3)) << 16 |
                                       uint32_t(p.at(j+2)) << 8 | p.at(j+1);
                decoded.dot(x + out%w, out/w, color);
            }
            in += 4*(run & 128 ? 1 : n);
        }
    }
    assert(image.pixels == decoded.pixels);

    TestPort port;
    Display6wb display(port, false, readScrollSetting);
    NavView v;
    v.aa_type = 8;
    v.road = road;
    assert(display.showManeuver(v, 0, true, true) == ClusterDisplay::kOk);
    assert(port.drewShield());
    const std::string inlineStreet = std::string("Нева") + std::string(21, ' ');
    assert(port.streetWrite() == setText(0x1A, inlineStreet.c_str()));
    assert(port.sent(kSetVisibility, setVisibility(0x1A, true)));
    v.road = "Нева";
    assert(display.showManeuver(v, 0.25, true, true) == ClusterDisplay::kOk);
    assert(port.hidShield() && port.streetWrite() == setText(0x1A, "Нева            "));
    v.road = road;
    assert(display.showManeuver(v, 0.5, true, true) == ClusterDisplay::kOk);
    assert(port.drewShield() && port.streetWrite() == setText(0x1A, inlineStreet.c_str()));
    v.road = "М-11 Северный обход Твери, съезд на Ленинградское шоссе";
    assert(display.showManeuver(v, 1, true, true) == ClusterDisplay::kOk);
    const std::vector<uint8_t> first = port.streetWrite();
    assert(!first.empty() && !port.drewShield());
    port.batch.calls.clear();
    assert(display.keepUp(v, 2.5) == ClusterDisplay::kOk);
    assert(!port.streetWrite().empty() && port.streetWrite() != first && !port.drewShield() && !port.hidShield());
    v.road = "М-11";
    assert(display.showManeuver(v, 3, true, true) == ClusterDisplay::kOk);
    assert(port.streetWrite() == setText(0x1A, "") && !port.hidShield());
    assert(port.sent(kSetVisibility, setVisibility(0x1A, false)));
    port.failures = 1;
    assert(display.keepUp(v, 4) == ClusterDisplay::kOk);
    assert(port.hidShield() && !port.drewShield());
    const std::string native = v.road + std::string(12, ' ');
    assert(port.streetWrite() == setText(0x1A, native.c_str()));
}

void checkPolishShields() {
    const uint32_t red = 0xffc1121c, yellow = 0xffffd348, green = 0xff007541, white = 0xffffffff, black = 0xff000000;
    struct { const char* road; const char* label; uint32_t face; uint32_t ink; const char* rest; } known[] = {
        {"A2", "A2", red, white, ""},
        {"S8/E67", "S8", red, white, "E67"},
        {"E67/S8", "S8", red, white, "E67"},
        {"Trasa S17", "S17", red, white, "Trasa"},
        {"DK7", "7", red, white, ""},
        {"Puławska/DK79", "79", red, white, "Puławska"},
        {"Droga krajowa 50", "50", red, white, ""},
        {"DW719", "719", yellow, black, ""},
        {"Aleje Jerozolimskie/DW719", "719", yellow, black, "Aleje Jerozolimskie"},
        {"Droga wojewódzka 801", "801", yellow, black, ""},
        {"DROGA WOJEWÓDZKA 801", "801", yellow, black, ""},
        {"E30", "E30", green, white, ""},
    };
    for (const auto& c : known) {
        const nbt::signs::Shield s = wb::streetShield(c.road, "PL");
        assert(s.label == c.label && s.shape == nbt::signs::Rectangle);
        assert(s.background == c.face && s.ink == c.ink && s.border == c.ink);
        assert(wb::streetWithoutShield(c.road, s) == c.rest);
        // The number must actually fit and be painted. / Номер должен поместиться и быть нарисован.
        nbt::signs::Shield blank = s;
        blank.label.clear();
        assert(wb::paintShield(s).pixels != wb::paintShield(blank).pixels);
    }
    const char* plain[] = {"3 Maja", "11 Listopada", "Aleja Solidarności", "Aleja Krakowska 7", "S123", "DK100", "DW1000", "DWa 5"};
    for (const char* road : plain) assert(wb::streetShield(road, "PL").label.empty());

    assert(wb::streetShield("DK7", NULL).label == "7" && wb::streetShield("DW719", "").label == "719");
    assert(wb::streetShield("A2", NULL).label.empty() && wb::streetShield("S8", NULL).label.empty());
    assert(wb::streetShield("DK7", "DE").label.empty());
    assert(wb::streetShield("A2", "DE").shape == nbt::signs::Autobahn);
}

void checkSouthAfricanShields() {
    const uint32_t blue = 0xff005eb8, green = 0xff007b30, white = 0xffffffff;
    const uint32_t yellowN = 0xffffcd00, yellowR = 0xffffe200;
    struct { const char* road; const char* label; nbt::signs::Silhouette shape;
             uint32_t face, ink; const char* rest; } known[] = {
        {"N1", "N1", nbt::signs::Rectangle, blue, yellowN, ""},
        {"N12 North", "N12", nbt::signs::Rectangle, blue, yellowN, "North"},
        {"N21", "N21", nbt::signs::Rectangle, blue, yellowN, ""},
        {"R21", "R21", nbt::signs::Rectangle, green, yellowR, ""},
        {"R57 Main", "R57", nbt::signs::Rectangle, green, yellowR, "Main"},
        {"R101", "R101", nbt::signs::Rectangle, green, yellowR, ""},
        {"Main Rd / R512", "R512", nbt::signs::Rectangle, green, yellowR, "Main Rd"},
        {"R799", "R799", nbt::signs::Rectangle, green, yellowR, ""},
        {"M5", "M5", nbt::signs::Rectangle, green, yellowR, ""},
        {"M71 North", "M71", nbt::signs::Rectangle, green, yellowR, "North"},
        {"M999", "M999", nbt::signs::Rectangle, green, yellowR, ""},
    };
    for (const auto& c : known) {
        const nbt::signs::Shield s = wb::streetShield(c.road, "ZA");
        assert(s.label == c.label && s.shape == c.shape);
        assert(s.background == c.face && s.ink == c.ink && s.border == white);
        assert(wb::streetWithoutShield(c.road, s) == c.rest);
        nbt::signs::Shield blank = s;
        blank.label.clear();
        assert(wb::paintShield(s).pixels != wb::paintShield(blank).pixels);
        Batch batch;
        assert(wb::drawRoadShield(batch, 0, s) == wb::ShieldA);
        for (const Call& call : batch.calls)
            if (call.fkt == kAddBitmap)
                assert(call.payload.size() <= 10 + kBitmapDataLimit);
    }
    const nbt::signs::Shield combined = wb::streetShield("N1 / R21", "ZA");
    assert(combined.label == "N1" && combined.background == blue);
    assert(wb::streetWithoutShield("N1 / R21", combined) == "R21");
    const char* plain[] = {"N0", "N22", "N100", "R5", "R20", "R100", "R800",
                           "R1234", "M0", "M1000", "N1A", "Main Road 12"};
    for (const char* road : plain) assert(wb::streetShield(road, "ZA").label.empty());
    assert(wb::streetShield("N1", NULL).label.empty());
    assert(wb::streetShield("N1", "RU").label.empty());
    assert(wb::streetShield("R21", "DE").label.empty());
    assert(wb::streetShield("M11", "RU").shape == nbt::signs::Russian);
    assert(wb::streetShield("M11", "ZA").shape == nbt::signs::Rectangle);
    assert(wb::streetShield("M11", "ZA").label == "M11");
    assert(wb::streetShield("R21", "RU").shape == nbt::signs::Russian);
    assert(wb::streetShield("R21", "ZA").shape == nbt::signs::Rectangle);
    assert(wb::streetShield("R21", "ZA").label == "R21");
    assert(wb::streetShield("E40", "ZA").label.empty());
    assert(wb::streetShield("I-95", "US").shape == nbt::signs::Interstate);
    assert(wb::streetShield("US-66", "US").shape == nbt::signs::USHighway);
    assert(wb::streetShield("A7", "DE").shape == nbt::signs::Autobahn);
    assert(wb::streetShield("A1", "IT").shape == nbt::signs::Autostrada);
    assert(wb::streetShield("М-11", "RU").shape == nbt::signs::Russian);
}

void checkBitmapRefusal() {
    nbt::hudterm::Core core(Display6wb::config());
    const uint16_t host = 0x0102, self = 0x2077;
    core.setLink(true, self, 0);
    core.setHost(host, 0);
    Raster image(2, 1);
    image.dot(0, 0, 0xFFFFFFFFu);
    Batch batch;
    uint8_t id = 0;
    wb::addShieldBitmap(batch, wb::ShieldA, image, 0, image.width, id);
    batch.add(kSetVisibility, setVisibility(wb::ShieldA, true), true, true);
    batch.add(kTextareaSetText, setText(0x1B, "500"));
    HandleSet textOnly;
    textOnly.allow(wb::ShieldA);
    assert(!callOk(batch.calls.front(), textOnly));
    assert(core.submit(batch, 0) == kQueued);

    nbt::most::Msg sent;
    assert(core.next(0, sent) && sent.fkt == kAddBitmap);
    assert(!core.next(1, sent));
    const uint8_t error[] = {0, wb::ShieldA, 0x41};
    nbt::most::View ack = {};
    ack.src = host; ack.dst = self; ack.fblock = kFBlock;
    ack.fkt = kAddBitmap; ack.op = nbt::most::kOpErrorAck; ack.data = error; ack.len = sizeof(error);
    core.onMessage(ack, 1);
    assert(core.status() == kReady && core.bitmapFailures() == 1);
    assert(core.next(2, sent) && sent.fkt == kTextareaSetText);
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
    checkStreetLayout();
    checkPolishShields();
    checkSouthAfricanShields();
    checkLatinClusterText();
    checkBitmapRefusal();
    checkHudProjection();
    checkFollowingManeuver();
    checkHudInstances();
    checkArtwork();
    puts("test_6wb OK");
}
