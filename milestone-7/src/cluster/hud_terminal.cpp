// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "cluster/hud_terminal.hpp"

#include "cluster/clock_line.hpp"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace nbt {
namespace hudterm {

namespace {

uint32_t nowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec * 1000u + (uint32_t)(ts.tv_nsec / 1000000);
}

// ms left of a span that started at `from`, 0 once it has passed.
uint32_t left(uint32_t from, uint32_t span, uint32_t now) {
    uint32_t gone = now - from;
    return gone >= span ? 0 : span - gone;
}

// "0101->200D 210 TextareaSetText ResultAck(D) h2 len 3: 00 02 00"
std::string describeMsg(const most::View& m) {
    char b[160];
    snprintf(b, sizeof(b), "%04X->%04X %03X %s %s(%X)", m.src, m.dst, m.fkt, fktName(m.fkt), most::opName(m.op), m.op);
    std::string s(b);
    if (m.len >= 2) {
        snprintf(b, sizeof(b), " h%u", rdBe16(m.data));
        s += b;
    }
    snprintf(b, sizeof(b), " len %u:", (unsigned)m.len);
    s += b;
    const size_t cap = m.fkt == kTextareaSetText ? 3 : 24;
    for (size_t i = 0; i < m.len && i < cap; ++i) {
        snprintf(b, sizeof(b), " %02x", m.data[i]);
        s += b;
    }
    if (m.len > cap) s += " \xE2\x80\xA6";
    return s;
}

void carClock(char* buf, size_t size) {
    struct tm t;
    if (!nbt::kombinav::carLocalTime(time(NULL), &t)) memset(&t, 0, sizeof(t));
    snprintf(buf, size, "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
}

} // namespace

const char* statusName(Status s) {
    switch (s) {
        case kOffline: return "offline";
        case kReady: return "ready";
        case kNavActive: return "factory-nav";
        case kFailed: return "failed";
    }
    return "?";
}

const char* factoryRouteName(FactoryRoute r) {
    switch (r) {
        case kRouteUnknown: return "route unknown";
        case kRouteNone: return "no iDrive route";
        case kRouteActive: return "iDrive route";
    }
    return "?";
}

const char* submitResultName(SubmitResult r) {
    switch (r) {
        case kQueued: return "queued";
        case kReplaced: return "replaced";
        case kMerged: return "merged";
        case kNotReady: return "not-ready";
        case kRefused: return "refused";
    }
    return "?";
}

// ---- Core ----------------------------------------------------------------------------------------------------------

Core::Core(const Config& cfg)
    : cfg_(cfg), linkUp_(false), self_(0), host_(0), failed_(false), navActive_(false), routeOn_(false),
      frameOff_(false),
      lastNavMs_(0), navStartMs_(0), factoryRoute_(kRouteUnknown), yieldRoute_(false), warnSeen_(false),
      status_(kOffline), changed_(false), haveCurrent_(false),
      nextCall_(0), batchStartMs_(0), recent_(cfg.copyMs), tag_(1), epoch_(0),
      measureDue_(false), measureInFlight_(false), measureLate_(false), measureSentMs_(0), haveSize_(false), sizeW_(0), sizeH_(0),
      haveMovedTo_(false), compactSize_(false), proofPending_(false), currentNative_(false), ownFrameOn_(false),
      barsHidden_(false), sendingRestore_(false), frameOffSeen_(false), sendingHide_(false), restoreDue_(false),
      nativeGeneration_(0),
      textRefusals_(0), lastRefusedText_(0), ourFar_(false), ourPanel1_(false), leave_(kLeaveNone), farTouched_(false),
      warnLog_(false), warnStartMs_(0), warnLastMs_(0), warnMsgs_(0), warnLongestGap_(0) {
    if (cfg_.maxInFlight == 0) cfg_.maxInFlight = 1;
    for (size_t i = 0; i < cfg_.farLeave.size(); ++i) {
        if (!callOk(cfg_.farLeave[i], cfg_.handles)) {
            printf("[HudTerm] far view teardown call %s breaks a limit: no teardown, and warnings end after %u ms "
                   "quiet, not %u\n", describeCall(cfg_.farLeave[i]).c_str(), (unsigned)cfg_.navQuietMs,
                   (unsigned)cfg_.warnQuietMs);
            cfg_.farLeave.clear();
            break;
        }
        cfg_.farLeave[i].allowTimeout = true;   // unanswered: skipped, never a failure
    }
    memset(&stats_, 0, sizeof(stats_));
}

bool Core::measuredSize(int& w, int& h) const {
    if (!haveSize_) return false;
    w = sizeW_;
    h = sizeH_;
    return true;
}

// Geometry remains usable while the optional destructive hide capability waits for fresh evidence.
void Core::identityChanged() {
    compactSize_ = proofPending_ = ownFrameOn_ = false;
    ++nativeGeneration_;
    if (cfg_.nativeBars) {
        measureInFlight_ = measureLate_ = false;
        measureDue_ = cfg_.measureHandle != 0;
    }
}

bool Core::nativeReady() const {
    return cfg_.nativeBars && cfg_.maxBatch >= 2 && cfg_.navFrame == 1 && cfg_.measureHandle == 5 && compactSize_ && ownFrameOn_ && status_ == kReady;
}

// The bars we hid, back on show: the cluster's own strips belong to the cluster whenever we are not drawing over them.
// Only the handles we actually hid and that the profile does not pin itself (a manual NBT_HUD_HIDE keeps its own path).
// Built as a native batch, so every call is re-validated under MOST's send lock like the hides, and answer timeouts are
// skipped instead of failing the terminal.
bool Core::installNativeRestore() {
    if (!barsHidden_ || !host_ || !linkUp_ || !self_) return false;
    restoreDue_ = false;
    Batch b("native bars back");
    for (int h = 21; h <= 22; ++h)
        if (!cfg_.handles.has(h)) b.add(kSetVisibility, setVisibility(h, true), false, true);
    if (b.calls.empty()) {                 // both pinned by hand: nothing of ours to put back
        barsHidden_ = false;
        return false;
    }
    installBatch(b);
    currentNative_ = true;
    sendingRestore_ = true;
    barsHidden_ = false;
    return true;
}

// A batch from outside the queue (the native bars back, the far-view teardown), sent next.
void Core::installBatch(const Batch& b) {
    current_ = b;
    haveCurrent_ = true;
    nextCall_ = 0;
    batchStartMs_ = 0;
    ++stats_.batches;
}

void Core::requestNativeRestore(uint32_t now) {
    if (!barsHidden_) return;
    restoreDue_ = true;
    if (!haveCurrent_ && inFlight_.empty() && pending_.empty()) installNativeRestore();
}

// Once the hold is over: the teardown if it is still wanted, never into a batch under way.
void Core::installFarLeave(uint32_t now) {
    if (leave_ != kLeaveHeld || left(warnStartMs_, cfg_.farLeaveHoldMs, now) > 0) return;
    const char* skip = status_ != kNavActive ? "the yield ended"
                     : !warning() ? (yieldRoute_ ? "iDrive route" : factoryRouteName(factoryRoute_))
                     : farTouched_ ? "the navigation drew on the far panel" : NULL;
    if (skip) {
        leave_ = kLeaveNone;
        ++stats_.farLeavesSkipped;
        printf("%sfar view teardown skipped: %s\n", warnPrefix(now).c_str(), skip);
        return;
    }
    if (haveCurrent_ || !inFlight_.empty()) return;
    installBatch(Batch("far view leave"));
    current_.calls = cfg_.farLeave;
    leave_ = kLeaveSending;
    leaveOutcome_.clear();
    ++stats_.farLeaves;
    printf("%sfar view teardown sent (%u calls)\n", warnPrefix(now).c_str(), (unsigned)current_.calls.size());
}

// The teardown is over: logged once, with how it ended.
void Core::endLeave(const char* outcome, uint32_t now) {
    printf("%sfar view teardown %s\n", warnPrefix(now).c_str(), outcome);
    leave_ = kLeaveNone;
    leaveOutcome_.clear();
}

// "+N ms" since the warning began while one is logged.
std::string Core::warnPrefix(uint32_t now) const {
    if (!warnLog_) return "[HudTerm] ";
    char b[40];
    snprintf(b, sizeof(b), "[HudTerm]   +%u ms ", (unsigned)(now - warnStartMs_));
    return b;
}

void Core::warnBegin(uint32_t now) {
    warnLog_ = true;
    warnMsgs_ = warnLongestGap_ = 0;
    warnStartMs_ = warnLastMs_ = now;
    warnFkts_.clear();
    ++stats_.warnings;
    char clk[16];
    carClock(clk, sizeof(clk));
    printf("[HudTerm] factory warning at %s (car time), %s, ours: %s -> yield\n", clk, factoryRouteName(factoryRoute_),
           ourFar_ ? "far view" : ourPanel1_ ? "panel 1" : "nothing");
}

void Core::warnMessage(const most::View& m, uint32_t now) {
    ++warnMsgs_;
    if (m.op != most::kOpStatus && now - warnLastMs_ > warnLongestGap_) warnLongestGap_ = now - warnLastMs_;
    size_t i = 0;
    while (i < warnFkts_.size() && warnFkts_[i].first != m.fkt) ++i;
    if (i == warnFkts_.size()) warnFkts_.push_back(std::make_pair(m.fkt, (uint32_t)0));
    ++warnFkts_[i].second;
    if (warnMsgs_ <= cfg_.warnLogMax)
        printf("%s%s\n", warnPrefix(now).c_str(), describeMsg(m).c_str());
    else if (warnMsgs_ == cfg_.warnLogMax + 1)
        printf("[HudTerm]   ... more messages counted, not logged\n");
}

void Core::warnEnd(const char* why) {
    if (!warnLog_) return;
    warnLog_ = false;
    char clk[16];
    carClock(clk, sizeof(clk));
    std::string fkts;
    for (size_t i = 0; i < warnFkts_.size(); ++i) {
        char b[24];
        snprintf(b, sizeof(b), "%s%X x%u", i ? ", " : "", warnFkts_[i].first, (unsigned)warnFkts_[i].second);
        fkts += b;
    }
    printf("[HudTerm] factory warning over at %s: %u s, %u msgs (%s), longest gap %u.%u s, end: %s\n", clk,
           (unsigned)((warnLastMs_ - warnStartMs_) / 1000), (unsigned)warnMsgs_, fkts.c_str(),
           (unsigned)(warnLongestGap_ / 1000), (unsigned)(warnLongestGap_ % 1000 / 100), why);
}

void Core::setFactoryRoute(FactoryRoute r, uint32_t) {
    factoryRoute_ = r;
    if (navActive_ && r == kRouteActive) yieldRoute_ = true;
    if (r != kRouteNone) warnEnd(factoryRouteName(r));
}

// What our sent calls leave on show. The teardown gives panel 1 back to the navigation, not to us.
void Core::noteSent(const Call& c) {
    const int frame = cfg_.navFrame;
    if (c.fkt == kSwitchVisibility) {
        const uint16_t from = c.handle(), to = rdBe16(&c.payload[2]);
        if (cfg_.farFrame && to == cfg_.farFrame) {
            ourFar_ = true;
            ourPanel1_ = false;
        }
        if (cfg_.farFrame && from == cfg_.farFrame) ourFar_ = false;
        if (frame > 0 && to == frame) ourPanel1_ = leave_ != kLeaveSending;
    } else if (c.fkt == kSetVisibility) {
        if (frame > 0 && c.handle() == frame) ourPanel1_ = c.payload[2] != 0;
        if (cfg_.farFrame && c.handle() == cfg_.farFrame) ourFar_ = c.payload[2] != 0;
    }
}

// A navigation message on the far panel: its frame, a handle of the teardown, or a switch to the far panel.
bool Core::touchesFar(const most::View& m) const {
    if (m.len < 2) return false;
    const uint16_t h = rdBe16(m.data);
    if (h == cfg_.farFrame || (m.fkt == kSwitchVisibility && m.len >= 4 && rdBe16(m.data + 2) == cfg_.farFrame))
        return true;
    for (size_t i = 0; i < cfg_.farLeave.size(); ++i)
        if (cfg_.farLeave[i].handle() == h) return true;
    return false;
}

// Reads the batch that just finished: was our panel switched on (hide the strips again) and was it switched off (give
// them back -- #346 review). The two are separate facts: an identity change also clears ownFrameOn_, and that alone is
// not our frame going off.
bool Core::wantsNativeBars() {
    bool refresh = false;
    frameOffSeen_ = false;
    for (size_t i = 0; i < current_.calls.size(); ++i) {
        const Call& c = current_.calls[i];
        if (c.fkt == kSetVisibility && c.handle() == cfg_.navFrame) {
            ownFrameOn_ = c.payload[2] != 0;
            frameOffSeen_ = !ownFrameOn_;
            refresh = true;
        }
        if (c.fkt == kTextareaSetText && (c.handle() == 3 || c.handle() == 4)) refresh = true;
    }
    return ownFrameOn_ && refresh;
}

bool Core::nativeSendAllowed(const most::Msg& m, uint32_t generation, uint32_t now) {
    bool payload = m.data == setVisibility(21,false) || m.data == setVisibility(22,false) ||
                   (sendingRestore_ && (m.data == setVisibility(21,true) || m.data == setVisibility(22,true)));
    if (!currentNative_ || !(sendingRestore_ || nativeReady()) || generation != nativeGeneration_ || m.src != self_ ||
        m.dst != host_ || m.fblock != kFBlock || m.inst != kInst || m.fkt != kSetVisibility || !payload) return false;
    bool pending = false;
    for (size_t i = 0; i < inFlight_.size(); ++i)
        if (inFlight_[i].fkt == m.fkt && inFlight_[i].handle == rdBe16(&m.data[0])) {
            inFlight_[i].sentMs = now; // reply timeout starts after waiting for the physical send lock
            pending = true;
        }
    if (!pending) return false;
    if (sendingHide_) barsHidden_ = true;   // the hide is going out now: the strips are ours to put back
    recent_.add(m.fkt,rdBe16(&m.data[0]),now);
    return true;
}

void Core::nativeNotSent(const most::Msg& m, uint32_t stamp, uint32_t now) {
    const uint16_t h = rdBe16(&m.data[0]);
    recent_.remove(m.fkt,h,stamp);
    for (size_t i = 0; i < inFlight_.size(); ++i)
        if (inFlight_[i].fkt == m.fkt && inFlight_[i].handle == h) { inFlight_.erase(inFlight_.begin()+i); break; }
    if (currentNative_) nextCall_ = current_.calls.size();
    finishIfDone(now);
}

uint32_t Core::textRefusals(uint16_t* lastHandle) const {
    if (lastHandle) *lastHandle = lastRefusedText_;
    return textRefusals_;
}

void Core::dropWork(uint32_t now) {
    stats_.batchesDropped += (haveCurrent_ ? 1 : 0) + (uint32_t)pending_.size();
    if (haveCurrent_ || !pending_.empty()) ++epoch_;
    if (sendingRestore_) restoreDue_ = true;   // the bars are still ours to put back
    if (sendingHide_) barsHidden_ = true;      // some of the hides may have gone out before the drop
    sendingHide_ = false;
    haveCurrent_ = false;
    current_ = Batch();
    currentNative_ = false;
    sendingRestore_ = false;
    if (leave_ == kLeaveSending) endLeave("dropped", now);
    leave_ = kLeaveNone;
    ownFrameOn_ = false;
    pending_.clear();
    nextCall_ = 0;
    for (size_t i = 0; i < inFlight_.size(); ++i) {
        InFlight f = inFlight_[i];
        f.sentMs = now;
        dropped_.push_back(f);
    }
    inFlight_.clear();
}

void Core::expireDropped(uint32_t now) {
    size_t k = 0;
    for (size_t i = 0; i < dropped_.size(); ++i)
        if (left(dropped_[i].sentMs, cfg_.replyMs, now) > 0) dropped_[k++] = dropped_[i];
    dropped_.resize(k);
}

// An answer to a call dropped within replyMs: taken off the list. Older entries are let go.
bool Core::takeDropped(uint16_t fkt, bool byHandle, uint16_t handle, uint32_t now) {
    expireDropped(now);
    for (size_t i = 0; i < dropped_.size(); ++i) {
        if (dropped_[i].fkt != fkt || (byHandle && dropped_[i].handle != handle)) continue;
        dropped_.erase(dropped_.begin() + i);
        return true;
    }
    return false;
}

// A call of ours still waiting for this function and handle, or dropped within replyMs: a message from the host to
// another address is its copy. A cold cluster sends the copy late, and before our answer.
bool Core::awaited(const most::View& m, uint32_t now) const {
    if (m.len < 2) return false;
    uint16_t h = rdBe16(m.data);
    for (size_t i = 0; i < inFlight_.size(); ++i)
        if (inFlight_[i].fkt == m.fkt && inFlight_[i].handle == h) return true;
    for (size_t i = 0; i < dropped_.size(); ++i)
        if (dropped_[i].fkt == m.fkt && dropped_[i].handle == h && left(dropped_[i].sentMs, cfg_.replyMs, now) > 0)
            return true;
    return false;
}

void Core::refresh(const char* why, uint32_t now) {
    Status s = (!linkUp_ || !self_ || !host_) ? kOffline : failed_ ? kFailed
             : navActive_ ? kNavActive : kReady;
    if (s == status_) return;
    printf("[HudTerm] %s -> %s (%s)\n", statusName(status_), statusName(s), why);
    if (status_ == kNavActive && warnLog_) {
        char end[32];
        snprintf(end, sizeof(end), "quiet %u s%s", (unsigned)((cfg_.farLeave.empty() ? cfg_.navQuietMs : cfg_.warnQuietMs) / 1000),
                 frameOff_ ? " after frame off" : "");
        warnEnd(s == kOffline ? "link" : s == kFailed ? "failed" : end);
    }
    if (status_ == kReady) ++epoch_;          // what we drew may be gone or overdrawn: the driver redraws
    if (s != kReady) dropWork(now);
    if (s == kReady && cfg_.measureHandle && !haveSize_) measureDue_ = true;   // ask the buffer size once we can send
    if (status_ == kReady && s != kReady) {
        measureInFlight_ = measureLate_ = false;   // a pending measure is dropped; re-ask later
        if (barsHidden_ && s != kFailed) restoreDue_ = true;   // leaving ready with the strips hidden: give them back
    }
    status_ = s;
    changed_ = true;
}

void Core::fail(const char* why, uint32_t now) {
    printf("[HudTerm] FAILED: %s\n", why);
    failed_ = true;
    refresh(why, now);
    // A failed terminal has stopped talking to the cluster, and nothing proves a hide of ours went out: no restore
    // is sent to it (the cluster repaints its own strips when it drops us). Best effort, never a failure (#346).
    barsHidden_ = restoreDue_ = sendingRestore_ = false;
}

// The navigation state is kept across a link change: a route that ends while the link is down leaves us yielded until
// the navigation's next route ends, which is the safe side.
void Core::setLink(bool up, uint16_t self, uint32_t now) {
    if (!up) {
        if (!linkUp_) return;
        identityChanged();
        linkUp_ = false;          // self_ stays, so late answers to our old address are not taken for the navigation
        refresh("link down", now);
        return;
    }
    if (!isAppAddress(self)) {
        printf("[HudTerm] link up but address %04X is not an app address: nothing will be sent\n", self);
        linkUp_ = false;
        refresh("no usable address", now);
        return;
    }
    if (linkUp_ && self == self_) return;
    identityChanged();
    warnEnd("link");
    linkUp_ = true;
    self_ = self;
    failed_ = false;
    dropWork(now);
    char why[48];
    snprintf(why, sizeof(why), "link up, address %04X", self);
    refresh(why, now);
}

void Core::setHost(uint16_t host, uint32_t now) {
    if (!isRingNode(host)) host = 0;
    if (host == host_) return;
    char why[64];
    if (host) snprintf(why, sizeof(why), "82/00 host %04X%s", host, host_ ? " (changed)" : "");
    else snprintf(why, sizeof(why), "no 82/00 host on a ring node in the registry");
    identityChanged();
    warnEnd("link");
    host_ = host;
    failed_ = false;
    navActive_ = false;
    yieldRoute_ = false;
    routeOn_ = false;
    frameOff_ = false;
    ourFar_ = ourPanel1_ = false;
    recent_.clear();
    dropWork(now);
    dropped_.clear();                          // answers from the old host are not ours to match
    haveSize_ = false;                         // a new host's buffer is measured afresh
    measureInFlight_ = measureLate_ = false;
    measureDue_ = cfg_.measureHandle != 0;      // also a ready-to-ready host change needs a fresh answer
    refresh(why, now);
}

void Core::reset(uint32_t now) {
    if (!failed_) return;
    failed_ = false;
    refresh("reset", now);
}

SubmitResult Core::submit(const Batch& b, uint32_t) {
    if (b.calls.empty() || b.calls.size() > cfg_.maxBatch) {
        ++stats_.refused;
        printf("[HudTerm] batch '%s' refused: %u calls (1..%u)\n", b.label.c_str(), (unsigned)b.calls.size(), cfg_.maxBatch);
        return kRefused;
    }
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& c = b.calls[i];
        if (callOk(c, cfg_.handles)) continue;
        ++stats_.refused;
        printf("[HudTerm] batch '%s' refused: call %u, %03X %s handle %u, %u bytes, breaks a limit\n", b.label.c_str(),
               (unsigned)i, c.fkt, fktName(c.fkt), c.handle(), (unsigned)c.payload.size());
        return kRefused;
    }
    if (status_ != kReady) return kNotReady;
    if (!haveCurrent_) {
        ++stats_.batches;
        current_ = b;
        haveCurrent_ = true;
        nextCall_ = 0;
        batchStartMs_ = 0;
        return kQueued;
    }
    if (b.slot == kSlotAll) {                         // a clear: nothing waiting is wanted any more
        bool any = !pending_.empty();
        ++stats_.batches;
        if (any) ++stats_.replaced;
        pending_.clear();
        pending_.push_back(b);
        return any ? kReplaced : kQueued;
    }
    size_t k = 0;
    while (k < pending_.size() && pending_[k].slot != b.slot) ++k;
    if (k == pending_.size()) {
        ++stats_.batches;
        pending_.push_back(b);
        return kQueued;
    }
    if (b.full) {                                     // to the back: what it is drawn on goes out first
        ++stats_.batches;
        ++stats_.replaced;
        pending_.erase(pending_.begin() + k);
        pending_.push_back(b);
        return kReplaced;
    }
    if (!merge(pending_[k], b)) {
        ++stats_.refused;
        printf("[HudTerm] batch '%s' refused: merged into '%s' it would be over %u calls\n", b.label.c_str(),
               pending_[k].label.c_str(), cfg_.maxBatch);
        return kRefused;
    }
    ++stats_.merged;
    return kMerged;
}

