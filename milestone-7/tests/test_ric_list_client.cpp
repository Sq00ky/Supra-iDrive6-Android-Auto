// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the own "now playing" list client (src/cluster/ric_list_client.cpp) end to end against a fake KOMBI on
// loopback. The fake speaks the parts of SOME/IP 0xB00E the client uses and nothing else; it answers every request
// TWICE like the emulated Supra does, and can refuse frames, hand out iDrive's model ids, and drop the connection.
//
// Covered: the create reply walk (handle, list model, text range), duplicate answers dropped by session, the frame
// order of one open group (texts, list, cursor 0x13, state 0x2E, commit - twice) and of a silent one (texts, list,
// commit: no 0x2E), 0x21 / 0x22 / 0x27 refusals (dispose, backoff, give up after three), a track change rate-limited to
// one group per 500 ms, reconnect after the link drops, dispose on stop, the fail-closed path when a reply hands us
// iDrive's own list models, and the kl3 behaviour: rows Previous / title / Next with the title row display-only (the
// cursor only ever on Previous or Next, starting on Next, no play/pause), a track change or pause that does not open
// the pop-up unless NBT_KOMBI_LIST_SHOW_ON_TRACK is on, the fade (0x2E = 0xFFFFFFFF, instance kept) and the wheel's
// reopen, the wheel's cursor steps and press actions, and a selection notification from the KOMBI.
#include "cluster/ric_list_client.hpp"

#include <assert.h>
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>

#include <vector>

using namespace nbt;
using namespace nbt::ricown;

namespace {

uint32_t monoMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000));
}

struct Req {
    uint16_t method, client, session;
    Bytes body;
    Req() : method(0), client(0), session(0) {}
};

// ---- the fake KOMBI ----------------------------------------------------------------------------------------------
class FakeKombi {
public:
    FakeKombi()
        : listenFd_(-1), port_(0), stop_(false), dup_(false), createRc_(0), modelRc_(0), closeAfter_(0),
          idriveReply_(false), handle_(0x64), eventAfter_(0), eventRow_(0), conns_(0), served_(0) {
        pthread_mutex_init(&mu_, NULL);
        pthread_cond_init(&cv_, NULL);
    }
    ~FakeKombi() {
        shutdown();
        pthread_cond_destroy(&cv_);
        pthread_mutex_destroy(&mu_);
    }

    void setDup(bool v) { dup_ = v; }
    void setCreateRc(uint8_t rc) { createRc_ = rc; }
    void setModelRc(uint8_t rc) { modelRc_ = rc; }      // refuses the 0x000B list frame with that return code
    void setCloseAfter(unsigned n) { closeAfter_ = n; } // 0 = keep the connection
    void setIdriveReply(bool v) { idriveReply_ = v; }
    void setHandle(uint32_t h) { handle_ = h; }
    // Send ONE unsolicited 0x2C selection notification (row) after the n-th request on a connection.
    void setEventAfter(unsigned n, unsigned row) { eventAfter_ = n; eventRow_ = row; }

    bool start() {
        listenFd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (listenFd_ < 0) return false;
        int one = 1;
        setsockopt(listenFd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
        struct sockaddr_in a;
        memset(&a, 0, sizeof(a));
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = 0;
        if (bind(listenFd_, (struct sockaddr*)&a, sizeof(a)) != 0) return false;
        socklen_t l = sizeof(a);
        if (getsockname(listenFd_, (struct sockaddr*)&a, &l) != 0) return false;
        port_ = ntohs(a.sin_port);
        if (listen(listenFd_, 4) != 0) return false;
        return pthread_create(&th_, NULL, &FakeKombi::stub, this) == 0;
    }

    void shutdown() {
        pthread_mutex_lock(&mu_);
        if (stop_) { pthread_mutex_unlock(&mu_); return; }
        stop_ = true;
        pthread_cond_broadcast(&cv_);
        pthread_mutex_unlock(&mu_);
        pthread_join(th_, NULL);
        if (listenFd_ >= 0) { close(listenFd_); listenFd_ = -1; }
    }

    uint16_t port() const { return port_; }
    unsigned count() { pthread_mutex_lock(&mu_); const unsigned n = (unsigned)reqs_.size(); pthread_mutex_unlock(&mu_); return n; }
    unsigned connections() { pthread_mutex_lock(&mu_); const unsigned n = conns_; pthread_mutex_unlock(&mu_); return n; }
    unsigned countMethod(uint16_t m) {
        pthread_mutex_lock(&mu_);
        unsigned n = 0;
        for (size_t i = 0; i < reqs_.size(); ++i) if (reqs_[i].method == m) ++n;
        pthread_mutex_unlock(&mu_);
        return n;
    }
    Req at(unsigned i) {
        pthread_mutex_lock(&mu_);
        const Req r = i < reqs_.size() ? reqs_[i] : Req();
        pthread_mutex_unlock(&mu_);
        return r;
    }
    std::vector<Req> snapshot() {
        pthread_mutex_lock(&mu_);
        const std::vector<Req> r = reqs_;
        pthread_mutex_unlock(&mu_);
        return r;
    }
    // Waits until at least n requests have been recorded; false on timeout.
    bool waitFor(unsigned n, int timeoutMs) {
        const uint32_t end = monoMs() + (uint32_t)timeoutMs;
        pthread_mutex_lock(&mu_);
        while (reqs_.size() < n) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_nsec += 20 * 1000000L;
            if (ts.tv_nsec >= 1000000000L) { ts.tv_sec += 1; ts.tv_nsec -= 1000000000L; }
            pthread_cond_timedwait(&cv_, &mu_, &ts);
            if ((int32_t)(monoMs() - end) >= 0) { pthread_mutex_unlock(&mu_); return false; }
        }
        pthread_mutex_unlock(&mu_);
        return true;
    }

private:
    static void* stub(void* self) { static_cast<FakeKombi*>(self)->run(); return NULL; }

