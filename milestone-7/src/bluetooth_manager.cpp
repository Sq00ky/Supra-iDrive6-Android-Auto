// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "bluetooth_manager.hpp"
#include "bt_a2dp_policy.hpp"
#include "bt_most_a2dp.hpp"
#include "most/client.hpp"
#include "log_privacy.hpp"
#include "dsi_client.hpp"
#include "gap_parse.hpp"
#include "spp_direction.hpp"
#include "spp_rereg.hpp"
#include "status_hint.hpp"       // kHintRefusedRun: when a refusal run is worth explaining

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <string>
#include <vector>

namespace nbt {

namespace {
DsiClient g_gap;

// GapErrorCode values (libbssservice.so enum order): 0 NONE, 1 TIMEOUT, 2 BUSY,
// 3 STATE, 4 REFUSED, 5 DEFAULT, 6 INVALID_PARAM. DEFAULT is what the stack
// returns for "service name/uuid already exists", e.g. a registration left
// behind by an earlier nbt-aad run (we never deregister at shutdown).
const char* gapErrorName(uint32_t e) {
    switch (e) {
    case 0: return "OK";
    case 1: return "TIMEOUT";
    case 2: return "BUSY";
    case 3: return "STATE";
    case 4: return "REFUSED";
    case 5: return "DEFAULT (name/uuid already registered?)";
    case 6: return "INVALID_PARAM";
    default: return "FAILED";
    }
}

enum SppState { SPP_IDLE, SPP_REG_SENT, SPP_DEREG_SENT, SPP_REREG_SENT, SPP_DONE };
volatile SppState g_spp = SPP_IDLE;
volatile bool g_periodic = false;      // current deregister/register pair was started by reregister()
volatile bool g_bounce = false;
volatile uint32_t g_lastDeregErr = 0xFFFFFFFFu;   // GapErrorCode of the deregister in the current round (none = ~0)        // ... and by requestSppBounce() (handshake failed), not the periodic loop
volatile bool g_txBusy = false;        // an off-callback sendRequest is in flight
uint32_t g_stateSec = 0;               // when g_spp last changed (monotonic s)
pthread_mutex_t g_stateMx = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t g_txMx = PTHREAD_MUTEX_INITIALIZER;
pthread_mutex_t g_a2dpMx = PTHREAD_MUTEX_INITIALIZER;
BtA2dpPolicy g_a2dp;
most::Client* g_mostBt = NULL;
uint16_t g_mostBtDst = 0;
uint16_t g_mostBtHandle = 0x0100;
uint32_t g_mostBtTag = 0;

uint32_t monoSec() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint32_t)ts.tv_sec;
}

void setState(SppState s) {
    pthread_mutex_lock(&g_stateMx);
    g_spp = s;
    g_stateSec = monoSec();
    pthread_mutex_unlock(&g_stateMx);
}

// Sends from the connection thread (response callbacks) wait for a send that reregister() started on the wireless
// thread and that is still returning, so two threads never write this client's stream at once. Bounded: 200 ms.
void waitTxIdle() {
    for (int i = 0; g_txBusy && i < 200; ++i) usleep(1000);
}

void sendRegister(DsiClient* c) {
    const char* uuidCon = getenv("NBT_SPP_UUID_CON");
    if (!uuidCon || !*uuidCon) uuidCon = AA_BT_UUID;   // connect UUID: same as service UUID (INFERRED)
    std::vector<uint8_t> p;
    DsiClient::putString(p, AA_SPP_NAME);
    DsiClient::putString(p, AA_BT_UUID);
    DsiClient::putString(p, uuidCon);
    DsiClient::putU32(p, 0);   // type 0 = DevA (inferred)
    printf("[BluetoothManager] SppUuidRegister(name='%s', uuid=%s, con=%s, type=0)\n",
           AA_SPP_NAME, AA_BT_UUID, uuidCon);
    waitTxIdle();
    c->sendRequest(DSI_REQ_SPP_UUID_REGISTER, p);
}

void sendDeregister(DsiClient* c, const char* why) {
    std::vector<uint8_t> p;
    DsiClient::putString(p, AA_SPP_NAME);   // libdsiservice: deregister takes the service name only
    printf("[BluetoothManager] SppUuidDeregister(name='%s'): %s\n", AA_SPP_NAME, why);
    c->sendRequest(DSI_REQ_SPP_UUID_DEREGISTER, p);
}

