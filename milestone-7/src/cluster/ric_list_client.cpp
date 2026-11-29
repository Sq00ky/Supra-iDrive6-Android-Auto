// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// See cluster/ric_list_client.hpp for what this is and why. The socket work mirrors cluster/ric_media.cpp (connect
// with a timeout, one message at a time, magic cookies skipped); the worker-thread shape mirrors cluster/j29_client.cpp.
#include "cluster/ric_list_client.hpp"
#include "nbt_env.hpp"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>

namespace nbt {
namespace ricown {

const char* const KombiListClient::kDefaultHost = "160.48.199.96";

namespace {

const size_t kMaxReply = 4096;
const int kMaxSkips = 16;        // cookies / replies to older sessions we read while waiting for one answer

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)((uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000));
}

int connectTo(const std::string& host, uint16_t port, int io_ms) {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    struct sockaddr_in a;
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &a.sin_addr) != 1) { close(fd); errno = EINVAL; return -1; }
    int fl = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    int rc = connect(fd, (struct sockaddr*)&a, sizeof(a));
    if (rc != 0 && errno != EINPROGRESS) { int e = errno; close(fd); errno = e; return -1; }
    if (rc != 0) {
        struct pollfd p;
        p.fd = fd; p.events = POLLOUT; p.revents = 0;
        if (poll(&p, 1, io_ms) <= 0) { close(fd); errno = ETIMEDOUT; return -1; }
        int err = 0;
        socklen_t l = sizeof(err);
        if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &l) < 0) err = errno;
        if (err) { close(fd); errno = err; return -1; }
    }
    fcntl(fd, F_SETFL, fl);
    struct timeval tv;
    tv.tv_sec = io_ms / 1000;
    tv.tv_usec = (io_ms % 1000) * 1000;
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    return fd;
}

bool writeAll(int fd, const Bytes& b) {
    size_t off = 0;
    while (off < b.size()) {
#ifdef MSG_NOSIGNAL
        ssize_t w = send(fd, &b[off], b.size() - off, MSG_NOSIGNAL);
#else
        ssize_t w = send(fd, &b[off], b.size() - off, 0);
#endif
        if (w < 0) { if (errno == EINTR) continue; return false; }
        off += (size_t)w;
    }
    return true;
}

bool readN(int fd, uint8_t* p, size_t n) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = recv(fd, p + got, n - got, 0);
        if (r == 0) { errno = ECONNRESET; return false; }
        if (r < 0) { if (errno == EINTR) continue; return false; }
        got += (size_t)r;
    }
    return true;
}

// One whole SOME/IP message (head + payload), cookies included: the caller decides what to skip.
bool readMessage(int fd, Bytes& m) {
    uint8_t h[8];
    if (!readN(fd, h, 8)) return false;
    const uint32_t len = ((uint32_t)h[4] << 24) | ((uint32_t)h[5] << 16) | ((uint32_t)h[6] << 8) | h[7];
    if (len < 8 || len > kMaxReply) { errno = EPROTO; return false; }
    m.assign(h, h + 8);
    m.resize(8 + len);
    return readN(fd, &m[8], len);
}

uint16_t be16(const Bytes& b, size_t at) { return (uint16_t)(((uint16_t)b[at] << 8) | b[at + 1]); }

}  // namespace

KombiListClient::KombiListClient()
    : running_(false), stop_(false), gaveUp_(false), want_(false), version_(0), handle_(0), listModel_(0),
      stateModel_(0), textBase_(0), textCount_(0), creates_(0), groups_(0), refusals_(0), dropped_(0), port_(kDefaultPort),
      rateLimitMs_((uint32_t)kRateLimitMs), maxRefusals_((uint32_t)kMaxRefusals), backoffFirst_(1000), backoffMax_(30000),
      nextPaintMs_(0), ioMs_(1000), fd_(-1), session_(0), created_(false), paintedVersion_(0), retryAtMs_(0),
      backoffMs_(1000), needPaint_(false) {
    pthread_mutex_init(&mu_, NULL);
    pthread_cond_init(&cv_, NULL);
}

KombiListClient::~KombiListClient() {
    stop();
    pthread_cond_destroy(&cv_);
    pthread_mutex_destroy(&mu_);
}

bool KombiListClient::enabled() { return nbt::envFlag("NBT_KOMBI_LIST") == 1; }

