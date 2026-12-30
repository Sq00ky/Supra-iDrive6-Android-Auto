// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the HUDTerminal transport (cluster/hud_terminal.hpp) against a scripted cluster. Core: request bytes,
// refusals, batches sent back to back and answered, copies ignored, the factory navigation taking over mid-batch and
// finishing, timeouts and error answers. HudTerminal: its send thread with a fake sender, and its wiring to a
// most::Client over the fake DsiClient. Addresses are invented: host 0123, us 2077, the factory navigation 2033.
#include "cluster/hud_terminal.hpp"
#include "fake_dsi_client.hpp"
#include "most_fixture.hpp"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

using namespace nbt;
using namespace nbt::hudterm;

static const uint16_t kHost = 0x0123, kSelf = 0x2077, kNav = 0x2033;
static const int kFrame = 1;

static Config config() {
    Config c;
    for (int h = 1; h <= 10; ++h) c.handles.allow(h);
    c.handles.allow(22);
    c.navFrame = kFrame;
    return c;
}

// A received message whose payload outlives the View.
struct Wire {
    std::vector<uint8_t> data;
    most::View v;
    Wire(uint16_t src, uint16_t dst, uint16_t fkt, uint8_t op, const std::vector<uint8_t>& p, uint8_t fblock = kFBlock)
        : data(p) {
        memset(&v, 0, sizeof(v));
        v.varTag = 2;
        v.src = src; v.dst = dst; v.fblock = fblock; v.inst = kInst; v.fkt = fkt; v.op = op;
        v.data = data.empty() ? NULL : &data[0];
        v.len = data.size();
    }
};

// The cluster's answer to a call, and the copy it sends to the navigation. A text's answer leaves out the 00 00.
static std::vector<uint8_t> answerPayload(const most::Msg& m) {
    std::vector<uint8_t> p = m.data;
    if (m.fkt == kTextareaSetText && p.size() >= 2) p.resize(p.size() - 2);
    return p;
}
static Wire answer(const most::Msg& m, uint8_t op = most::kOpResultAck) {
    return Wire(kHost, kSelf, m.fkt, op, answerPayload(m));
}
static Wire copyOf(const most::Msg& m) { return Wire(kHost, kNav, m.fkt, most::kOpResultAck, answerPayload(m)); }
static Wire navCall(uint16_t fkt, const std::vector<uint8_t>& p) { return Wire(kNav, kHost, fkt, most::kOpStartResultAck, p); }
static Wire navAnswer(uint16_t fkt, const std::vector<uint8_t>& p) { return Wire(kHost, kNav, fkt, most::kOpResultAck, p); }
// The cluster's answer to a navigation text: like ours, without the 00 00.
static Wire navTextAnswer(uint16_t h, const char* t) {
    std::vector<uint8_t> p = setText(h, t);
    p.resize(p.size() - 2);
    return navAnswer(kTextareaSetText, p);
}

static Core readyCore(const Config& c = config()) {
    Core k(c);
    k.setLink(true, kSelf, 0);
    k.setHost(kHost, 0);
    return k;
}

static Batch batchOf(int n) {
    Batch b("test");
    for (int i = 0; i < n; ++i) b.add(kSetFillColor, setFillColor((uint16_t)(5 + (i % 2)), (uint8_t)i));
    return b;
}

// Sends everything next() offers, answering each one with its copy. Returns how many were sent.
static int pumpAnswered(Core& k, uint32_t now) {
    int n = 0;
    most::Msg m;
    while (k.next(now, m)) {
        Wire a = answer(m), c = copyOf(m);
        k.onMessage(a.v, now);
        k.onMessage(c.v, now);
        ++n;
    }
    return n;
}

// ---- Core ----------------------------------------------------------------------------------------------------------

// The cluster's answer to ImageGetSize for handle h: [handle][w][h], to us or (its copy) to the navigation.
static Wire sizeAnswer(uint16_t dst, uint16_t h, int w, int ht) {
    std::vector<uint8_t> p;
    p.push_back((uint8_t)(h >> 8)); p.push_back((uint8_t)h);
    p.push_back((uint8_t)(w >> 8)); p.push_back((uint8_t)w);
    p.push_back((uint8_t)(ht >> 8)); p.push_back((uint8_t)ht);
    return Wire(kHost, dst, kGetSize, most::kOpResultAck, p);
}

// The picture-buffer measurement (Config::measureHandle), asked once ready, outside the batches. A cold cluster answers
// it only after the reply timeout (#264): the core keeps listening and takes the late answer, and the copy to the
// navigation - before or after ours - is known as ours, not taken for the factory navigation. A size for another
// handle is not the measurement; an error answer lets it go without failing the terminal.
static void testMeasure() {
    Config c = config();
    c.measureHandle = 5;
    int w, h;
    {
        Core k = readyCore(c);
        most::Msg m;
        assert(k.measuring());                                   // due once ready
        assert(k.next(0, m) && m.fkt == kGetSize && rdBe16(&m.data[0]) == 5 && k.measuring());
        k.tick(c.replyMs + 1);                                   // no answer in time: still listening, not failed
        assert(k.status() == kReady && !k.measuredSize(w, h) && !k.measuring());   // drawn on the defaults meanwhile
        Wire early = sizeAnswer(kNav, 5, 126, 77), ours = sizeAnswer(kSelf, 5, 126, 77), after = sizeAnswer(kNav, 5, 126, 77);
        k.onMessage(early.v, c.replyMs + 900);                  // the copy first: ours, not the factory navigation
        assert(k.status() == kReady);
        k.onMessage(ours.v, c.replyMs + 900);
        assert(k.measuredSize(w, h) && w == 126 && h == 77);
        k.onMessage(after.v, c.replyMs + 950);                  // and a copy right after ours
        assert(k.status() == kReady);
    }
    {
        Core k = readyCore(c);
        most::Msg m;
        assert(k.next(0, m) && m.fkt == kGetSize);
        Wire other = sizeAnswer(kSelf, 6, 99, 99), ours = sizeAnswer(kSelf, 5, 176, 126);
        k.onMessage(other.v, 10);                               // not the measured handle: still waiting
        assert(!k.measuredSize(w, h) && k.status() == kReady);
        k.onMessage(ours.v, 20);
        assert(k.measuredSize(w, h) && w == 176 && h == 126);
    }
    {
        Core k = readyCore(c);
        most::Msg m;
        assert(k.next(0, m) && m.fkt == kGetSize);
        std::vector<uint8_t> e;
        e.push_back(0x05); e.push_back(0x00);
        Wire err(kHost, kSelf, kGetSize, most::kOpError, e);
        k.onMessage(err.v, 10);                                 // refused: the defaults stay, the terminal too
        assert(!k.measuredSize(w, h) && k.status() == kReady);
    }
    {
        Core k = readyCore(c);
        most::Msg m;
        assert(k.next(0, m) && m.fkt == kGetSize);
        Wire hud = sizeAnswer(kSelf, 5, 126, 77), cluster = sizeAnswer(kSelf, 5, 176, 126);
        k.onMessage(hud.v, 10);
        assert(k.measuredSize(w, h) && w == 126 && h == 77 && !k.next(20, m));
        const uint8_t inCluster[] = { 0x01, 0x00, 0xa0, 0x00, 0xe2, 0x02 }, inHud[] = { 0x01, 0x00, 0x5e, 0x00, 0xb8, 0x03 };
        Wire toCluster(kHost, 0x0140, kGuidanceMovedFkt, 0x2, std::vector<uint8_t>(inCluster, inCluster + 6), kGuidanceFBlock);
        Wire toHud(kHost, 0x0140, kGuidanceMovedFkt, 0x2, std::vector<uint8_t>(inHud, inHud + 6), kGuidanceFBlock);
        Wire navAnswer(0x0140, kHost, kGuidanceMovedFkt, most::kOpStatus, std::vector<uint8_t>(inHud, inHud + 6),
                       kGuidanceFBlock);
        assert(!k.measuring());
        k.guidanceMoved(toCluster.v);                           // the guidance moved to the cluster
        assert(k.measuredSize(w, h) && w == 126 && k.measuring());   // the last size stands until the answer
        assert(k.next(30, m) && m.fkt == kGetSize && rdBe16(&m.data[0]) == 5 && k.measuring());
        k.onMessage(cluster.v, 40);
        assert(k.measuredSize(w, h) && w == 176 && h == 126 && k.stats().remeasures == 1 && !k.measuring());
        for (int i = 0; i < 25; ++i) k.guidanceMoved(toCluster.v);   // the same place over and over: nothing moved
        k.guidanceMoved(navAnswer.v);                           // the navigation's answer, not the cluster
        assert(k.stats().remeasures == 1 && !k.next(50, m));
        k.guidanceMoved(toHud.v);                               // and back to the HUD: asked again, once
        k.guidanceMoved(toHud.v);
        assert(k.stats().remeasures == 2 && k.next(60, m) && m.fkt == kGetSize && !k.next(61, m));
    }
    printf("  measure: a late answer taken, its copies ours, another handle and an error let go, asked again on a move, not on a repeat\n");
}

