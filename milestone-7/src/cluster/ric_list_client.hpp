// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// KombiListClient: the phone's "now playing" as OUR OWN instance of the KOMBI's list service (SOME/IP 0xB00E,
// REMOTEINSTRUMENTCLUSTER.RICServiceList:BMW.Kombi, TCP 160.48.199.96:30502). On by default (NBT_KOMBI_LIST=0 turns it off), and
// nothing here runs before start().
//
// Why an own instance (docs/re/riclist.md, scratch/w7/riclist_bench.md): every RIC method is addressed by a
// server-allocated handle, and only ric_create (0x0001) hands one out with model ids of our own. Writing into iDrive's
// handle with our own text index is what v1.9.59 did - the KOMBI answered E_OK and drew iDrive's list, because the
// models we named were iDrive's. On the emulated Supra cluster an own instance draws in the cluster's media pop-up:
//   create -> reply walker (texts 0x03000000.., list 0x30000000) -> texts -> setListData(list)
//   -> setListCtrlData 0x2E (listed = our list; 0xFFFFFFFF closes; only when the pop-up is opened) -> initialize,
//   the group sent TWICE
// and the instance lives with the TCP connection, so the socket is held open.
//
// The worker (one thread, like cluster/ric_media.cpp and cluster/j29_client.cpp) is a small state machine:
//   connect -> create -> parse -> texts/list/ctrl/init x2 -> hold the socket
//   -> on a MediaState change: the texts and the list again, at most once per kRateLimitMs (500 ms). A track change
//      does NOT open the pop-up (NBT_KOMBI_LIST_SHOW_ON_TRACK, default 0): on the car the HUD mirrors the panel's list
//      pop-up, so an unsolicited open shows the song list on the HUD. Only a thumb-wheel roll opens it; while it is
//      open (= the user rolled) a track change is painted in place.
//   -> kShowMs after the last paint / wheel step: state 0xFFFFFFFF (the pop-up fades), the instance and the socket stay
//   -> on a track with no metadata / an AA disconnect (update() with an empty title) or stop(): close + dispose + close
//   -> on socket loss: reconnect with backoff and create again (the instance died with the old socket)
// The rows are "Previous" / the track title / "Next", and the title row is display-only: the cursor only ever sits on
// Previous or Next (a turn up from Next lands on Previous and vice versa, skipping the title; both ends clamp), so the
// cluster never highlights the song name and there is no play/pause action anywhere on this list. A press on Previous
// is AA previous, a press on Next is AA next; a new track and a reopen both put the cursor on Next. The wheel is read
// on the head-unit side (car/mfl.hpp, car/ccs_input.cpp): the cluster has no wheel input of its own, and iDrive's HMI
// moves its own list by sending these same frames.
// update() only takes a mutex and signals: the session thread never waits on the network.
//
// Fail closed (the car's iDrive already owns handle 0x64 there): every frame goes through ricown::ownBody(), so only
// the handle and model ids OUR create reply returned can reach the wire; the handle and ids are logged at create
// time; a reply that hands us iDrive's list / state models (0x6B / 0x65 / 0x70 / 0x71) is never written to - the
// client logs it and closes its socket without a dispose. A refusal (0x21 unknown handle, 0x22 refused, 0x27 model
// type mismatch, ...) closes the pop-up and disposes, is retried with backoff, and after kMaxRefusals the feature
// gives up for the rest of the run.
#ifndef CLUSTER_RIC_LIST_CLIENT_HPP
#define CLUSTER_RIC_LIST_CLIENT_HPP

#include <pthread.h>
#include <stdint.h>
#include <stddef.h>
#include <string>

#include "cluster/ric_list_frames.hpp"

namespace nbt {
namespace ricown {

class KombiListClient {
public:
    static const uint16_t kDefaultPort = 30502;
    static const char* const kDefaultHost;   // 160.48.199.96
    enum { kRateLimitMs = 500, kMaxRefusals = 3, kShowMs = 5000, kRowsShown = 3, kRtlChars = 24 };