std::string KombiListClient::hostFromEnv() {
    const char* e = getenv("NBT_KOMBI_LIST_HOST");
    if (e && *e) return e;
    return kDefaultHost;
}

uint16_t KombiListClient::portFromEnv() {
    const char* e = getenv("NBT_KOMBI_LIST_PORT");
    if (!e || !*e) return kDefaultPort;
    char* end = NULL;
    long v = strtol(e, &end, 10);
    if (!end || end == e || v <= 0 || v > 65535) return kDefaultPort;
    return (uint16_t)v;
}

bool KombiListClient::start(const std::string& host, uint16_t port) {
    pthread_mutex_lock(&mu_);
    if (running_) { pthread_mutex_unlock(&mu_); return true; }
    stop_ = false;
    gaveUp_ = false;
    pthread_mutex_unlock(&mu_);
    host_ = host.empty() ? std::string(kDefaultHost) : host;
    port_ = port ? port : kDefaultPort;
    fd_ = -1;
    created_ = false;
    needPaint_ = false;
    backoffMs_ = backoffFirst_;
    retryAtMs_ = 0;
    nextPaintMs_ = 0;
    if (pthread_create(&thread_, NULL, &KombiListClient::workerStub, this) != 0) {
        printf("[KombiList] now playing list on the cluster: off, the worker thread could not be started\n");
        return false;
    }
    pthread_mutex_lock(&mu_);
    running_ = true;
    pthread_mutex_unlock(&mu_);
    printf("[KombiList] now playing list on the cluster: ON (NBT_KOMBI_LIST), KOMBI %s:%u, one group per %u ms at "
           "most, gives up after %u refusals\n", host_.c_str(), (unsigned)port_, (unsigned)rateLimitMs_,
           (unsigned)maxRefusals_);
    return true;
}

void KombiListClient::stop() {
    pthread_mutex_lock(&mu_);
    if (!running_) { pthread_mutex_unlock(&mu_); return; }
    stop_ = true;
    pthread_cond_broadcast(&cv_);
    pthread_mutex_unlock(&mu_);
    pthread_join(thread_, NULL);
    pthread_mutex_lock(&mu_);
    running_ = false;
    want_ = false;
    pthread_mutex_unlock(&mu_);
}

void KombiListClient::update(const std::string& title, const std::string& artist, const std::string& album,
                             const std::string& source, bool playing) {
    const bool want = playing && !title.empty();
    pthread_mutex_lock(&mu_);
    if (!running_) { pthread_mutex_unlock(&mu_); return; }
    if (want != want_ || title != title_ || artist != artist_ || album != album_ || source != source_) {
        want_ = want;
        title_ = title;
        artist_ = artist;
        album_ = album;
        source_ = source;
        ++version_;
        pthread_cond_signal(&cv_);
    }
    pthread_mutex_unlock(&mu_);
}

uint32_t KombiListClient::handle() const { pthread_mutex_lock(&mu_); const uint32_t v = handle_; pthread_mutex_unlock(&mu_); return v; }
uint32_t KombiListClient::listModel() const { pthread_mutex_lock(&mu_); const uint32_t v = listModel_; pthread_mutex_unlock(&mu_); return v; }
uint32_t KombiListClient::stateModel() const { pthread_mutex_lock(&mu_); const uint32_t v = stateModel_; pthread_mutex_unlock(&mu_); return v; }
uint32_t KombiListClient::textBase() const { pthread_mutex_lock(&mu_); const uint32_t v = textBase_; pthread_mutex_unlock(&mu_); return v; }
unsigned KombiListClient::textCount() const { pthread_mutex_lock(&mu_); const unsigned v = textCount_; pthread_mutex_unlock(&mu_); return v; }
unsigned KombiListClient::creates() const { pthread_mutex_lock(&mu_); const unsigned v = creates_; pthread_mutex_unlock(&mu_); return v; }
unsigned KombiListClient::groups() const { pthread_mutex_lock(&mu_); const unsigned v = groups_; pthread_mutex_unlock(&mu_); return v; }
unsigned KombiListClient::refusals() const { pthread_mutex_lock(&mu_); const unsigned v = refusals_; pthread_mutex_unlock(&mu_); return v; }
unsigned KombiListClient::dropped() const { pthread_mutex_lock(&mu_); const unsigned v = dropped_; pthread_mutex_unlock(&mu_); return v; }
bool KombiListClient::gaveUp() const { pthread_mutex_lock(&mu_); const bool v = gaveUp_; pthread_mutex_unlock(&mu_); return v; }
bool KombiListClient::running() const { pthread_mutex_lock(&mu_); const bool v = running_; pthread_mutex_unlock(&mu_); return v; }