uint32_t readErr(const uint8_t* pl, uint32_t len) {
    return (pl && len >= 4) ? (uint32_t)(pl[0] | (pl[1] << 8) | (pl[2] << 16) | ((uint32_t)pl[3] << 24)) : 0xffffffffu;
}

// NBT_BT_TRACE=1 (read-only diagnostics, ported from Milestone-6): subscribe to the Bluetooth stack's device / service
// informs, as Connectivity does, and log when the phone connects or drops, with uptime. Meant for "after the car
// sleeps and wakes, the phone never opens the Android Auto Bluetooth link" (Supra 2026-10-29): did the phone come back
// over Bluetooth at all, and when, against the re-registrations. Never RegisterEvents (0x02): Connectivity's list.
const uint32_t kReqDeviceListGet = 0x13, kRspDeviceListGet = 0x80000028;
const uint32_t kInfDeviceDisconnected = 0x80000000, kInfDeviceListChanged = 0x80000001;
const uint32_t kInfServiceDisconnected = 0x80000007, kInfServiceListChanged = 0x80000008;
const uint32_t kReqServiceListGet = 0x18, kRspServiceListGet = 0x8000002d;
// Incoming link requests from the phone (libbssservice EvntServiceRequest / ...Complete / ...Error).
const uint32_t kInfServiceRequest = 0x80000009, kInfServiceRequestComplete = 0x8000000a,
               kInfServiceRequestError = 0x8000000b;
SppDirection g_dir;
int g_dirMode = 0;
pthread_mutex_t g_dirMx = PTHREAD_MUTEX_INITIALIZER;
bool btTrace() {
    static int t = -1;
    if (t < 0) { const char* e = getenv("NBT_BT_TRACE"); t = (e && e[0] == '1') ? 1 : 0; }
    return t == 1;
}
double upSecBt() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + ts.tv_nsec / 1e9;
}
std::string g_phoneAddr;
uint32_t g_phoneConn = 0;
bool g_devKnown = false;   // the car has sent its device list at least once (status hint: no "connect phone" before)
bool g_listAsked = false;
// Refused phone-opened links in a row (ServiceRequestError, reset by ServiceRequestComplete), and whether the phone's
// service list was already fetched once for such a run (DSI callback thread only).
unsigned g_reqErrRun = 0;
// The phone's A2DP_SOURCE state in its last service list (-1 = not read yet).
int g_a2dpState = -1;
// Last phone request of any kind (ServiceRequest / ...Complete / ...Error), under g_dirMx.
bool g_askSeen = false;
uint32_t g_askAt = 0;
bool g_reqErrListAsked = false;
bool g_reqErrListPending = false;

const char* connName(uint32_t c) {
    static const char* const k[] = { "not in range", "in range", "connected", "service connected" };
    return c < 4 ? k[c] : "?";
}

void logServiceList(const uint8_t* pl, uint32_t len, bool withError) {
    GapServiceList L;
    uint32_t err = 0;
    if (!gapParseServiceList(pl, len, withError, L, &err)) {
        printf("[BluetoothManager] service list not parsed (%u bytes, error %u)\n", len, err);
        return;
    }
    std::string sv;
    for (size_t i = 0; i < L.services.size(); ++i) {
        char st[16];
        snprintf(st, sizeof(st), "%u", i < L.states.size() ? L.states[i] : 0u);
        sv += (i ? ", " : "") + L.services[i] + "(" + st + ")";
    }
    printf("[BluetoothManager] [%9.3f] phone %s services: %s%s%s\n", upSecBt(), logMac(L.address).c_str(), sv.c_str(),
           err ? " | error " : "", err ? gapErrorText(err) : "");
    // The phone's Bluetooth-audio link decides whether the car accepts its Android Auto serial link (#480): say it
    // once, in one line, while the car is refusing - the "check the coding" advice above is wrong in this state.
    g_a2dpState = gapServiceState(L, "A2DP_SOURCE");
    if (g_a2dpState == 0 && g_reqErrRun >= kHintRefusedRun)
        printf("[BluetoothManager] the phone has no Bluetooth audio link to the car (A2DP_SOURCE(0)) and the car has "
               "refused the Android Auto link %u times in a row: turn Bluetooth audio on for this phone (iDrive, "
               "Mobile devices, the phone, Audio), or delete the phone in iDrive and on the phone and pair it again "
               "with Audio ticked. This is not a coding problem (#480)\n", g_reqErrRun);
}