bool Core::waiting(int slot) const {
    for (size_t i = 0; i < pending_.size(); ++i)
        if (pending_[i].slot == slot || pending_[i].slot == kSlotAll) return true;
    return false;
}

// A partial batch into its slot's waiting one: a text for a handle it already sets replaces that payload where it
// stands (the newest text wins, in the waiting batch's order), anything else is appended. Nothing changes if the result
// would be too long.
bool Core::merge(Batch& into, const Batch& b) {
    Batch m = into;
    for (size_t i = 0; i < b.calls.size(); ++i) {
        const Call& c = b.calls[i];
        size_t k = 0;
        if (c.fkt == kTextareaSetText || c.fkt == kPotentiometerSetValue)
            while (k < m.calls.size() && !(m.calls[k].fkt == c.fkt && m.calls[k].handle() == c.handle())) ++k;
        else
            k = m.calls.size();
        if (k < m.calls.size()) {
            m.calls[k].payload = c.payload;
            m.calls[k].afterReplies = m.calls[k].afterReplies || c.afterReplies;
            m.calls[k].allowTimeout = c.allowTimeout;
        } else m.calls.push_back(c);
    }
    if (m.calls.size() > cfg_.maxBatch) return false;
    into = m;
    return true;
}

bool Core::next(uint32_t now, most::Msg& out, bool* native) {
    if (native) *native = false;
    // A restore we owe (a frame-off, a detach, stop()) and the far-view teardown are the batches that also go out while
    // the terminal is not ready, one after the other. Neither displaces drawing or the buffer measurement, is waited
    // for, or fails the terminal on a refused send.
    if (status_ != kReady && restoreDue_ && !haveCurrent_ && inFlight_.empty()) installNativeRestore();
    installFarLeave(now);
    const bool restoring = currentNative_ && sendingRestore_, leaving = leave_ == kLeaveSending;
    if (status_ != kReady && !restoring && !leaving) return false;
    if (inFlight_.size() >= cfg_.maxInFlight) return false;
    // The one-shot buffer measurement goes first, ahead of any drawing and outside inFlight_: its answer is captured in
    // onAnswer, also a late one (tick() only notes the timeout), and no answer never fails the terminal. recent_.add so
    // the cluster's copy to the navigation is known as ours.
    if (status_ == kReady && !restoring && !leaving && cfg_.measureHandle && measureDue_ && !measureInFlight_) {
        Call mc(kGetSize, getSize(cfg_.measureHandle));
        if (buildCall(host_, mc, tag_, cfg_.handles, out)) {
            ++tag_;
            measureDue_ = false;
            measureInFlight_ = true;
            proofPending_ = cfg_.nativeBars;
            measureSentMs_ = now;
            recent_.add(kGetSize, cfg_.measureHandle, now);
            ++stats_.calls;
            return true;
        }
        measureDue_ = false;                   // cannot build (host or handle): keep the defaults
    }
    if (currentNative_ && !sendingRestore_ && !nativeReady()) {
        nextCall_ = current_.calls.size();
        finishIfDone(now);
    }
    if (!haveCurrent_ || nextCall_ >= current_.calls.size()) {
        // Nothing else to send: the restore owed, last (the measurement above goes first).
        if (status_ == kReady && restoreDue_ && installNativeRestore()) {
            // its two calls go out below
        } else return false;
    }
    const Call& c = current_.calls[nextCall_];
    if (c.afterReplies && !inFlight_.empty()) return false;
    HandleSet allowed = cfg_.handles;
    if (currentNative_) { allowed.allow(21); allowed.allow(22); }
    if (!buildCall(host_, c, tag_, allowed, out)) {   // checked at submit: only a host change could do this
        fail("a queued call no longer builds", now);
        return false;
    }
    if (nextCall_ == 0) batchStartMs_ = now;
    ++tag_;
    ++nextCall_;
    InFlight f;
    f.fkt = c.fkt;
    f.handle = c.handle();
    f.sentMs = now;
    f.allowTimeout = c.allowTimeout;
    inFlight_.push_back(f);
    if (!currentNative_) {
        recent_.add(c.fkt, f.handle, now);
        noteSent(c);
    }
    if (native) *native = currentNative_;
    ++stats_.calls;
    return true;
}