void KombiListClient::setRateLimitMs(uint32_t ms) { rateLimitMs_ = ms; }
void KombiListClient::setMaxRefusals(unsigned n) { maxRefusals_ = n ? n : 1; }
void KombiListClient::setBackoffMs(uint32_t first, uint32_t maxMs) {
    backoffFirst_ = first ? first : 1;
    backoffMax_ = maxMs < backoffFirst_ ? backoffFirst_ : maxMs;
    backoffMs_ = backoffFirst_;
}
void KombiListClient::setIoTimeoutMs(int ms) { ioMs_ = ms < 100 ? 100 : ms; }

// ---- worker ------------------------------------------------------------------------------------------------------
void* KombiListClient::workerStub(void* self) {
    static_cast<KombiListClient*>(self)->worker();
    return NULL;
}

bool KombiListClient::stopping() {
    pthread_mutex_lock(&mu_);
    const bool s = stop_;
    pthread_mutex_unlock(&mu_);
    return s;
}

void KombiListClient::sleepMs(uint32_t ms) {
    uint32_t left = ms;
    while (left > 0 && !stopping()) {
        const uint32_t chunk = left < 20 ? left : 20;
        usleep((useconds_t)chunk * 1000);
        left -= chunk;
    }
}

void KombiListClient::closeFd() {
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
}

void KombiListClient::scheduleRetry() {
    const uint32_t delay = backoffMs_;
    backoffMs_ = backoffMs_ * 2;
    if (backoffMs_ > backoffMax_) backoffMs_ = backoffMax_;
    retryAtMs_ = nowMs() + delay;
}

std::string KombiListClient::fitText(const std::string& s, unsigned maxUnits) {
    if (!maxUnits || s.empty()) return s;
    std::string out;
    unsigned units = 0;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        const size_t n = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
        const unsigned u = n == 4 ? 2u : 1u;      // one UTF-16 unit, or a surrogate pair
        if (units + u > maxUnits) break;
        out.append(s, i, n);
        i += n;
        units += u;
    }
    return out;
}

bool KombiListClient::connectNow(std::string* why) {
    fd_ = connectTo(host_, port_, ioMs_);
    if (fd_ < 0) {
        char b[200];
        snprintf(b, sizeof(b), "connect to %s:%u failed (%s); retrying", host_.c_str(), (unsigned)port_, strerror(errno));
        *why = b;
        return false;
    }
    printf("[KombiList] connected to the KOMBI at %s:%u\n", host_.c_str(), (unsigned)port_);
    return true;
}

KombiListClient::SendResult KombiListClient::sendNow(uint16_t method, const Bytes& body, Bytes* payload, uint8_t* rc,
                                                     std::string* why) {
    *rc = 0;
    const char* guard = "";
    // ric_create is the one body that is not addressed by the handle yet (it is what hands us one); every other frame
    // goes through the guard.
    if (method != kMethodCreate && !ownBody(method, body, ids_, &guard)) {
        char b[200];
        snprintf(b, sizeof(b), "method 0x%04X not sent: %s", method, guard);
        *why = b;
        return kSendRefused;   // our own guard: fail closed rather than put a guessed id on the wire
    }
    if (++session_ == 0) session_ = 1;
    const uint16_t ses = session_;
    const Bytes req = riclist::someipRequest(method, body, kClientId, ses);
    if (!writeAll(fd_, req)) {
        char b[160];
        snprintf(b, sizeof(b), "method 0x%04X: send failed (%s)", method, strerror(errno));
        *why = b;
        return kSendLink;
    }
    return readAnswer(method, ses, payload, rc, why);
}