void updateDevices(DsiClient* c, const std::vector<GapDevice>& d, const char* from) {
    g_devKnown = true;
    size_t best = d.size();
    for (size_t i = 0; i < d.size(); ++i)
        if (d[i].connection >= 2 && (best == d.size() || d[i].connection > d[best].connection)) best = i;
    std::string addr = best < d.size() ? d[best].address : std::string();
    uint32_t conn = best < d.size() ? d[best].connection : 0;
    if (addr == g_phoneAddr && conn == g_phoneConn) return;
    pthread_mutex_lock(&g_a2dpMx);
    g_phoneAddr = addr;
    g_phoneConn = conn;
    pthread_mutex_unlock(&g_a2dpMx);
    if (addr.empty())
        printf("[BluetoothManager] [%9.3f] %s: no phone connected over Bluetooth (%u paired)\n", upSecBt(), from,
               (unsigned)d.size());
    else
        printf("[BluetoothManager] [%9.3f] %s: phone '%s' %s is %s over Bluetooth\n", upSecBt(), from,
               d[best].name.c_str(), logMac(addr).c_str(), connName(conn));
    if (btTrace() && !addr.empty() && conn >= 2) {   // the phone's services: diagnostics only
        std::vector<uint8_t> p;
        DsiClient::putString(p, addr.c_str());
        waitTxIdle();
        c->sendRequest(kReqServiceListGet, p);
    }
}

bool sendMostA2dpCmd(uint16_t fkt, const std::string& addr, const char* opName) {
    uint8_t mac[6];
    if (!btParseMacBytes(addr, mac)) {
        printf("[BluetoothManager] [%9.3f] MOST %s: invalid BT MAC '%s'\n", upSecBt(), opName, logMac(addr).c_str());
        fflush(stdout);
        return false;
    }
    most::Client* mc = NULL;
    uint16_t dst = 0, handle = 0;
    uint32_t tag = 0;
    pthread_mutex_lock(&g_a2dpMx);
    mc = g_mostBt;
    dst = g_mostBtDst;
    handle = g_mostBtHandle++;
    if (g_mostBtHandle == 0) g_mostBtHandle = 0x0100;
    tag = ++g_mostBtTag;
    pthread_mutex_unlock(&g_a2dpMx);
    if (!mc || dst == 0) {
        printf("[BluetoothManager] [%9.3f] MOST %s skipped: FBlock 0x54/00 not in registry yet\n", upSecBt(), opName);
        fflush(stdout);
        return false;
    }
    most::Msg msg = buildBtMostA2dpCmd(dst, fkt, handle, tag, mac);
    bool ok = mc->send(msg);
    printf("[BluetoothManager] [%9.3f] MOST %s(dst=0x%04X, addr=%s, svc=0x%02X A2DP, handle=0x%04X) -> %s\n",
           upSecBt(), opName, (unsigned)dst, logMac(addr).c_str(), (unsigned)kBtMostSvcA2dp, (unsigned)handle,
           ok ? "sent" : "FAILED");
    fflush(stdout);
    return ok;
}

void onMostBtRegistry(const std::vector<most::RegistryEntry>& reg, void*) {
    const most::RegistryEntry* e = most::findRegistryEntry(reg, kBtMostRegKey);
    uint16_t dst = e ? e->address : 0;
    bool changed = false;
    pthread_mutex_lock(&g_a2dpMx);
    if (dst != g_mostBtDst) {
        g_mostBtDst = dst;
        changed = true;
    }
    pthread_mutex_unlock(&g_a2dpMx);
    if (changed) {
        if (dst) printf("[BluetoothManager] MOST FBlock 0x54/00 (Bluetooth) discovered at 0x%04X\n", (unsigned)dst);
        else printf("[BluetoothManager] MOST FBlock 0x54/00 (Bluetooth) left registry\n");
        fflush(stdout);
    }
}