    // What a thumb-wheel press means on the row the cursor is on. There is no play/pause: the title row is not a
    // menu option, so nothing can select it.
    enum WheelAction { kPressNone = 0, kPressPrevious = 1, kPressNext = 2 };
    // The three rows of the list body. kRowTitle is display-only (never a cursor position).
    enum { kRowPrevious = 0, kRowTitle = 1, kRowNext = 2, kRowDefault = kRowNext };
    // Where one turn from the rest position puts the cursor: dir < 0 = down (towards Next), > 0 = up (towards
    // Previous). With two selectable rows the answer depends only on the direction, which is also what clamps a turn
    // that is already at its end.
    static unsigned rowAfterTurn(unsigned row, int dir);

    KombiListClient();
    ~KombiListClient();

    // nbt::kombiListEnabled(): NBT_KOMBI_LIST, defaulted by main() to on for a J29 only. NBT_KOMBI_LIST_HOST / _PORT
    // override the address (the bench points it at 127.0.0.1:<forwarded port>). Returns true once, logs nothing.
    static bool enabled();
    static std::string hostFromEnv();
    static uint16_t portFromEnv();
    // NBT_KOMBI_LIST_SHOW_MS: how long the pop-up stays up after the last paint / wheel step (default 5000; 0 = never
    // fade, anything below 200 is read as 200).
    static uint32_t showMsFromEnv();
    // NBT_KOMBI_LIST_SHOW_ON_TRACK: opt back in to opening the pop-up on a track change (default 0 = only the thumb
    // wheel opens it; a silent update sends the texts and the list but no 0x2E open).
    static bool showOnTrackFromEnv();
    // NBT_KOMBI_LIST_RTL_CHARS: the longest header / title line with right-to-left letters (Hebrew, Arabic, ...), in
    // characters (default kRtlChars; 0 = no cut of our own, else 4..60). The cluster cuts off what does not fit on the
    // right, which is the beginning of a right-to-left line, so a longer one is cut here at its end and ends in "...".
    // Off with NBT_KOMBI_BIDI=0.
    static unsigned rtlCharsFromEnv();

    // The texts of the header row and the title row, as paint() sends them before they are put in drawing order:
    // maxUnits = the text model's size in UTF-16 units (0 = no limit), rtlChars as rtlCharsFromEnv().
    static std::string headerRow(const std::string& source, const std::string& artist, unsigned maxUnits,
                                 unsigned rtlChars);
    static std::string titleRow(const std::string& title, unsigned maxUnits, unsigned rtlChars);

    // Starts the worker. Empty host / port 0 fall back to kDefaultHost / kDefaultPort. Returns false (and logs why)
    // when the thread cannot be started; the rest of the daemon is not affected.
    bool start(const std::string& host = std::string(), uint16_t port = 0);
    // Closes the pop-up, disposes our instance and joins the worker. Safe when not started.
    void stop();

    // The phone's current track and whether it plays. Any thread, never blocks on I/O: a change wakes the worker,
    // which rate-limits groups itself. An empty title (AA ended / nothing to show) closes the pop-up and disposes;
    // playing=false with a title (paused / stopped) redraws once and lets the fade close it - the instance stays.
    void update(const std::string& title, const std::string& artist, const std::string& album,
                const std::string& source, bool playing);

    // ---- thumb wheel (any thread, never blocks) ----------------------------------------------------------------
    // One turn away from the 7f rest position: dir < 0 = down (towards Next), > 0 = up (towards Previous). While the
    // pop-up is shown the cursor moves between Previous and Next (never onto the title, clamped at both rows) and the
    // group is re-sent; while it is hidden the turn reopens the pop-up on Next and does not move it.
    void wheelTurn(int dir);
    // The press: acts on the row the cursor is on (Previous -> kPressPrevious, Next -> kPressNext). kPressNone with
    // the pop-up hidden (nothing was shown to press).
    WheelAction wheelPress();

    // A selection the KOMBI reports back on our instance (0x2C, never sent by us): the action the row means, delivered
    // on the worker thread. Optional; the car captures never showed one, the log line above says so when it happens.
    typedef void (*SelectFn)(int action, void* user);
    void setSelectHook(SelectFn fn, void* user);

    // State for the log line / the bench / the host test.
    bool shown() const;            // the pop-up is up (after a paint, before the fade)
    unsigned cursorRow() const;    // 0 Previous or 2 Next - never 1 (the title row is display-only)
    unsigned fades() const;        // how often the pop-up was faded out
    unsigned cursorMoves() const;  // cursor groups sent
    unsigned events() const;       // unsolicited frames the KOMBI sent us
    bool handlesWheel() const;     // running, created at least once, not given up: the wheel belongs to this client