// The Supra answers every request twice (bench §3): a message whose session is not the one we are waiting for is the
// second copy of an older answer and is dropped; magic cookies are skipped.
KombiListClient::SendResult KombiListClient::readAnswer(uint16_t method, uint16_t session, Bytes* payload, uint8_t* rc,
                                                        std::string* why) {
    for (int seen = 0; seen < kMaxSkips; ++seen) {
        Bytes m;
        if (!readMessage(fd_, m)) {
            *why = "no reply (the KOMBI link is gone)";
            return kSendLink;
        }
        if (m.size() >= 4 && m[0] == 0xFF && m[1] == 0xFF) continue;   // magic cookie
        if (m.size() < 16) { *why = "short reply"; continue; }
        if (be16(m, 10) != session) {
            pthread_mutex_lock(&mu_);
            ++dropped_;
            pthread_mutex_unlock(&mu_);
            continue;
        }
        if (be16(m, 0) != kService || be16(m, 2) != method || be16(m, 8) != kClientId) {
            *why = "a reply to another request";
            continue;
        }
        *rc = m[15];
        if (m[14] == 0x81 || m[15] != 0x00) {
            char b[160];
            snprintf(b, sizeof(b), "method 0x%04X refused: return code 0x%02X", method, m[15]);
            *why = b;
            return kSendRefused;
        }
        if (m[14] != 0x80) { *why = "the reply is not a RESPONSE"; return kSendRefused; }
        if (payload) payload->assign(m.begin() + 16, m.end());
        return kSendOk;
    }
    *why = "only cookies or answers to older requests";
    return kSendLink;
}

bool KombiListClient::createNow(std::string* why) {
    Bytes payload;
    uint8_t rc = 0;
    const Bytes body = createStringsBody(kNameList, kNameListControl, std::string(), kRows, kCols, kMaxText);
    const SendResult r = sendNow(kMethodCreate, body, &payload, &rc, why);
    if (r == kSendLink) return false;
    if (r == kSendRefused) { refuse(why->c_str(), rc); return false; }

    const CreateReply rep = parseCreateReply(payload);
    char b[240];
    if (!rep.ok()) {
        snprintf(b, sizeof(b), "create reply carried no usable handle (%u bytes)", (unsigned)payload.size());
        *why = b;
        refuse(why->c_str(), 0);
        return false;
    }
    // On the car iDrive's own list instance lives on this service. A reply that hands us its models is that
    // instance, not a fresh one: writing to it would replace iDrive's list, so close our socket and stop for good -
    // and never dispose, that would tear iDrive's list down. Checked before the shape checks, because iDrive's ids
    // (0x0000006B and friends) do not even look like our 0x30 / 0x03 models to the walker.
    if (replyHanded(rep, kIdriveListModel) || replyHanded(rep, kIdriveStateModel) || replyHanded(rep, kIdriveValueModel) ||
        replyHanded(rep, kIdriveCursorModel)) {
        printf("[KombiList] create returned iDrive's own list models (handle 0x%X): not touching it, giving up\n",
               rep.handle);
        pthread_mutex_lock(&mu_);
        gaveUp_ = true;
        pthread_mutex_unlock(&mu_);
        closeFd();
        return false;
    }

    uint32_t listModel = 0;
    if (!replyModelOfType(rep, kTypeGenericList, &listModel)) {
        *why = "create reply has no 0x30 list model";
        refuse(why->c_str(), 0);
        return false;
    }
    uint32_t tbase = 0;
    unsigned tcount = 0;
    if (!replyTextRange(rep, &tbase, &tcount) || tcount <= kTextHeader + 3) {
        snprintf(b, sizeof(b), "create reply offers %u text models (base 0x%08X): not enough for a header + 3 rows",
                 tcount, tbase);
        *why = b;
        refuse(why->c_str(), 0);
        return false;
    }
    OwnIds ids;
    ids.handle = rep.handle;
    ids.listModel = listModel;
    ids.stateModel = kStateModel;
    const ReplyEntry* fe = replyEntryOfType(rep, kTypeFocus);
    ids.cursorModel = fe ? fe->modelId : 0;
    ids.headerText = kTextHeader;
    const ReplyEntry* le = replyEntryOfType(rep, kTypeGenericList);
    const ReplyEntry* te = replyEntryOfType(rep, kTypeText);
    ids.listRows = le ? le->maxRows : 0;
    ids.listCols = (le && le->maxCols) ? le->maxCols : (uint16_t)kCols;
    ids.maxText = te ? te->maxText : (le ? le->maxText : 0);
    ids.textCount = tcount;
    ids_ = ids;
    created_ = true;

    pthread_mutex_lock(&mu_);
    handle_ = ids.handle;
    listModel_ = ids.listModel;
    stateModel_ = ids.stateModel;
    textBase_ = tbase;
    textCount_ = tcount;
    ++creates_;
    pthread_mutex_unlock(&mu_);

    printf("[KombiList] create accepted: handle 0x%X, list model 0x%08X (%ux%u, %u chars), texts 0x%08X..0x%08X (%u), "
           "state model 0x%08X%s\n", ids.handle, ids.listModel, (unsigned)ids.listRows, (unsigned)ids.listCols,
           (unsigned)ids.maxText, tbase, tbase + (tcount ? tcount - 1 : 0), tcount, ids.stateModel,
           ids.cursorModel ? "" : ", no cursor model in the reply");
    if (!rep.walked)
        printf("[KombiList] create reply: the entry walk stopped before the array's end (%u entries, %u bytes) - using "
               "what parsed\n", rep.entries, rep.arrayLen);
    return true;
}