void Core::sendFailed(uint32_t now) {
    if (sendingRestore_ || leave_ == kLeaveSending) {   // a refused restore or teardown is given up, never a failure
        if (!currentNative_ && !inFlight_.empty()) inFlight_.pop_back();   // nativeNotSent takes a native call back
        currentNative_ = false;
        sendingRestore_ = false;
        nextCall_ = current_.calls.size();
        if (leave_ == kLeaveSending && leaveOutcome_.empty()) leaveOutcome_ = "send refused";
        finishIfDone(now);
        return;
    }
    fail("the MOST client did not send a call", now);
}

void Core::finishIfDone(uint32_t now) {
    if (!haveCurrent_ || nextCall_ < current_.calls.size() || !inFlight_.empty()) return;
    ++stats_.batchesDone;
    if (cfg_.logBatches)
        printf("[HudTerm] batch '%s': %u calls answered in %u ms\n", current_.label.c_str(),
               (unsigned)current_.calls.size(), now - batchStartMs_);
    const bool wasRestore = sendingRestore_;
    const bool wasLeave = leave_ == kLeaveSending;
    if (wasLeave) endLeave(leaveOutcome_.empty() ? "answered" : leaveOutcome_.c_str(), now);
    sendingHide_ = false;
    bool wantsBars = !currentNative_ && !wasRestore && !wasLeave && wantsNativeBars();
    bool bars = nativeReady() && wantsBars;
    currentNative_ = false;
    sendingRestore_ = false;
    // Our own frame went off in the batch that just finished: the cluster's strips are its own again (#346 review).
    if (!wasRestore && !wasLeave && barsHidden_ && frameOffSeen_) restoreDue_ = true;
    if (bars) {
        Batch b("native bars");
        // Manual hide permissions retain their original path; do not duplicate them.
        for (int h = 21; h <= 22; ++h)
            if (!cfg_.handles.has(h)) b.add(kSetVisibility,setVisibility(h,false));
        if (!b.calls.empty()) {
            current_ = b; currentNative_ = true; sendingHide_ = true; nextCall_ = 0; batchStartMs_ = 0;
            ++stats_.batches;
            return;
        }
    }
    haveCurrent_ = false;
    if (pending_.empty()) {
        if (!restoreDue_ || !installNativeRestore()) current_ = Batch();
        return;
    }
    current_ = pending_.front();
    pending_.erase(pending_.begin());
    haveCurrent_ = true;
    nextCall_ = 0;
}