void onMostBtReply(const most::View& m, void*) {
    if (m.fblock != kBtMostFBlock || m.inst != kBtMostInst) return;
    if (m.op != most::kOpResultAck && m.op != most::kOpErrorAck) return;
    most::Client* mc = NULL;
    pthread_mutex_lock(&g_a2dpMx);
    mc = g_mostBt;
    pthread_mutex_unlock(&g_a2dpMx);
    if (!mc || m.dst != mc->selfAddress()) return; // ignore replies to iDrive HMI (e.g. 0x201A)

    uint16_t handle = 0;
    uint8_t err = 0xff;
    bool parsed = (m.op == most::kOpResultAck)
        ? parseBtMostA2dpResultAck(m.data, m.len, &handle, &err)
        : parseBtMostA2dpErrorAck(m.data, m.len, &handle, &err);
    if (m.op == most::kOpErrorAck && err == 0) err = 0xff;

    if (m.fkt == kBtMostFktDisconnectAs) {
        printf("[BluetoothManager] [%9.3f] MOST BTDDisconnectAs %s: handle=0x%04X err=0x%02X (%s)%s\n",
               upSecBt(), m.op == most::kOpResultAck ? "ResultAck" : "ErrorAck", (unsigned)handle, (unsigned)err,
               (m.op == most::kOpResultAck && err == 0) ? "OK" : "FAILED", parsed ? "" : " [short]");
        std::string reconnAddr;
        BtA2dpPolicy::Action act = BtA2dpPolicy::ACTION_NONE;
        pthread_mutex_lock(&g_a2dpMx);
        act = g_a2dp.onDisconnectResponse(err, &reconnAddr);
        pthread_mutex_unlock(&g_a2dpMx);
        if (act == BtA2dpPolicy::ACTION_RECONNECT) {
            if (!sendMostA2dpCmd(kBtMostFktConnectAs, reconnAddr, "BTDConnectAs (session already ended)")) {
                pthread_mutex_lock(&g_a2dpMx);
                g_a2dp.onConnectResponse(1u);
                pthread_mutex_unlock(&g_a2dpMx);
            }
        }
        fflush(stdout);
    } else if (m.fkt == kBtMostFktConnectAs) {
        printf("[BluetoothManager] [%9.3f] MOST BTDConnectAs %s: handle=0x%04X err=0x%02X (%s)%s\n",
               upSecBt(), m.op == most::kOpResultAck ? "ResultAck" : "ErrorAck", (unsigned)handle, (unsigned)err,
               (m.op == most::kOpResultAck && err == 0) ? "OK" : "FAILED", parsed ? "" : " [short]");
        pthread_mutex_lock(&g_a2dpMx);
        g_a2dp.onConnectResponse(err);
        pthread_mutex_unlock(&g_a2dpMx);
        g_reqErrRun = 0;
        g_reqErrListAsked = false;
        fflush(stdout);
    }
}

void onGapAttached(DsiClient* c, void*) {
    {   // read-only, always: the phone's link requests (direction learning when NBT_SPP_DIRECTION is not 0, and
        // holding the periodic re-registration while the phone is already asking)
        const uint32_t req[] = { kInfServiceRequest, kInfServiceRequestComplete, kInfServiceRequestError };
        for (size_t i = 0; i < sizeof(req) / sizeof(req[0]); ++i) c->setNotification(req[i]);
        printf("[BluetoothManager] watching the phone's incoming link requests (ServiceRequest): an Android Auto "
               "link is opened by the phone, a BMW Apps link by the car\n");
    }
    {   // always: whether a phone is connected over Bluetooth decides the iDrive row's "Waiting for Bluetooth
        // device" (status_hint.hpp). Before v1.9.116 this was NBT_BT_TRACE=1 only, so the row never got it.
        // DeviceDisconnected stays trace-only: its handler is, and an unhandled inform would reach the SPP state
        // machine below as if it were the deregister response. DeviceListChanged is always consumed before that.
        c->setNotification(kInfDeviceListChanged);
    }
    if (btTrace()) {
        const uint32_t informs[] = { kInfDeviceDisconnected, kInfServiceDisconnected, kInfServiceListChanged };
        for (size_t i = 0; i < sizeof(informs) / sizeof(informs[0]); ++i) c->setNotification(informs[i]);
        printf("[BluetoothManager] NBT_BT_TRACE=1: logging the phone's Bluetooth connection and services\n");
    }
    g_periodic = false;
    setState(SPP_REG_SENT);
    sendRegister(c);
}

