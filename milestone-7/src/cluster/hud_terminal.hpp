// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef CLUSTER_HUD_TERMINAL_HPP
#define CLUSTER_HUD_TERMINAL_HPP

// The MOST transport for the cluster's HUDTerminal (FB 82/00, cluster/hudterm.hpp). A cluster driver hands it batches
// of calls; it sends them to the registry's host of 82/00, matches the cluster's answers, and steps aside whenever the
// factory navigation uses the terminal. It knows nothing of what is drawn: the handles it may use and the factory's
// frame instance come from the driver's profile.
//
// Core is the logic, pure and single-threaded, with time passed in: host-tested in tests/test_hud_terminal.cpp against
// a scripted cluster. HudTerminal runs a Core on its own send thread, fed by most::Client's callbacks.
//
// Status:
//   kOffline    no MOST link, no registered address, or no host of 82/00 in the registry
//   kReady      batches are sent
//   kNavActive  the factory navigation is using the terminal: queued work is dropped, and nothing is sent but the
//               native bars back and the far-view teardown
//   kFailed     a call got no answer within the reply timeout, or an error answer: nothing is sent until reset(), the
//               link comes back, or the host changes
// Leaving kReady drops the batch in progress and the one queued, so on the way back to kReady the driver redraws its
// whole state. It is told through the status listener, and epoch() changes whenever work was dropped.
//
// Batches: one is sent at a time, back to back. Each belongs to a slot, one per thing the driver draws on its own (the
// main picture with its texts, a route overlay, lanes), and one batch per slot waits behind the one in progress, in
// the order they came. A "full" batch redraws everything of its slot (a new maneuver, a new route), so a full batch
// submitted while one of its slot waits takes its place, at the back of the queue: what it draws on comes first. A
// partial batch (a new distance) is merged into its slot's waiting batch instead: a text call for a handle the waiting
// batch already sets replaces that call's payload in place, anything else is appended. So a distance update never
// wipes out a new maneuver that has not gone out yet, and a new route never wipes out the roads it is drawn on. A
// batch for every slot (a clear) takes the place of everything waiting.
//
// The factory navigation, as the 6WA showed it (car, S19):
//   - what we see of it is the cluster's answers to it (host -> the navigation's address, each with its call's
//     payload); its calls to the host are not routed to us. A call to the host would count the same way.
//   - any FB 82 message to or from the host that is neither ours, nor an answer to us, nor the cluster's copy of an answer
//     to us (RecentCalls) is the navigation: we yield from that message on.
//   - a route is on screen once the navigation draws: SetVisibility(frame, 1), SwitchVisibility, an item added, or a
//     non-empty text. A route ends with SetVisibility(frame, 0), then the navigation clearing its instances (no
//     drawing), about 3 s later. Once the frame is off, nothing but SetVisibility(frame, 1) puts a route back on
//     screen until we are released: the clean-up may swap buffers back or set a status text, and that must not keep
//     us yielded for good.
//   - quiet alone does not end a route: the navigation only sends on a change, so a parked car on a route is quiet too.
//     So the navigation is over once no route is on screen and the terminal has been quiet for navQuietMs. Traffic that
//     never draws (a set-up, a status) ends that way too.
//   - a warning without a route (a speed camera: no route on iDrive, per KombiNav's route state) sends about every 6 s,
//     so it counts as over after warnQuietMs (15 s) of quiet, when the profile has a far-view leave call. With our far
//     view on top, farLeave goes out farLeaveHoldMs after the warning began, unless the navigation touched the far
//     panel or an iDrive route started meanwhile; it is never waited for and never fails the terminal. A status
//     notification (op Status, like the cluster's C01) is a plain yield: it neither makes a warning nor, with a far-view
//     leave call, counts for a warning's quiet.
//   - at start-up the navigation is taken to be idle: whether a route that is already running can be seen without
//     traffic is a car test still to do. Its state is kept when the link drops (a route that ended meanwhile leaves us
//     yielded until the next one ends, the safe side) and reset when the host changes.
//
// A cold cluster answers late: for minutes after a cold start every answer came alike 1.1 to 7.5 s after its call, none
// was lost (6WA, 2026-11-20). So replyMs is long, and the cluster's copy of an answer to us is ours while its call
// waits and within copyMs of the call or of our answer. A window from the call alone took a late copy for the
// navigation drawing; one of replyMs would take the navigation for our copies for that long.
//
// Answers to calls the terminal dropped (leaving kReady drops the calls in flight) can still arrive. Within replyMs of
// the drop, a success is a stray and an error is counted (lateErrors) and does not fail the terminal: a navigation
// taking over the instances can make a call of ours fail that was fine when it was sent.