    bool stopRequested() {
        pthread_mutex_lock(&mu_);
        const bool s = stop_;
        pthread_mutex_unlock(&mu_);
        return s;
    }

    void run() {
        while (!stopRequested()) {
            struct pollfd p;
            p.fd = listenFd_; p.events = POLLIN; p.revents = 0;
            if (poll(&p, 1, 50) <= 0) continue;
            const int fd = accept(listenFd_, NULL, NULL);
            if (fd < 0) continue;
            pthread_mutex_lock(&mu_);
            ++conns_;
            pthread_mutex_unlock(&mu_);
            serve(fd);
            close(fd);
        }
    }

    // One SOME/IP message; false on EOF / error / the run's stop.
    bool readMsg(int fd, Bytes& m) {
        uint8_t h[16];
        size_t got = 0;
        while (got < 16) {
            fd_set r;
            FD_ZERO(&r);
            FD_SET(fd, &r);
            struct timeval tv = { 0, 100000 };
            const int sr = select(fd + 1, &r, NULL, NULL, &tv);
            if (sr < 0) { if (errno == EINTR) continue; return false; }
            if (sr == 0) { if (stopRequested()) return false; continue; }
            const ssize_t n = recv(fd, h + got, 16 - got, 0);
            if (n <= 0) return false;
            got += (size_t)n;
        }
        const uint32_t len = ((uint32_t)h[4] << 24) | ((uint32_t)h[5] << 16) | ((uint32_t)h[6] << 8) | h[7];
        if (len > 4096) return false;
        m.assign(h, h + 16);
        m.resize(16 + len - 8);
        size_t off = 16;
        while (off < m.size()) {
            fd_set r;
            FD_ZERO(&r);
            FD_SET(fd, &r);
            struct timeval tv = { 0, 500000 };
            const int sr = select(fd + 1, &r, NULL, NULL, &tv);
            if (sr < 0) { if (errno == EINTR) continue; return false; }
            if (sr == 0) { if (stopRequested()) return false; continue; }
            const ssize_t n = recv(fd, &m[off], m.size() - off, 0);
            if (n <= 0) return false;
            off += (size_t)n;
        }
        return true;
    }

    static void entry(Bytes& a, uint32_t kind, uint32_t modelId, uint8_t count, uint32_t firstId, const Bytes& params) {
        riclist::put32(a, (uint32_t)(10 + params.size()));
        riclist::put32(a, kind);
        a.push_back((uint8_t)kind);
        riclist::put32(a, modelId);
        a.push_back(count);
        riclist::put32(a, firstId);
        a.insert(a.end(), params.begin(), params.end());
    }

    Bytes createPayload() const {
        const uint32_t listModel = idriveReply_ ? 0x0000006Bu : 0x30000000u;
        Bytes a;
        Bytes tp;                                   // a text model: u16 maxText
        tp.push_back(0); tp.push_back(30);
        entry(a, 36, 0x03000000u, 100, 0x03000000u, tp);
        Bytes lp;                                   // a list shape: 4 zeros, rows, cols, u16 maxText, 4 zeros
        lp.push_back(0); lp.push_back(0); lp.push_back(0); lp.push_back(0);
        lp.push_back(3); lp.push_back(2);
        lp.push_back(0); lp.push_back(30);
        lp.push_back(0); lp.push_back(0); lp.push_back(0); lp.push_back(0);
        entry(a, 12, listModel, 1, listModel, lp);
        Bytes none;
        entry(a, 1, 0x13000000u, 1, 0x13000000u, none);   // focus / cursor
        entry(a, 1, 0x2C000000u, 1, 0x2C000000u, none);   // selection
        if (idriveReply_) entry(a, 1, 0x00000065u, 1, 0x00000065u, none);   // iDrive's state model
        Bytes p;
        riclist::put32(p, handle_);
        riclist::put32(p, (uint32_t)a.size());
        p.insert(p.end(), a.begin(), a.end());
        return p;
    }