void Core::onMessage(const most::View& m, uint32_t now) {
    if (m.fblock != kFBlock || m.inst != kInst || !host_) return;
    if (self_ && m.src == self_) return;                      // our own, if the server shows them to us
    if (self_ && m.dst == self_) {
        if (m.src == host_) onAnswer(m, now);
        return;
    }
    if (m.src != host_ && m.dst != host_) return;             // not this terminal
    // The cluster's copy of an answer to us. A late answer to the measurement is past recent_'s window, and its copy
    // may come before our own: while it is awaited, a size for the measured handle is ours too, not the navigation.
    bool measureCopy = (measureInFlight_ || proofPending_) && m.fkt == kGetSize && m.len >= 2 && rdBe16(m.data) == cfg_.measureHandle;
    if (m.src == host_ && (measureCopy || recent_.isCopy(m.fkt, m.data, m.len, now) || awaited(m, now))) {
        ++stats_.copies;
        if (cfg_.logCopies) {
            if (navActive_) printf("[HudTerm]   copy? +%u ms %s\n", (unsigned)(now - navStartMs_), describeMsg(m).c_str());
            else printf("[HudTerm]   copy? %s %s\n", statusName(status_), describeMsg(m).c_str());
        }
        return;
    }
    onNav(m, now);
}