#include "cluster/hudterm.hpp"
#include "most/client.hpp"
#include <pthread.h>
#include <stdint.h>
#include <string>
#include <utility>
#include <vector>

namespace nbt {
namespace hudterm {

enum Status { kOffline, kReady, kNavActive, kFailed };
const char* statusName(Status s);

enum FactoryRoute { kRouteUnknown = 0, kRouteNone, kRouteActive };
const char* factoryRouteName(FactoryRoute r);

struct Config {
    HandleSet handles;       // the only handles calls may use
    int navFrame;            // the factory navigation's frame instance: SetVisibility(navFrame, 0) ends a route
    uint32_t replyMs;        // per call: no answer in this long fails the terminal
    uint32_t copyMs;         // the copy window; an answer later than this is slow
    uint32_t navQuietMs;     // quiet after the frame went off before the navigation counts as finished
    unsigned maxInFlight;    // calls sent and not yet answered; a batch goes out back to back up to this
    unsigned maxBatch;       // calls admitted in one batch: 32 by default (main's limit); only the opt-in paths that
                             // build more are raised to 64 (hudterm::batchCap, set in nav_core)
    bool logBatches;         // a line per finished batch (otherwise only status changes, refusals and failures)
    uint16_t measureHandle;  // ImageGetSize is asked for this handle once the terminal is ready, for the driver to fit
                             // its box to the cluster's real buffer (0 = don't; the shadow mode leaves it 0)
    bool nativeBars;         // fixed compact 6WA roles: optional guarded hides after a main drawing batch
    uint16_t farFrame;       // the far-view panel's handle (0 = the profile has none)
    std::vector<Call> farLeave;  // calls that take the far view off the HUD (empty = never)
    uint32_t farLeaveHoldMs; // farLeave waits this long after the warning began; dropped if the far panel is touched
                             // or a route is reported
    uint32_t warnQuietMs;    // quiet before a factory warning without a route counts as finished
    uint32_t warnLogMax;     // factory messages logged per warning
    bool logCopies;          // also log the cluster's copies of our answers
    Config() : navFrame(-1), replyMs(10000), copyMs(1500), navQuietMs(5000), maxInFlight(8), maxBatch(32),
               logBatches(false), measureHandle(0), nativeBars(false), farFrame(0), farLeaveHoldMs(1000),
               warnQuietMs(15000), warnLogMax(40), logCopies(false) {}
};

// What a batch draws: its own slot's waiting batch is the only one it may take the place of or merge into.
enum Slot { kSlotMain = 0, kSlotRoute, kSlotLanes, kSlotCount, kSlotAll = 255 };

struct Batch {
    std::string label;       // for the log
    std::vector<Call> calls;
    bool full;               // redraws everything of its slot: may replace that slot's waiting batch
    uint8_t slot;            // Slot; kSlotAll (a clear) replaces every waiting batch
    Batch() : full(false), slot(kSlotMain) {}
    explicit Batch(const char* l, bool f = false, uint8_t s = kSlotMain) : label(l), full(f), slot(s) {}
    void add(uint16_t fkt, const std::vector<uint8_t>& p, bool afterReplies = false, bool allowTimeout = false) {
        calls.push_back(Call(fkt, p, afterReplies, allowTimeout));
    }
};

enum SubmitResult {
    kQueued,      // will be sent after the batch in progress, if any
    kReplaced,    // a full batch took the place of a queued one of its slot that had not started: the newest wins
    kMerged,      // a partial batch was merged into its slot's queued one
    kNotReady,    // status is not kReady: dropped, the driver redraws when kReady comes back
    kRefused      // empty, too long, or a call breaks a limit (cluster/hudterm.hpp): nothing of it is sent
};
const char* submitResultName(SubmitResult r);

struct TerminalStats {
    uint32_t batches, batchesDone, batchesDropped, replaced, merged, refused;
    uint32_t calls, answers, copies, strays, navMsgs, timeouts, errors, lateErrors;
    uint32_t remeasures;     // the guidance moved (kGuidanceMovedFkt): the picture buffer asked again
    uint32_t slow;           // answers later than copyMs
    uint32_t farLeaves, farLeavesSkipped;   // far-view teardowns sent, and held ones that did not go out
    uint32_t warnings;       // factory warnings logged
};

class Core {
public:
    explicit Core(const Config& cfg);