    void sendReply(int fd, const Bytes& req, uint8_t rc, const Bytes& payload) {
        Bytes m;
        m.push_back(req[0]); m.push_back(req[1]);          // service
        m.push_back(req[2]); m.push_back(req[3]);          // method
        riclist::put32(m, (uint32_t)(8 + payload.size()));
        m.push_back(req[8]); m.push_back(req[9]);          // client
        m.push_back(req[10]); m.push_back(req[11]);        // session
        m.push_back(0x01); m.push_back(0x01);
        m.push_back(rc ? 0x81 : 0x80); m.push_back(rc);     // ERROR reply when refused
        m.insert(m.end(), payload.begin(), payload.end());
        send(fd, &m[0], m.size(), 0);
        if (dup_) send(fd, &m[0], m.size(), 0);
    }

    void serve(int fd) {
        unsigned onConn = 0;
        for (;;) {
            Bytes m;
            if (!readMsg(fd, m)) return;
            Req r;
            r.method = (uint16_t)((m[2] << 8) | m[3]);
            r.client = (uint16_t)((m[8] << 8) | m[9]);
            r.session = (uint16_t)((m[10] << 8) | m[11]);
            r.body.assign(m.begin() + 16, m.end());
            pthread_mutex_lock(&mu_);
            reqs_.push_back(r);
            ++served_;
            pthread_cond_broadcast(&cv_);
            pthread_mutex_unlock(&mu_);

            uint8_t rc = 0;
            Bytes payload;
            if (r.method == 0x0001) {
                rc = createRc_;
                if (!rc) payload = createPayload();
            } else if (r.method == 0x000B && modelRc_) {
                rc = modelRc_;
            }
            sendReply(fd, m, rc, payload);
            ++onConn;
            if (eventAfter_ && onConn == eventAfter_) {
                // An EVENT / NOTIFICATION (message type 0x02) carrying a 0x2C selection on our instance, the shape the
                // KOMBI would use if it ever reported a row back (no J29 capture has one).
                Bytes ev;
                ev.push_back(0xB0); ev.push_back(0x0E);
                ev.push_back(0x00); ev.push_back(0x02);
                riclist::put32(ev, 8 + 24);
                ev.push_back(0x7E); ev.push_back(0x01);
                ev.push_back(0x00); ev.push_back(0x01);
                ev.push_back(0x01); ev.push_back(0x01); ev.push_back(0x02); ev.push_back(0x00);
                Bytes b = cursorBody(0x64, 0x2C000000u, (uint16_t)eventRow_);
                b[8] = 0x2C;
                ev.insert(ev.end(), b.begin(), b.end());
                send(fd, &ev[0], ev.size(), 0);
            }
            if (closeAfter_ && onConn >= closeAfter_) return;
        }
    }

    int listenFd_;
    uint16_t port_;
    pthread_t th_;
    pthread_mutex_t mu_;
    pthread_cond_t cv_;
    bool stop_, dup_;
    uint8_t createRc_, modelRc_;
    unsigned closeAfter_;
    bool idriveReply_;
    uint32_t handle_;
    unsigned eventAfter_, eventRow_;
    unsigned conns_, served_;
    std::vector<Req> reqs_;
};

// ---- helpers -----------------------------------------------------------------------------------------------------
std::string utf16At(const Bytes& body, size_t at) {
    std::string out;
    for (size_t i = at; i + 1 < body.size(); i += 2) {
        const uint16_t u = (uint16_t)(((uint16_t)body[i] << 8) | body[i + 1]);
        if (!u) break;
        if (u < 0x80) out += (char)u;
        else if (u < 0x800) { out += (char)(0xC0 | (u >> 6)); out += (char)(0x80 | (u & 0x3F)); }
        else { out += (char)(0xE0 | (u >> 12)); out += (char)(0x80 | ((u >> 6) & 0x3F)); out += (char)(0x80 | (u & 0x3F)); }
    }
    return out;
}

// The row texts of one text frame: head(17) + model id, type, 6, length byte, BOM, UTF-16BE.
std::string textOf(const Bytes& body) {
    if (body.size() < 32 || body[28] != 0xFE || body[29] != 0xFF) return std::string("<no BOM>");
    return utf16At(body, 30);
}

bool waitClients(unsigned want, KombiListClient& c, int timeoutMs) {
    const uint32_t end = monoMs() + (uint32_t)timeoutMs;
    while (c.groups() < want) {
        if ((int32_t)(monoMs() - end) >= 0) return false;
        usleep(10000);
    }
    return true;
}

