// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
// KombiListClient: the phone's "now playing" as OUR OWN instance of the KOMBI's list service (SOME/IP 0xB00E,
// REMOTEINSTRUMENTCLUSTER.RICServiceList:BMW.Kombi, TCP 160.48.199.96:30502). Opt-in: NBT_KOMBI_LIST=1 only, and
// nothing here runs before start().
//
// Why an own instance (docs/re/riclist.md, scratch/w7/riclist_bench.md): every RIC method is addressed by a
// server-allocated handle, and only ric_create (0x0001) hands one out with model ids of our own. Writing into iDrive's
// handle with our own text index is what v1.9.59 did - the KOMBI answered E_OK and drew iDrive's list, because the
// models we named were iDrive's. On the emulated Supra cluster an own instance draws in the cluster's media pop-up:
//   create -> reply walker (texts 0x03000000.., list 0x30000000) -> texts -> setListData(list)
//   -> setListCtrlData 0x2E (listed = our list; 0xFFFFFFFF closes) -> initialize, the group sent TWICE
// and the instance lives with the TCP connection, so the socket is held open.
//
// The worker (one thread, like cluster/ric_media.cpp and cluster/j29_client.cpp) is a small state machine:
//   connect -> create -> parse -> texts/list/ctrl/init x2 -> hold the socket
//   -> on a MediaState change: the same group again, at most once per kRateLimitMs (500 ms)
//   -> on a stop / AA disconnect: state 0xFFFFFFFF (close the pop-up) + dispose + close
//   -> on socket loss: reconnect with backoff and create again (the instance died with the old socket)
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
    enum { kRateLimitMs = 500, kMaxRefusals = 3 };

    KombiListClient();
    ~KombiListClient();

    // NBT_KOMBI_LIST=1 turns it on; unset (or anything but 1/on/yes/true) leaves it off. NBT_KOMBI_LIST_HOST / _PORT
    // override the address (the bench points it at 127.0.0.1:<forwarded port>). Returns true once, logs nothing.
    static bool enabled();
    static std::string hostFromEnv();
    static uint16_t portFromEnv();

    // Starts the worker. Empty host / port 0 fall back to kDefaultHost / kDefaultPort. Returns false (and logs why)
    // when the thread cannot be started; the rest of the daemon is not affected.
    bool start(const std::string& host = std::string(), uint16_t port = 0);
    // Closes the pop-up, disposes our instance and joins the worker. Safe when not started.
    void stop();

    // The phone's current track and whether it plays. Any thread, never blocks on I/O: a change wakes the worker,
    // which rate-limits groups itself. playing=false (or an empty title) closes the pop-up and disposes.
    void update(const std::string& title, const std::string& artist, const std::string& album,
                const std::string& source, bool playing);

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

private:
    enum SendResult { kSendOk = 0, kSendLink = 1, kSendRefused = 2 };

    static void* workerStub(void* self);
    void worker();
    bool connectNow(std::string* why);
    bool createNow(std::string* why);
    SendResult sendNow(uint16_t method, const Bytes& body, Bytes* payload, uint8_t* rc, std::string* why);
    SendResult readAnswer(uint16_t method, uint16_t session, Bytes* payload, uint8_t* rc, std::string* why);
    bool paint(const std::string& title, const std::string& artist, const std::string& album,
               const std::string& source, unsigned version);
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
    bool want_;
    unsigned version_;

    // Read by the accessors (under mu_), written by the worker at create.
    uint32_t handle_, listModel_, stateModel_, textBase_;
    unsigned textCount_;
    unsigned creates_, groups_, refusals_, dropped_;

    std::string host_;
    uint16_t port_;
    uint32_t rateLimitMs_, maxRefusals_, backoffFirst_, backoffMax_, nextPaintMs_;
    int ioMs_;

    // Worker only (no lock needed).
    int fd_;
    uint16_t session_;
    bool created_;
    unsigned paintedVersion_;
    uint32_t retryAtMs_, backoffMs_;
    bool needPaint_;
    OwnIds ids_;
};

} // namespace ricown
} // namespace nbt

#endif // CLUSTER_RIC_LIST_CLIENT_HPP
