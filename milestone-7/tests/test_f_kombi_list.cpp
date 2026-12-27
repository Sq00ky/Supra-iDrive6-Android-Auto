// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: cluster/f_kombi_list (the F-series cluster pop-up, MOST CA/00). The builders against the bytes iDrive sent
// in the F30 capture of 2026-12-07 (most-spy-car round 2, list 02 and the cleared list 03), the client's Status opt-in,
// and the worker end to end against the fake DsiClient: a wheel step sends C02 + C03 + C01, the timeout clears.
#include "cluster/f_kombi_list.hpp"
#include "car/source_tracker.hpp"
#include "most/client.hpp"
#include "fake_dsi_client.hpp"
#include "most_fixture.hpp"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

using namespace nbt;
using namespace nbt::fkombi;

static Bytes hex(const char* s) {
    Bytes b;
    for (; s[0] && s[1]; s += 2) {
        unsigned v;
        sscanf(s, "%2x", &v);
        b.push_back((uint8_t)v);
    }
    return b;
}

static void testCapturedBytes() {
    // iDrive's Bluetooth pop-up, list 02, cursor on Next, "Power Of The Beast".
    assert(rowsPayload(0x02, "Power Of The Beast", 60) ==
           hex("00000000010203000100000002000202020101000050006f0077006500720020004f0066002000540068006500200042006500610073007400000000030203000200000001ffff02ffffff000000ff"));
    // iDrive's list for a 31-character title (capture 2026-12-08): cut to 25 UTF-16 units, no "...".
    assert(rowsPayload(0x02, "Hooked (Addicted You Might Say)", FKombiList::kTitleUnits) ==
           hex("00000000010203000100000002000202020101000048006f006f006b00650064002000280041006400640069006300740065006400200059006f00750020004d00690067006800000000030203000200000001ffff02ffffff000000ff"));
    assert(cursorPayload(0x02, kRowNext) == hex("02000300000003"));
    assert(cursorPayload(0x04, kRowPrevious) == hex("04000300000001"));
    assert(headerPayload(0x02, false) == hex("0203000000000000000000040403"));
    // The cleared list 03.
    assert(clearedRowsPayload(0x03) == hex("000000ffff03ffffff000000ff"));
    assert(cursorPayload(0x03, 0) == hex("03000300000000"));
    assert(headerPayload(0x03, true) == hex("0300000000000000000000000000"));
}

static void testUtf16() {
    assert(utf16be("A\xc3\xa9", 0) == hex("004100e9"));
    assert(utf16be("\xf0\x9f\x8e\xb5x", 0) == hex("d83cdfb50078"));     // a surrogate pair
    assert(utf16be("\xf0\x9f\x8e\xb5x", 2) == hex("d83cdfb5"));         // the limit counts units
    assert(utf16be("a\xf0\x9f\x8e\xb5", 2) == hex("0061"));             // and never splits a pair
    assert(utf16be(std::string("a\0b", 3), 0) == hex("0061fffd0062"));  // no NUL inside a row's text
    // Not Unicode scalar values -> U+FFFD, never a lone or bogus surrogate (the KOMBI drops such a list silently).
    assert(utf16be("\xf7\xbf\xbf\xbf", 0) == hex("fffd"));             // above U+10FFFF (lead byte F7)
    assert(utf16be("\xf4\x90\x80\x80", 0) == hex("fffd"));             // U+110000
    assert(utf16be("\xed\xa0\x80x", 0) == hex("fffd0078"));            // a UTF-8-encoded surrogate (U+D800)
    assert(utf16be("\xc0\x80", 0) == hex("fffd"));                     // overlong NUL
    assert(utf16be("\xe0\x80\xaf", 0) == hex("fffd"));                 // overlong '/'
    assert(utf16be("\xf4\x8f\xbf\xbf", 0) == hex("dbffdfff"));        // U+10FFFF itself is fine
}

static void handler(const most::View&, void*) {}