void onGapData(DsiClient* c, uint32_t type, uint32_t id, uint32_t, const uint8_t* pl, uint32_t len, void*) {
    if (id == kInfServiceRequest || id == kInfServiceRequestComplete || id == kInfServiceRequestError) {
        GapReader r(pl, len);
        std::string name, addr, svc;
        if (id == kInfServiceRequest) name = r.str();
        addr = r.str();
        svc = r.str();
        const char* what = id == kInfServiceRequest ? "ServiceRequest"
                         : (id == kInfServiceRequestComplete ? "ServiceRequestComplete" : "ServiceRequestError");
        printf("[BluetoothManager] [%9.3f] %s from the phone: %s%s%s service '%s'%s\n", upSecBt(), what,
               name.empty() ? "" : "'", name.c_str(), name.empty() ? logMac(addr).c_str() : ("' " + logMac(addr)).c_str(), svc.c_str(),
               r.ok() ? "" : " (payload not fully parsed)");
        pthread_mutex_lock(&g_dirMx);
        const uint32_t nowSec = monoSec();
        if (sppRequestHolds(svc)) {        // only the Android Auto serial link holds re-registration, not A2DP/HFP
            g_askSeen = true;
            g_askAt = nowSec;
        }
        if (id != kInfServiceRequestError && g_dirMode != 0) g_dir.onPhoneRequest(svc, nowSec);
        pthread_mutex_unlock(&g_dirMx);
        if (id == kInfServiceRequestComplete) g_reqErrRun = 0;
        bool a2dpSuppressed = false;
        if (id == kInfServiceRequestError) {
            pthread_mutex_lock(&g_a2dpMx);
            a2dpSuppressed = g_a2dp.a2dpDroppedByUs();
            pthread_mutex_unlock(&g_a2dpMx);
        }
        if (id == kInfServiceRequestError && !a2dpSuppressed && ++g_reqErrRun % 60 == 5) {
            // The car's Bluetooth manager (Connectivity) refused the phone's link. One or two right after the phone
            // connects are normal: it asks before its Bluetooth audio is up, and the next request completes (seen on
            // three cars). A run of them is not about Bluetooth audio: a Z Fold8 on a Toyota (bugreport 2026-11-14) had
            // A2DP and AVRCP connected, found the service (SDP, channel 2) and passed the security check, and the car
            // still answered every channel open with DM within ~30 ms. That is Connectivity's own decision for this
            // phone: its per-device functions / pairing, or ignition (terminal R) off, the pairing menu or an NFC session.
            printf("[BluetoothManager] the car has refused the phone's Android Auto Bluetooth link %u times in a row. "
                   "The phone sees the service and the car turns the link down for this phone: check the phone's "
                   "functions in iDrive (Mobile devices, the phone's settings), delete the phone in iDrive and on the "
                   "phone and pair it again, with the ignition on and the pairing menu closed. If it keeps refusing, the car is "
                   "most likely missing coding: see coding-requirements.md on GitHub (A4A_ANDROID, "
                   "A4A_WIRELESS_ANDROID); iDrive's Android Auto row says so too\n", g_reqErrRun);
            if (!g_reqErrListAsked && !addr.empty()) {   // which of its services the car has connected (once per run)
                g_reqErrListAsked = true;
                g_reqErrListPending = true;
                std::vector<uint8_t> p;
                DsiClient::putString(p, addr.c_str());
                waitTxIdle();
                c->sendRequest(kReqServiceListGet, p);
            }
        }
        fflush(stdout);
        return;
    }
    if (!btTrace() && g_reqErrListPending && id == kRspServiceListGet) {
        g_reqErrListPending = false;
        logServiceList(pl, len, true);
        fflush(stdout);
        return;
    }
    if (id == kRspDeviceListGet || id == kInfDeviceListChanged) {
        std::vector<GapDevice> d;
        uint32_t err = 0;
        if (gapParseDeviceList(pl, len, id == kRspDeviceListGet, d, &err))
            updateDevices(c, d, id == kRspDeviceListGet ? "DeviceList" : "DeviceListChanged");
        else
            printf("[BluetoothManager] 0x%x: device list not parsed (%u bytes, error %u)\n", id, len, err);
        fflush(stdout);
        return;
    }
    if (btTrace() && (id == kRspServiceListGet || id == kInfServiceListChanged)) {
        logServiceList(pl, len, id == kRspServiceListGet);
        fflush(stdout);
        return;
    }
    if (btTrace() && (id == kInfDeviceDisconnected || id == kInfServiceDisconnected)) {
        GapReader r(pl, len);
        if (id == kInfDeviceDisconnected) {
            std::string a = r.str();
            uint32_t why = r.u32();
            printf("[BluetoothManager] [%9.3f] DeviceDisconnected %s (reason %u)\n", upSecBt(), a.c_str(), why);
        } else {
            std::string dv = r.str(), in = r.str(), a = r.str(), sv = r.str();
            uint32_t why = r.u32();
            printf("[BluetoothManager] [%9.3f] ServiceDisconnected %s '%s' (reason %u)\n", upSecBt(), a.c_str(),
                   sv.c_str(), why);
        }
        fflush(stdout);
        return;
    }
    if (id == DSI_RSP_SPP_UUID_REGISTER) {
        uint32_t err = readErr(pl, len);
        printf("[BluetoothManager] SppUuidRegister response: GapErrorCode=%u (%s)%s\n", err, gapErrorName(err),
               g_spp == SPP_REREG_SENT ? (g_periodic ? " [re-registered]" : " [retry]") : "");
        if (err != 0 && g_spp == SPP_REG_SENT) {
            setState(SPP_DEREG_SENT);
            waitTxIdle();
            sendDeregister(c, "clearing a stale registration, then retrying");
            return;
        }
        if (err == 5 && g_periodic && g_lastDeregErr == 5) {
            // Deregister 5 then register 5: in 250 of 250 logged rounds the pair came together. Logged as measured
            // codes, not read as a failure (it is not known what 5 means here: DEFAULT, "already registered?").
            static unsigned pairs = 0;
            if ((pairs++ % 20) == 0)
                printf("[BluetoothManager] deregister answered 5 and register answered 5 (%u such round(s) so far): "
                       "logged, not treated as a failure; the next automatic round follows\n", pairs);
        } else if (err != 0 && g_periodic)
            printf("[BluetoothManager] re-registering the Android Auto Bluetooth service failed: use Restart in the "
                   "iDrive menu (the next automatic try follows)\n");
        else if (err != 0)
            printf("[BluetoothManager] SPP registration still failing: the phone will not find Android Auto over Bluetooth "
                   "(reboot the head unit and try again)\n");
        else if (g_periodic)
            printf("[BluetoothManager] Android Auto Bluetooth service registered again: a connected phone can now open "
                   "the Bluetooth setup link\n");
        setState(SPP_DONE);
        if (!g_listAsked) {   // who is connected right now (later changes come as informs); always (status row)
            g_listAsked = true;
            waitTxIdle();
            c->sendRequest(kReqDeviceListGet, std::vector<uint8_t>());
        }
    } else if (g_spp == SPP_DEREG_SENT && type == 0x200 && id != kRspDeviceListGet && id != kRspServiceListGet) {
        // Deregister response (0x80000044 on the car); take the first plain response after the request.
        uint32_t err = readErr(pl, len);
        g_lastDeregErr = err;   // always register again and log what the register answers (a measurement, not a guess)
        printf("[BluetoothManager] SppUuidDeregister response (id=0x%x): GapErrorCode=%u (%s); registering again\n",
               id, err, gapErrorName(err));
        setState(SPP_REREG_SENT);
        sendRegister(c);
    } else if (type == 0x204 || type == 0x202) {
        printf("[BluetoothManager] request rejected by stub/server (type=0x%x id=0x%x)\n", type, id);
        if (g_spp == SPP_DEREG_SENT) {   // no deregister support: still try once more
            setState(SPP_REREG_SENT);
            sendRegister(c);
        } else if (g_spp == SPP_REREG_SENT) {
            setState(SPP_DONE);
        }
    }
    fflush(stdout);
}
} // namespace