    // Inputs. now: monotonic ms.
    void setLink(bool up, uint16_t self, uint32_t now);
    void setHost(uint16_t host, uint32_t now);
    void onMessage(const most::View& m, uint32_t now);
    void tick(uint32_t now);                  // timeouts and the end of the navigation's route
    void guidanceMoved(const most::View& m);  // the cluster's kGuidanceMovedFkt: on a new place, measure again
    bool claim(uint32_t now);                 // a new guidance of ours: a quiet navigation's HUD is ours (Port)
    void reset(uint32_t now);                 // leave kFailed
    void setFactoryRoute(FactoryRoute r, uint32_t now);
    FactoryRoute factoryRoute() const { return factoryRoute_; }

    SubmitResult submit(const Batch& b, uint32_t now);

    // The next message to send, if any, already counted as in flight. After a failed send, sendFailed().
    bool next(uint32_t now, most::Msg& out, bool* native = NULL);
    void identityChanged(); // discard native-bar proof, retain legacy geometry and re-arm its one-shot probe
    uint32_t nativeGeneration() const { return nativeGeneration_; }
    bool nativeSendAllowed(const most::Msg& actual, uint32_t generation, uint32_t now);
    void requestNativeRestore(uint32_t now);   // stop()/detach: put the hidden native bars back, best effort
    bool nativeRestorePending() const { return restoreDue_ || sendingRestore_; }
    // The calls that put the native strips back (21/22, true): a send of one that fails is never a terminal failure.
    bool wasRestore(const most::Msg& m) const {
        return m.fkt == kSetVisibility && (m.data == setVisibility(21,true) || m.data == setVisibility(22,true));
    }
    void nativeNotSent(const most::Msg& m, uint32_t stamp, uint32_t now);
    void sendFailed(uint32_t now);

    Status status() const { return status_; }
    bool busy() const { return haveCurrent_ || !pending_.empty(); }
    // A batch of this slot (or a clear) waits behind the one in progress.
    bool waiting(int slot) const;
    uint32_t epoch() const { return epoch_; }      // changes whenever submitted work was dropped
    uint16_t host() const { return host_; }
    uint16_t selfAddress() const { return self_; }
    // The cluster's answer to the measureHandle ImageGetSize, once it has arrived; false until then.
    bool measuredSize(int& w, int& h) const;
    // TextareaSetText calls the cluster answered with an error (a glyph its font lacks), and the last one's handle.
    uint32_t textRefusals(uint16_t* lastHandle) const;
    // A measurement is due or awaited and not yet late: a picture drawn now would be on the last size.
    bool measuring() const { return measureDue_ || (measureInFlight_ && !measureLate_); }
    // How long until tick() has something to do, for the send thread's wait; a large value when nothing is timed.
    uint32_t msUntilDeadline(uint32_t now) const;
    // A status change since the last call, for the listener.
    bool takeStatusChange(Status& s);
    TerminalStats stats() const { return stats_; }

private:
    struct InFlight { uint16_t fkt, handle; uint32_t sentMs; bool allowTimeout; };
    enum LeaveState { kLeaveNone, kLeaveHeld, kLeaveSending };