static void testClientStatusOptIn() {
    fake_dsi::reset();
    most::Client c;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(c.allowSend(0x82, 0) && c.allowStatus(0xCA, 0));
    most_fixture::startClient(c);
    most::Msg m;
    m.txType = 0; m.varTag = 1; m.varVal = 0; m.dst = 0x0101; m.src = 0; m.inst = 0; m.fkt = 0xC03; m.hdrTag = 1;
    m.data.push_back(0);
    m.fblock = 0x82; m.opType = most::kOpStatus;
    assert(!c.send(m));                        // allowSend alone: commands only
    m.fblock = 0xCA;
    assert(c.send(m));                         // allowStatus: Status too
    m.opType = most::kOpResultAck;
    assert(!c.send(m));                        // but no other answer
    m.opType = most::kOpStatus; m.dst = 0x2023;
    assert(!c.send(m));                        // and only to ring nodes
}

static size_t messagesSent() {
    size_t n = 0;
    for (size_t i = 0; i < fake_dsi::calls.size(); ++i)
        if (fake_dsi::calls[i].kind == fake_dsi::Call::kRequest && fake_dsi::calls[i].id == most::kReqProcessMessage) ++n;
    return n;
}

// The k-th ProcessMessage request: fkt and payload.
static void sentMessage(size_t k, uint16_t* fkt, uint8_t* op, Bytes* payload) {
    for (size_t i = 0; i < fake_dsi::calls.size(); ++i) {
        const fake_dsi::Call& c = fake_dsi::calls[i];
        if (c.kind != fake_dsi::Call::kRequest || c.id != most::kReqProcessMessage) continue;
        if (k--) continue;
        const uint8_t* p = &c.payload[4];   // after the u32 client id
        assert(most::rdLe16(p + 12) == 0x0101 && p[16] == 0xCA && p[17] == 0x00);
        *fkt = most::rdLe16(p + 18);
        *op = p[20];
        const uint32_t n = most::rdLe32(p + 28);
        payload->assign(p + 32, p + 32 + n);
        return;
    }
    assert(!"no such message");
}

static void testWorker() {
    fake_dsi::reset();
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "500", 1);
    setenv("NBT_F_KOMBI_LIST_ID", "20", 1);
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    assert(!list.handlesWheel());              // nothing to show yet
    list.wheelTurn(-1);
    assert(list.wheelPress() == FKombiList::kPressNone);
    list.update("Song", FKombiList::kStatePlaying);
    assert(list.handlesWheel());
    usleep(200 * 1000);
    assert(messagesSent() == 0);               // a title alone opens nothing
    list.wheelTurn(-1);                        // down: Next
    usleep(200 * 1000);
    assert(messagesSent() == 3);
    uint16_t fkt; uint8_t op; Bytes p;
    sentMessage(0, &fkt, &op, &p); assert(fkt == 0xC02 && op == most::kOpStatus && p == rowsPayload(0x20, "Song", FKombiList::kTitleUnits));
    sentMessage(1, &fkt, &op, &p); assert(fkt == 0xC03 && p == cursorPayload(0x20, kRowNext));
    sentMessage(2, &fkt, &op, &p); assert(fkt == 0xC01 && p == headerPayload(0x20, false));
    assert(list.wheelPress() == FKombiList::kPressNext);
    list.wheelTurn(1);                         // up while it is up: only the cursor, same list id
    usleep(200 * 1000);
    assert(messagesSent() == 4);
    sentMessage(3, &fkt, &op, &p); assert(fkt == 0xC03 && p == cursorPayload(0x20, kRowPrevious));
    list.wheelTurn(1);                         // the same row again (the F30 repeats 80 per notch): nothing sent
    usleep(200 * 1000);
    assert(messagesSent() == 4);
    assert(list.wheelPress() == FKombiList::kPressPrevious);
    list.update("Next song", FKombiList::kStatePlaying);                  // a title change while it is up re-sends it as a new list
    usleep(200 * 1000);
    assert(messagesSent() == 7);
    sentMessage(4, &fkt, &op, &p); assert(fkt == 0xC02 && p == rowsPayload(0x21, "Next song", FKombiList::kTitleUnits));
    sentMessage(5, &fkt, &op, &p); assert(p == cursorPayload(0x21, kRowPrevious));
    list.wheelTurn(1);                         // a wheel event keeps it up past the press's timeout
    usleep(400 * 1000);
    assert(messagesSent() == 7);
    usleep(400 * 1000);                        // then it times out
    assert(messagesSent() == 10);
    sentMessage(7, &fkt, &op, &p); assert(fkt == 0xC02 && p == clearedRowsPayload(0x22));
    sentMessage(9, &fkt, &op, &p); assert(fkt == 0xC01 && p == headerPayload(0x22, true));
    assert(list.wheelPress() == FKombiList::kPressNone);
    list.update("Third", FKombiList::kStatePlaying);                      // closed: a title change sends nothing
    usleep(200 * 1000);
    assert(messagesSent() == 10);
    list.wheelTurn(-1);                        // closed: a new list
    usleep(200 * 1000);
    assert(messagesSent() == 13);
    sentMessage(10, &fkt, &op, &p); assert(p == rowsPayload(0x23, "Third", FKombiList::kTitleUnits));
    list.update(std::string(), FKombiList::kStatePlaying);                // AA gone: cleared at once
    usleep(200 * 1000);
    assert(messagesSent() == 16 && !list.handlesWheel());
    list.stop();
    assert(messagesSent() == 16);              // nothing up, nothing to clear
    assert(list.sent() == 6 && list.refused() == 0);   // 5 lists + 1 cursor move
}