static void testMeasureRefusedAfterTakeover() {
    Config c = config();
    c.measureHandle = 5;
    Core k = readyCore(c);
    most::Msg msg;
    assert(k.next(0, msg) && msg.fkt == kGetSize);

    Wire factory = navAnswer(0xC02, std::vector<uint8_t>(3, 0));
    k.onMessage(factory.v, 1);
    assert(k.status() == kNavActive);

    // The cluster replied to the discarded startup measurement while factory navigation held the HUD.
    const uint8_t payload[] = {0x00, 0x05, 0x07, 0x01};
    Wire refused(kHost, kSelf, kGetSize, most::kOpErrorAck, std::vector<uint8_t>(payload, payload + sizeof(payload)));
    k.onMessage(refused.v, 2);
    k.onMessage(refused.v, 3);
    assert(k.status() == kNavActive && k.stats().errors == 0 && k.stats().lateErrors == 2);

    const uint32_t ready = c.navQuietMs + 4;
    assert(k.claim(ready));
    assert(k.next(ready, msg) && msg.fkt == kGetSize);
    k.onMessage(refused.v, ready + 1);
    int w, h;
    assert(k.status() == kReady && !k.measuredSize(w, h));
    assert(k.submit(batchOf(1), ready + 2) == kQueued);
    assert(pumpAnswered(k, ready + 2) == 1 && k.stats().batchesDone == 1);

    const uint8_t otherPayload[] = {0x00, 0x04, 0x07, 0x01};
    Wire other(kHost, kSelf, kGetSize, most::kOpErrorAck,
               std::vector<uint8_t>(otherPayload, otherPayload + sizeof(otherPayload)));
    k.onMessage(other.v, ready + 3);
    assert(k.status() == kFailed && k.stats().errors == 1);

    Core withoutMeasurement = readyCore();
    withoutMeasurement.onMessage(refused.v, 2);
    assert(withoutMeasurement.status() == kFailed);
}

static void testReplyBarrier() {
    Core k = readyCore();
    Batch b("ordered");
    b.add(kSetVisibility, setVisibility(1, true));
    b.add(kSetVisibility, setVisibility(2, true));
    b.add(kTextareaSetText, setText(2, "A"), true);
    b.add(kTextareaSetText, setText(3, "B"));
    assert(k.submit(b, 0) == kQueued);
    most::Msg first, second, text;
    assert(k.next(1, first) && k.next(1, second) && !k.next(1, text));
    k.onMessage(answer(second).v, 2);
    assert(!k.next(2, text));
    k.onMessage(answer(first).v, 3);
    assert(k.next(3, text) && text.fkt == kTextareaSetText);
    assert(k.next(3, text) && text.fkt == kTextareaSetText);
}

// Replacing a queued payload keeps an existing barrier and can add one; later updates cannot remove it.
static void testMergedReplyBarrier() {
    for (int text = 0; text != 2; ++text)
    for (int original = 0; original != 2; ++original)
    for (int update = 0; update != 2; ++update) {
        Core k = readyCore();
        assert(k.submit(batchOf(1), 0) == kQueued);
        const uint16_t fkt = text ? kTextareaSetText : kPotentiometerSetValue;
        Batch waiting("waiting");
        waiting.add(kSetVisibility, setVisibility(kFrame, true));
        waiting.add(fkt, text ? setText(3, "Old") : setBarValue(3, 10), original != 0);
        assert(k.submit(waiting, 0) == kQueued);
        Batch replacement("replacement");
        replacement.add(fkt, text ? setText(3, "New") : setBarValue(3, 20), update != 0);
        assert(k.submit(replacement, 0) == kMerged);
        Batch newest("newest");
        const std::vector<uint8_t> payload = text ? setText(3, "Newest") : setBarValue(3, 30);
        newest.add(fkt, payload);
        assert(k.submit(newest, 0) == kMerged);

        most::Msg current, frame, call;
        assert(k.next(1, current));
        k.onMessage(answer(current).v, 2);
        assert(k.next(3, frame) && frame.fkt == kSetVisibility);
        const bool barrier = original || update;
        if (barrier) assert(!k.next(3, call));
        else assert(k.next(3, call));
        k.onMessage(answer(frame).v, 4);
        if (barrier) assert(k.next(4, call));
        assert(call.fkt == fkt && call.data == payload);
        k.onMessage(answer(call).v, 5);
        assert(k.stats().merged == 2 && k.status() == kReady && !k.busy());
    }
}

static void testStatusAndOffline() {
    Core k(config());
    Status s;
    assert(k.status() == kOffline && !k.takeStatusChange(s));
    assert(k.submit(batchOf(1), 0) == kNotReady);
    k.setHost(kHost, 0);
    assert(k.status() == kOffline);                     // no link yet
    k.setLink(true, 0x0105, 0);                         // a device address, not an app's: never a sender
    assert(k.status() == kOffline);
    k.setLink(true, kSelf, 0);
    assert(k.status() == kReady && k.takeStatusChange(s) && s == kReady && !k.takeStatusChange(s));
    k.setHost(0x2020, 0);                               // not a ring node: no host
    assert(k.status() == kOffline);
    k.setHost(kHost, 0);
    assert(k.status() == kReady);
    k.setLink(false, 0, 0);
    assert(k.status() == kOffline && k.takeStatusChange(s) && s == kOffline);
    most::Msg m;
    assert(!k.next(0, m));
}

static void testRequestBytes() {
    Core k = readyCore();
    Batch b("show");
    b.add(kSetVisibility, setVisibility(kFrame, true));
    b.add(kTextareaSetText, setText(3, "250"));
    assert(k.submit(b, 10) == kQueued && k.busy());
    most::Msg m1, m2, m3;
    assert(k.next(10, m1) && k.next(11, m2) && !k.next(12, m3));
    assert(m1.dst == kHost && m1.fblock == 0x82 && m1.inst == 0 && m1.fkt == kSetVisibility);
    assert(m1.opType == most::kOpStartResultAck && m1.data == setVisibility(kFrame, true));
    assert(m2.fkt == kTextareaSetText && m2.data == setText(3, "250"));
    assert(m2.hdrTag == m1.hdrTag + 1);
    TerminalStats st = k.stats();
    assert(st.calls == 2 && st.batches == 1);
}

static void testRefusals() {
    Core k = readyCore();
    Batch b("bad");
    assert(k.submit(b, 0) == kRefused);                                       // empty
    b.add(kSetVisibility, setVisibility(2, true));
    b.add(kSetVisibility, setVisibility(11, true));                           // handle 11 not in the profile
    assert(k.submit(b, 0) == kRefused);
    Batch sw("swap");
    sw.add(kSwitchVisibility, switchVisibility(5, 30));
    assert(k.submit(sw, 0) == kRefused);
    Batch iv("isvisible");
    iv.add(kIsVisible, removeAllItems(1));
    assert(k.submit(iv, 0) == kRefused);
    Batch shape("shape");
    std::vector<uint8_t> t = setText(3, "1");
    t.resize(t.size() - 2);
    shape.add(kTextareaSetText, t);
    assert(k.submit(shape, 0) == kRefused);
    assert(k.submit(batchOf(config().maxBatch + 1), 0) == kRefused);           // over maxBatch
    most::Msg m;
    assert(!k.next(0, m) && !k.busy() && k.stats().refused == 6 && k.stats().calls == 0);
    assert(k.status() == kReady);                                             // a refusal is not a failure
    assert(k.submit(batchOf(config().maxBatch), 0) == kQueued);
    assert(pumpAnswered(k, 1) == (int)config().maxBatch);
}

static void testBackToBackAndWindow() {
    Core k = readyCore();
    assert(k.submit(batchOf(5), 0) == kQueued);
    most::Msg m;
    int sent = 0;
    while (k.next(0, m)) ++sent;
    assert(sent == 5);                                  // all of it before any answer

    Config c = config();
    c.maxInFlight = 2;
    Core w = readyCore(c);
    assert(w.submit(batchOf(5), 0) == kQueued);
    most::Msg a, b, x;
    assert(w.next(0, a) && w.next(0, b) && !w.next(0, x));
    Wire ra = answer(a);
    w.onMessage(ra.v, 5);
    assert(w.next(5, x) && !w.next(5, x));
}