// ErrorAck (9) carries the handle first, like every answer to an Ack method; Error (F) does not, so it matches on the
// function alone. A refusal fails the terminal unless it belongs to a dropped call or the optional size measurement.
void Core::onAnswer(const most::View& m, uint32_t now) {
    if (m.op == most::kOpProcessingAck || m.op == most::kOpProcessing) return;   // still working: the timeout stands
    // The legacy fitter accepts additional replies. Only a solicited current-primary ResultAck is hide proof.
    if (proofPending_ && most::classify(m) == most::kNormal && m.fkt == kGetSize && m.op == most::kOpResultAck &&
        (m.len == 6 || (m.len == 7 && m.data[2] == 1)) && rdBe16(m.data) == cfg_.measureHandle) {
        const uint8_t* a = m.data + (m.len == 7 ? 3 : 2);
        int w = rdBe16(a), h = rdBe16(a+2);
        if (w >= 24 && h >= 24 && w <= 1023 && h <= 1023) {
            compactSize_ = w == 126 && h == 77;
            proofPending_ = false;
            if (compactSize_) ++epoch_; // late evidence redraws the same view even with pinned/equal geometry
        }
    }
    if (m.fkt == kGetSize && (m.op == most::kOpError ||
        (m.op == most::kOpErrorAck && m.len >= 2 && rdBe16(m.data) == cfg_.measureHandle))) proofPending_ = false;
    bool sized = (m.op == most::kOpResultAck || m.op == most::kOpStatus) && (m.len == 6 || m.len == 7);
    if (m.fkt == kGetSize && measureInFlight_ && (!sized || rdBe16(m.data) == cfg_.measureHandle)) {
        // The buffer measurement, outside inFlight_ (a size for another handle is not it: matched below, a stray).
        if (sized) {
            const uint8_t* a = m.data + (m.len == 7 ? 3 : 2);   // skip the handle, and the 6WB form's 01 byte
            int w = (a[0] << 8) | a[1], h = (a[2] << 8) | a[3];
            if (w > 0 && h > 0) { sizeW_ = w; sizeH_ = h; haveSize_ = true; }
            if (measureLate_)
                printf("[HudTerm] ImageGetSize answered late, after %u ms: %dx%d\n", (unsigned)(now - measureSentMs_), w,
                       h);
        }
        measureInFlight_ = measureLate_ = false;        // answered (or a form we don't read): keep the defaults, don't fail
        recent_.add(kGetSize, cfg_.measureHandle, now);  // its copy to the navigation may follow: ours
        ++stats_.answers;
        return;
    }
    bool error = m.op != most::kOpResultAck && m.op != most::kOpStatus;
    bool byHandle = m.op != most::kOpError && m.len >= 2;
    uint16_t h = byHandle ? rdBe16(m.data) : 0;
    size_t i = 0;
    while (i < inFlight_.size() && !(inFlight_[i].fkt == m.fkt && (!byHandle || inFlight_[i].handle == h))) ++i;
    bool matched = i < inFlight_.size();
    if (matched) {
        if (now - inFlight_[i].sentMs > cfg_.copyMs) ++stats_.slow;
        inFlight_.erase(inFlight_.begin() + i);
    }
    if (byHandle) recent_.add(m.fkt, h, now);        // its copy to the navigation may follow: ours
    if (error && !matched && takeDropped(m.fkt, byHandle, h, now)) {
        ++stats_.lateErrors;
        printf("[HudTerm] %s(%X) to %03X %s handle %u, a call dropped when the terminal left ready: not a failure\n",
               most::opName(m.op), m.op, m.fkt, fktName(m.fkt), h);
        return;
    }
    if (!matched && m.op == most::kOpErrorAck && m.fkt == kGetSize && cfg_.measureHandle && h == cfg_.measureHandle) {
        // Factory navigation or a display change can drop the optional measurement before its reply arrives.
        ++stats_.lateErrors;
        printf("[HudTerm] late ImageGetSize refusal ignored; keeping the current bounds\n");
        return;
    }
    if (error) {
        ++stats_.errors;
        char why[160];
        int n = snprintf(why, sizeof(why), "%s(%X) to %03X %s%s, payload", most::opName(m.op), m.op, m.fkt, fktName(m.fkt),
                         matched ? "" : " (matches no call in flight)");
        for (size_t k = 0; k < m.len && k < 12 && n < (int)sizeof(why) - 4; ++k)
            n += snprintf(why + n, sizeof(why) - n, " %02x", m.data[k]);
        if (matched && leave_ == kLeaveSending) {      // a teardown is in flight (a native restore may queue behind it)
            char o[96], hs[16] = "";
            if (byHandle) snprintf(hs, sizeof(hs), " h%u", h);
            snprintf(o, sizeof(o), "refused: %s(%X) to %03X %s%s, not a failure", most::opName(m.op), m.op, m.fkt,
                     fktName(m.fkt), hs);
            if (leaveOutcome_.empty()) leaveOutcome_ = o;
            finishIfDone(now);
            return;
        }
        if (matched && (m.fkt == kTextareaSetText || m.fkt == kPotentiometerSetValue)) {
            printf("[HudTerm] %s: %s refused, guidance kept\n", why,
                   m.fkt == kTextareaSetText ? "text" : "distance bar");
            if (m.fkt == kTextareaSetText) {           // the driver may send that text again in letters the font has
                ++textRefusals_;
                lastRefusedText_ = h;
            }
            finishIfDone(now);                          // matched only: an unrelated error still fails the terminal
            return;
        }
        fail(why, now);
        return;
    }
    if (!matched) {
        takeDropped(m.fkt, byHandle, h, now);
        ++stats_.strays;
        return;
    }
    ++stats_.answers;
    finishIfDone(now);
}