static void testTitleUnits() {
    fake_dsi::reset();
    unsetenv("NBT_F_KOMBI_LIST_ID");
    setenv("NBT_F_KOMBI_LIST_TITLE_UNITS", "6", 1);
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    list.update("Hooked (Addicted You Might Say)", FKombiList::kStatePlaying);
    list.wheelTurn(1);
    usleep(200 * 1000);
    assert(messagesSent() == 3);
    uint16_t fkt; uint8_t op; Bytes p;
    sentMessage(0, &fkt, &op, &p); assert(p == rowsPayload(0x01, "Hooked", 0));
    list.stop();
    unsetenv("NBT_F_KOMBI_LIST_TITLE_UNITS");
}

static void testFixedId() {
    fake_dsi::reset();
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "500", 1);
    setenv("NBT_F_KOMBI_LIST_ID", "7", 1);
    setenv("NBT_F_KOMBI_LIST_ID_STEP", "0", 1);
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    list.update("Song", FKombiList::kStatePlaying);
    list.wheelTurn(1);
    usleep(800 * 1000);                        // opened, then cleared
    assert(messagesSent() == 6);
    uint16_t fkt; uint8_t op; Bytes p;
    sentMessage(0, &fkt, &op, &p); assert(p == rowsPayload(0x07, "Song", FKombiList::kTitleUnits));
    sentMessage(3, &fkt, &op, &p); assert(p == clearedRowsPayload(0x07));   // the same id
    list.stop();
    unsetenv("NBT_F_KOMBI_LIST_ID_STEP");
}

// Registry as the server sends it: u32 count, then {u16 address, u16 key} pairs.
static void sendRegistry(const uint16_t* pairs, size_t n) {
    std::vector<uint8_t> p;
    most::putLe32(p, (uint32_t)n);
    for (size_t i = 0; i < n; ++i) { most::putLe16(p, pairs[2 * i]); most::putLe16(p, pairs[2 * i + 1]); }
    fake_dsi::data(most::kAttrRegistry, &p[0], (uint32_t)p.size());
}