// A refusal (or an unusable reply): give the instance back at once - close the pop-up, dispose - then retry with
// backoff, and stop the feature for good after maxRefusals_.
void KombiListClient::refuse(const char* why, uint8_t rc) {
    unsigned n;
    pthread_mutex_lock(&mu_);
    n = ++refusals_;
    pthread_mutex_unlock(&mu_);
    (void)rc;
    printf("[KombiList] %s\n", why);
    closeAndDispose();
    if (n >= maxRefusals_) {
        char b[160];
        snprintf(b, sizeof(b), "%u refusals: giving up (the cluster list is iDrive's from here on)", n);
        failClosed(b);
        return;
    }
    scheduleRetry();
}

void KombiListClient::failClosed(const char* why) {
    printf("[KombiList] %s\n", why);
    closeAndDispose();
    closeFd();
    pthread_mutex_lock(&mu_);
    gaveUp_ = true;
    pthread_mutex_unlock(&mu_);
    pthread_cond_broadcast(&cv_);
}

void KombiListClient::linkLost() {
    if (fd_ >= 0) printf("[KombiList] the KOMBI link dropped: our instance died with it, reconnecting\n");
    closeFd();
    created_ = false;
    ids_ = OwnIds();
    needPaint_ = true;
    scheduleRetry();
}

bool KombiListClient::closeAndDispose() {
    bool ok = false;
    if (fd_ >= 0 && created_) {
        std::string why;
        uint8_t rc = 0;
        const Bytes closed = stateBody(ids_.handle, ids_.stateModel, 0xFFFFFFFFu);
        const SendResult r1 = sendNow(kMethodSetListCtrlData, closed, NULL, &rc, &why);
        const Bytes dis = handleBody(ids_.handle);
        const SendResult r2 = sendNow(kMethodDispose, dis, NULL, &rc, &why);
        ok = r1 == kSendOk && r2 == kSendOk;
        printf("[KombiList] pop-up closed, instance 0x%X disposed%s\n", ids_.handle,
               ok ? "" : " (not acknowledged)");
    }
    created_ = false;
    ids_ = OwnIds();
    closeFd();
    return ok;
}