// Whether a navigation message (its call, or the cluster's answer with the call's payload) draws: a route is on screen.
// Clearing up (RemoveAllItems, empty texts, other instances switched off) is not drawing.
static bool draws(const most::View& m) {
    switch (m.fkt) {
        case kSwitchVisibility: case kAddPolygon: case kAddCircle: case kAddCircleDiameter: case 0xC05:   // ImageAddBitmap
            return true;
        case kTextareaSetText:                    // handle, encoding byte, then the text
            for (size_t i = 3; i < m.len; ++i)
                if (m.data[i]) return true;
            return false;
        default:
            return false;
    }
}

void Core::onNav(const most::View& m, uint32_t now) {
    ++stats_.navMsgs;
    lastNavMs_ = now;
    if (m.fkt == kSetVisibility && m.len >= 3 && cfg_.navFrame > 0 && rdBe16(m.data) == cfg_.navFrame) {
        routeOn_ = m.data[2] != 0;
        frameOff_ = !routeOn_;
    } else if (draws(m) && !frameOff_) {
        routeOn_ = true;
    }
    if (!navActive_) {
        navActive_ = true;
        yieldRoute_ = factoryRoute_ == kRouteActive;
        warnSeen_ = false;
        navStartMs_ = now;
        char why[96];
        snprintf(why, sizeof(why), "factory navigation: %04X->%04X %03X %s %s(%X) len %u", m.src, m.dst, m.fkt,
                 fktName(m.fkt), most::opName(m.op), m.op, (unsigned)m.len);
        refresh(why, now);
        if (leave_ == kLeaveHeld) leave_ = kLeaveNone;   // a hold never outlasts its yield
        farTouched_ = false;
    }
    const bool counts = m.op != most::kOpStatus;   // a status notification neither makes nor prolongs a warning
    if (counts && !warnSeen_) {
        warnSeen_ = true;
        if (status_ == kNavActive && warning()) {
            warnBegin(now);
            if (ourFar_ && !cfg_.farLeave.empty()) leave_ = kLeaveHeld;
        }
    }
    if (warnLog_) warnMessage(m, now);
    if (counts) warnLastMs_ = now;
    if (leave_ == kLeaveHeld && touchesFar(m)) farTouched_ = true;
}

// The guidance moved between the HUD and the cluster, whose picture buffers differ: ask ImageGetSize again, ahead of
// the next drawing. The last size stands until the answer (a driver refits only on a change).
// Only the cluster's own message counts (an answer from the navigation would be on the same function), and only a
// place other than the last one: with the factory navigation coded in but not licensed, the function arrived many times
// a second from the start on (F30, #264), and asking on each one sent ImageGetSize at bus speed. The first one after a
// start asks once.
void Core::guidanceMoved(const most::View& m) {
    if (!cfg_.measureHandle || !host_ || m.src != host_) return;
    if (haveMovedTo_ && m.len == movedTo_.size() && (m.len == 0 || memcmp(m.data, &movedTo_[0], m.len) == 0)) return;
    identityChanged();
    movedTo_.assign(m.data, m.data + m.len);
    haveMovedTo_ = true;
    measureInFlight_ = measureLate_ = false;
    measureDue_ = true;
    ++stats_.remeasures;
}

// A navigation we yield to holds the HUD until its frame goes off and it is quiet (tick): a parked route is quiet too,
// and is not to be drawn over. But a navigation that went without its frame-off would hold it for good: CarPlay
// Advanced on the same picture buffers, when the CarPlay session ended mid-route (F30, #264), left its last picture on
// show and our Android Auto guidance never drew until the daemon restarted. So a new guidance of ours, which has drawn
// nothing yet (the driver's call, Port::claim), takes the HUD over from a navigation quiet for navQuietMs, route on
// screen or not. One still drawing keeps it, and drawing again takes it back.
bool Core::claim(uint32_t now) {
    if (navActive_ && left(lastNavMs_, cfg_.navQuietMs, now) == 0) {
        warnEnd("claimed by our guidance");
        navActive_ = false;
        routeOn_ = false;
        refresh("factory navigation quiet with its route on screen: our new guidance takes the HUD", now);
        frameOff_ = false;
    }
    return status_ == kReady;
}

void Core::tick(uint32_t now) {
    // No answer to ImageGetSize in time. A cold cluster answers it later (after an iDrive restart, #264), so keep
    // listening and take it then; meanwhile the defaults stand. Never a failure, never asked again.
    if (measureInFlight_ && !measureLate_ && left(measureSentMs_, cfg_.copyMs, now) == 0) {
        measureLate_ = true;
        printf("[HudTerm] no answer to ImageGetSize in %u ms: still listening, the defaults meanwhile\n",
               (unsigned)cfg_.copyMs);
    }
    while (status_ == kReady && !inFlight_.empty() && left(inFlight_[0].sentMs, cfg_.replyMs, now) == 0) {
        InFlight f = inFlight_.front();
        ++stats_.timeouts;
        char why[96];
        snprintf(why, sizeof(why), "no answer to %03X %s handle %u in %u ms", f.fkt, fktName(f.fkt), f.handle, cfg_.replyMs);
        if (!f.allowTimeout) {
            fail(why, now);
            break;
        }
        printf("[HudTerm] %s, skipped %s\n", why,
               leave_ == kLeaveSending ? "far view teardown call" : "optional media text");
        inFlight_.erase(inFlight_.begin());
        f.sentMs = now;
        expireDropped(now);
        dropped_.push_back(f);
        if (leave_ == kLeaveSending && leaveOutcome_.empty()) leaveOutcome_ = "timed out";
        finishIfDone(now);
    }
    installFarLeave(now);
    if (navActive_ && !routeOn_ && quietLeft(now) == 0) {
        navActive_ = false;
        refresh("factory navigation finished: no route on screen, then quiet", now);
        frameOff_ = false;                     // the next drawing, frame-on seen or not, is a route again
    }
}