    bool nativeReady() const;
    bool wantsNativeBars();
    void onAnswer(const most::View& m, uint32_t now);
    void onNav(const most::View& m, uint32_t now);
    bool merge(Batch& into, const Batch& b);
    void fail(const char* why, uint32_t now);
    void refresh(const char* why, uint32_t now);
    bool installNativeRestore();
    void installBatch(const Batch& b);
    void installFarLeave(uint32_t now);
    void noteSent(const Call& c);
    bool touchesFar(const most::View& m) const;
    bool nativeBarsHeld() const { return barsHidden_; }
    void dropWork(uint32_t now);
    void expireDropped(uint32_t now);
    bool takeDropped(uint16_t fkt, bool byHandle, uint16_t handle, uint32_t now);
    bool awaited(const most::View& m, uint32_t now) const;
    void finishIfDone(uint32_t now);
    void endLeave(const char* outcome, uint32_t now);
    void warnBegin(uint32_t now);
    void warnMessage(const most::View& m, uint32_t now);
    void warnEnd(const char* why);
    std::string warnPrefix(uint32_t now) const;
    bool warning() const { return navActive_ && warnSeen_ && factoryRoute_ == kRouteNone && !yieldRoute_; }
    uint32_t quietLeft(uint32_t now) const;   // until the yield counts as quiet, once no route is on screen

    Config cfg_;
    bool linkUp_;
    uint16_t self_, host_;
    bool failed_, navActive_, routeOn_;
    bool frameOff_;          // the navigation switched its frame off: only frame-on draws again until the release
    uint32_t lastNavMs_;
    uint32_t navStartMs_;    // when the navigation took the terminal
    FactoryRoute factoryRoute_;
    bool yieldRoute_;        // an iDrive route was on at, or came during, this yield
    bool warnSeen_;          // this yield had a message other than a status notification
    Status status_;
    bool changed_;

    Batch current_;
    std::vector<Batch> pending_;      // at most one per slot, in the order they came
    bool haveCurrent_;
    size_t nextCall_;
    uint32_t batchStartMs_;
    std::vector<InFlight> inFlight_;
    std::vector<InFlight> dropped_;   // calls in flight when work was dropped, sentMs = the drop time
    RecentCalls recent_;
    uint32_t tag_;
    uint32_t epoch_;
    TerminalStats stats_;

    // The one-shot picture-buffer measurement (cfg_.measureHandle). Sent outside the batch queue and not tracked in
    // inFlight_, so no answer keeps the defaults instead of failing the terminal; a late one is still taken.
    bool measureDue_;        // ready, not yet asked this ready-session
    bool measureInFlight_;   // asked, waiting for the answer
    bool measureLate_;       // past copyMs, and still listening
    uint32_t measureSentMs_;
    bool haveSize_;
    int sizeW_, sizeH_;
    std::vector<uint8_t> movedTo_;   // the last place the cluster named in kGuidanceMovedFkt
    bool haveMovedTo_;
    bool compactSize_, proofPending_, currentNative_, ownFrameOn_;
    // #346 review: the bars we hid are put back when our frame goes off, when the terminal leaves ready or detaches, and
    // on stop -- a best-effort SetVisibility(21/22, true) that is never waited for and never fails the terminal.
    bool barsHidden_;        // SetVisibility-off sent on 21/22 and not put back yet
    bool sendingRestore_;    // the batch in flight is that restore (sends with or without kReady)
    bool frameOffSeen_;      // the batch that just finished switched our own panel off
    bool sendingHide_;       // the batch in flight is the hides, so barsHidden_ is only set once they went out
    bool restoreDue_;        // a restore is owed, but a batch or the link keeps it waiting
    uint32_t nativeGeneration_;
    uint32_t textRefusals_;          // TextareaSetText answered with an error, since the start
    uint16_t lastRefusedText_;       // the handle of the last one
    bool ourFar_;            // our far view is on top, by the calls we sent
    bool ourPanel1_;         // our panel 1 is on, by the calls we sent
    LeaveState leave_;       // the far-view teardown: held until farLeaveHoldMs, then sending
    bool farTouched_;        // the navigation used the far panel while the teardown was held
    bool warnLog_;           // a factory warning is being logged
    uint32_t warnStartMs_;   // when the warning began: the hold and the log count from it
    uint32_t warnLastMs_;    // this yield's last message other than a status notification: a warning is quiet from it
    uint32_t warnMsgs_, warnLongestGap_;
    std::string leaveOutcome_;   // why the teardown in progress ended other than answered
    std::vector<std::pair<uint16_t, uint32_t> > warnFkts_;   // messages per function, in order of first appearance
};

// What a HUDTerminal cluster driver needs from the transport: HudTerminal, or a test's fake.
class Port {
public:
    virtual ~Port() {}
    virtual SubmitResult submit(const Batch& b) = 0;
    virtual Status status() const = 0;
    virtual uint32_t epoch() const = 0;
    // A batch of this slot (or a clear) waits behind the one in progress: a full batch of the slot submitted now would
    // take its place.
    virtual bool waiting(int slot) const = 0;
    virtual void reset() = 0;                     // leave kFailed
    // Until everything submitted is answered: true then; false on the timeout or once the status leaves kReady.
    virtual bool waitIdle(uint32_t ms) = 0;
    // The cluster's picture-buffer size (ImageGetSize), once it has arrived; false until then, or when the transport
    // does not measure. A driver fits its box to it. Default false: a test fake need not implement it.
    virtual bool measuredSize(int& w, int& h) const { (void)w; (void)h; return false; }
    // The picture buffer is being measured (again, once the guidance moved) and the answer is not late yet: a driver
    // waits with its picture. Default false.
    virtual bool measuring() const { return false; }
    // A new guidance of ours meets a navigation we yield to: take the HUD over when that navigation has been quiet for
    // navQuietMs, even with its route still on screen (Core::claim). True when the terminal is then ready. Default
    // false: a test fake need not implement it.
    virtual bool claim() { return false; }
    // How many TextareaSetText calls the cluster refused since the start, and the last one's handle: a driver that sent
    // letters the font may lack sends that text again without them. Default 0: a test fake need not implement it.
    virtual uint32_t textRefusals(uint16_t* lastHandle) const { if (lastHandle) *lastHandle = 0; return 0; }
};

// A Core on its own thread. attach() before the client's start(). The listener runs on the terminal's thread with no
// lock held, so it may submit().
class HudTerminal : public Port {
public:
    typedef bool (*SendFn)(const most::Msg& m, void* user);
    typedef void (*StatusCb)(Status s, void* user);