bool waitGaveUp(KombiListClient& c, int timeoutMs) {
    const uint32_t end = monoMs() + (uint32_t)timeoutMs;
    while (!c.gaveUp()) {
        if ((int32_t)(monoMs() - end) >= 0) return false;
        usleep(10000);
    }
    return true;
}

// The frame order every group must have, twice: four texts, the list, the cursor, the 0x2E state, the commit.
void checkGroupOrder(const std::vector<Req>& r, size_t from) {
    assert(r.size() >= from + 16);
    for (int round = 0; round < 2; ++round) {
        const size_t base = from + (size_t)round * 8;
        for (int i = 0; i < 4; ++i) assert(r[base + (size_t)i].method == 0x0003);
        assert(r[base + 4].method == 0x000B);
        assert(r[base + 5].method == 0x0009);
        assert(r[base + 6].method == 0x0009);
        assert(r[base + 7].method == 0x0004);
        assert(get32(r[base + 5].body, 4) == 0x13000000u);        // the cursor, iDrive's 24-byte body
        assert(r[base + 5].body[8] == 0x13 && r[base + 5].body.size() == 24);
        assert(((unsigned)r[base + 5].body[22] << 8 | r[base + 5].body[23]) == 2);   // on Next, never the title
        assert(get32(r[base + 6].body, 4) == 0x2E000000u);        // the state frame
        assert(get32(r[base + 6].body, 22) == 0x30000000u);       // listed = our list
    }
}

// ---- tests -------------------------------------------------------------------------------------------------------
void testCreateAndGroup() {
    FakeKombi fake;
    fake.setDup(true);                 // the Supra answers every request twice
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowOnTrack(true);            // this test is about the open group; the default (silent) is testNoOpenOnTrack
    assert(c.start("127.0.0.1", fake.port()));
    assert(c.handle() == 0);           // nothing before a create reply
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));

    assert(c.handle() == 0x64);
    assert(c.listModel() == 0x30000000u);
    assert(c.stateModel() == 0x2E000000u);
    assert(c.textBase() == 0x03000000u);
    assert(c.textCount() == 100);
    assert(c.creates() == 1);

    const std::vector<Req> r = fake.snapshot();
    assert(r.size() >= 1 + 16);
    assert(r[0].method == 0x0001 && r[0].client == 0x7E01);
    assert(r[0].body == createStringsBody(kNameList, kNameListControl, std::string(), kRows, kCols, kMaxText));
    checkGroupOrder(r, 1);
    assert(textOf(r[1].body) == "Spotify - Daft Punk");  // header: "App - Artist" when the whole line fits 30 units
    assert(textOf(r[2].body) == "Previous");
    assert(textOf(r[3].body) == "Around the World");    // the title row
    assert(textOf(r[4].body) == "Next");
    assert(get32(r[1].body, 4) == 0x03000020u);         // our own text indices, above iDrive's 1..6
    // the list names our three row texts and our header
    const size_t lp = 17 + 25;
    assert(get32(r[5].body, 4) == 0x30000000u && r[5].body[8] == 0x30);
    assert(get32(r[5].body, lp + 9) == 0x03000021u);
    assert(get32(r[5].body, lp + 14 + 9) == 0x03000022u);
    assert(get32(r[5].body, lp + 28 + 9) == 0x03000023u);
    // every model frame carries our handle, never iDrive's (the create body starts with a string length)
    for (size_t i = 1; i < r.size(); ++i) assert(get32(r[i].body, 0) == 0x64);

    // The duplicate answers are dropped by session, not taken for the next frame's answer: the group completed and at
    // least one second copy was read and thrown away.
    const uint32_t end = monoMs() + 2000;
    while (c.dropped() == 0 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(c.dropped() >= 1);

    // stop: the pop-up is closed (0x2E = 0xFFFFFFFF) and our instance disposed, on the same socket.
    c.stop();
    const std::vector<Req> after = fake.snapshot();
    assert(after.size() >= r.size() + 2);
    const Req close = after[after.size() - 2], dis = after[after.size() - 1];
    assert(close.method == 0x0009 && get32(close.body, 4) == 0x2E000000u);
    assert(get32(close.body, 22) == 0xFFFFFFFFu);
    assert(dis.method == 0x0007 && dis.body.size() == 4 && get32(dis.body, 0) == 0x64);
    assert(!c.running());
    fake.shutdown();
    printf("testCreateAndGroup OK\n");
}