uint32_t Core::quietLeft(uint32_t now) const {
    if (warning() && !cfg_.farLeave.empty()) return left(warnLastMs_, cfg_.warnQuietMs, now);
    return left(lastNavMs_, cfg_.navQuietMs, now);
}

uint32_t Core::msUntilDeadline(uint32_t now) const {
    uint32_t d = 0xFFFFFFFFu;
    if (status_ == kReady && !inFlight_.empty()) {
        uint32_t t = left(inFlight_[0].sentMs, cfg_.replyMs, now);
        if (t < d) d = t;
    }
    if (navActive_ && !routeOn_) {
        uint32_t t = quietLeft(now);
        if (t < d) d = t;
    }
    if (leave_ == kLeaveHeld) {   // past the hold it waits for a batch's answers, which wake the thread
        uint32_t t = left(warnStartMs_, cfg_.farLeaveHoldMs, now);
        if (t > 0 && t < d) d = t;
    }
    return d;
}

bool Core::takeStatusChange(Status& s) {
    if (!changed_) return false;
    changed_ = false;
    s = status_;
    return true;
}

// ---- HudTerminal ---------------------------------------------------------------------------------------------------

HudTerminal::HudTerminal(const Config& cfg)
    : core_(cfg), client_(NULL), send_(NULL), sendUser_(NULL), statusCb_(NULL), statusUser_(NULL), running_(false),
      stop_(false), clientIdentity_(0) {
    memset(&lastHealth_, 0, sizeof(lastHealth_));
    pthread_mutex_init(&lock_, NULL);
    pthread_condattr_t a;
    pthread_condattr_init(&a);
    pthread_condattr_setclock(&a, CLOCK_MONOTONIC);
    pthread_cond_init(&cond_, &a);
    pthread_condattr_destroy(&a);
}

HudTerminal::~HudTerminal() {
    stop();
    pthread_cond_destroy(&cond_);
    pthread_mutex_destroy(&lock_);
}

bool HudTerminal::attach(most::Client& c, bool sending) {
    client_ = &c;
    if (!send_) {
        send_ = &HudTerminal::clientSend;
        sendUser_ = this;
    }
    if (sending && !c.allowSend(kFBlock, kInst)) return false;
    return c.addRoute(kFBlock, kInst, most::kAny, most::kAny, &HudTerminal::msgTramp, this) &&
           c.addRoute(kGuidanceFBlock, kGuidanceInst, kGuidanceMovedFkt, most::kAny, &HudTerminal::movedTramp, this) &&
           c.addLinkListener(&HudTerminal::linkTramp, this) && c.addRegistryListener(&HudTerminal::regTramp, this);
}

void HudTerminal::setSender(SendFn fn, void* user) {
    send_ = fn;
    sendUser_ = user;
}

void HudTerminal::setStatusListener(StatusCb cb, void* user) {
    statusCb_ = cb;
    statusUser_ = user;
}

bool HudTerminal::start() {
    if (running_) return false;
    stop_ = false;
    if (pthread_create(&thread_, NULL, &HudTerminal::threadMain, this) != 0) {
        printf("[HudTerm] could not start the send thread\n");
        return false;
    }
    running_ = true;
    return true;
}

void HudTerminal::stop() {
    if (!running_) return;
    // Put the native speed bars back before the thread goes, so a stopped daemon does not leave the compact F30 HUD
    // without its own strips (#346 review). Best effort: it goes out through the normal queue while the thread still
    // runs, and it is given a short window -- the terminal is never failed over it.
    pthread_mutex_lock(&lock_);
    core_.requestNativeRestore(nowMs());
    pthread_mutex_unlock(&lock_);
    wake();
    for (int i = 0; i < 20; ++i) {
        pthread_mutex_lock(&lock_);
        bool waiting = core_.nativeRestorePending() && core_.busy();
        pthread_mutex_unlock(&lock_);
        if (!waiting) break;
        struct timespec d = { 0, 10 * 1000000 };
        nanosleep(&d, NULL);
    }
    pthread_mutex_lock(&lock_);
    stop_ = true;
    pthread_cond_signal(&cond_);
    pthread_mutex_unlock(&lock_);
    pthread_join(thread_, NULL);
    running_ = false;
}

void HudTerminal::wake() { pthread_cond_signal(&cond_); }