    explicit HudTerminal(const Config& cfg);
    ~HudTerminal();

    // A route for 82/00, link and registry listeners and, when sending, allowSend. Without allowSend the client refuses
    // every call, which is what the shadow mode wants: the terminal only watches.
    bool attach(most::Client& c, bool sending = true);
    void setSender(SendFn fn, void* user);        // in place of the client's send (host tests)
    void setStatusListener(StatusCb cb, void* user);
    bool start();
    void stop();

    SubmitResult submit(const Batch& b);
    void reset();
    void setFactoryRoute(FactoryRoute r);
    Status status() const;
    uint32_t epoch() const;
    bool waiting(int slot) const;
    bool waitIdle(uint32_t ms);
    bool measuredSize(int& w, int& h) const;
    bool measuring() const;
    bool claim();
    uint32_t textRefusals(uint16_t* lastHandle) const;
    TerminalStats stats() const;
    void logHealth();                             // one line, from main's 60 s loop

    // What the client's callbacks feed in; public for the host tests.
    void onMessage(const most::View& m);
    void onLink(bool up, uint16_t self);
    void onRegistry(const std::vector<most::RegistryEntry>& reg);
    void onGuidanceMoved(const most::View& m);    // the cluster's kGuidanceMovedFkt to the navigation

private:
    static void* threadMain(void* self);
    static void msgTramp(const most::View& m, void* self);
    static void linkTramp(most::LinkState s, void* self);
    static void regTramp(const std::vector<most::RegistryEntry>& reg, void* self);
    static void movedTramp(const most::View& m, void* self);
    static bool clientSend(const most::Msg& m, void* self);
    struct NativeSend {
        HudTerminal* terminal; uint32_t generation, stamp; bool allowed;
    };
    static bool nativeGuard(const most::Msg& actual, void* user);
    void syncIdentity(uint32_t identity, uint16_t address);
    void run();
    void wake();

    Core core_;
    most::Client* client_;
    SendFn send_;
    void* sendUser_;
    StatusCb statusCb_;
    void* statusUser_;
    mutable pthread_mutex_t lock_;
    pthread_cond_t cond_;
    pthread_t thread_;
    bool running_, stop_;
    uint32_t clientIdentity_;
    TerminalStats lastHealth_;
};

} // namespace hudterm
} // namespace nbt

#endif