void testRateLimitAndTrackChange() {
    FakeKombi fake;
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowOnTrack(true);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));

    const uint32_t t0 = monoMs();
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", true);
    assert(waitClients(2, c, 5000));
    const uint32_t gap = monoMs() - t0;
    assert(gap >= 450);                 // the 500 ms rate limit, less scheduling slack

    const std::vector<Req> r = fake.snapshot();
    // the second group is the last 8 frames (its second round): header, Previous, the new title, Next
    const size_t base = r.size() - 8;
    assert(textOf(r[base + 0].body) == "Spotify - Daft Punk");
    assert(textOf(r[base + 1].body) == "Previous");
    assert(textOf(r[base + 2].body) == "One More Time");
    assert(textOf(r[base + 3].body) == "Next");

    // the same state again changes nothing: no third group
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", true);
    usleep(700000);
    assert(c.groups() == 2);

    c.stop();
    fake.shutdown();
    printf("testRateLimitAndTrackChange OK\n");
}

void testRefusal(uint8_t rc) {
    FakeKombi fake;
    fake.setHandle(0x77);               // not iDrive's 0x64: nothing may ever address that handle
    fake.setModelRc(rc);
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(300);
    c.setBackoffMs(50, 50);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitGaveUp(c, 6000));
    assert(c.refusals() == 3);
    assert(c.gaveUp());
    assert(fake.countMethod(0x0001) == 3);          // one create per attempt, then given up
    assert(fake.countMethod(0x000B) == 3);          // the refused list, once per attempt
    assert(fake.countMethod(0x0007) == 3);          // every refusal disposed our own instance
    const std::vector<Req> r = fake.snapshot();
    for (size_t i = 0; i < r.size(); ++i) {
        if (r[i].method != 0x0001) assert(get32(r[i].body, 0) == 0x77);   // our handle, never iDrive's 0x64
        if (r[i].method == 0x0007) assert(r[i].body.size() == 4);
    }
    c.stop();
    fake.shutdown();
    printf("testRefusal(0x%02X) OK\n", rc);
}

void testReconnect() {
    FakeKombi fake;
    fake.setCloseAfter(17);             // a whole create + group (1 + 16 frames), then the link is gone
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(300);
    c.setBackoffMs(100, 100);
    c.setShowOnTrack(true);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 8000));
    const uint32_t end = monoMs() + 4000;
    while (fake.connections() < 2 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(fake.connections() >= 2);    // a second connection was made
    assert(c.creates() >= 2);           // and the instance was created again on it
    assert(c.groups() >= 1);
    c.stop();
    fake.shutdown();
    printf("testReconnect OK\n");
}

void testIdriveReplyFailClosed() {
    FakeKombi fake;
    fake.setIdriveReply(true);          // handle 0x64, list model 0x6B, state model 0x65: iDrive's own instance
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(300);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitGaveUp(c, 4000));
    assert(fake.count() == 1);          // only the create: nothing was written to it
    assert(fake.countMethod(0x0007) == 0);   // and no dispose - that would tear iDrive's list down
    assert(c.refusals() == 0);
    c.stop();
    fake.shutdown();
    printf("testIdriveReplyFailClosed OK\n");
}

// The fade: 0x2E listed = 0xFFFFFFFF after showMs, the instance and the socket stay (no dispose, no create on the way
// back), and the next track change reopens the same instance.
void testFadeAndReopen() {
    FakeKombi fake;
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowMs(350);
    c.setShowOnTrack(true);            // a track change reopens here; the default keeps it shut (testNoOpenOnTrack)
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));
    assert(c.shown());

    uint32_t end = monoMs() + 3000;
    while (c.fades() == 0 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(c.fades() == 1);
    assert(!c.shown());
    assert(c.creates() == 1);
    assert(fake.countMethod(0x0007) == 0);                 // the instance was NOT disposed
    assert(fake.connections() == 1);                       // and the socket is the same one
    std::vector<Req> r = fake.snapshot();
    assert(r.size() >= 2);
    assert(r[r.size() - 2].method == 0x0009);              // 0x2E = 0xFFFFFFFF
    assert(get32(r[r.size() - 2].body, 4) == 0x2E000000u);
    assert(get32(r[r.size() - 2].body, 22) == 0xFFFFFFFFu);
    assert(r[r.size() - 1].method == 0x0004);              // + the commit

    const unsigned before = fake.count();
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", true);
    assert(waitClients(2, c, 5000));
    assert(c.shown());
    assert(c.creates() == 1);                              // reopened on the same instance
    assert(fake.countMethod(0x0001) == 1);
    r = fake.snapshot();
    bool opened = false;
    for (size_t i = before; i < r.size(); ++i)
        if (r[i].method == 0x0009 && get32(r[i].body, 4) == 0x2E000000u && get32(r[i].body, 22) == 0x30000000u)
            opened = true;
    assert(opened);
    c.stop();
    fake.shutdown();
    printf("testFadeAndReopen OK\n");
}