static void testAutoMode() {
    fake_dsi::reset();
    unsetenv("NBT_F_KOMBI_LIST_ID");
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeAuto));
    most_fixture::startClient(c);
    assert(list.start());
    list.update("Song", FKombiList::kStatePlaying);
    assert(!list.active() && !list.handlesWheel());       // no registry yet: nothing
    list.wheelTurn(1);
    usleep(200 * 1000);
    assert(messagesSent() == 0);
    const uint16_t j29[] = {0x1001, 0x0200, 0x201B, 0xCA00};           // CA/00 but no KOMBI on the ring
    sendRegistry(j29, 2);
    assert(!list.active());
    const uint16_t f30[] = {0x0101, 0x0660, 0x0123, 0x8200, 0x0123, 0xE000, 0x201B, 0xCA00};   // the KOMBI at 0123
    sendRegistry(f30, 4);
    assert(list.active() && list.handlesWheel());
    list.wheelTurn(1);
    usleep(200 * 1000);
    assert(messagesSent() == 3);
    const fake_dsi::Call* last = NULL;
    for (size_t i = 0; i < fake_dsi::calls.size(); ++i)
        if (fake_dsi::calls[i].kind == fake_dsi::Call::kRequest && fake_dsi::calls[i].id == most::kReqProcessMessage)
            last = &fake_dsi::calls[i];
    assert(last && most::rdLe16(&last->payload[4] + 12) == 0x0123);    // sent to the registry's KOMBI
    list.update("Song", FKombiList::kStateStopped);       // AA stopped: the pop-up closes, the wheel is not ours
    usleep(200 * 1000);
    assert(messagesSent() == 6 && !list.handlesWheel());
    list.update("Song", FKombiList::kStatePlaying);
    const uint16_t g30[] = {0x201B, 0xCA00};               // the KOMBI left the ring: off again
    sendRegistry(g30, 1);
    assert(!list.active() && !list.handlesWheel());
    list.stop();
}

static void testPausedWindow() {
    fake_dsi::reset();
    unsetenv("NBT_F_KOMBI_LIST_ID");
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "5000", 1);
    setenv("NBT_F_KOMBI_LIST_PAUSED_MS", "300", 1);
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    list.update("Song", FKombiList::kStatePaused);       // paused: still the source for a while
    assert(list.handlesWheel());
    list.wheelTurn(1);
    usleep(150 * 1000);
    assert(messagesSent() == 3);
    usleep(300 * 1000);                                    // the pause outlived the window: closed, wheel not ours
    assert(messagesSent() == 6 && !list.handlesWheel());
    list.update("Song", FKombiList::kStatePlaying);        // playing again
    assert(list.handlesWheel());
    list.update("Song", FKombiList::kStatePaused);         // a new pause starts a new window
    assert(list.handlesWheel());
    usleep(400 * 1000);
    assert(!list.handlesWheel());
    list.stop();
    unsetenv("NBT_F_KOMBI_LIST_PAUSED_MS");
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "500", 1);
}

static void testFailedSend() {
    fake_dsi::reset();
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    list.update("Song", FKombiList::kStatePlaying);
    fake_dsi::detach();                                    // the MOST link is gone: the client refuses every send
    list.wheelTurn(1);
    usleep(200 * 1000);
    assert(messagesSent() == 0 && list.refused() == 2);    // the list and the clear after it, both refused
    assert(list.wheelPress() == FKombiList::kPressNone);   // nothing was shown, so a press does nothing
    list.stop();
}

// C02 rows sent since message `from` that carry `title` (any list id), and whether a cleared list went out.
static unsigned rowsWithTitle(size_t from, const char* title) {
    unsigned n = 0;
    for (size_t i = from; i < messagesSent(); ++i) {
        uint16_t f; uint8_t o; Bytes p; sentMessage(i, &f, &o, &p);
        for (unsigned id = 0x40; id < 0x60; ++id)
            if (f == 0xC02 && p == rowsPayload((uint8_t)id, title, FKombiList::kTitleUnits)) ++n;
    }
    return n;
}
static bool clearedSince(size_t from) {
    for (size_t i = from; i < messagesSent(); ++i) {
        uint16_t f; uint8_t o; Bytes p; sentMessage(i, &f, &o, &p);
        for (unsigned id = 0x40; id < 0x60; ++id)
            if (f == 0xC02 && p == clearedRowsPayload((uint8_t)id)) return true;
    }
    return false;
}