void sppDirConfigure(int mode, uint32_t windowS, int model) {
    pthread_mutex_lock(&g_dirMx);
    g_dirMode = mode;
    g_dir.setWindowSeconds(windowS);
    g_dir.setModel((SppDirection::Model)model);
    pthread_mutex_unlock(&g_dirMx);
}

int sppDirMode() {
    pthread_mutex_lock(&g_dirMx);
    int m = g_dirMode;
    pthread_mutex_unlock(&g_dirMx);
    return m;
}

bool sppDirTakePhoneOpened(std::string* service) {
    pthread_mutex_lock(&g_dirMx);
    bool r = g_dirMode != 0 && g_dir.takePhoneOpened(monoSec(), service);
    pthread_mutex_unlock(&g_dirMx);
    return r;
}

int sppDirLinkResult(bool phoneOpened, bool spoke) {
    pthread_mutex_lock(&g_dirMx);
    int r = (g_dirMode != 0 && g_dir.onLinkResult(phoneOpened, spoke)) ? (int)g_dir.model() : -1;
    pthread_mutex_unlock(&g_dirMx);
    return r;
}

bool sppDirGate() {
    pthread_mutex_lock(&g_dirMx);
    bool r = g_dirMode != 0 && g_dir.gate(g_dirMode == 1);
    pthread_mutex_unlock(&g_dirMx);
    return r;
}