// A paused track keeps the instance and redraws once (then the fade takes it down): only "nothing to show" disposes.
void testPauseKeepsInstance() {
    FakeKombi fake;
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowMs(60000);
    c.setShowOnTrack(true);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", false);   // paused
    assert(waitClients(2, c, 5000));
    assert(fake.countMethod(0x0007) == 0);                 // no dispose on pause
    assert(c.shown());
    c.update(std::string(), std::string(), std::string(), std::string(), false);   // AA ended
    const uint32_t end = monoMs() + 2000;
    while (fake.countMethod(0x0007) == 0 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(fake.countMethod(0x0007) == 1);                 // disposed once, on the disconnect
    assert(!c.shown());
    c.stop();
    fake.shutdown();
    printf("testPauseKeepsInstance OK\n");
}

// The wheel: the press acts on the row the cursor is on, a turn moves the cursor and commits list + cursor + state,
// the top and bottom rows clamp.
void testWheelCursorAndPress() {
    FakeKombi fake;
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowMs(60000);
    c.setShowOnTrack(true);            // the wheel tests want the pop-up already up
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));
    assert(c.cursorRow() == 2);                            // Next: the title row is never a cursor position
    assert(c.wheelPress() == KombiListClient::kPressNext);

    // The pure step: up lands on Previous, down lands on Next, and that is the clamp at both ends too.
    assert(KombiListClient::rowAfterTurn(2, 1) == 0);
    assert(KombiListClient::rowAfterTurn(0, 1) == 0);      // still Previous
    assert(KombiListClient::rowAfterTurn(0, -1) == 2);
    assert(KombiListClient::rowAfterTurn(2, -1) == 2);     // still Next

    const unsigned before = fake.count();
    c.wheelTurn(1);                                        // up: Previous, skipping the title row
    assert(c.cursorRow() == 0);
    uint32_t end = monoMs() + 3000;
    while (c.cursorMoves() == 0 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(c.cursorMoves() == 1);
    std::vector<Req> r = fake.snapshot();
    assert(r.size() >= before + 4);
    const size_t b = r.size() - 4;
    assert(r[b].method == 0x000B);                                    // the list
    assert(r[b + 1].method == 0x0009 && get32(r[b + 1].body, 4) == 0x13000000u);
    assert(r[b + 1].body.size() == 24 && r[b + 1].body[8] == 0x13);
    assert((((unsigned)r[b + 1].body[22] << 8) | r[b + 1].body[23]) == 0);
    assert(r[b + 2].method == 0x0009 && get32(r[b + 2].body, 4) == 0x2E000000u);
    assert(r[b + 3].method == 0x0004);                                // commit
    assert(c.wheelPress() == KombiListClient::kPressPrevious);

    c.wheelTurn(1);                                        // already on the first row: no move
    assert(c.cursorRow() == 0);
    c.wheelTurn(-1);                                       // down: Next, skipping the title row
    assert(c.cursorRow() == 2);
    end = monoMs() + 3000;
    while (c.cursorMoves() < 2 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(c.cursorMoves() == 2);
    r = fake.snapshot();
    assert(r.size() >= b + 8);
    assert(r[r.size() - 4].method == 0x000B);
    assert((((unsigned)r[r.size() - 3].body[22] << 8) | r[r.size() - 3].body[23]) == 2);
    assert(c.wheelPress() == KombiListClient::kPressNext);
    c.wheelTurn(-1);                                       // already on the last row: no move
    assert(c.cursorRow() == 2);
    assert(c.cursorMoves() == 2);
    c.stop();
    fake.shutdown();
    printf("testWheelCursorAndPress OK\n");
}

// A turn while the pop-up is closed reopens it on the title row without moving; a press then acts on that row.
void testWheelReopensAfterFade() {
    FakeKombi fake;
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowMs(300);
    c.setShowOnTrack(true);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));
    c.wheelTurn(1);                                        // moves to Previous before the fade
    assert(c.cursorRow() == 0);
    uint32_t end = monoMs() + 3000;
    while (c.fades() == 0 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(c.fades() == 1 && !c.shown());
    c.wheelTurn(-1);                                       // hidden: reopens on Next, does not step
    assert(c.cursorRow() == 2);
    assert(waitClients(2, c, 5000));
    assert(c.shown());
    assert(c.wheelPress() == KombiListClient::kPressNext);
    assert(c.creates() == 1);
    c.stop();
    fake.shutdown();
    printf("testWheelReopensAfterFade OK\n");
}

static int g_selectAction = 0;
static void onSelect(int action, void*) { g_selectAction = action; }