bool KombiListClient::paint(const std::string& title, const std::string& artist, const std::string& album,
                            const std::string& source, unsigned version) {
    std::string texts[4];
    texts[0] = fitText(source.empty() ? std::string("Android Auto") : source, ids_.maxText);
    texts[1] = fitText(title, ids_.maxText);
    texts[2] = fitText(artist, ids_.maxText);
    texts[3] = fitText(album, ids_.maxText);
    const Bytes list = listBody(ids_);
    const Bytes state = stateBody(ids_.handle, ids_.stateModel, ids_.listModel);
    const Bytes init = handleBody(ids_.handle);

    // The group twice: the first puts the panel up, the second paints the rows (bench §3). Each frame is a request the
    // cluster answers, so a refusal or a dead link shows up here and not silently.
    for (int round = 0; round < 2; ++round) {
        for (int i = 0; i < 4; ++i) {
            Bytes tb;
            if (!riclist::textFrame(ids_.handle, kTextHeader + (uint32_t)i, texts[i], tb)) {
                failClosed("a row text does not fit its frame");
                return false;
            }
            std::string why;
            uint8_t rc = 0;
            const SendResult r = sendNow(kMethodSetResource, tb, NULL, &rc, &why);
            if (r != kSendOk) {
                if (r == kSendRefused) refuse(why.c_str(), rc);
                else linkLost();
                return false;
            }
        }
        static const uint16_t kMethods[3] = { kMethodSetListData, kMethodSetListCtrlData, kMethodInitialize };
        const Bytes* bodies[3] = { &list, &state, &init };
        for (int i = 0; i < 3; ++i) {
            std::string why;
            uint8_t rc = 0;
            const SendResult r = sendNow(kMethods[i], *bodies[i], NULL, &rc, &why);
            if (r != kSendOk) {
                if (r == kSendRefused) refuse(why.c_str(), rc);
                else linkLost();
                return false;
            }
        }
    }
    pthread_mutex_lock(&mu_);
    ++groups_;
    pthread_mutex_unlock(&mu_);
    paintedVersion_ = version;
    needPaint_ = false;
    nextPaintMs_ = nowMs() + rateLimitMs_;
    backoffMs_ = backoffFirst_;
    printf("[KombiList] drawn: header '%s', rows '%s' | '%s' | '%s' (handle 0x%X, list 0x%08X)\n", texts[0].c_str(),
           texts[1].c_str(), texts[2].c_str(), texts[3].c_str(), ids_.handle, ids_.listModel);
    return true;
}

void KombiListClient::worker() {
    for (;;) {
        pthread_mutex_lock(&mu_);
        if (stop_) break;
        if (gaveUp_) { pthread_cond_wait(&cv_, &mu_); pthread_mutex_unlock(&mu_); continue; }
        const uint32_t now = nowMs();
        if (fd_ < 0 && (int32_t)(now - retryAtMs_) < 0) {
            const uint32_t wait = retryAtMs_ - now;
            pthread_mutex_unlock(&mu_);
            sleepMs(wait < 100 ? wait : 100);
            continue;
        }
        const bool want = want_;
        const std::string title = title_, artist = artist_, album = album_, source = source_;
        if (!want) {
            pthread_mutex_unlock(&mu_);
            if (fd_ >= 0) closeAndDispose();
            pthread_mutex_lock(&mu_);
            if (!stop_ && !want_) pthread_cond_wait(&cv_, &mu_);
            pthread_mutex_unlock(&mu_);
            continue;
        }
        const unsigned ver = version_;
        pthread_mutex_unlock(&mu_);

        if (fd_ < 0) {
            std::string why;
            if (!connectNow(&why)) {
                printf("[KombiList] %s\n", why.c_str());
                scheduleRetry();
                continue;
            }
            if (!createNow(&why)) {
                closeFd();
                // refuse() has already scheduled its retry; a link failure has not.
                if ((int32_t)(retryAtMs_ - nowMs()) <= 0 && !gaveUp()) scheduleRetry();
                continue;
            }
            needPaint_ = true;
        }
        if (needPaint_ || ver != paintedVersion_) {
            const uint32_t t = nowMs();
            if ((int32_t)(t - nextPaintMs_) < 0) {
                uint32_t wait = nextPaintMs_ - t;
                if (wait > 100) wait = 100;
                sleepMs(wait);
                continue;
            }
            if (!paint(title, artist, album, source, ver)) continue;   // paint() closed or scheduled the retry
        }

        // Hold the socket (the instance lives with it): spot a closed link, swallow the KOMBI's cookies and a late
        // duplicate answer so the next request does not read it.
        struct pollfd p;
        p.fd = fd_;
        p.events = POLLIN;
        p.revents = 0;
        const int pr = poll(&p, 1, 100);
        if (pr > 0) {
            if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) { linkLost(); continue; }
            if (p.revents & POLLIN) {
                Bytes m;
                if (!readMessage(fd_, m)) { linkLost(); continue; }
                if (!(m.size() >= 4 && m[0] == 0xFF && m[1] == 0xFF)) {
                    pthread_mutex_lock(&mu_);
                    ++dropped_;
                    pthread_mutex_unlock(&mu_);
                }
            }
        }
    }
    pthread_mutex_unlock(&mu_);
    if (fd_ >= 0) closeAndDispose();
}

}  // namespace ricown
}  // namespace nbt
