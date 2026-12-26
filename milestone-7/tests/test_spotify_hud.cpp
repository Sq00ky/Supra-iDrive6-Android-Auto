// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Fake phone on loopback. The client and phone take turns, so poll() must never wait for a reply.
#include "cluster/spotify_hud.hpp"
#include "cluster/f_kombi_list.hpp"
#include "most_fixture.hpp"
#include <algorithm>
#include <assert.h>
#include <stdlib.h>
#include <netinet/in.h>
#include <openssl/hmac.h>
#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>

using namespace nbt::fkombi;
using std::string;
const char* const kKey = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";

static string packet(const string& body) {
    unsigned char key[32], mac[EVP_MAX_MD_SIZE];
    for (unsigned i = 0; i < sizeof(key); ++i) key[i] = i;
    unsigned n = 0;
    assert(HMAC(EVP_sha256(), key, sizeof(key), (const unsigned char*)body.data(), body.size(), mac, &n));
    assert(n == 32);
    return string((const char*)mac, n) + body;
}

static string getNonce(int phone, sockaddr_in& car) {
    char buf[256];
    socklen_t len = sizeof(car);
    ssize_t n = recvfrom(phone, buf, sizeof(buf), 0, (sockaddr*)&car, &len);
    assert(n == 32 + 4 + 32 + 1);
    const string nonce(buf + 36, 32);
    assert(nonce.find_first_not_of("0123456789abcdef") == string::npos);
    assert(string(buf, n) == packet("GET " + nonce + "\n"));
    return nonce;
}

static void reply(int phone, const sockaddr_in& car, const string& data) {
    assert(sendto(phone, data.data(), data.size(), 0, (const sockaddr*)&car, sizeof(car)) == (ssize_t)data.size());
}

static void waitForSend(FKombiList& list, unsigned n) {
    for (int i = 0; i < 100 && list.sent() < n; ++i) usleep(10000);
    assert(list.sent() == n);
}

static Bytes latest(uint16_t fkt) {
    const std::vector<fake_dsi::Call> calls = fake_dsi::snapshot();
    for (size_t i = calls.size(); i > 0; --i) {
        const fake_dsi::Call& c = calls[i-1];
        if (c.kind == fake_dsi::Call::kRequest && c.id == nbt::most::kReqProcessMessage &&
            nbt::most::rdLe16(&c.payload[4+18]) == fkt)
            return Bytes(c.payload.begin() + 4 + 32, c.payload.end());
    }
    assert(false);
    return Bytes();
}

static bool hasTitle(const Bytes& rows, const string& title) {
    const Bytes text = utf16be(title, 25);
    return std::search(rows.begin(), rows.end(), text.begin(), text.end()) != rows.end();
}

static void handler(const nbt::most::View&, void*) {}

// Exercise the actual F-series worker, with both a fake phone and the MOST test fixture.
static void testWheel(int phone, uint32_t ip) {
    fake_dsi::reset();
    setenv("NBT_SPOTIFY_PSK", kKey, 1);
    setenv("NBT_F_KOMBI_LIST_ID", "20", 1);
    setenv("NBT_F_KOMBI_LIST_SHOW_MS", "4000", 1);
    nbt::most::Client c;
    FKombiList list;
    assert(c.addRoute(0x82, 0, nbt::most::kAny, nbt::most::kAny, &handler, NULL));
    assert(list.attach(c, FKombiList::kModeOn));
    most_fixture::startClient(c);
    assert(list.start());
    list.setPhone(ip);
    list.update("Now", FKombiList::kStatePlaying, "Artist");
    sockaddr_in car = {};
    const string nonce = getNonce(phone, car);
    const string gen(32, 'a');
    reply(phone, car, packet("LIST " + nonce + " " + gen + " 2\nArtist\nFirst\nSecond\nNow\nFourth\nFifth\n"));
    usleep(150000);
    assert(list.sent() == 0);
    assert(!list.wheelTurn(-1));
    waitForSend(list, 1);
    assert(latest(kFktRows) == rowsPayload(0x20, "Now", 25));
    assert(list.wheelPress() == FKombiList::kPressNext);
    assert(list.wheelTurn(-1));
    waitForSend(list, 2);
    assert(hasTitle(latest(kFktRows), "Fourth") && hasTitle(latest(kFktRows), "Fifth"));
    assert(latest(kFktCursor) == cursorPayload(0x21, 2));
    list.wheelTurn(1);                       // back onto the Next shortcut
    waitForSend(list, 3);
    assert(latest(kFktRows) == rowsPayload(0x22, "Now", 25));
    list.wheelTurn(1);
    waitForSend(list, 4);
    assert(list.wheelPress() == FKombiList::kPressPrevious);
    list.wheelTurn(4);                       // roll up past the start, clamp to First
    waitForSend(list, 5);
    assert(latest(kFktCursor) == cursorPayload(0x23, 1));
    assert(hasTitle(latest(kFktRows), "First") && hasTitle(latest(kFktRows), "Second"));
    assert(list.wheelPress() == FKombiList::kPressPlaylist);
    assert(list.wheelPress() == FKombiList::kPressNone);
    char buf[256];
    const ssize_t n = recv(phone, buf, sizeof(buf), 0);
    assert(n > 0 && string(buf, n) == packet("PLAY " + nonce + " " + gen + " 0\n"));
    waitForSend(list, 6);
    assert(latest(kFktRows) == clearedRowsPayload(0x24));
    list.wheelTurn(-1);                      // no fresh list: original two actions still work
    waitForSend(list, 7);
    list.wheelTurn(-1);
    assert(list.wheelPress() == FKombiList::kPressNext);
    // A different source taking the speakers between the roll and press must cancel the choice.
    const string fresh = getNonce(phone, car);
    reply(phone, car, packet("LIST " + fresh + " " + string(32, 'b') + " 0\nArtist\nNow\nLast\n"));
    usleep(150000);
    assert(list.wheelTurn(-1));
    waitForSend(list, 8);
    assert(hasTitle(latest(kFktRows), "Last") && latest(kFktCursor) == cursorPayload(0x26, 3));
    list.setSourceOwned(false);
    assert(!list.handlesWheel() && list.wheelPress() == FKombiList::kPressNone);
    waitForSend(list, 9);
    assert(latest(kFktRows) == clearedRowsPayload(0x27));
    assert(recv(phone, buf, sizeof(buf), MSG_DONTWAIT) < 0);
    list.stop();
}