// NBT_F_KOMBI_LIST_TITLE_SETTLE_MS: a new title goes up at once; only a quick return to the title shown before it
// (the phone sends the old title again for a moment during a skip) and an empty title wait for the window.
static void testTitleSettle() {
    fake_dsi::reset();
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "4000", 1);        // keep the pop-up up through the test
    setenv("NBT_F_KOMBI_LIST_ID", "40", 1);
    setenv("NBT_F_KOMBI_LIST_TITLE_SETTLE_MS", "300", 1);
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    // The first title is usable at once: a wheel turn right after the music starts opens the pop-up.
    list.update("First", FKombiList::kStatePlaying);
    assert(list.handlesWheel());
    list.wheelTurn(-1);
    usleep(150 * 1000);
    assert(rowsWithTitle(0, "First") == 1);
    // A skip: the new title goes up at the worker's next tick, not after the window.
    size_t mark = messagesSent();
    list.update("Second", FKombiList::kStatePlaying);
    usleep(100 * 1000);
    assert(rowsWithTitle(mark, "Second") == 1);
    // The old title comes back for a moment and the new one returns: the old one never reaches the cluster.
    mark = messagesSent();
    list.update("First", FKombiList::kStatePlaying);
    usleep(100 * 1000);
    list.update("Second", FKombiList::kStatePlaying);
    usleep(400 * 1000);
    assert(rowsWithTitle(mark, "First") == 0 && rowsWithTitle(mark, "Second") == 0);   // nothing changed on screen
    // An empty title in a gap between tracks does not close the pop-up; the next title goes up at once.
    mark = messagesSent();
    list.update("", FKombiList::kStatePlaying);
    usleep(100 * 1000);
    list.update("Third", FKombiList::kStatePlaying);
    usleep(100 * 1000);
    assert(!clearedSince(mark) && rowsWithTitle(mark, "Third") == 1);
    // A real return to the previous title (the driver went back a track) shows, at most a window late.
    mark = messagesSent();
    list.update("Second", FKombiList::kStatePlaying);
    usleep(150 * 1000);
    assert(rowsWithTitle(mark, "Second") == 0);            // held: < 300 ms after "Third" went up
    usleep(300 * 1000);
    assert(rowsWithTitle(mark, "Second") == 1);
    // An empty title that stays closes the pop-up once the window has passed.
    mark = messagesSent();
    list.update("", FKombiList::kStatePlaying);
    usleep(150 * 1000);
    assert(!clearedSince(mark));
    usleep(300 * 1000);
    assert(clearedSince(mark));
    list.stop();
    setenv("NBT_F_KOMBI_LIST_TITLE_SETTLE_MS", "0", 1);    // restore for anything after
}

// NBT_F_KOMBI_LIST_STOPPED_MS: Spotify reports stopped between tracks. A stop straight after playing keeps the pop-up
// up for the window, so a skip from it shows the next title; a stop that lasts, or one after a pause, closes it.
static void testStoppedBetweenTracks() {
    fake_dsi::reset();
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "4000", 1);
    setenv("NBT_F_KOMBI_LIST_ID", "40", 1);
    setenv("NBT_F_KOMBI_LIST_STOPPED_MS", "300", 1);
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    list.update("One", FKombiList::kStatePlaying);
    list.wheelTurn(-1);
    usleep(150 * 1000);
    assert(rowsWithTitle(0, "One") == 1);
    // A skip: stopped with the old title, stopped with the new one, then playing. The pop-up stays up throughout
    // and shows the new title.
    size_t mark = messagesSent();
    list.update("One", FKombiList::kStateStopped);
    usleep(100 * 1000);
    list.update("Two", FKombiList::kStateStopped);
    assert(list.handlesWheel());                           // the wheel stays ours through the gap
    usleep(100 * 1000);
    list.update("Two", FKombiList::kStatePlaying);
    usleep(100 * 1000);
    assert(!clearedSince(mark) && rowsWithTitle(mark, "Two") == 1);
    // A stop that lasts past the window closes it.
    mark = messagesSent();
    list.update("Two", FKombiList::kStateStopped);
    usleep(150 * 1000);
    assert(!clearedSince(mark));
    usleep(300 * 1000);
    assert(clearedSince(mark) && !list.handlesWheel());
    // A stop after a pause is not between tracks: no window.
    list.update("Two", FKombiList::kStatePaused);
    list.wheelTurn(-1);
    usleep(150 * 1000);
    mark = messagesSent();
    list.update("Two", FKombiList::kStateStopped);
    usleep(100 * 1000);
    assert(clearedSince(mark));
    list.stop();
    setenv("NBT_F_KOMBI_LIST_STOPPED_MS", "0", 1);         // restore for anything after
}

