// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// Host test: the own "now playing" list client (src/cluster/ric_list_client.cpp) end to end against a fake KOMBI on
// loopback. The fake speaks the parts of SOME/IP 0xB00E the client uses and nothing else; it answers every request
// TWICE like the emulated Supra does, and can refuse frames, hand out iDrive's model ids, and drop the connection.
//
// Covered: the create reply walk (handle, list model, text range), duplicate answers dropped by session, the frame
// order of one group (texts, list, ctrl 0x2E, commit, twice), 0x21 / 0x22 / 0x27 refusals (dispose, backoff, give up
// after three), a track change rate-limited to one group per 500 ms, reconnect after the link drops, dispose on stop,
// and the fail-closed path when a reply hands us iDrive's own list models.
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
          idriveReply_(false), handle_(0x64), conns_(0), served_(0) {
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
            if (closeAfter_ && ++onConn >= closeAfter_) return;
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

// The frame order every group must have, twice: four texts, the list, the 0x2E state, the commit.
void checkGroupOrder(const std::vector<Req>& r, size_t from) {
    assert(r.size() >= from + 14);
    for (int round = 0; round < 2; ++round) {
        const size_t base = from + (size_t)round * 7;
        for (int i = 0; i < 4; ++i) assert(r[base + (size_t)i].method == 0x0003);
        assert(r[base + 4].method == 0x000B);
        assert(r[base + 5].method == 0x0009);
        assert(r[base + 6].method == 0x0004);
        assert(get32(r[base + 5].body, 4) == 0x2E000000u);        // the state frame, not the cursor
        assert(get32(r[base + 5].body, 22) == 0x30000000u);       // listed = our list
    }
}

// ---- tests -------------------------------------------------------------------------------------------------------
void testCreateAndGroup() {
    FakeKombi fake;
    fake.setDup(true);                 // the Supra answers every request twice
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(500);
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
    assert(r.size() >= 1 + 14);
    assert(r[0].method == 0x0001 && r[0].client == 0x7E01);
    assert(r[0].body == createStringsBody(kNameList, kNameListControl, std::string(), kRows, kCols, kMaxText));
    checkGroupOrder(r, 1);
    assert(textOf(r[1].body) == "Spotify");             // header = the app name
    assert(textOf(r[2].body) == "Around the World");
    assert(textOf(r[3].body) == "Daft Punk");
    assert(textOf(r[4].body) == "Homework");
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
    assert(c.start("127.0.0.1", fake.port()));
    c.update("Around the World", "Daft Punk", "Homework", "Spotify", true);
    assert(waitClients(1, c, 5000));

    const uint32_t t0 = monoMs();
    c.update("One More Time", "Daft Punk", "Discovery", "Spotify", true);
    assert(waitClients(2, c, 5000));
    const uint32_t gap = monoMs() - t0;
    assert(gap >= 450);                 // the 500 ms rate limit, less scheduling slack

    const std::vector<Req> r = fake.snapshot();
    // the second group is the last 14 frames: its rows are the new track
    const size_t base = r.size() - 14;
    assert(textOf(r[base + 1].body) == "One More Time");
    assert(textOf(r[base + 3].body) == "Discovery");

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
    fake.setCloseAfter(15);             // a whole create + group, then the link is gone
    assert(fake.start());
    KombiListClient c;
    c.setIoTimeoutMs(300);
    c.setBackoffMs(100, 100);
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

void testNotEnabled() {
    assert(!KombiListClient().running());
    printf("testNotEnabled OK\n");
}

}  // namespace

int main() {
    testNotEnabled();
    testCreateAndGroup();
    testRateLimitAndTrackChange();
    testRefusal(0x21);                  // unknown handle
    testRefusal(0x22);                  // refused
    testRefusal(0x27);                  // model id type does not match the frame's type
    testReconnect();
    testIdriveReplyFailClosed();
    printf("test_ric_list_client OK\n");
    return 0;
}