    // What the create reply gave us (0 before one). Logged at create time; the accessors are for the log line, the
    // bench and the host test.
    uint32_t handle() const;
    uint32_t listModel() const;
    uint32_t stateModel() const;
    uint32_t textBase() const;
    unsigned textCount() const;
    unsigned creates() const;      // create requests answered with a usable reply
    unsigned groups() const;       // painted groups (texts + list + ctrl + init, twice)
    unsigned refusals() const;     // refused requests (0x21 / 0x22 / 0x27 / an unusable reply)
    unsigned dropped() const;      // duplicate / stale answers skipped (the Supra answers twice)
    bool gaveUp() const;           // fail-closed: no more attempts this run
    bool running() const;

    // Test / bench knobs, before start(): minimum spacing of two groups, how many refusals end the feature, the first
    // and longest reconnect delay, and the connect / per-reply timeout.
    void setRateLimitMs(uint32_t ms);
    void setMaxRefusals(unsigned n);
    void setBackoffMs(uint32_t first, uint32_t maxMs);
    void setIoTimeoutMs(int ms);
    void setShowMs(uint32_t ms);
    void setShowOnTrack(bool on);

private:
    enum SendResult { kSendOk = 0, kSendLink = 1, kSendRefused = 2 };

    static void* workerStub(void* self);
    void worker();
    bool connectNow(std::string* why);
    bool createNow(std::string* why);
    SendResult sendNow(uint16_t method, const Bytes& body, Bytes* payload, uint8_t* rc, std::string* why);
    SendResult readAnswer(uint16_t method, uint16_t session, Bytes* payload, uint8_t* rc, std::string* why);
    bool paint(const std::string& title, const std::string& artist, const std::string& album,
               const std::string& source, unsigned version, bool open);
    bool sendCursor(unsigned row);
    bool fadeOut();
    void noteEvent(const Bytes& m);
    static std::string headerFor(const std::string& source, const std::string& artist, unsigned maxUnits,
                                 unsigned rtlChars);
    bool closeAndDispose();
    void linkLost();
    void refuse(const char* why, uint8_t rc);
    void failClosed(const char* why);
    void scheduleRetry();
    void sleepMs(uint32_t ms);
    bool stopping();
    void closeFd();

    static std::string fitText(const std::string& s, unsigned maxUnits);

    pthread_t thread_;
    mutable pthread_mutex_t mu_;
    pthread_cond_t cv_;
    bool running_, stop_, gaveUp_;

    // Published by update() (under mu_): the rows we would show, and a version that changes with them.
    std::string title_, artist_, album_, source_;
    bool want_, playing_;
    unsigned version_;

    // Wheel / pop-up state (under mu_). The rows a turn asked for wait in a small ring, so two turns before the worker
    // gets to the socket are two cursor frames and not one (a fast spin must not swallow the rows in between).
    bool shown_, reopenPending_;      // shown_ = the pop-up is open (only a wheel opens it); reopenPending_ = a roll
    bool showOnTrack_, showOnTrackExplicit_;
    unsigned cursorRow_;
    enum { kCursorQueue = 4 };
    unsigned cursorQueue_[kCursorQueue], cursorHead_, cursorTail_, cursorCount_;
    unsigned fades_, cursorMoves_, events_;

    // Read by the accessors (under mu_), written by the worker at create.
    uint32_t handle_, listModel_, stateModel_, textBase_;
    unsigned textCount_;
    unsigned creates_, groups_, refusals_, dropped_;

    std::string host_;
    uint16_t port_;
    uint32_t rateLimitMs_, maxRefusals_, backoffFirst_, backoffMax_, nextPaintMs_, showMs_;
    unsigned rtlChars_;
    bool showMsExplicit_;
    int ioMs_;
    SelectFn selectHook_;
    void* selectUser_;

    // Worker only (no lock needed).
    int fd_;
    uint16_t session_;
    bool created_;
    unsigned paintedVersion_;
    uint32_t retryAtMs_, backoffMs_;
    bool needPaint_;
    uint32_t fadeAtMs_;
    OwnIds ids_;
};

} // namespace ricown
} // namespace nbt

#endif // CLUSTER_RIC_LIST_CLIENT_HPP