// A selection notification from the KOMBI (0x2C on our instance) is logged and turned into the row's action.
// The default (NBT_KOMBI_LIST_SHOW_ON_TRACK unset): a track change and a pause update the instance but do NOT open the
// pop-up. On the car the HUD mirrors the panel's list pop-up, so an unsolicited 0x2E shows the song list there.
void testNoOpenOnTrack() {
    FakeKombi fake;
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowMs(60000);
    c.setShowOnTrack(false);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));
    assert(!c.shown());                              // nothing opened
    assert(fake.countMethod(0x0009) == 0);           // no 0x2E at all, open or close
    assert(fake.countMethod(0x000B) == 2);           // the list went out (both rounds)
    assert(fake.countMethod(0x0003) == 8);           // four texts x2
    assert(fake.countMethod(0x0004) == 2);           // and the commit, so the frames were answered
    std::vector<Req> r = fake.snapshot();
    // per round: four texts, the list, the commit - and no cursor frame while the pop-up is closed
    for (int round = 0; round < 2; ++round) {
        const size_t b = 1 + (size_t)round * 6;
        for (int i = 0; i < 4; ++i) assert(r[b + (size_t)i].method == 0x0003);
        assert(r[b + 4].method == 0x000B);
        assert(r[b + 5].method == 0x0004);
    }

    // a track change: still silent, the new text on the wire
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", true);
    assert(waitClients(2, c, 5000));
    assert(!c.shown() && fake.countMethod(0x0009) == 0);
    r = fake.snapshot();
    assert(textOf(r[r.size() - 4].body) == "One More Time");   // texts .., list, commit

    // pause / resume: silent too
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", false);
    assert(waitClients(3, c, 5000));
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", true);
    assert(waitClients(4, c, 5000));
    assert(!c.shown() && fake.countMethod(0x0009) == 0);

    // the thumb wheel is the only thing that opens it, on Next
    c.wheelTurn(-1);
    assert(waitClients(5, c, 5000));
    assert(c.shown());
    assert(c.cursorRow() == 2);
    r = fake.snapshot();
    bool opened = false;
    for (size_t i = 0; i < r.size(); ++i)
        if (r[i].method == 0x0009 && get32(r[i].body, 4) == 0x2E000000u && get32(r[i].body, 22) == 0x30000000u)
            opened = true;
    assert(opened);

    // and a track change while it is up keeps it up, in place
    c.update("Digital Love", "Daft Punk", "Discovery", "Spotify", true);
    assert(waitClients(6, c, 5000));
    assert(c.shown());
    c.stop();
    fake.shutdown();
    printf("testNoOpenOnTrack OK\n");
}

// A track change puts the cursor back on Next (a reopen does too), so nothing ever starts on the title row.
void testNewTrackCursorOnNext() {
    FakeKombi fake;
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowMs(60000);
    c.setShowOnTrack(true);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));
    c.wheelTurn(1);
    assert(c.cursorRow() == 0);
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", true);
    assert(c.cursorRow() == 2);                            // new track: back on Next
    assert(waitClients(2, c, 5000));
    assert(c.groups() == 2);
    c.stop();
    fake.shutdown();
    printf("testNewTrackCursorOnNext OK\n");
}

// A selection notification from the KOMBI (0x2C on our instance) is logged and turned into the row's action - except on
// the title row, which is display-only and has no action.
void testKombiSelection(unsigned row, int expect) {
    g_selectAction = 0x7F;                                 // a value no action can be, so "nothing ran" is visible
    FakeKombi fake;
    fake.setEventAfter(1 + 16, row);                       // after the create and one group: this row selected
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
    c.setShowMs(60000);
    c.setShowOnTrack(true);
    c.setSelectHook(&onSelect, NULL);
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));
    const uint32_t end = monoMs() + 3000;
    while (c.events() == 0 && (int32_t)(monoMs() - end) < 0) usleep(10000);
    assert(c.events() == 1);
    assert(g_selectAction == expect);
    c.stop();
    fake.shutdown();
    printf("testKombiSelection row %u OK\n", row);
}