int main() {
    alarm(10); // Bound a regression to blocking I/O or a missing request.
    const int phone = socket(AF_INET, SOCK_DGRAM, 0);
    assert(phone >= 0);
    sockaddr_in addr = {}, car = {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(52831);
    assert(bind(phone, (sockaddr*)&addr, sizeof(addr)) == 0);

    assert(!SpotifyHud(NULL).enabled() && !SpotifyHud("bad").enabled());
    SpotifyHud hud(kKey);
    assert(hud.enabled());
    Playlist list;
    const uint32_t ip = addr.sin_addr.s_addr;
    const uint32_t start = 0xfffffc00u; // Poll and expiry cross the millisecond clock wrap.
    assert(!hud.poll(ip, start, list));
    const string nonce = getNonce(phone, car);
    const string generation = "0123456789abcdef0123456789abcdef";
    const string prefix = "LIST " + nonce + " " + generation + " ";
    const string valid = packet(prefix + "1\nArtist\nFirst\nSecond\nThird\n");

    string badMac = valid;
    badMac[0] ^= 1;
    reply(phone, car, badMac);
    assert(!hud.poll(ip, start + 1, list));
    const string invalid[] = {"2\nArtist\nA\nB\n", "0\nArtist\nA\nB", "0\nArtist\nA\n\n",
                              "0\nArtist\nA\nB\tC\n", "0\nArtist\nA\n" + string(97, 'b') + "\n"};
    for (unsigned i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i) {
        reply(phone, car, packet(prefix + invalid[i]));
        assert(!hud.poll(ip, start + 2 + i, list));
    }
    assert(list.titles.empty() && list.generation.empty());
    reply(phone, car, valid);
    assert(hud.poll(ip, start + 100, list));
    assert(list.nonce == nonce && list.generation == generation && list.requested == start);
    assert(list.artist == "Artist" && list.current == 1 && list.titles.size() == 3);
    assert(list.titles[0] == "First" && list.titles[1] == "Second" && list.titles[2] == "Third");
    assert(!hud.play(list, 1, start + 101) && !hud.play(list, 3, start + 101));
    assert(hud.play(list, 2, start + 102));
    char buf[256];
    const ssize_t n = recv(phone, buf, sizeof(buf), 0);
    assert(n > 0 && string(buf, n) == packet("PLAY " + nonce + " " + generation + " 2\n"));

    assert(!hud.poll(ip, start + 1999, list));
    assert(!hud.poll(ip, start + 2000, list));
    const string next = getNonce(phone, car);
    assert(next != nonce);
    reply(phone, car, valid); // Authenticated, but for the previous request.
    assert(!hud.poll(ip, start + 2001, list) && list.requested == start);
    assert(!hud.poll(ip, start + 4000, list));
    const string last = getNonce(phone, car);
    assert(list.fresh(start + 4499) && !list.fresh(start + 4500));
    assert(!hud.play(list, 2, start + 4500));
    reply(phone, car, packet("EMPTY " + last + "\n"));
    assert(hud.poll(ip, start + 4501, list));
    assert(!list.fresh(start + 4501) && list.titles.empty() && list.generation.empty());
    testWheel(phone, ip);
    close(phone);
    puts("test_spotify_hud OK");
    return 0;
}