static void testAnswersAndQueue() {
    Core k = readyCore();
    Batch b("polys");
    std::vector<Point> pts(4);
    b.add(kAddPolygon, addPolygon(5, 0, kPolygon, pts));
    b.add(kAddPolygon, addPolygon(5, 1, kPolygon, pts));
    b.add(kTextareaSetText, setText(3, "1.2"));
    assert(k.submit(b, 0) == kQueued);
    most::Msg p0, p1, t;
    assert(k.next(0, p0) && k.next(0, p1) && k.next(0, t));

    assert(k.submit(batchOf(1), 1) == kQueued);         // waits for this batch
    Batch full = batchOf(2);
    full.full = true;
    assert(k.submit(full, 1) == kReplaced);             // a full batch: the newest state wins
    most::Msg x;
    assert(!k.next(1, x));

    Wire busy = answer(t, most::kOpProcessingAck);
    k.onMessage(busy.v, 2);                             // not an answer yet
    Wire at = answer(t);
    k.onMessage(at.v, 3);                               // out of order: matched by function and handle
    Wire stray = Wire(kHost, kSelf, kSetVisibility, most::kOpResultAck, setVisibility(9, true));
    k.onMessage(stray.v, 3);
    Wire a0 = answer(p0), a1 = answer(p1);
    k.onMessage(a0.v, 4);
    assert(!k.next(4, x));                              // one polygon still in flight
    k.onMessage(a1.v, 5);
    TerminalStats st = k.stats();
    assert(st.answers == 3 && st.strays == 1 && st.batchesDone == 1 && st.replaced == 1);

    int n = 0;                                          // the queued batch: the replacing one, two calls
    while (k.next(6, x)) ++n;
    assert(n == 2 && k.busy());
    assert(k.status() == kReady);
}

// A partial batch never wipes out a full one that is waiting: texts replace in place, the rest is appended.
static void testMerge() {
    Config c = config();
    c.maxBatch = 5;
    Core k = readyCore(c);
    assert(k.submit(batchOf(1), 0) == kQueued);         // in progress
    Batch show("maneuver", true);
    std::vector<Point> pts(3);
    show.add(kAddPolygon, addPolygon(5, 0, kPolygon, pts));
    show.add(kTextareaSetText, setText(3, "300"));
    show.add(kTextareaSetText, setText(4, "m"));
    assert(k.submit(show, 0) == kQueued);               // waiting
    Batch d1("distance");
    d1.add(kTextareaSetText, setText(3, "250"));
    assert(k.submit(d1, 1) == kMerged);
    Batch d2("distance");
    d2.add(kTextareaSetText, setText(3, "200"));
    d2.add(kTextareaSetText, setText(4, "ft"));
    assert(k.submit(d2, 2) == kMerged);
    Batch vis("frame");
    vis.add(kSetVisibility, setVisibility(kFrame, true));
    assert(k.submit(vis, 3) == kMerged);                // appended: 4 calls
    Batch two("two");
    two.add(kSetVisibility, setVisibility(2, true));
    two.add(kSetVisibility, setVisibility(3, true));
    assert(k.submit(two, 4) == kRefused);               // 6 > maxBatch: the waiting batch stays as it was
    assert(k.stats().merged == 3 && k.stats().refused == 1);

    most::Msg cur;                                      // the batch in progress, answered
    assert(k.next(5, cur));
    Wire a = answer(cur);
    k.onMessage(a.v, 5);
    most::Msg m[4], x;
    for (int i = 0; i < 4; ++i) assert(k.next(6, m[i]));
    assert(!k.next(6, x));
    assert(m[0].fkt == kAddPolygon);
    assert(m[1].fkt == kTextareaSetText && decodeText(&m[1].data[0], m[1].data.size()) == "200");
    assert(m[2].fkt == kTextareaSetText && decodeText(&m[2].data[0], m[2].data.size()) == "ft");
    assert(m[3].fkt == kSetVisibility);

    // Nothing waiting: a partial batch just waits behind the one in progress.
    Batch d3("distance");
    d3.add(kTextareaSetText, setText(3, "150"));
    assert(k.submit(d3, 7) == kQueued);
}

// One waiting batch per slot, sent in the order they came. A full batch takes its slot's place at the back (what it
// is drawn on goes first); a partial one merges into its own slot's batch; a clear (every slot) replaces them all.
static Batch slotBatch(const char* label, uint8_t slot, uint16_t h, int n, bool full = true) {
    Batch b(label, full, slot);
    for (int i = 0; i < n; ++i) b.add(kSetFillColor, setFillColor(h, (uint8_t)i));
    return b;
}

static std::vector<uint16_t> drainHandles(Core& k, uint32_t now) {
    std::vector<uint16_t> hs;
    most::Msg m;
    while (k.next(now, m)) {
        hs.push_back((uint16_t)(m.data[0] << 8 | m.data[1]));
        Wire a = answer(m);
        k.onMessage(a.v, now);
    }
    return hs;
}