// Feed a real C03 ConnectionMaster frame the way main.cpp's onConnectionTable does: our AA ConnId (0x1d0) in the table
// means Android Auto owns the source; an empty/transitional table leaves ownership as it was.
static void feedC03(FKombiList& list, const uint8_t* p, size_t n) {
    if (nbt::tableHasConn(p, n, (uint16_t)0x1d0)) list.setSourceOwned(true);   // 0x1d0 = kBrowserEntConn (our AA audio)
    else if (nbt::tableHasAudible(p, n)) list.setSourceOwned(false);
}

// The C03 source signal (setSourceOwned) replaces the pausedMs_ guess: the pop-up follows the real audio source.
// Driven by the actual G30 C03 frames (ivo1bg, #454), where 0x1c1 (TEL_REF) is always present, and the exact user bug:
// after FM -> back to AA while paused, the wheel must show the AA track again, not iDrive's stale FM list.
static void testSourceOwned() {
    fake_dsi::reset();
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "5000", 1);   // long, so nothing times out mid-test
    setenv("NBT_F_KOMBI_LIST_ID", "50", 1);
    setenv("NBT_F_KOMBI_LIST_PAUSED_MS", "0", 1);    // old crutch = 0: proves the C03 signal, not the timeout, shows it
    most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, most::kAny, most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());

    const uint8_t aa[] = {0x00, 0x00, 0x01, 0xc1, 0x00, 0x01, 0xd0, 0x00};   // TEL_REF + AA
    const uint8_t fm[] = {0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0xc1, 0x00};   // FM + TEL_REF, AA gone

    // AA owns the source and is playing: the wheel opens our pop-up.
    feedC03(list, aa, sizeof(aa));
    list.update("Song", FKombiList::kStatePlaying);
    assert(list.handlesWheel());
    list.wheelTurn(-1);
    usleep(200 * 1000);
    assert(messagesSent() == 3);

    // Pick FM: 0x1d0 leaves the table and the phone reports paused. Our open pop-up is cleared and the wheel is no
    // longer ours, so iDrive's FM station list is left alone.
    feedC03(list, fm, sizeof(fm));
    list.update("Song", FKombiList::kStatePaused);
    usleep(200 * 1000);
    assert(messagesSent() == 6);                 // the list was cleared (C02 + C03 + C01)
    assert(!list.handlesWheel());
    list.wheelTurn(-1);                          // a wheel step while FM owns the source opens nothing of ours
    usleep(200 * 1000);
    assert(messagesSent() == 6);

    // Back to AA, still paused (no auto-resume): 0x1d0 is in the table again, so the wheel is ours and the pop-up
    // shows the AA track again - even with PAUSED_MS=0, which under the old play-state path would have hidden it.
    feedC03(list, aa, sizeof(aa));
    assert(list.handlesWheel());
    list.wheelTurn(-1);
    usleep(200 * 1000);
    assert(messagesSent() == 9);                 // our AA pop-up opens again

    // Session end: clearSourceSignal() drops the C03 signal so the pop-up falls back to play-state (no carry-over).
    feedC03(list, fm, sizeof(fm));
    assert(!list.handlesWheel());                // FM owns per the signal -> not ours
    list.update("Song", FKombiList::kStatePlaying);
    assert(!list.handlesWheel());                // signal still says not-owned, overriding the play state
    list.clearSourceSignal();
    assert(list.handlesWheel());                 // signal forgotten -> play-state fallback (playing) shows again
    list.stop();
}

int main() {
    // The mechanics tests below expect a title to apply at once; the settle window is exercised on its own in
    // testTitleSettle(). Off here so the rest stay deterministic without 400 ms waits.
    setenv("NBT_F_KOMBI_LIST_TITLE_SETTLE_MS", "0", 1);
    setenv("NBT_F_KOMBI_LIST_STOPPED_MS", "0", 1);         // likewise the stop between tracks (testStoppedBetweenTracks)
    testCapturedBytes();
    testUtf16();
    testClientStatusOptIn();
    testWorker();
    testFixedId();
    testTitleUnits();
    testAutoMode();
    testPausedWindow();
    testFailedSend();
    testTitleSettle();
    testStoppedBetweenTracks();
    testSourceOwned();
    printf("test_f_kombi_list OK\n");
    return 0;
}