int sppDirModel() {
    pthread_mutex_lock(&g_dirMx);
    int r = (int)g_dir.model();
    pthread_mutex_unlock(&g_dirMx);
    return r;
}

unsigned sppDirRequests() {
    pthread_mutex_lock(&g_dirMx);
    unsigned r = g_dir.requestsSeen();
    pthread_mutex_unlock(&g_dirMx);
    return r;
}

bool sppPhoneAsking(unsigned* agoSec) {
    pthread_mutex_lock(&g_dirMx);
    bool seen = g_askSeen;
    uint32_t at = g_askAt;
    pthread_mutex_unlock(&g_dirMx);
    uint32_t now = monoSec();
    if (agoSec) *agoSec = seen ? (unsigned)(now - at) : 0;
    return sppReregHeld(seen, at, now, sppReregHoldSec());
}

BluetoothManager::BluetoothManager() : is_registered_(false) {}

BluetoothManager::~BluetoothManager() { stop(); }

bool BluetoothManager::init() {
    printf("[BluetoothManager] Initializing (DSI client to BSS_GAP.SGBluetoothGap %d.%d)\n",
           DSI_GAP_MAJOR, DSI_GAP_MINOR);
    return true;
}

bool BluetoothManager::registerAndroidAutoSdp() {
    if (is_registered_) return true;
    g_gap.setCallbacks(&onGapAttached, &onGapData, NULL);
    if (!g_gap.open(DSI_SERVICE_BLUETOOTH_GAP, DSI_ROLE_BLUETOOTH_GAP, DSI_GAP_MAJOR, DSI_GAP_MINOR)) {
        printf("[BluetoothManager] DSI client could not be created; no SDP registration\n");
        return false;
    }
    is_registered_ = true;   // request goes out asynchronously when the server attaches
    return true;
}

bool BluetoothManager::reregister(const char* why, bool bounce) {
    if (!is_registered_ || !g_gap.attached()) {
        printf("[BluetoothManager] %s: Bluetooth service not attached, nothing to re-register\n", why);
        fflush(stdout);
        return false;
    }
    pthread_mutex_lock(&g_stateMx);
    SppState s = g_spp;
    uint32_t age = monoSec() - g_stateSec;
    bool inFlight = (s == SPP_REG_SENT || s == SPP_DEREG_SENT || s == SPP_REREG_SENT);
    if (s == SPP_IDLE || (inFlight && age < 15)) {
        pthread_mutex_unlock(&g_stateMx);
        printf("[BluetoothManager] %s: a registration is still in progress, not re-registering now\n", why);
        fflush(stdout);
        return false;
    }
    if (inFlight)
        printf("[BluetoothManager] previous registration request got no answer in %u s, starting over\n", (unsigned)age);
    g_spp = SPP_DEREG_SENT;
    g_stateSec = monoSec();
    g_periodic = true;
    g_bounce = bounce;
    g_lastDeregErr = 0xFFFFFFFFu;
    pthread_mutex_unlock(&g_stateMx);

    printf("[BluetoothManager] [%9.3f] %s: re-registering the Android Auto Bluetooth service (what Restart does)\n",
           upSecBt(), why);
    pthread_mutex_lock(&g_txMx);
    g_txBusy = true;
    sendDeregister(&g_gap, "removing the registration, then registering again");
    g_txBusy = false;
    pthread_mutex_unlock(&g_txMx);
    fflush(stdout);
    return true;
}

void BluetoothManager::requestSppBounce() {
    reregister("handshake failed before the phone accepted the Wi-Fi start", true);
}

void BluetoothManager::configureA2dpDrop(bool optIn, bool nativeAudio, uint32_t settleDelaySec) {
    pthread_mutex_lock(&g_a2dpMx);
    g_a2dp.configure(optIn, nativeAudio, settleDelaySec);
    pthread_mutex_unlock(&g_a2dpMx);
    if (!optIn) return;
    if (!nativeAudio) {
        printf("[BluetoothManager] bt-drop-a2dp / NBT_BT_DROP_A2DP ignored: only permitted in Native Audio (browser) mode\n");
    } else {
        printf("[BluetoothManager] bt-drop-a2dp / NBT_BT_DROP_A2DP active (Native Audio): will disconnect A2DP via MOST FBlock 0x54 "
               "BTDDisconnectAs %u s after AA starts (HFPGW untouched) and reconnect via BTDConnectAs when AA ends\n",
               (unsigned)settleDelaySec);
    }
    fflush(stdout);
}