static void testSlots() {
    Core k = readyCore();
    assert(k.submit(slotBatch("m1", kSlotMain, 5, 1), 0) == kQueued);        // in progress
    assert(!k.waiting(kSlotMain) && !k.waiting(kSlotRoute));
    assert(k.submit(slotBatch("m2", kSlotMain, 6, 1), 0) == kQueued);
    assert(k.submit(slotBatch("r1", kSlotRoute, 7, 2), 0) == kQueued);
    assert(k.submit(slotBatch("l1", kSlotLanes, 9, 1), 0) == kQueued);
    assert(k.waiting(kSlotMain) && k.waiting(kSlotRoute) && k.waiting(kSlotLanes));
    assert(k.submit(slotBatch("r2", kSlotRoute, 8, 1), 1) == kReplaced);     // r1 never goes out; r2 after l1
    Batch d("distance");
    d.add(kTextareaSetText, setText(3, "120"));
    assert(k.submit(d, 2) == kMerged);                                       // into m2, not into a route
    std::vector<uint16_t> hs = drainHandles(k, 3);
    assert(hs.size() == 5);
    assert(hs[0] == 5 && hs[1] == 6 && hs[2] == 3 && hs[3] == 9 && hs[4] == 8);
    assert(!k.busy());

    // A partial batch of a slot with nothing waiting waits on its own, after the others.
    assert(k.submit(slotBatch("m3", kSlotMain, 5, 1), 4) == kQueued);        // in progress
    assert(k.submit(slotBatch("r3", kSlotRoute, 7, 1, false), 4) == kQueued);
    assert(k.submit(slotBatch("m4", kSlotMain, 6, 1, false), 4) == kQueued);
    assert(k.submit(slotBatch("r4", kSlotRoute, 8, 1, false), 4) == kMerged);
    // A clear replaces everything waiting, whatever its slot.
    Batch clr = slotBatch("clear", kSlotAll, 5, 2);
    assert(k.submit(clr, 5) == kReplaced);
    assert(k.waiting(kSlotMain) && k.waiting(kSlotRoute) && k.waiting(kSlotLanes));
    hs = drainHandles(k, 6);
    assert(hs.size() == 3 && hs[0] == 5 && hs[1] == 5 && hs[2] == 5);        // m3, then the clear's two
    assert(!k.waiting(kSlotMain) && !k.busy());
    // With nothing waiting, a clear is queued behind the batch in progress, not counted as a replacement.
    assert(k.submit(slotBatch("m5", kSlotMain, 5, 1), 7) == kQueued);
    assert(k.submit(clr, 7) == kQueued);
    // Dropped work counts every batch waiting.
    assert(k.submit(slotBatch("r5", kSlotRoute, 7, 1), 7) == kQueued);
    uint32_t dropped = k.stats().batchesDropped, e = k.epoch();
    Wire nav = navCall(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(nav.v, 8);
    assert(k.status() == kNavActive && k.epoch() != e);
    assert(k.stats().batchesDropped == dropped + 3 && !k.busy() && !k.waiting(kSlotRoute));
}

// The epoch moves whenever submitted work may be lost: dropped work, or the status leaving ready.
static void testEpoch() {
    Core k = readyCore();
    uint32_t e0 = k.epoch();
    assert(k.submit(batchOf(2), 0) == kQueued);
    assert(k.epoch() == e0);
    Wire nav = navCall(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(nav.v, 1);                              // the navigation: our batch is dropped
    assert(k.status() == kNavActive && k.epoch() != e0);
    uint32_t e1 = k.epoch();
    Wire off = navCall(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(off.v, 2);
    k.tick(2 + 5000);
    assert(k.status() == kReady && k.epoch() == e1);    // coming back changes nothing more
    k.setLink(false, 0, 5100);                          // nothing queued, but what we drew may be gone
    assert(k.epoch() != e1);
}

static void testCopiesIgnored() {
    Core k = readyCore();
    Batch b("text");
    b.add(kTextareaSetText, setText(3, "40"));
    b.add(kRemoveAllItems, removeAllItems(6));
    assert(k.submit(b, 100) == kQueued);
    most::Msg t, r;
    assert(k.next(100, t) && k.next(100, r));
    Wire ct = copyOf(t), cr = copyOf(r);
    k.onMessage(ct.v, 100);                             // the copy of a text answer has no terminator
    k.onMessage(cr.v, 101);
    assert(k.status() == kReady && k.stats().copies == 2 && k.stats().navMsgs == 0);
    Wire at = answer(t), ar = answer(r);
    k.onMessage(at.v, 102);
    k.onMessage(ar.v, 102);
    assert(k.stats().batchesDone == 1);

    Wire late = copyOf(r);
    k.onMessage(late.v, 102 + config().copyMs + 1);     // past the window after our answer: that is the navigation
    assert(k.status() == kNavActive && k.stats().navMsgs == 1);
}

static void testOwnAndForeignIgnored() {
    Core k = readyCore();
    Wire own(kSelf, kHost, kSetVisibility, most::kOpStartResultAck, setVisibility(kFrame, true));
    Wire other(kHost, kNav, kSetVisibility, most::kOpResultAck, setVisibility(kFrame, true), 0x52);
    Wire elsewhere(0x0140, kNav, kSetVisibility, most::kOpResultAck, setVisibility(kFrame, true));
    k.onMessage(own.v, 0);
    k.onMessage(other.v, 0);
    k.onMessage(elsewhere.v, 0);
    assert(k.status() == kReady && k.stats().navMsgs == 0);
}

static void testNavTakeoverMidBatch() {
    Config c = config();
    c.maxInFlight = 3;
    Core k = readyCore(c);
    assert(k.submit(batchOf(6), 0) == kQueued);
    assert(k.submit(batchOf(2), 0) == kQueued);
    most::Msg m[3], x;
    assert(k.next(0, m[0]) && k.next(0, m[1]) && k.next(0, m[2]) && !k.next(0, x));
    Wire a0 = answer(m[0]);
    k.onMessage(a0.v, 1);

    Wire nav = navCall(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(nav.v, 2);
    Status s;
    assert(k.status() == kNavActive && k.takeStatusChange(s) && s == kNavActive);
    assert(!k.next(2, x) && !k.busy() && k.stats().batchesDropped == 2);
    assert(k.submit(batchOf(1), 3) == kNotReady);

    Wire a1 = answer(m[1]), a2 = answer(m[2]);
    k.onMessage(a1.v, 4);                               // answers to the dropped calls: strays, nothing more
    k.onMessage(a2.v, 4);
    assert(k.stats().strays == 2 && k.status() == kNavActive);
    k.tick(100000);                                     // quiet, but the frame is on: still the navigation's
    assert(k.status() == kNavActive);
}

static void testNavFinishes() {
    Core k = readyCore();
    Wire start = navAnswer(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(start.v, 1000);
    assert(k.status() == kNavActive);
    k.tick(60000);
    assert(k.status() == kNavActive);                   // a parked route is quiet too
    assert(k.msUntilDeadline(60000) == 0xFFFFFFFFu);

    Wire off = navCall(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(off.v, 61000);
    assert(k.msUntilDeadline(61000) == 5000);
    Wire clear = navCall(kRemoveAllItems, removeAllItems(5));
    k.onMessage(clear.v, 64000);                         // the navigation clearing up restarts the quiet time
    k.tick(68000);
    assert(k.status() == kNavActive && k.msUntilDeadline(68000) == 1000);
    Wire otherOff = navCall(kSetVisibility, setVisibility(22, false));
    k.onMessage(otherOff.v, 68500);                      // another instance does not change the frame state
    k.tick(73499);
    assert(k.status() == kNavActive);
    k.tick(73500);
    Status s;
    assert(k.status() == kReady && k.takeStatusChange(s) && s == kReady);

    Wire again = navCall(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(again.v, 80000);                          // a frame-off on its own (e.g. at start-up) ends after quiet
    assert(k.status() == kNavActive);
    Wire on = navCall(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(on.v, 81000);                             // then on again: a route
    k.tick(200000);
    assert(k.status() == kNavActive);
}

// A navigation gone quiet with its route still on screen (CarPlay Advanced after its session ended mid-route) holds the
// HUD for good on its own; a new guidance of ours may take it once it has been quiet for navQuietMs. One still drawing
// keeps it, and drawing again takes it back.
static void testNavClaim() {
    Core k = readyCore();
    assert(k.claim(500));                                     // nothing to take: ready
    Wire on = navAnswer(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(on.v, 1000);
    Wire poly = navAnswer(kAddPolygon, addPolygon(6, 0, kPolygon, std::vector<Point>(3)));
    k.onMessage(poly.v, 2000);
    k.tick(120000);
    assert(k.status() == kNavActive);                         // its route is on screen: no quiet ever releases it
    Wire poly2 = navAnswer(kAddPolygon, addPolygon(6, 1, kPolygon, std::vector<Point>(3)));
    k.onMessage(poly2.v, 121000);
    assert(!k.claim(125999) && k.status() == kNavActive);     // drawn 4999 ms ago: still its HUD
    Status s;
    while (k.takeStatusChange(s)) {}
    assert(k.claim(126000) && k.status() == kReady && k.takeStatusChange(s) && s == kReady);
    k.onMessage(poly.v, 127000);                              // it draws again: it has the HUD back
    assert(k.status() == kNavActive);
}

// Navigation traffic that never draws (a set-up, a status, clearing up) yields only until the terminal is quiet; a
// drawing seen without its frame-on (a route already running at start-up) holds until the frame goes off.
static void testNavWithoutRoute() {
    Core k = readyCore();
    Wire setup = navAnswer(kRemoveAllItems, removeAllItems(7));
    k.onMessage(setup.v, 1000);
    assert(k.status() == kNavActive && k.msUntilDeadline(1000) == 5000);
    Wire empty = navTextAnswer(3, "");
    k.onMessage(empty.v, 2000);                               // an empty text is not drawing
    Wire other = navAnswer(kSetVisibility, setVisibility(22, true));
    k.onMessage(other.v, 2500);                               // nor another instance switched on
    k.tick(7499);
    assert(k.status() == kNavActive);
    k.tick(7500);
    Status s;
    assert(k.status() == kReady && k.takeStatusChange(s) && s == kReady);

    Wire dist = navTextAnswer(3, "400");
    k.onMessage(dist.v, 10000);                               // a route's text: on screen, frame-on never seen
    k.tick(200000);
    assert(k.status() == kNavActive && k.msUntilDeadline(200000) == 0xFFFFFFFFu);
    Wire off = navAnswer(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(off.v, 201000);
    Wire clear5 = navAnswer(kRemoveAllItems, removeAllItems(5));
    k.onMessage(clear5.v, 204000);                            // the navigation clearing up: quiet starts again
    k.onMessage(empty.v, 204000);
    k.tick(208999);
    assert(k.status() == kNavActive);
    k.tick(209000);
    assert(k.status() == kReady);

    Wire poly = navAnswer(kAddPolygon, addPolygon(6, 0, kPolygon, std::vector<Point>(3)));
    k.onMessage(poly.v, 300000);                              // drawing alone is a route too (after the release)
    k.tick(400000);
    assert(k.status() == kNavActive);
}

// After the frame went off, the navigation's clean-up may swap its buffers back or set a text: that is not a route
// on screen again, so we are released after the quiet. Frame-on is, and drawing after it holds us again.
static void testCleanUpAfterFrameOff() {
    Core k = readyCore();
    Wire on = navAnswer(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(on.v, 1000);
    assert(k.status() == kNavActive);
    Wire off = navAnswer(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(off.v, 50000);
    Wire swap = navAnswer(kSwitchVisibility, switchVisibility(5, 6));
    k.onMessage(swap.v, 51000);                               // clean-up: back to the buffer it leaves on show
    Wire status = navTextAnswer(7, "1");
    k.onMessage(status.v, 52000);                             // a text on another instance
    k.tick(56999);
    assert(k.status() == kNavActive);
    k.tick(57000);
    assert(k.status() == kReady);

    k.onMessage(on.v, 60000);                                 // the next route
    k.onMessage(off.v, 61000);
    k.onMessage(on.v, 62000);                                 // frame on again: on screen
    Wire dist = navTextAnswer(3, "400");
    k.onMessage(dist.v, 63000);
    k.tick(200000);
    assert(k.status() == kNavActive);
    k.onMessage(off.v, 201000);
    k.onMessage(swap.v, 202000);
    k.tick(207000);
    assert(k.status() == kReady);
}

// An error answer to a call the terminal dropped when the navigation took over is not a failure, within replyMs.
static void testLateErrorAfterTakeover() {
    std::vector<uint8_t> err;
    putBe16(err, 5);
    err.push_back(0x07);                                      // invented error code
    for (int late = 0; late <= 1; ++late) {
        Core k = readyCore();
        assert(k.submit(batchOf(2), 0) == kQueued);
        most::Msg m0, m1;
        assert(k.next(0, m0) && k.next(0, m1));
        Wire nav = navAnswer(kSetVisibility, setVisibility(kFrame, true));
        k.onMessage(nav.v, 10);
        assert(k.status() == kNavActive && k.stats().batchesDropped == 1);
        Wire e(kHost, kSelf, m0.fkt, most::kOpErrorAck, err);
        k.onMessage(e.v, late ? 10 + config().replyMs : 300);
        if (!late) {
            assert(k.status() == kNavActive && k.stats().errors == 0 && k.stats().lateErrors == 1);
            k.onMessage(e.v, 310);                            // the same answer again: matches nothing any more
            assert(k.status() == kFailed && k.stats().errors == 1);
        } else {
            assert(k.status() == kFailed && k.stats().errors == 1 && k.stats().lateErrors == 0);
        }
    }

    Core k = readyCore();                                     // a success to a dropped call: a stray, as before
    assert(k.submit(batchOf(1), 0) == kQueued);
    most::Msg m;
    assert(k.next(0, m));
    Wire nav = navAnswer(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(nav.v, 10);
    Wire a = answer(m);
    k.onMessage(a.v, 20);
    assert(k.stats().strays == 1 && k.status() == kNavActive);
    Wire off = navAnswer(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(off.v, 30);
    k.tick(5030);
    assert(k.status() == kReady);
}

static void testTimeoutAndReset() {
    const uint32_t r = config().replyMs;
    Core k = readyCore();
    assert(k.submit(batchOf(2), 0) == kQueued);
    most::Msg a, b;
    assert(k.next(0, a) && k.next(10, b));
    assert(k.msUntilDeadline(0) == r);
    Wire ra = answer(a);
    k.onMessage(ra.v, 200);
    k.tick(r + 9);
    assert(k.status() == kReady && k.msUntilDeadline(r + 9) == 1);
    k.tick(r + 10);
    assert(k.status() == kFailed && k.stats().timeouts == 1 && !k.busy());
    assert(k.submit(batchOf(1), r + 100) == kNotReady);
    k.reset(r + 200);
    assert(k.status() == kReady);
    assert(pumpAnswered(k, r + 300) == 0);
    assert(k.submit(batchOf(1), r + 300) == kQueued && pumpAnswered(k, r + 300) == 1 && !k.busy());

    // A link that comes back clears it too, and so does a new host.
    const uint32_t t = 2 * r;
    assert(k.submit(batchOf(1), t) == kQueued);
    most::Msg c;
    assert(k.next(t, c));
    k.tick(t + r);
    assert(k.status() == kFailed);
    k.setLink(false, 0, t + r + 100);
    k.setLink(true, kSelf, t + r + 200);
    assert(k.status() == kReady);
    k.sendFailed(t + r + 300);
    assert(k.status() == kFailed);
    k.setHost(0x0124, t + r + 400);
    assert(k.status() == kReady && k.host() == 0x0124);
}

// After a cold start the cluster answered every call, but all of them up to 7.5 s late (car, 2026-11-20): a late
// answer is not a failure, and its copy to the navigation, before or after ours, is ours too, not the navigation
// drawing. Only no answer in replyMs fails the terminal.
static void testLateAnswers() {
    Config c = config();
    Core k = readyCore(c);
    Batch b("late");
    b.add(kSetVisibility, setVisibility(kFrame, true));
    b.add(kTextareaSetText, setText(3, "400"));
    assert(k.submit(b, 0) == kQueued);
    most::Msg v, t;
    assert(k.next(0, v) && k.next(0, t));
    k.tick(1600);
    assert(k.status() == kReady);
    Wire cv = copyOf(v), av = answer(v), at = answer(t), ct = copyOf(t);
    k.onMessage(cv.v, 5300);                                  // the copy first, as on the car
    k.onMessage(av.v, 5300);
    k.onMessage(at.v, 5320);
    k.onMessage(ct.v, 5330);                                  // and a copy after ours
    k.tick(5400);
    assert(k.status() == kReady && k.stats().navMsgs == 0 && k.stats().copies == 2 && k.stats().slow == 2);
    assert(k.stats().batchesDone == 1 && k.stats().timeouts == 0 && !k.busy());

    assert(k.submit(batchOf(1), 6000) == kQueued);
    most::Msg m;
    assert(k.next(6000, m));
    k.tick(6000 + c.replyMs - 1);
    assert(k.status() == kReady);
    k.tick(6000 + c.replyMs);
    assert(k.status() == kFailed && k.stats().timeouts == 1);
}

// An optional call (the song title) that gets no answer is skipped, not a failure. Since #316 the answer window is
// replyMs (a cold cluster answers seconds late), so the skip comes at replyMs, not after 1.5 s.
static void testMediaTextTimeout() {
    Config c = config();
    Core k = readyCore(c);
    Batch media("media-text");
    media.add(kTextareaSetText, setText(3, "Song"), false, true);
    assert(k.submit(media, 0) == kQueued);
    most::Msg text;
    assert(k.next(0, text));
    assert(k.submit(batchOf(1), 10) == kQueued);
    k.tick(c.replyMs - 1);
    assert(k.status() == kReady && k.stats().timeouts == 0);
    k.tick(c.replyMs);
    assert(k.status() == kReady && k.stats().timeouts == 1);
    Wire late = answer(text);
    k.onMessage(late.v, c.replyMs + 1);
    assert(k.stats().strays == 1);
    assert(pumpAnswered(k, c.replyMs + 2) == 1 && !k.busy());
}

static void testErrorAnswers() {
    Core k = readyCore();
    assert(k.submit(batchOf(1), 0) == kQueued);
    most::Msg m;
    assert(k.next(0, m));
    std::vector<uint8_t> err;
    putBe16(err, 5);
    err.push_back(0x07);                                 // invented error code
    Wire e(kHost, kSelf, m.fkt, most::kOpErrorAck, err);
    k.onMessage(e.v, 5);
    assert(k.status() == kFailed && k.stats().errors == 1);

    Core k2 = readyCore();
    assert(k2.submit(batchOf(1), 0) == kQueued);
    assert(k2.next(0, m));
    std::vector<uint8_t> code(1, 0x02);
    Wire e2(kHost, kSelf, m.fkt, most::kOpError, code);  // no handle: matched on the function
    k2.onMessage(e2.v, 5);
    assert(k2.status() == kFailed && k2.stats().errors == 1 && k2.stats().strays == 0);
}

static void testLinkDropKeepsNav() {
    Core k = readyCore();
    Wire nav = navCall(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(nav.v, 0);
    k.setLink(false, 0, 10);
    k.setLink(true, kSelf, 20);
    assert(k.status() == kNavActive);                    // still the navigation's
    k.setHost(0x0124, 30);
    assert(k.status() == kReady);                        // another cluster: start over
}

static void testLateAnswerAfterLinkDrop() {
    Core k = readyCore();
    assert(k.submit(batchOf(1), 0) == kQueued);
    most::Msg m;
    assert(k.next(0, m));
    k.setLink(false, 0, 10);
    Wire a = answer(m);
    k.onMessage(a.v, 20);                                // to our old address: not the navigation
    k.setLink(true, kSelf, 30);
    assert(k.status() == kReady && k.stats().navMsgs == 0);
}

// ---- "guidance active" told to the cluster -------------------------------------------------------------------------

static const uint16_t kNavCopy = 0x201A;   // where the copy goes that we see of the navigation's status

static Config guidanceConfig() {
    Config c = config();
    c.guidanceStatus = true;
    return c;
}

static Batch clearOf(int n) { return slotBatch("clear", kSlotAll, 5, n); }

static Wire navGuides(bool on) {
    return Wire(kNav, kNavCopy, 0x276, most::kOpStatus, std::vector<uint8_t>(1, on ? 1 : 0), 0x52);
}

static Wire navDistance(uint32_t metres) {
    std::vector<uint8_t> p;
    putBe32(p, (int32_t)metres);
    const uint8_t rest[] = { 0x02, 0x0a, 0x1e, 0x00, 0x02 };
    p.insert(p.end(), rest, rest + sizeof(rest));
    return Wire(kNav, kNavCopy, 0xD10, most::kOpStatus, p, 0x52);
}

// src asks the navigation for a property; control 1 names it, 0 means all, 3 takes the request back.
static Wire asksFor(uint16_t src, uint16_t fkt, uint8_t control = 1) {
    std::vector<uint8_t> p(1, control);
    putBe16(p, src);
    if (control) putBe16(p, fkt);
    return Wire(src, kNav, 0x001, most::kOpSet, p, 0x52);
}

// Everything next() offers now, each drawing call answered: '.' a call, '+' "guidance active", '-' "over".
static std::string trace(Core& k, uint32_t now) {
    std::string s;
    most::Msg m;
    while (k.next(now, m)) {
        if (m.fblock == kFBlock) {
            Wire a(k.host(), kSelf, m.fkt, most::kOpResultAck, answerPayload(m));
            k.onMessage(a.v, now);
            s += '.';
            continue;
        }
        assert(m.dst == k.host() && m.fblock == 0x52 && m.inst == 0 && m.fkt == 0x276 && m.opType == most::kOpStatus);
        assert(m.txType == 0 && m.varTag == 2 && m.varVal == 0 && m.hdrTag == 0xFFFF);
        assert(m.data.size() == 1 && m.data[0] <= 1);
        s += m.data[0] ? '+' : '-';
    }
    return s;
}

static Core shownCore() {
    Core k = readyCore(guidanceConfig());
    assert(k.submit(batchOf(1), 0) == kQueued);
    assert(trace(k, 0) == "+.");
    return k;
}

static void testGuidanceOrder() {
    Core k = readyCore(guidanceConfig());
    const uint32_t e = k.epoch();
    assert(k.submit(batchOf(3), 0) == kQueued);
    assert(trace(k, 0) == "+...");
    assert(k.submit(batchOf(2), 100) == kQueued);
    assert(trace(k, 100) == "..");
    assert(k.submit(clearOf(2), 200) == kQueued);
    assert(trace(k, 200) == ".." && trace(k, 2199).empty());
    assert(trace(k, 2200) == "-" && trace(k, 9000).empty());
    assert(k.stats().batchesDone == 3 && k.status() == kReady);
    assert(k.epoch() == e);                               // a picture announced in time is not drawn twice
}

// Clearing what a killed run may have left is no picture, and there is nothing of ours to take back.
static void testGuidanceClearAlone() {
    Core k = readyCore(guidanceConfig());
    assert(k.submit(clearOf(1), 0) == kQueued);
    assert(trace(k, 0) == "." && trace(k, 9000).empty());
}

static void testGuidanceNextPictureWaits() {
    Core k = shownCore();
    assert(k.submit(batchOf(1), 10) == kQueued && k.submit(clearOf(1), 10) == kQueued);
    assert(k.submit(batchOf(2), 10) == kQueued);
    assert(trace(k, 10) == "...." && trace(k, 9000).empty());
}

static void testGuidanceHost() {
    Core k = readyCore(guidanceConfig());
    k.setHost(0x0102, 0);
    assert(k.submit(batchOf(1), 0) == kQueued);
    assert(trace(k, 0) == "+.");
    k.setHost(0x0101, 10);
    assert(trace(k, 10) == "+");
}

// An iDrive route is why our picture goes: nothing of ours follows its "active", and its end is its own message.
static void testGuidanceRouteStarts() {
    Core k = shownCore();
    assert(k.submit(clearOf(1), 1000) == kQueued);
    assert(trace(k, 1000) == ".");
    Wire on = navGuides(true), off = navGuides(false);
    k.onGuidance(on.v, 1200);
    assert(trace(k, 60000).empty());
    k.onGuidance(off.v, 61000);
    assert(trace(k, 90000).empty());
}

// It ends under our picture: the cluster went dark, so it is told again and the driver draws everything anew.
static void testGuidanceRouteEnds() {
    Core k = shownCore();
    Wire on = navGuides(true), off = navGuides(false);
    k.onGuidance(on.v, 1000);
    k.onGuidance(off.v, 5000);
    const uint32_t e = k.epoch();
    assert(trace(k, 5999).empty() && k.epoch() == e);
    assert(trace(k, 6000) == "+" && k.epoch() != e);
    assert(k.submit(batchOf(1), 6100) == kQueued);
    assert(trace(k, 6100) == ".");
}

// Should the server show us our own status: it is not an iDrive route.
static void testGuidanceOwnMessage() {
    Core k = shownCore();
    Wire own(kSelf, kHost, 0x276, most::kOpStatus, std::vector<uint8_t>(1, 1), 0x52);
    k.onGuidance(own.v, 10);
    assert(k.submit(clearOf(1), 1000) == kQueued);
    assert(trace(k, 1000) == "." && trace(k, 3000) == "-");
}

// The daemon started during an iDrive route: only the navigation's distance tells.
static void testGuidanceRouteByDistance() {
    Core k = shownCore();
    assert(k.submit(clearOf(1), 1000) == kQueued);
    assert(trace(k, 1000) == ".");
    Wire left = navDistance(4660), none = navDistance(0xFFFFFFFFu);
    k.onGuidance(left.v, 2500);
    assert(trace(k, 4000).empty());
    k.onGuidance(none.v, 4100);
    assert(trace(k, 4100) == "-");
}

static void testGuidanceAsksAnew() {
    Core k = shownCore();
    Wire other = asksFor(kHost, 0xD10), stranger = asksFor(0x0140, 0x276), back = asksFor(kHost, 0x276, 3);
    k.onGuidance(other.v, 1000);
    k.onGuidance(stranger.v, 1000);
    k.onGuidance(back.v, 1000);
    assert(trace(k, 4000).empty());

    Wire ask = asksFor(kHost, 0x276), all = asksFor(kHost, 0, 0);
    const uint32_t e = k.epoch();
    k.onGuidance(ask.v, 5000);
    assert(trace(k, 5999).empty() && k.epoch() == e);
    assert(trace(k, 6000) == "+" && k.epoch() != e);
    k.onGuidance(all.v, 10000);
    assert(trace(k, 11000) == "+");
}

// A cluster that keeps asking: it is told again and again, but the picture is not redrawn at that rate.
static void testGuidanceAskStorm() {
    const uint32_t every[] = { 100, 300, 2000 };
    for (int i = 0; i < 3; ++i) {
        Core k = shownCore();
        Wire ask = asksFor(kHost, 0x276);
        uint32_t e = k.epoch();
        int told = 0, redraws = 0;
        for (uint32_t t = 1000; t < 61000; t += 50) {
            if (t % every[i] == 0) k.onGuidance(ask.v, t);
            told += (int)trace(k, t).size();
            if (k.epoch() != e) ++redraws;
            e = k.epoch();
        }
        assert(told >= 25 && redraws == 3);
    }
}

static void testGuidanceFactoryDraws() {
    Core k = shownCore();
    Wire on = navGuides(true), off = navGuides(false);
    Wire frameOn = navCall(kSetVisibility, setVisibility(kFrame, true));
    Wire frameOff = navCall(kSetVisibility, setVisibility(kFrame, false));
    k.onGuidance(on.v, 900);
    k.onMessage(frameOn.v, 1000);
    assert(k.status() == kNavActive && trace(k, 9000).empty());
    k.onMessage(frameOff.v, 20000);
    k.onGuidance(off.v, 20100);
    k.tick(25000);
    assert(k.status() == kReady && trace(k, 25000).empty());
    assert(k.submit(batchOf(1), 25100) == kQueued);
    assert(trace(k, 25100) == "+.");
}

// Our picture ended while the link was down: taken back once it is up again, unless an iDrive route started meanwhile.
static void testGuidanceLinkDrop() {
    for (int route = 0; route < 2; ++route) {
        Core k = shownCore();
        k.setLink(false, 0, 1000);
        assert(trace(k, 5000).empty());
        k.setLink(true, kSelf, 60000);
        assert(k.status() == kReady && trace(k, 64000).empty());
        Wire left = navDistance(4660);
        if (route) k.onGuidance(left.v, 64000);
        assert(trace(k, 65000) == (route ? "" : "-"));
    }
}

// A call failed and nothing is drawn any more: the cluster is still told that the guidance is over, unless the factory
// navigation has the terminal.
static void testGuidanceFailed() {
    for (int nav = 0; nav < 2; ++nav) {
        Core k = shownCore();
        most::Msg m;
        assert(k.submit(batchOf(1), 1000) == kQueued);
        assert(k.next(1000, m) && m.fblock == kFBlock);
        k.notSent(m, 1000);
        Wire frameOn = navCall(kSetVisibility, setVisibility(kFrame, true));
        if (nav) k.onMessage(frameOn.v, 1500);
        assert(k.status() == kFailed && trace(k, 2999).empty());
        assert(trace(k, 3000) == (nav ? "" : "-") && k.status() == kFailed);
    }
}

// The status is not worth the arrows: they are drawn without it, once, and the next picture tries again.
static void testGuidanceNotSent() {
    Core k = readyCore(guidanceConfig());
    const uint32_t e = k.epoch();
    assert(k.submit(batchOf(1), 0) == kQueued);
    most::Msg m;
    assert(k.next(0, m) && m.fblock == 0x52);
    k.notSent(m, 0);
    assert(k.status() == kReady && trace(k, 0) == ".");
    assert(trace(k, 90000).empty() && k.epoch() == e);
    assert(k.submit(clearOf(1), 90100) == kQueued);
    assert(trace(k, 90100) == ".");
    assert(k.submit(batchOf(1), 90200) == kQueued);
    assert(trace(k, 90200) == "+.");
    assert(k.submit(batchOf(1), 90300) == kQueued);
    assert(k.next(90300, m) && m.fblock == kFBlock);
    k.notSent(m, 90300);
    assert(k.status() == kFailed);                        // a drawing call that does not go out still fails the terminal
}

static void testGuidanceStatusOff() {
    Core k = readyCore();
    Wire ask = asksFor(kHost, 0x276);
    assert(k.submit(batchOf(2), 0) == kQueued);
    assert(trace(k, 0) == "..");
    k.onGuidance(ask.v, 100);
    assert(k.submit(clearOf(1), 5000) == kQueued);
    assert(trace(k, 5000) == "." && trace(k, 90000).empty());
}

// ---- HudTerminal, threaded -----------------------------------------------------------------------------------------

struct FakeCluster {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    std::vector<most::Msg> sent;
    bool refuse, refuseStatus;
    FakeCluster() : refuse(false), refuseStatus(false) { pthread_mutex_init(&lock, NULL); pthread_cond_init(&cond, NULL); }
    bool waitSent(size_t n) {
        for (int i = 0; i < 200; ++i) {
            pthread_mutex_lock(&lock);
            bool ok = sent.size() >= n;
            pthread_mutex_unlock(&lock);
            if (ok) return true;
            usleep(10 * 1000);
        }
        return false;
    }
    most::Msg at(size_t i) {
        pthread_mutex_lock(&lock);
        most::Msg m = sent[i];
        pthread_mutex_unlock(&lock);
        return m;
    }
};

static bool fakeSend(const most::Msg& m, void* user) {
    FakeCluster* f = static_cast<FakeCluster*>(user);
    pthread_mutex_lock(&f->lock);
    bool ok = !f->refuse && !(f->refuseStatus && m.fblock == 0x52);
    if (ok) f->sent.push_back(m);
    pthread_mutex_unlock(&f->lock);
    return ok;
}

struct StatusLog {
    pthread_mutex_t lock;
    std::vector<Status> seen;
    StatusLog() { pthread_mutex_init(&lock, NULL); }
    bool waitFor(Status s) {
        for (int i = 0; i < 200; ++i) {
            pthread_mutex_lock(&lock);
            bool ok = !seen.empty() && seen.back() == s;
            pthread_mutex_unlock(&lock);
            if (ok) return true;
            usleep(10 * 1000);
        }
        return false;
    }
};

static void onStatus(Status s, void* user) {
    StatusLog* l = static_cast<StatusLog*>(user);
    pthread_mutex_lock(&l->lock);
    l->seen.push_back(s);
    pthread_mutex_unlock(&l->lock);
}

static std::vector<most::RegistryEntry> registry(uint16_t host) {
    std::vector<most::RegistryEntry> reg;
    most::RegistryEntry e;
    e.address = host;
    e.key = most::registryKey(0x82, 0x00);
    reg.push_back(e);
    return reg;
}

static void testThreaded() {
    FakeCluster fc;
    StatusLog log;
    Config c = config();
    c.replyMs = 300;
    HudTerminal t(c);
    t.setSender(&fakeSend, &fc);
    t.setStatusListener(&onStatus, &log);
    assert(t.start());
    assert(t.submit(batchOf(1)) == kNotReady);
    t.onLink(true, kSelf);
    t.onRegistry(registry(kHost));
    assert(log.waitFor(kReady) && t.status() == kReady);

    assert(t.submit(batchOf(3)) == kQueued);
    assert(fc.waitSent(3));
    assert(!t.waitIdle(50));                             // nothing answered yet: times out
    for (size_t i = 0; i < 3; ++i) {
        most::Msg m = fc.at(i);
        Wire a = answer(m), cp = copyOf(m);
        t.onMessage(a.v);
        t.onMessage(cp.v);
    }
    assert(t.waitIdle(1000));
    assert(t.stats().batchesDone == 1 && t.stats().copies == 3 && t.status() == kReady);

    Wire nav = navCall(kSetVisibility, setVisibility(kFrame, true));
    t.onMessage(nav.v);
    assert(log.waitFor(kNavActive));
    Wire off = navCall(kSetVisibility, setVisibility(kFrame, false));
    t.onMessage(off.v);
    t.stop();

    // No answer: the send thread's own timer fails it.
    HudTerminal t2(c);
    StatusLog log2;
    FakeCluster fc2;
    t2.setSender(&fakeSend, &fc2);
    t2.setStatusListener(&onStatus, &log2);
    assert(t2.start());
    t2.onLink(true, kSelf);
    t2.onRegistry(registry(kHost));
    assert(log2.waitFor(kReady));
    assert(t2.submit(batchOf(1)) == kQueued);
    assert(fc2.waitSent(1));
    assert(!t2.waitIdle(5000));                          // returns when the status leaves ready, not after 5 s
    assert(log2.waitFor(kFailed) && t2.stats().timeouts == 1);
    t2.reset();
    assert(log2.waitFor(kReady));
    pthread_mutex_lock(&fc2.lock);
    fc2.refuse = true;                                   // the client did not send it
    pthread_mutex_unlock(&fc2.lock);
    assert(t2.submit(batchOf(1)) == kQueued);
    assert(log2.waitFor(kFailed));
    t2.logHealth();
    t2.stop();
}

static void testGuidanceStatusRefused() {
    FakeCluster fc;
    fc.refuseStatus = true;
    HudTerminal t(guidanceConfig());
    t.setSender(&fakeSend, &fc);
    assert(t.start());
    t.onLink(true, kSelf);
    t.onRegistry(registry(kHost));
    assert(t.submit(batchOf(2)) == kQueued);
    assert(fc.waitSent(2) && t.status() == kReady);
    t.stop();
}

// Also with the window full of calls the cluster has not answered yet.
static void testGuidanceStop() {
    FakeCluster fc;
    HudTerminal t(guidanceConfig());
    t.setSender(&fakeSend, &fc);
    assert(t.start());
    t.onLink(true, kSelf);
    t.onRegistry(registry(kHost));
    assert(t.submit(batchOf(9)) == kQueued);
    assert(fc.waitSent(9) && fc.at(0).fblock == 0x52 && fc.at(0).data[0] == 1);
    t.stop();
    assert(fc.sent.size() == 10 && fc.sent[9].fblock == 0x52 && fc.sent[9].data[0] == 0);
}

// ---- HudTerminal on a most::Client --------------------------------------------------------------------------------

static void deliver(const most::Msg& m) {
    std::vector<uint8_t> f = most::buildMessage(m);
    fake_dsi::data(most::kInfoMessage, &f[0], (uint32_t)f.size());
}

static void testOnClient() {
    fake_dsi::reset();
    most::Client client;
    HudTerminal t(config());
    assert(t.attach(client));
    assert(client.start("T"));
    fake_dsi::attach();
    std::vector<uint8_t> resp;
    most::putLe32(resp, 77);
    most::putLe16(resp, kSelf);
    fake_dsi::data(most::kInfoClientResponse, &resp[0], (uint32_t)resp.size());
    assert(t.status() == kOffline);                      // no registry yet
    std::vector<uint8_t> reg;
    most::putLe32(reg, 2);
    most::putLe16(reg, 0x0140); most::putLe16(reg, most::registryKey(0x52, 0));
    most::putLe16(reg, kHost); most::putLe16(reg, most::registryKey(0x82, 0));
    fake_dsi::data(most::kAttrRegistry, &reg[0], (uint32_t)reg.size());
    assert(t.status() == kReady);

    // A call as the terminal builds it, through the client's guarded send: our address is filled in.
    most::Msg m;
    assert(buildCall(kHost, Call(kSetVisibility, setVisibility(kFrame, true)), 9, config().handles, m));
    assert(client.send(m));
    const fake_dsi::Call& req = fake_dsi::calls.back();
    assert(req.kind == fake_dsi::Call::kRequest && req.id == most::kReqProcessMessage);
    assert(most::rdLe32(&req.payload[0]) == 77);
    most::View v;
    assert(most::parseView(&req.payload[4], req.payload.size() - 4, v));
    assert(v.src == kSelf && v.dst == kHost && v.fblock == 0x82 && v.inst == 0 && v.fkt == kSetVisibility);
    assert(v.op == most::kOpStartResultAck && v.len == 3 && v.data[0] == 0 && v.data[1] == kFrame && v.data[2] == 1);

    // The route: the navigation's traffic reaches the terminal.
    most::Msg nav;
    nav.txType = 0; nav.varTag = 2; nav.varVal = 0; nav.dst = kNav; nav.src = kHost; nav.fblock = 0x82; nav.inst = 0;
    nav.fkt = kRemoveAllItems; nav.opType = most::kOpResultAck; nav.hdrTag = 0;
    nav.data = removeAllItems(7);
    deliver(nav);
    assert(t.status() == kNavActive);

    fake_dsi::detach();
    assert(t.status() == kOffline);
}

// The cluster telling the navigation that the guidance moved (0x52/00 0xCFF) reaches the terminal through the client.
static void testGuidanceMovedOnClient() {
    fake_dsi::reset();
    most::Client client;
    Config c = config();
    c.measureHandle = 5;
    HudTerminal t(c);
    assert(t.attach(client));
    assert(client.start("T"));
    fake_dsi::attach();
    std::vector<uint8_t> resp;
    most::putLe32(resp, 77);
    most::putLe16(resp, kSelf);
    fake_dsi::data(most::kInfoClientResponse, &resp[0], (uint32_t)resp.size());
    std::vector<uint8_t> reg;
    most::putLe32(reg, 2);
    most::putLe16(reg, 0x0140); most::putLe16(reg, most::registryKey(0x52, 0));
    most::putLe16(reg, kHost); most::putLe16(reg, most::registryKey(0x82, 0));
    fake_dsi::data(most::kAttrRegistry, &reg[0], (uint32_t)reg.size());
    assert(t.status() == kReady && t.stats().remeasures == 0);

    most::Msg moved;
    moved.txType = 0; moved.varTag = 2; moved.varVal = 0; moved.dst = 0x0140; moved.src = kHost;
    moved.fblock = kGuidanceFBlock; moved.inst = kGuidanceInst; moved.fkt = kGuidanceMovedFkt; moved.opType = 0x2;
    moved.hdrTag = 0;
    const uint8_t toCluster[] = { 0x01, 0x00, 0xa0, 0x00, 0xe2, 0x02 };   // as sabifa captured it (#255)
    moved.data.assign(toCluster, toCluster + sizeof(toCluster));
    deliver(moved);
    assert(t.stats().remeasures == 1 && t.status() == kReady && t.measuring());   // asked again, not the navigation
    for (int i = 0; i < 10; ++i) deliver(moved);                 // repeated many times a second (#264): asked once
    assert(t.stats().remeasures == 1 && t.status() == kReady);
    fake_dsi::detach();
}

// The values of the guidance status the client sent, in order.
static std::vector<int> statusSent() {
    std::vector<int> r;
    std::vector<fake_dsi::Call> calls = fake_dsi::snapshot();
    for (size_t i = 0; i < calls.size(); ++i) {
        most::View v;
        if (calls[i].kind != fake_dsi::Call::kRequest || calls[i].id != most::kReqProcessMessage) continue;
        assert(most::parseView(&calls[i].payload[4], calls[i].payload.size() - 4, v));
        if (v.fblock == 0x52 && v.fkt == 0x276) r.push_back(v.data[0]);
    }
    return r;
}

// Through the client: the status goes out ahead of the picture, and stop() takes it back - unless one of the messages
// on the navigation's block says that this is not ours to do, so each of them has to arrive.
static void testGuidanceOnClient() {
    for (int heard = 0; heard < 4; ++heard) {
        fake_dsi::reset();
        most::Client client;
        HudTerminal t(guidanceConfig());
        assert(t.attach(client) && client.start("T") && t.start());
        fake_dsi::attach();
        most_fixture::registered(77, kSelf);
        std::vector<uint8_t> reg;
        most::putLe32(reg, 1);
        most::putLe16(reg, kHost); most::putLe16(reg, most::registryKey(0x82, 0));
        fake_dsi::data(most::kAttrRegistry, &reg[0], (uint32_t)reg.size());
        assert(t.submit(batchOf(1)) == kQueued);
        for (int i = 0; i < 200 && t.stats().calls == 0; ++i) usleep(10 * 1000);
        assert(statusSent() == std::vector<int>(1, 1));

        Wire w = heard == 1 ? navGuides(true) : heard == 2 ? navDistance(4660) : asksFor(kHost, 0x276);
        most::Msg m;
        m.txType = 0; m.varTag = 2; m.varVal = 0; m.dst = w.v.dst; m.src = w.v.src; m.fblock = 0x52; m.inst = 0;
        m.fkt = w.v.fkt; m.opType = w.v.op; m.hdrTag = 0; m.data = w.data;
        if (heard) deliver(m);
        t.stop();
        assert(statusSent().size() == (heard ? 1u : 2u) && statusSent().back() == (heard ? 1 : 0));
        fake_dsi::detach();
    }
}

// Attached without sending (the shadow mode): the terminal watches, and the client refuses any call to 82/00.
static void testWatchOnly() {
    fake_dsi::reset();
    most::Client client;
    HudTerminal t(config());
    assert(t.attach(client, false));
    assert(client.start("T"));
    fake_dsi::attach();
    std::vector<uint8_t> resp;
    most::putLe32(resp, 77);
    most::putLe16(resp, kSelf);
    fake_dsi::data(most::kInfoClientResponse, &resp[0], (uint32_t)resp.size());
    std::vector<uint8_t> reg;
    most::putLe32(reg, 1);
    most::putLe16(reg, kHost); most::putLe16(reg, most::registryKey(0x82, 0));
    fake_dsi::data(most::kAttrRegistry, &reg[0], (uint32_t)reg.size());
    assert(t.status() == kReady);

    size_t before = fake_dsi::calls.size();
    most::Msg m;
    assert(buildCall(kHost, Call(kSetVisibility, setVisibility(kFrame, true)), 9, config().handles, m));
    assert(!client.send(m));
    assert(fake_dsi::calls.size() == before);

    most::Msg nav;
    nav.txType = 0; nav.varTag = 2; nav.varVal = 0; nav.dst = kHost; nav.src = kNav; nav.fblock = 0x82; nav.inst = 0;
    nav.fkt = kSetVisibility; nav.opType = most::kOpStartResultAck; nav.hdrTag = 0;
    nav.data = setVisibility(kFrame, true);
    deliver(nav);
    assert(t.status() == kNavActive);
    fake_dsi::detach();
}

int main() {
    testStatusAndOffline();
    testMeasure();
    testMeasureRefusedAfterTakeover();
    testReplyBarrier();
    testMergedReplyBarrier();
    testRequestBytes();
    testRefusals();
    testBackToBackAndWindow();
    testAnswersAndQueue();
    testMerge();
    testSlots();
    testEpoch();
    testCopiesIgnored();
    testOwnAndForeignIgnored();
    testNavTakeoverMidBatch();
    testNavFinishes();
    testNavClaim();
    testNavWithoutRoute();
    testCleanUpAfterFrameOff();
    testLateErrorAfterTakeover();
    testTimeoutAndReset();
    testLateAnswers();
    testMediaTextTimeout();
    testErrorAnswers();
    testLinkDropKeepsNav();
    testLateAnswerAfterLinkDrop();
    testGuidanceOrder();
    testGuidanceClearAlone();
    testGuidanceNextPictureWaits();
    testGuidanceHost();
    testGuidanceRouteStarts();
    testGuidanceRouteEnds();
    testGuidanceOwnMessage();
    testGuidanceRouteByDistance();
    testGuidanceAsksAnew();
    testGuidanceAskStorm();
    testGuidanceFactoryDraws();
    testGuidanceLinkDrop();
    testGuidanceFailed();
    testGuidanceNotSent();
    testGuidanceStatusOff();
    testThreaded();
    testGuidanceStatusRefused();
    testGuidanceStop();
    testGuidanceOnClient();
    testOnClient();
    testWatchOnly();
    testGuidanceMovedOnClient();
    printf("test_hud_terminal: all passed\n");
    return 0;
}
