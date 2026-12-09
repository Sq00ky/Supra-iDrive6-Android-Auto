// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the HUDTerminal transport (cluster/hud_terminal.hpp) against a scripted cluster. Core: request bytes,
// refusals, batches sent back to back and answered, copies ignored, the factory navigation taking over mid-batch and
// finishing, timeouts and error answers. HudTerminal: its send thread with a fake sender, and its wiring to a
// most::Client over the fake DsiClient. Addresses are invented: host 0123, us 2077, the factory navigation 2033.
#include "cluster/hud_terminal.hpp"
#include "fake_dsi_client.hpp"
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

// A factory warning without a route (no iDrive route, far-view leave call in the profile) sends about every 6 s: it is
// over after warnQuietMs, not navQuietMs.
static const uint16_t kFarFrame = 11;

static Config warnConfig() {
    Config c = config();
    for (int h = kFarFrame; h <= 15; ++h) c.handles.allow(h);
    c.farFrame = kFarFrame;
    c.farLeave.push_back(Call(kSwitchVisibility, switchVisibility(kFarFrame, kFrame)));
    c.farLeave.push_back(Call(kRemoveAllItems, removeAllItems(14)));
    c.farLeave.push_back(Call(kRemoveAllItems, removeAllItems(15)));
    c.farLeave.push_back(Call(kTextareaSetText, setText(12, "")));
    c.farLeave.push_back(Call(kTextareaSetText, setText(13, "")));
    return c;
}

static void startWarning(Core& k, uint32_t now) {
    k.setFactoryRoute(kRouteNone, 0);
    Wire w = navTextAnswer(2, "");
    k.onMessage(w.v, now);
}

// Our far view on top: SwitchVisibility(1 -> 11), sent and answered.
static void showFar(Core& k, uint32_t now) {
    Batch b("far");
    b.add(kSwitchVisibility, switchVisibility(kFrame, kFarFrame));
    assert(k.submit(b, now) == kQueued && pumpAnswered(k, now) == 1);
}

// Everything next() gives at `now`, after tick(now) as the send thread does it, unanswered.
static std::vector<most::Msg> sendAll(Core& k, uint32_t now) {
    std::vector<most::Msg> out;
    most::Msg m;
    k.tick(now);
    while (k.next(now, m)) out.push_back(m);
    return out;
}

static bool isFarLeave(const std::vector<most::Msg>& ms, const Config& c) {
    if (ms.size() != c.farLeave.size()) return false;
    for (size_t i = 0; i < ms.size(); ++i)
        if (ms[i].fkt != c.farLeave[i].fkt || ms[i].data != c.farLeave[i].payload) return false;
    return true;
}

static void answerAll(Core& k, const std::vector<most::Msg>& sent, uint32_t now) {
    for (size_t i = 0; i < sent.size(); ++i) {
        Wire a = answer(sent[i]);
        k.onMessage(a.v, now);
    }
}

static void copyAll(Core& k, const std::vector<most::Msg>& sent, uint32_t now) {
    for (size_t i = 0; i < sent.size(); ++i) {
        Wire cp = copyOf(sent[i]);
        k.onMessage(cp.v, now);
    }
}

// Ready, our far view up at 500, a warning from 1000: the teardown is due at 2000.
static Core farWarningCore(const Config& c) {
    Core k = readyCore(c);
    showFar(k, 500);
    startWarning(k, 1000);
    return k;
}

static void testWarningQuiet() {
    Core k = readyCore(warnConfig());
    startWarning(k, 1000);
    assert(k.status() == kNavActive);
    k.tick(15999);
    assert(k.status() == kNavActive);
    assert(k.msUntilDeadline(1000) == 15000);
    k.tick(16000);
    assert(k.status() == kReady);

    Wire a = navTextAnswer(2, ""), b = navTextAnswer(3, "");
    k.onMessage(a.v, 20000);
    k.onMessage(b.v, 26000);
    k.tick(31000);
    assert(k.status() == kNavActive);
    k.tick(41000);
    assert(k.status() == kReady);
}