bool BluetoothManager::attachMostA2dp(most::Client& most) {
    bool ok = most.allowSend(kBtMostFBlock, kBtMostInst) &&
              most.addRegistryListener(&onMostBtRegistry, NULL) &&
              most.addRoute(kBtMostFBlock, kBtMostInst, kBtMostFktDisconnectAs, -1, &onMostBtReply, NULL) &&
              most.addRoute(kBtMostFBlock, kBtMostInst, kBtMostFktConnectAs, -1, &onMostBtReply, NULL);
    if (ok) {
        pthread_mutex_lock(&g_a2dpMx);
        g_mostBt = &most;
        pthread_mutex_unlock(&g_a2dpMx);
        printf("[BluetoothManager] NBT_BT_DROP_A2DP attached to MOST FBlock 0x54/00 (BTDDisconnectAs/BTDConnectAs)\n");
    } else {
        pthread_mutex_lock(&g_a2dpMx);
        g_a2dp.onRejected();
        pthread_mutex_unlock(&g_a2dpMx);
        printf("[BluetoothManager] NBT_BT_DROP_A2DP failed to attach to MOST: disabled for this run\n");
    }
    fflush(stdout);
    return ok;
}

void BluetoothManager::onAaSessionStarted() {
    pthread_mutex_lock(&g_a2dpMx);
    g_a2dp.onSessionStarted(monoSec());
    pthread_mutex_unlock(&g_a2dpMx);
}

void BluetoothManager::tickA2dpDrop() {
    std::string addr;
    BtA2dpPolicy::Action act = BtA2dpPolicy::ACTION_NONE;
    pthread_mutex_lock(&g_a2dpMx);
    if (g_mostBt && g_mostBtDst != 0)
        act = g_a2dp.tick(monoSec(), g_phoneAddr, g_phoneConn, g_a2dpState, &addr);
    pthread_mutex_unlock(&g_a2dpMx);
    if (act == BtA2dpPolicy::ACTION_DISCONNECT) {
        if (!sendMostA2dpCmd(kBtMostFktDisconnectAs, addr, "BTDDisconnectAs (AA active)")) {
            pthread_mutex_lock(&g_a2dpMx);
            g_a2dp.onDisconnectResponse(1u, NULL);
            pthread_mutex_unlock(&g_a2dpMx);
        }
    }
}

void BluetoothManager::onAaSessionEnded() {
    std::string addr;
    BtA2dpPolicy::Action act = BtA2dpPolicy::ACTION_NONE;
    pthread_mutex_lock(&g_a2dpMx);
    act = g_a2dp.onSessionEnded(&addr);
    pthread_mutex_unlock(&g_a2dpMx);
    if (act == BtA2dpPolicy::ACTION_RECONNECT) {
        if (!sendMostA2dpCmd(kBtMostFktConnectAs, addr, "BTDConnectAs (AA ended)")) {
            pthread_mutex_lock(&g_a2dpMx);
            g_a2dp.onConnectResponse(1u);
            pthread_mutex_unlock(&g_a2dpMx);
        }
    }
}

void BluetoothManager::onShutdown() {
    std::string addr;
    BtA2dpPolicy::Action act = BtA2dpPolicy::ACTION_NONE;
    pthread_mutex_lock(&g_a2dpMx);
    act = g_a2dp.onShutdown(&addr);
    pthread_mutex_unlock(&g_a2dpMx);
    if (act == BtA2dpPolicy::ACTION_RECONNECT) {
        sendMostA2dpCmd(kBtMostFktConnectAs, addr, "BTDConnectAs (shutdown)");
    }
}

void BluetoothManager::stop() {
    if (!is_registered_) return;
    // Deregistration (request 0x2f) is intentionally not sent at shutdown: the DSI
    // connection thread is detached and sending off-thread is unsafe.
    is_registered_ = false;
}

// For the iDrive status hint (status_hint.hpp): plain word reads, written on the DSI callback thread only.
int btPhoneConnState() { return g_devKnown ? (int)g_phoneConn : -1; }
unsigned btRefusedRun() { return g_reqErrRun; }
int btA2dpState() { return g_a2dpState; }
void btResetRefusedRun() { g_reqErrRun = 0; g_reqErrListAsked = false; g_a2dpState = -1; }

} // namespace nbt