SubmitResult HudTerminal::submit(const Batch& b) {
    pthread_mutex_lock(&lock_);
    SubmitResult r = core_.submit(b, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return r;
}

void HudTerminal::reset() {
    pthread_mutex_lock(&lock_);
    core_.reset(nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

void HudTerminal::setFactoryRoute(FactoryRoute r) {
    pthread_mutex_lock(&lock_);
    if (core_.factoryRoute() == r) {
        pthread_mutex_unlock(&lock_);
        return;
    }
    core_.setFactoryRoute(r, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

Status HudTerminal::status() const {
    pthread_mutex_lock(&lock_);
    Status s = core_.status();
    pthread_mutex_unlock(&lock_);
    return s;
}

uint32_t HudTerminal::epoch() const {
    pthread_mutex_lock(&lock_);
    uint32_t e = core_.epoch();
    pthread_mutex_unlock(&lock_);
    return e;
}

bool HudTerminal::waiting(int slot) const {
    pthread_mutex_lock(&lock_);
    bool w = core_.waiting(slot);
    pthread_mutex_unlock(&lock_);
    return w;
}

bool HudTerminal::measuredSize(int& w, int& h) const {
    pthread_mutex_lock(&lock_);
    bool ok = core_.measuredSize(w, h);
    pthread_mutex_unlock(&lock_);
    return ok;
}

uint32_t HudTerminal::textRefusals(uint16_t* lastHandle) const {
    pthread_mutex_lock(&lock_);
    uint32_t n = core_.textRefusals(lastHandle);
    pthread_mutex_unlock(&lock_);
    return n;
}

bool HudTerminal::measuring() const {
    pthread_mutex_lock(&lock_);
    bool m = core_.measuring();
    pthread_mutex_unlock(&lock_);
    return m;
}

// Polled: it is only used for a clear, where a short wait does not matter.
bool HudTerminal::waitIdle(uint32_t ms) {
    uint32_t t0 = nowMs();
    for (;;) {
        pthread_mutex_lock(&lock_);
        Status s = core_.status();
        bool busy = core_.busy();
        pthread_mutex_unlock(&lock_);
        if (s != kReady) return false;
        if (!busy) return true;
        if (nowMs() - t0 >= ms) return false;
        struct timespec d = { 0, 10 * 1000000 };
        nanosleep(&d, NULL);
    }
}

TerminalStats HudTerminal::stats() const {
    pthread_mutex_lock(&lock_);
    TerminalStats s = core_.stats();
    pthread_mutex_unlock(&lock_);
    return s;
}

void HudTerminal::logHealth() {
    pthread_mutex_lock(&lock_);
    TerminalStats t = core_.stats(), l = lastHealth_;
    lastHealth_ = t;
    Status s = core_.status();
    uint16_t host = core_.host();
    pthread_mutex_unlock(&lock_);
    printf("[HudTerm] %s, host %04X: batches %u (done %u, dropped %u, replaced %u, merged %u, refused %u), calls %u, "
           "answers %u, copies %u, strays %u, nav msgs %u, timeouts %u, errors %u (late %u), remeasures %u, "
           "slow answers %u\n",
           statusName(s), host, t.batches - l.batches, t.batchesDone - l.batchesDone, t.batchesDropped - l.batchesDropped,
           t.replaced - l.replaced, t.merged - l.merged, t.refused - l.refused, t.calls - l.calls, t.answers - l.answers, t.copies - l.copies,
           t.strays - l.strays, t.navMsgs - l.navMsgs, t.timeouts - l.timeouts, t.errors - l.errors,
           t.lateErrors - l.lateErrors, t.remeasures - l.remeasures, t.slow - l.slow);
}

void HudTerminal::onMessage(const most::View& m) {
    uint32_t identity = client_ ? client_->identityEpoch() : 0;
    uint16_t address = client_ ? client_->selfAddress() : 0;
    pthread_mutex_lock(&lock_);
    syncIdentity(identity,address);
    core_.onMessage(m, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

bool HudTerminal::claim() {
    pthread_mutex_lock(&lock_);
    bool ready = core_.claim(nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
    return ready;
}

void HudTerminal::onGuidanceMoved(const most::View& m) {
    pthread_mutex_lock(&lock_);
    core_.guidanceMoved(m);
    wake();
    pthread_mutex_unlock(&lock_);
}

void HudTerminal::onLink(bool up, uint16_t self) {
    pthread_mutex_lock(&lock_);
    core_.setLink(up, self, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

void HudTerminal::onRegistry(const std::vector<most::RegistryEntry>& reg) {
    uint16_t host = terminalHost(reg);
    pthread_mutex_lock(&lock_);
    core_.setHost(host, nowMs());
    wake();
    pthread_mutex_unlock(&lock_);
}

void HudTerminal::msgTramp(const most::View& m, void* self) { static_cast<HudTerminal*>(self)->onMessage(m); }
void HudTerminal::movedTramp(const most::View& m, void* self) { static_cast<HudTerminal*>(self)->onGuidanceMoved(m); }

// On the DSI callback thread, after the client released its lock, so selfAddress() is safe here.
void HudTerminal::linkTramp(most::LinkState s, void* self) {
    HudTerminal* t = static_cast<HudTerminal*>(self);
    bool up = s == most::kUp;
    t->onLink(up, up && t->client_ ? t->client_->selfAddress() : 0);
}

void HudTerminal::regTramp(const std::vector<most::RegistryEntry>& reg, void* self) {
    static_cast<HudTerminal*>(self)->onRegistry(reg);
}

bool HudTerminal::clientSend(const most::Msg& m, void* self) {
    HudTerminal* t = static_cast<HudTerminal*>(self);
    return t->client_ && t->client_->send(m);
}

void HudTerminal::syncIdentity(uint32_t identity, uint16_t address) {
    if (identity == clientIdentity_) return;
    clientIdentity_ = identity;
    core_.identityChanged();
    if (address && core_.status() != kOffline) core_.setLink(true,address,nowMs());
}

bool HudTerminal::nativeGuard(const most::Msg& actual, void* user) {
    NativeSend* n = static_cast<NativeSend*>(user);
    HudTerminal* t = n->terminal;
    uint32_t identity = t->client_ ? t->client_->identityEpoch() : 0;
    pthread_mutex_lock(&t->lock_);
    t->syncIdentity(identity,actual.src);
    n->stamp = nowMs();
    n->allowed = !t->stop_ && t->core_.nativeSendAllowed(actual,n->generation,n->stamp);
    pthread_mutex_unlock(&t->lock_);
    return n->allowed;
}

void* HudTerminal::threadMain(void* self) {
    static_cast<HudTerminal*>(self)->run();
    return NULL;
}

// Sends with the lock released, so the DSI callback thread never waits behind a send; the call is already in flight
// when its answer can arrive.
void HudTerminal::run() {
    pthread_mutex_lock(&lock_);
    while (!stop_) {
        pthread_mutex_unlock(&lock_);
        uint32_t identity = client_ ? client_->identityEpoch() : 0;
        uint16_t address = client_ ? client_->selfAddress() : 0;
        pthread_mutex_lock(&lock_);
        syncIdentity(identity,address);
        uint32_t now = nowMs();
        core_.tick(now);
        most::Msg m;
        bool native;
        while (!stop_ && core_.next(now, m, &native)) {
            NativeSend n = { this, core_.nativeGeneration(), 0, false };
            if (native) m.src = core_.selfAddress();
            SendFn fn = send_;
            void* user = sendUser_;
            pthread_mutex_unlock(&lock_);
            bool ok;
            if (native && client_ && fn == &HudTerminal::clientSend && user == this) ok = client_->sendGuarded(m,&HudTerminal::nativeGuard,&n);
            else if (native) {
                // Scripted sender: the production path above checks after the real MOST send lock.
                most::Msg actual = m;
                ok = nativeGuard(actual,&n) && fn && fn(m,user);
            } else ok = fn && fn(m, user);
            pthread_mutex_lock(&lock_);
            now = nowMs();
            bool restore = native && core_.wasRestore(m);
            if (!ok && native) core_.nativeNotSent(m,n.stamp,now);
            if (!ok && (!native || (n.allowed && !restore))) core_.sendFailed(now);
        }
        Status s;
        if (core_.takeStatusChange(s)) {
            StatusCb cb = statusCb_;
            void* user = statusUser_;
            pthread_mutex_unlock(&lock_);
            if (cb) cb(s, user);
            pthread_mutex_lock(&lock_);
            continue;
        }
        uint32_t wait = core_.msUntilDeadline(now);
        if (wait > 1000) wait = 1000;
        struct timespec ts;
        clock_gettime(CLOCK_MONOTONIC, &ts);
        uint64_t ns = (uint64_t)ts.tv_nsec + (uint64_t)(wait + 1) * 1000000ull;
        ts.tv_sec += (time_t)(ns / 1000000000ull);
        ts.tv_nsec = (long)(ns % 1000000000ull);
        int rc = pthread_cond_timedwait(&cond_, &lock_, &ts);
        (void)rc;
    }
    pthread_mutex_unlock(&lock_);
}

} // namespace hudterm
} // namespace nbt