static void testWarningWithFrameOnOff() {
    Core k = readyCore(warnConfig());
    k.setFactoryRoute(kRouteNone, 0);
    Wire on = navAnswer(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(on.v, 1000);
    k.tick(100000);
    assert(k.status() == kNavActive);
    Wire off = navAnswer(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(off.v, 100000);
    k.tick(114999);
    assert(k.status() == kNavActive);
    k.tick(115000);
    assert(k.status() == kReady);
}

static void testRouteKeepsFiveSeconds() {
    const FactoryRoute routes[] = { kRouteActive, kRouteUnknown, kRouteNone };
    for (int i = 0; i < 3; ++i) {
        Config c = warnConfig();
        if (routes[i] == kRouteNone) c.farLeave.clear();
        Core k = readyCore(c);
        k.setFactoryRoute(routes[i], 0);
        Wire w = navTextAnswer(2, "");
        k.onMessage(w.v, 1000);
        assert(k.status() == kNavActive);
        k.tick(5999);
        assert(k.status() == kNavActive);
        assert(k.msUntilDeadline(1000) == 5000);
        k.tick(6000);
        assert(k.status() == kReady);
    }
}

static void testKnownRouteEndKeepsFiveSeconds() {
    Core k = readyCore(warnConfig());
    k.setFactoryRoute(kRouteActive, 0);
    Wire on = navAnswer(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(on.v, 1000);
    k.setFactoryRoute(kRouteNone, 1500);
    Wire off = navAnswer(kSetVisibility, setVisibility(kFrame, false));
    k.onMessage(off.v, 2000);
    k.tick(6999);
    assert(k.status() == kNavActive);
    k.tick(7000);
    assert(k.status() == kReady);
}

static void testRouteSeenInWarningStaysFiveSeconds() {
    Core k = readyCore(warnConfig());
    startWarning(k, 1000);
    k.setFactoryRoute(kRouteActive, 2000);
    Wire w = navTextAnswer(3, "");
    k.onMessage(w.v, 2500);
    k.setFactoryRoute(kRouteNone, 3000);
    k.tick(7499);
    assert(k.status() == kNavActive);
    k.tick(7500);
    assert(k.status() == kReady);
}

static void testRouteDuringWarning() {
    Core k = readyCore(warnConfig());
    startWarning(k, 1000);
    k.setFactoryRoute(kRouteActive, 2000);
    k.tick(5999);
    assert(k.status() == kNavActive);
    k.tick(6000);
    assert(k.status() == kReady);
}

// Captures what the code under test prints to stdout.
struct Stdout {
    int saved;
    FILE* tmp;
    Stdout() : saved(-1), tmp(NULL) {}
    void start() {
        fflush(stdout);
        tmp = tmpfile();
        saved = dup(fileno(stdout));
        dup2(fileno(tmp), fileno(stdout));
    }
    std::string stop() {
        fflush(stdout);
        dup2(saved, fileno(stdout));
        close(saved);
        std::string s;
        char buf[512];
        rewind(tmp);
        size_t r;
        while ((r = fread(buf, 1, sizeof(buf), tmp)) > 0) s.append(buf, r);
        fclose(tmp);
        return s;
    }
};

static bool has(const std::string& s, const char* t) { return s.find(t) != std::string::npos; }

static int countOf(const std::string& s, const char* t) {
    int n = 0;
    for (size_t p = s.find(t); p != std::string::npos; p = s.find(t, p + 1)) ++n;
    return n;
}

struct Capture {
    Stdout out;
    Capture() { out.start(); }
    std::string end() { return out.stop(); }
};

static void testWarningLog() {
    Config c = warnConfig();
    Capture cap;
    Core k = readyCore(c);
    showFar(k, 500);
    startWarning(k, 1000);
    std::vector<most::Msg> sent = sendAll(k, 2000);
    assert(isFarLeave(sent, c));
    answerAll(k, sent, 2210);
    std::vector<uint8_t> pot(7, 0);
    pot[1] = 22;
    Wire a = navTextAnswer(2, ""), b = navAnswer(kPotentiometerSetValue, pot);
    k.onMessage(a.v, 7000);
    k.onMessage(b.v, 13000);
    k.tick(28000);
    std::string s = cap.end();
    assert(has(s, "(210 x2, 227 x1)"));
    assert(has(s, "factory warning at "));
    assert(has(s, "(car time), no iDrive route, ours: far view -> yield"));
    assert(has(s, "+0 ms 0123->2033 210 TextareaSetText"));
    assert(has(s, "+6000 ms "));
    assert(has(s, "+1000 ms far view teardown sent (5 calls)"));
    assert(has(s, "+1210 ms far view teardown answered"));
    assert(countOf(s, "far view teardown ") == 2);
    assert(has(s, "factory warning over at "));
    assert(has(s, ": 12 s, 3 msgs"));
    assert(has(s, "longest gap 6.0 s"));
    assert(has(s, "end: quiet 15 s"));
    assert(k.stats().warnings == 1);
}

static void testWarningLogCapsTextPayload() {
    Capture cap;
    Core k = readyCore(warnConfig());
    k.setFactoryRoute(kRouteNone, 0);
    Wire w = navTextAnswer(2, "Secret");
    k.onMessage(w.v, 1000);
    std::string s = cap.end();
    const size_t p = s.find("h2 len ");
    assert(p != std::string::npos);
    const std::string line = s.substr(p, s.find('\n', p) - p);
    assert(has(line, ": 00 02 "));
    assert(line.substr(line.find(':') + 1).size() == 3 * 3 + 4 && has(line, " \xE2\x80\xA6"));
}

static void testWarningLogCap() {
    Config c = warnConfig();
    c.warnLogMax = 2;
    Capture cap;
    Core k = readyCore(c);
    startWarning(k, 1000);
    for (int i = 1; i < 5; ++i) {
        Wire w = navTextAnswer(2, "");
        k.onMessage(w.v, 1000 + 1000 * i);
    }
    k.tick(20000);
    std::string s = cap.end();
    assert(countOf(s, " ms 0123->2033") == 2);
    assert(countOf(s, "more messages counted, not logged") == 1);
    assert(has(s, "5 msgs"));
}

static void testNoWarningLogForRoutes() {
    const FactoryRoute routes[] = { kRouteActive, kRouteUnknown };
    for (int i = 0; i < 2; ++i) {
        Capture cap;
        Core k = readyCore(warnConfig());
        k.setFactoryRoute(routes[i], 0);
        Wire w = navTextAnswer(2, "");
        k.onMessage(w.v, 1000);
        k.tick(7000);
        std::string s = cap.end();
        assert(!has(s, "factory warning") && k.stats().warnings == 0);
    }
}

static void testWarningLogEndsOnRoute() {
    Capture cap;
    Core k = readyCore(warnConfig());
    startWarning(k, 1000);
    k.setFactoryRoute(kRouteActive, 2000);
    Wire w = navTextAnswer(3, "");
    k.onMessage(w.v, 3000);
    k.tick(8000);
    std::string s = cap.end();
    assert(has(s, "factory warning over at ") && has(s, "end: iDrive route"));
    assert(countOf(s, " ms 0123->2033") == 1);
    assert(countOf(s, "factory warning over") == 1);
}

static void testWarningLogEnds() {
    {
        Capture cap;
        Core k = readyCore(warnConfig());
        startWarning(k, 1000);
        k.setLink(false, 0, 2000);
        k.setLink(true, kSelf, 3000);
        Wire w = navTextAnswer(2, "");
        k.onMessage(w.v, 4000);
        std::string s = cap.end();
        assert(countOf(s, "factory warning at ") == 1 && k.stats().warnings == 1);
    }
    {
        Capture cap;
        Core k = readyCore(warnConfig());
        startWarning(k, 1000);
        assert(k.claim(6000));
        k.tick(7000);
        std::string s = cap.end();
        assert(has(s, "end: claimed by our guidance"));
    }
    {
        Capture cap;
        Core k = readyCore(warnConfig());
        startWarning(k, 1000);
        k.setLink(false, 0, 2000);
        std::string s = cap.end();
        assert(has(s, "end: link") && countOf(s, "factory warning over") == 1);
    }
    {
        Capture cap;
        Core k = readyCore(warnConfig());
        k.setFactoryRoute(kRouteNone, 0);
        Wire on = navAnswer(kSetVisibility, setVisibility(kFrame, true));
        Wire off = navAnswer(kSetVisibility, setVisibility(kFrame, false));
        k.onMessage(on.v, 1000);
        k.onMessage(off.v, 2000);
        k.tick(17000);
        std::string s = cap.end();
        assert(has(s, "end: quiet 15 s after frame off"));
    }
}

static void testWarningLogTeardownOutcomes() {
    Config c = warnConfig();
    {
        Capture cap;
        Core k = readyCore(c);
        showFar(k, 0);
        startWarning(k, 2000);
        Wire w = navAnswer(kRemoveAllItems, removeAllItems(14));
        k.onMessage(w.v, 2500);
        assert(sendAll(k, 3000).empty());
        std::string s = cap.end();
        assert(has(s, "+1000 ms far view teardown skipped: the navigation drew on the far panel"));
    }
    {
        Capture cap;
        Core k = farWarningCore(c);
        std::vector<most::Msg> sent = sendAll(k, 2000);
        std::vector<uint8_t> err;
        putBe16(err, kFarFrame);
        err.push_back(0x07);
        Wire e(kHost, kSelf, sent[0].fkt, most::kOpErrorAck, err);
        k.onMessage(e.v, 2100);
        answerAll(k, std::vector<most::Msg>(sent.begin() + 1, sent.end()), 2100);
        std::string s = cap.end();
        assert(has(s, "far view teardown refused: ErrorAck(9) to 20E SwitchVisibility h11, not a failure"));
        assert(countOf(s, "far view teardown ") == 2);
    }
    {
        Capture cap;
        Core k = farWarningCore(c);
        assert(isFarLeave(sendAll(k, 2000), c));
        k.tick(16000);
        k.tick(16000 + c.replyMs);
        std::string s = cap.end();
        assert(has(s, "far view teardown timed out"));
        assert(countOf(s, "far view teardown timed out") == 1 && !has(s, "teardown answered"));
    }
}

static void testCopyLog() {
    for (int on = 0; on < 2; ++on) {
        Config c = config();
        c.logCopies = on != 0;
        Capture cap;
        Core k = readyCore(c);
        Batch b = batchOf(1);
        assert(k.submit(b, 100) == kQueued);
        most::Msg m;
        assert(k.next(100, m));
        Wire a = answer(m), cp = copyOf(m);
        k.onMessage(a.v, 110);
        k.onMessage(cp.v, 120);
        std::string s = cap.end();
        assert(has(s, "copy? ready ") == (on != 0));
    }
}

// A warning with our far view on top: farLeave goes out after farLeaveHoldMs although the terminal yields.
static void testFarLeaveOnWarning() {
    Config c = warnConfig();
    Core k = farWarningCore(c);
    assert(k.status() == kNavActive);
    assert(k.msUntilDeadline(1000) == 1000);
    assert(sendAll(k, 1999).empty());
    std::vector<most::Msg> sent = sendAll(k, 2000);
    assert(isFarLeave(sent, c) && k.status() == kNavActive);
    answerAll(k, sent, 2100);
    copyAll(k, sent, 2100);
    assert(k.stats().farLeaves == 1 && k.stats().farLeavesSkipped == 0 && !k.busy());
    assert(k.status() == kNavActive && sendAll(k, 3000).empty());
    k.tick(16000);
    assert(k.status() == kReady);
}

// SetVisibility on the far panel counts like a switch: on puts our far view up, off takes it down.
static void testFarLeaveFollowsSetVisibility() {
    Config c = warnConfig();
    for (int on = 0; on < 2; ++on) {
        Core k = readyCore(c);
        if (!on) showFar(k, 0);
        Batch b("far panel");
        b.add(kSetVisibility, setVisibility(kFarFrame, on != 0));
        assert(k.submit(b, 0) == kQueued && pumpAnswered(k, 0) == 1);
        startWarning(k, 2000);
        assert(sendAll(k, 3000).size() == (on ? c.farLeave.size() : 0u));
    }
}

// No teardown with an iDrive route, an unknown route state, our far view not on top, or no farLeave.
static void testFarLeaveNotWhen() {
    for (int i = 0; i < 4; ++i) {
        Config c = warnConfig();
        if (i == 3) c.farLeave.clear();
        Core k = readyCore(c);
        if (i != 2) showFar(k, 500);
        k.setFactoryRoute(i == 0 ? kRouteActive : i == 1 ? kRouteUnknown : kRouteNone, 0);
        Wire w = navTextAnswer(2, "");
        k.onMessage(w.v, 1000);
        assert(k.status() == kNavActive);
        assert(sendAll(k, 2000).empty() && sendAll(k, 5000).empty());
        assert(k.stats().farLeaves == 0 && k.stats().farLeavesSkipped == 0);
    }
}

// The navigation touching the far panel, or an iDrive route, within the hold: no teardown. Our far view goes up more
// than copyMs before, so the navigation's SwitchVisibility(1, 11) is not taken for the copy of ours.
static void testFarLeaveSkippedWhenNavUsesPanel11() {
    for (int i = 0; i < 3; ++i) {
        Config c = warnConfig();
        Core k = readyCore(c);
        showFar(k, 0);
        startWarning(k, 2000);
        if (i == 0) {
            Wire w = navAnswer(kRemoveAllItems, removeAllItems(14));
            k.onMessage(w.v, 2500);
        } else if (i == 1) {
            Wire w = navAnswer(kSwitchVisibility, switchVisibility(kFrame, kFarFrame));
            k.onMessage(w.v, 2500);
        } else {
            k.setFactoryRoute(kRouteActive, 2500);
        }
        assert(sendAll(k, 3000).empty() && sendAll(k, 4000).empty());
        assert(k.stats().farLeaves == 0 && k.stats().farLeavesSkipped == 1 && k.status() == kNavActive);
    }
    Config c = warnConfig();
    c.farLeaveHoldMs = c.warnQuietMs + 1000;                  // the yield ends within the hold
    Core k = readyCore(c);
    showFar(k, 0);
    startWarning(k, 2000);
    k.tick(2000 + c.warnQuietMs);
    assert(k.status() == kReady);
    assert(sendAll(k, 2000 + c.farLeaveHoldMs).empty());
    assert(k.stats().farLeaves == 0 && k.stats().farLeavesSkipped == 1);
}

// A hold that outlasts its yield ends with it: a later warning without our far view up tears nothing down.
static void testFarLeaveHoldEndsWithYield() {
    Config c = warnConfig();
    c.farLeaveHoldMs = c.warnQuietMs + 5000;
    Core k = readyCore(c);
    showFar(k, 0);
    startWarning(k, 2000);
    k.tick(2000 + c.warnQuietMs);
    assert(k.status() == kReady);
    Batch near("near");
    near.add(kSwitchVisibility, switchVisibility(kFarFrame, kFrame));
    assert(k.submit(near, 17500) == kQueued && pumpAnswered(k, 17500) == 1);
    Wire on = navAnswer(kSetVisibility, setVisibility(kFrame, true));
    k.onMessage(on.v, 19500);                                 // a warning that draws: it holds the HUD
    assert(k.status() == kNavActive);
    assert(sendAll(k, 2000 + c.farLeaveHoldMs).empty() && sendAll(k, 19500 + c.farLeaveHoldMs).empty());
    assert(k.status() == kNavActive && k.stats().farLeaves == 0);
}

// An error answer, or none at all, to the teardown never fails the terminal, also once the yield is over.
static void testFarLeaveNeverFails() {
    Config c = warnConfig();
    {
        Core k = farWarningCore(c);
        std::vector<most::Msg> sent = sendAll(k, 2000);
        assert(isFarLeave(sent, c));
        std::vector<uint8_t> err;
        putBe16(err, kFarFrame);
        err.push_back(0x07);
        Wire e(kHost, kSelf, sent[0].fkt, most::kOpErrorAck, err);
        k.onMessage(e.v, 2100);
        assert(k.status() == kNavActive);
        answerAll(k, std::vector<most::Msg>(sent.begin() + 1, sent.end()), 2100);
        assert(k.status() == kNavActive && !k.busy() && k.stats().farLeaves == 1);
        k.tick(16000);
        assert(k.status() == kReady);
    }
    {
        Core k = farWarningCore(c);
        assert(isFarLeave(sendAll(k, 2000), c));
        k.tick(12000);
        assert(k.status() == kNavActive);
        k.tick(16000);
        assert(k.status() == kReady);
        k.tick(16000 + c.replyMs);
        assert(k.status() == kReady && k.stats().timeouts == 5 && !k.busy());
    }
    {
        Core k = farWarningCore(c);
        k.tick(2000);
        most::Msg m;
        assert(k.next(2000, m) && m.fkt == kSwitchVisibility);
        k.sendFailed(2000);                                   // the client refused it: the teardown is given up
        assert(k.status() == kNavActive && !k.busy() && !k.next(2000, m));
    }
}

// The buffer measurement waits for the teardown, so a refused send of it is never taken for the teardown's.
static void testFarLeaveBeforeMeasurement() {
    Config c = warnConfig();
    c.measureHandle = 5;
    Core k = readyCore(c);
    most::Msg m;
    assert(k.next(0, m) && m.fkt == kGetSize);
    Wire size = answer(m);
    k.onMessage(size.v, 0);
    showFar(k, 500);
    startWarning(k, 1000);
    assert(isFarLeave(sendAll(k, 2000), c));
    k.tick(16000);
    assert(k.status() == kReady && k.measuring() && !k.next(16000, m));
    k.tick(16001);                                            // the unanswered teardown times out
    assert(k.next(16001, m) && m.fkt == kGetSize);
}

// A link drop or a host change drops the teardown, held or sending; the next warning tears down as usual.
static void testFarLeaveDroppedOnLinkOrHost() {
    Config c = warnConfig();
    for (int i = 0; i < 4; ++i) {
        const bool sending = (i & 1) != 0, host = (i & 2) != 0;
        Core k = farWarningCore(c);
        if (sending) assert(isFarLeave(sendAll(k, 2000), c));
        const uint32_t t = sending ? 2100 : 1500;
        if (host) {
            k.setHost(0x0124, t);
            k.setHost(kHost, t + 100);
        } else {
            k.setLink(false, 0, t);
            k.setLink(true, kSelf, t + 100);
        }
        assert(k.status() == (host ? kReady : kNavActive));
        assert(sendAll(k, 2500).empty() && !k.busy() && k.stats().farLeaves == (sending ? 1u : 0u));
        k.tick(16000);
        assert(k.status() == kReady);
        showFar(k, 17000);
        startWarning(k, 18000);
        assert(isFarLeave(sendAll(k, 19000), c) && k.stats().farLeaves == (sending ? 2u : 1u));
    }
}

// The cluster's copies of the answers to our teardown are ours: the warning's quiet runs from its last own message.
static void testFarLeaveCopiesAreOurs() {
    Config c = warnConfig();
    Core k = farWarningCore(c);
    std::vector<most::Msg> sent = sendAll(k, 2000);
    assert(isFarLeave(sent, c));
    const TerminalStats before = k.stats();
    copyAll(k, sent, 2100);
    answerAll(k, sent, 2100);
    assert(k.stats().navMsgs == before.navMsgs && k.stats().copies == before.copies + 5 && !k.busy());
    k.tick(15999);
    assert(k.status() == kNavActive);
    k.tick(16000);
    assert(k.status() == kReady);
}

// Our switch to the far view went out, its batch was dropped unfinished: the next warning still takes it down.
static void testFarLeaveAfterDroppedEntry() {
    Config c = warnConfig();
    c.maxInFlight = 3;
    Core k = readyCore(c);
    Batch b("far enter");
    b.add(kSwitchVisibility, switchVisibility(kFrame, kFarFrame));
    for (int i = 0; i < 20; ++i) b.add(kSetFillColor, setFillColor(5, (uint8_t)i));
    assert(k.submit(b, 500) == kQueued);
    most::Msg m;
    for (int i = 0; i < 3; ++i) assert(k.next(500, m));
    assert(!k.next(500, m));
    startWarning(k, 1000);
    assert(k.status() == kNavActive && !k.busy());
    std::vector<most::Msg> sent;
    for (uint32_t t = 2000; t < 2010; ++t) {
        std::vector<most::Msg> now = sendAll(k, t);
        answerAll(k, now, t);
        sent.insert(sent.end(), now.begin(), now.end());
    }
    assert(isFarLeave(sent, c) && k.stats().farLeaves == 1 && k.status() == kNavActive && !k.busy());
}

// The cluster's status notification to the navigation (C01, about every 9 s on some drives).
static Wire navStatus() {
    std::vector<uint8_t> p;
    p.push_back(0x5c);
    p.push_back(0x68);
    return Wire(kHost, kNav, 0xC01, most::kOpStatus, p);
}

// Status notifications alone are a plain yield: 5 s each, no teardown, no warning log.
static void testStatusIsNoWarning() {
    Config c = warnConfig();
    Capture cap;
    Core k = readyCore(c);
    showFar(k, 500);
    k.setFactoryRoute(kRouteNone, 0);
    const uint32_t at[] = { 1000, 10000, 19000 };
    for (int i = 0; i < 3; ++i) {
        Wire w = navStatus();
        k.onMessage(w.v, at[i]);
        assert(k.status() == kNavActive && k.msUntilDeadline(at[i]) == c.navQuietMs);
        assert(sendAll(k, at[i] + c.navQuietMs - 1).empty() && k.status() == kNavActive);
        assert(sendAll(k, at[i] + c.navQuietMs).empty() && k.status() == kReady);
    }
    std::string s = cap.end();
    assert(!has(s, "factory warning") && !has(s, "teardown"));
    assert(k.stats().warnings == 0 && k.stats().farLeaves == 0 && k.stats().farLeavesSkipped == 0);
}

// A status yield turns into a warning at the first other message: hold, log and quiet count from it, and later status
// notifications are logged but neither move the release nor count for the duration or the gaps.
static void testStatusThenWarning() {
    Config c = warnConfig();
    Capture cap;
    Core k = readyCore(c);
    showFar(k, 500);
    k.setFactoryRoute(kRouteNone, 0);
    Wire st = navStatus();
    k.onMessage(st.v, 1000);
    assert(sendAll(k, 2999).empty() && k.status() == kNavActive);
    Wire w = navTextAnswer(2, "");
    k.onMessage(w.v, 3000);
    assert(k.msUntilDeadline(3000) == c.farLeaveHoldMs);
    assert(sendAll(k, 3999).empty());
    std::vector<most::Msg> sent = sendAll(k, 4000);
    assert(isFarLeave(sent, c));
    answerAll(k, sent, 4100);
    copyAll(k, sent, 4100);
    k.onMessage(st.v, 10000);
    assert(k.msUntilDeadline(10000) == 8000);
    k.onMessage(st.v, 16000);
    assert(k.msUntilDeadline(16000) == 2000);
    k.tick(17999);
    assert(k.status() == kNavActive);
    k.tick(18000);
    assert(k.status() == kReady);
    std::string s = cap.end();
    assert(countOf(s, "factory warning at ") == 1 && k.stats().warnings == 1 && k.stats().farLeaves == 1);
    assert(has(s, "+0 ms 0123->2033 210 TextareaSetText"));
    assert(has(s, "+1000 ms far view teardown sent (5 calls)"));
    assert(has(s, "+7000 ms 0123->2033 C01 ") && has(s, "+13000 ms 0123->2033 C01 "));
    assert(has(s, ": 0 s, 3 msgs (210 x1, C01 x2), longest gap 0.0 s, end: quiet 15 s"));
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

// ---- HudTerminal, threaded -----------------------------------------------------------------------------------------

struct FakeCluster {
    pthread_mutex_t lock;
    pthread_cond_t cond;
    std::vector<most::Msg> sent;
    bool refuse;
    FakeCluster() : refuse(false) { pthread_mutex_init(&lock, NULL); pthread_cond_init(&cond, NULL); }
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
    if (!f->refuse) f->sent.push_back(m);
    bool ok = !f->refuse;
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
    testWarningQuiet();
    testWarningWithFrameOnOff();
    testRouteKeepsFiveSeconds();
    testRouteDuringWarning();
    testKnownRouteEndKeepsFiveSeconds();
    testRouteSeenInWarningStaysFiveSeconds();
    testWarningLog();
    testWarningLogCapsTextPayload();
    testWarningLogCap();
    testNoWarningLogForRoutes();
    testWarningLogEndsOnRoute();
    testWarningLogEnds();
    testWarningLogTeardownOutcomes();
    testCopyLog();
    testFarLeaveOnWarning();
    testFarLeaveFollowsSetVisibility();
    testFarLeaveNotWhen();
    testFarLeaveSkippedWhenNavUsesPanel11();
    testFarLeaveHoldEndsWithYield();
    testFarLeaveNeverFails();
    testFarLeaveBeforeMeasurement();
    testFarLeaveDroppedOnLinkOrHost();
    testFarLeaveCopiesAreOurs();
    testFarLeaveAfterDroppedEntry();
    testStatusIsNoWarning();
    testStatusThenWarning();
    testNavWithoutRoute();
    testCleanUpAfterFrameOff();
    testLateErrorAfterTakeover();
    testTimeoutAndReset();
    testLateAnswers();
    testMediaTextTimeout();
    testErrorAnswers();
    testLinkDropKeepsNav();
    testLateAnswerAfterLinkDrop();
    testThreaded();
    testOnClient();
    testWatchOnly();
    testGuidanceMovedOnClient();
    printf("test_hud_terminal: all passed\n");
    return 0;
}