// #431: the wheel is the list's only after an accepted create, and not after giving up or with no KOMBI at all.
void testWheelOwnership() {
    {   // nothing listens (an F-series car: the KOMBI is on MOST): running, retrying, but the wheel stays iDrive's
        FakeKombi probe;
        assert(probe.start());
        const uint16_t port = probe.port();
        probe.shutdown();                                   // a port that refuses connections
        KombiListClient c;
        c.setIoTimeoutMs(200);
        c.setBackoffMs(50, 50);
        assert(c.start("127.0.0.1", port));
        c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
        usleep(600000);
        assert(c.running() && c.creates() == 0 && !c.handlesWheel());
        c.stop();
    }
    {   // the emulated Supra: ours from the first create on
        FakeKombi fake;
        fake.setDup(true);
        assert(fake.start());
        KombiListClient c;
        c.setIoTimeoutMs(500);
        assert(c.start("127.0.0.1", fake.port()));
        assert(!c.handlesWheel());                          // before any create reply
        c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
        assert(waitClients(1, c, 5000));
        assert(c.creates() >= 1 && c.handlesWheel());
        c.stop();
        assert(!c.handlesWheel());
        fake.shutdown();
    }
    {   // three refusals: given up, the wheel goes back
        FakeKombi fake;
        fake.setHandle(0x77);
        fake.setModelRc(0x22);
        assert(fake.start());
        KombiListClient c;
        c.setIoTimeoutMs(300);
        c.setBackoffMs(50, 50);
        assert(c.start("127.0.0.1", fake.port()));
        c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
        assert(waitGaveUp(c, 6000));
        assert(c.running() && c.creates() > 0 && !c.handlesWheel());
        c.stop();
        fake.shutdown();
    }
    printf("testWheelOwnership OK\n");
}

// Right-to-left rows: the cluster cuts off the right of a line, the beginning of a Hebrew one, so a long one is cut
// at its logical end here. Hebrew letters by their UTF-8 bytes (alef, bet).
void testRightToLeftRows() {
    const std::string alef = "\xD7\x90", bet = "\xD7\x91";
    std::string he20;
    for (int i = 0; i < 10; ++i) he20 += alef + bet;
    const std::string he30 = he20 + he20.substr(0, 20);
    // a title longer than 24 characters: its first 21 and "...", whatever the text model's 30 units allow
    const std::string cut = KombiListClient::titleRow(he30, 30, 24);
    assert(cut == he20 + alef + "...");
    assert(KombiListClient::titleRow(he20, 30, 24) == he20);              // fits: as it is
    assert(KombiListClient::titleRow(he30, 30, 0) == he30);               // 0: the model's 30 units only
    const std::string latin(30, 'a');
    assert(KombiListClient::titleRow(latin + "b", 30, 24) == latin);      // no right-to-left letter: as before
    // the header keeps the artist only when it fits the width too
    const std::string he16 = he20.substr(0, 32);
    assert(KombiListClient::headerRow("AntennaPod", he16, 30, 24) == "AntennaPod");      // 29 characters
    assert(KombiListClient::headerRow("AntennaPod", he16, 30, 0) == "AntennaPod - " + he16);
    assert(KombiListClient::headerRow("AntennaPod", he20, 30, 0) == "AntennaPod");       // 33 units: as before
    assert(KombiListClient::headerRow("Waze", alef + bet, 30, 24) == "Waze - " + alef + bet);
    assert(KombiListClient::headerRow("Spotify", latin.substr(0, 20), 30, 24) == "Spotify - " + latin.substr(0, 20));
    // the setting
    unsetenv("NBT_KOMBI_LIST_RTL_CHARS");
    assert(KombiListClient::rtlCharsFromEnv() == (unsigned)KombiListClient::kRtlChars);
    setenv("NBT_KOMBI_LIST_RTL_CHARS", "0", 1);
    assert(KombiListClient::rtlCharsFromEnv() == 0);
    setenv("NBT_KOMBI_LIST_RTL_CHARS", "2", 1);
    assert(KombiListClient::rtlCharsFromEnv() == 4);
    setenv("NBT_KOMBI_LIST_RTL_CHARS", "27", 1);
    assert(KombiListClient::rtlCharsFromEnv() == 27);
    setenv("NBT_KOMBI_BIDI", "0", 1);
    assert(KombiListClient::rtlCharsFromEnv() == 0);                      // no reordering: no cut of our own
    unsetenv("NBT_KOMBI_BIDI");
    unsetenv("NBT_KOMBI_LIST_RTL_CHARS");
    printf("testRightToLeftRows OK\n");
}

void testNotEnabled() {
    assert(!KombiListClient().running());
    printf("testNotEnabled OK\n");
}

}  // namespace

int main() {
    testNotEnabled();
    testRightToLeftRows();
    testCreateAndGroup();
    testRateLimitAndTrackChange();
    testRefusal(0x21);                  // unknown handle
    testRefusal(0x22);                  // refused
    testRefusal(0x27);                  // model id type does not match the frame's type
    testReconnect();
    testIdriveReplyFailClosed();
    testFadeAndReopen();
    testPauseKeepsInstance();
    testWheelCursorAndPress();
    testWheelReopensAfterFade();
    testNoOpenOnTrack();
    testNewTrackCursorOnNext();
    testKombiSelection(2, (int)KombiListClient::kPressNext);
    testKombiSelection(0, (int)KombiListClient::kPressPrevious);
    testKombiSelection(1, 0x7F);          // the title row: no action at all
    testWheelOwnership();
    printf("test_ric_list_client OK\n");
    return 0;
}
