// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#include "usb_direct.hpp"
#include "usb_aoap.hpp"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <time.h>

#ifdef __QNX__
#include <sys/usbdi.h>
#include <sys/procfs.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <devctl.h>
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <unistd.h>
#endif

namespace nbt {

#ifdef __QNX__

static const uint32_t kGoogleVendor = 0x18d1;
static const uint32_t kFirstAccessoryPid = 0x2d00;   // accessory, + adb, + audio, ... (AOA 1 and 2)
static const uint32_t kLastAccessoryPid = 0x2d05;
static const unsigned kRxSlots = 8;                   // bulk-in transfers kept queued in io-usb
static const size_t kRxBuf = 16384;                   // like devc-serusb-aoap -l 16384; a longer transfer continues
                                                      // in the next one (a stream to us)
static const size_t kTxBuf = 65536;
static const uint32_t kAppleVendor = 0x05ac;          // iPhones: CarPlay's, never asked
static const uint32_t kMicrochipVendor = 0x0424;      // the head unit's own hub controller (2530) and network
                                                      // adapter (9e00, umass-enum.cfg): never asked
static const double kSwitchRetryS = 1.0;              // a device that does not answer the AOA request: ask again
static const double kSwitchGiveUpS = 120.0;           // after this long plugged in without an answer, stop asking
static const unsigned kCtrlTimeoutMs = 1000;
static const size_t kCtrlBuf = 256;
// io-usb reports the devices already plugged in right after usbd_connect. A phone plugged in within this time counts
// too (it only gets a reset it didn't need), unless nbt-aad switched it itself (aoap::accessoryStartState).
static const double kPresentAtStartS = 1.0;

// Where medialauncher starts the accessory driver from (umass-enum.cfg), and what /opt/mm resolves to on the car.
static const char* const kAoapDriverPaths[] = { "/opt/mm/bin/devc-serusb-aoap",
                                                "/fs/sda0/opt/mm/bin/devc-serusb-aoap" };
static const unsigned kAoapDriverPathCount = sizeof(kAoapDriverPaths) / sizeof(kAoapDriverPaths[0]);

// AOA vendor requests (Android Open Accessory protocol).
static const uint16_t kAoaGetProtocol = 51;
static const uint16_t kAoaSendString = 52;
static const uint16_t kAoaStart = 53;

static UsbDirect* g_direct = NULL;   // libusbdi's insertion/removal callbacks carry no user pointer

static void onInsert(struct usbd_connection*, usbd_device_instance_t* inst) {
    if (g_direct) g_direct->inserted(inst);
}

static void onRemove(struct usbd_connection*, usbd_device_instance_t* inst) {
    if (g_direct) g_direct->removed(inst);
}

static std::string keyOf(const usbd_device_instance_t* inst) {
    char k[32];
    snprintf(k, sizeof(k), "usb%u.%u.%u", (unsigned)inst->path, (unsigned)inst->devno, (unsigned)inst->generation);
    return k;
}

// Classes that are never a phone; some USB sticks misbehave on the AOA request (medialauncher's oap_query_blist).
static bool neverPhone(const usbd_device_instance_t* inst) {
    switch (inst->ident.dclass) {
    case 0x01:   // audio
    case 0x03:   // HID
    case 0x07:   // printer
    case 0x08:   // mass storage
    case 0x09:   // hub
    case 0x0e:   // video
        return true;
    default:
        return inst->ident.vendor == kAppleVendor || inst->ident.vendor == kMicrochipVendor;
    }
}

static double monoS() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void deadline(struct timespec& ts, unsigned ms) {
    clock_gettime(CLOCK_REALTIME, &ts);   // pthread_cond_timedwait's default clock
    ts.tv_sec += ms / 1000;
    ts.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (ts.tv_nsec >= 1000000000L) {
        ts.tv_sec += 1;
        ts.tv_nsec -= 1000000000L;
    }
}

UsbDirect::UsbDirect() : conn_(NULL), connected_s_(0), switch_s_(0), claim_(NULL) {
    pthread_mutex_init(&mu_, NULL);
}

UsbDirect::~UsbDirect() {
    stop();
    pthread_mutex_destroy(&mu_);
}

bool UsbDirect::start() {
    if (conn_) return true;
    if (g_direct && g_direct != this) return false;
    g_direct = this;
    // Every device: accessories to read, and other devices to switch (switchPhones).
    static usbd_device_ident_t ident = { USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD,
                                         USBD_CONNECT_WILDCARD, USBD_CONNECT_WILDCARD };
    static usbd_funcs_t funcs = { _USBDI_NFUNCS, onInsert, onRemove, NULL };
    usbd_connect_parm_t parm;
    memset(&parm, 0, sizeof(parm));
    parm.vusb = USB_VERSION;
    parm.vusbd = USBD_VERSION;
    parm.ident = &ident;
    parm.funcs = &funcs;
    parm.connect_wait = USBD_CONNECT_WAIT;
    int r = usbd_connect(&parm, &conn_);
    if (r != EOK) {
        aoap::usbLog("[UsbDirect] usbd_connect failed: %s\n", strerror(r));
        conn_ = NULL;
        g_direct = NULL;
        return false;
    }
    pthread_mutex_lock(&mu_);
    connected_s_ = monoS();
    pthread_mutex_unlock(&mu_);
    aoap::usbLog("[UsbDirect] connected to io-usb: phones are switched and read through libusbdi (NBT_USB_DIRECT)\n");
    return true;
}

void UsbDirect::stop() {
    releaseAoapDriver();
    if (!conn_) return;
    usbd_disconnect(conn_);
    conn_ = NULL;
    pthread_mutex_lock(&mu_);
    accs_.clear();
    cands_.clear();
    pthread_mutex_unlock(&mu_);
    if (g_direct == this) g_direct = NULL;
}

void UsbDirect::inserted(const void* p) {
    const usbd_device_instance_t* inst = reinterpret_cast<const usbd_device_instance_t*>(p);
    std::string key = keyOf(inst);
    if (inst->ident.vendor != kGoogleVendor || inst->ident.device < kFirstAccessoryPid ||
        inst->ident.device > kLastAccessoryPid) {
        if (neverPhone(inst)) return;
        pthread_mutex_lock(&mu_);
        bool known = false;
        for (size_t i = 0; i < cands_.size(); ++i) known = known || cands_[i].key == key;   // one per device
        if (!known) {
            Candidate c;
            c.key = key;
            c.instance.assign(reinterpret_cast<const uint8_t*>(inst),
                              reinterpret_cast<const uint8_t*>(inst) + sizeof(*inst));
            c.seen_s = monoS();
            c.next_try_s = 0;
            c.last = -1;
            c.done = false;
            cands_.push_back(c);
        }
        pthread_mutex_unlock(&mu_);
        if (!known)
            aoap::usbLog("[UsbDirect] USB device %04x:%04x (class %02x) at %s\n", (unsigned)inst->ident.vendor,
                   (unsigned)inst->ident.device, (unsigned)inst->ident.dclass, key.c_str());
        return;
    }
    pthread_mutex_lock(&mu_);
    bool known = false;
    for (size_t i = 0; i < accs_.size(); ++i) known = known || accs_[i].key == key;   // one entry per device
    aoap::StartState st = aoap::kAccNew;
    double since_connect = 0, since_switch = 0;
    if (!known) {
        Accessory a;
        a.key = key;
        a.instance.assign(reinterpret_cast<const uint8_t*>(inst),
                          reinterpret_cast<const uint8_t*>(inst) + sizeof(*inst));
        a.seen_s = monoS();
        a.link = NULL;
        st = aoap::accessoryStartState(connected_s_, a.seen_s, switch_s_, kPresentAtStartS);
        a.present_at_start = aoap::resetAtStart(st);
        since_connect = connected_s_ > 0 ? a.seen_s - connected_s_ : 0;
        since_switch = switch_s_ > 0 ? a.seen_s - switch_s_ : 0;
        accs_.push_back(a);
    }
    pthread_mutex_unlock(&mu_);
    if (!known) {
        char why[128];
        switch (st) {
        case aoap::kAccAtConnect:
            snprintf(why, sizeof(why), "already there when nbt-aad connected to io-usb: reset before the first session");
            break;
        case aoap::kAccSoonAfterConnect:
            snprintf(why, sizeof(why), "appeared %.2f s after nbt-aad connected, not switched by it: reset before the "
                     "first session", since_connect);
            break;
        case aoap::kAccSwitchedByUs:
            snprintf(why, sizeof(why), "switched by nbt-aad %.2f s ago: no reset", since_switch);
            break;
        default:
            snprintf(why, sizeof(why), "plugged in %.1f s after nbt-aad connected: no reset", since_connect);
            break;
        }
        aoap::usbLog("[UsbDirect] accessory %04x:%04x at %s (interface %u): %s\n", (unsigned)inst->ident.vendor,
                     (unsigned)inst->ident.device, key.c_str(), (unsigned)inst->iface, why);
    }
}

void UsbDirect::removed(const void* p) {
    const usbd_device_instance_t* inst = reinterpret_cast<const usbd_device_instance_t*>(p);
    std::string key = keyOf(inst);
    pthread_mutex_lock(&mu_);
    for (size_t i = accs_.size(); i-- > 0;) {
        if (accs_[i].key != key) continue;
        aoap::usbLog("[UsbDirect] accessory %s removed\n", key.c_str());
        if (accs_[i].link) accs_[i].link->gone();   // lock order: UsbDirect::mu_, then the link's
        accs_.erase(accs_.begin() + i);
    }
    for (size_t i = cands_.size(); i-- > 0;) {
        if (cands_[i].key == key) cands_.erase(cands_.begin() + i);
    }
    pthread_mutex_unlock(&mu_);
}

std::vector<std::string> UsbDirect::accessories(double min_age_s) {
    std::vector<std::string> keys;
    const double now = monoS();
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < accs_.size(); ++i) {
        if (accs_[i].link || now - accs_[i].seen_s >= min_age_s) keys.push_back(accs_[i].key);
    }
    pthread_mutex_unlock(&mu_);
    return keys;
}

UsbDirectLink* UsbDirect::open(const std::string& key) {
    if (!conn_) return NULL;
    usbd_device_instance_t inst;
    bool found = false;
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < accs_.size() && !found; ++i) {
        if (accs_[i].key == key && !accs_[i].link) {
            memcpy(&inst, &accs_[i].instance[0], sizeof(inst));
            found = true;
        }
    }
    pthread_mutex_unlock(&mu_);
    if (!found) return NULL;

    // Not under mu_: io-usb's callback thread may need it meanwhile.
    struct usbd_device* dev = NULL;
    int r = usbd_attach(conn_, &inst, 0, &dev);
    if (r != EOK) {
        aoap::usbLog("[UsbDirect] %s: usbd_attach failed: %s\n", key.c_str(), strerror(r));
        return NULL;
    }
    UsbDirectLink* link = new UsbDirectLink(this, key, dev);
    if (!link->openPipes(inst.config, inst.iface, inst.alternate)) {
        delete link;   // detaches
        return NULL;
    }
    bool still = false;
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < accs_.size() && !still; ++i) {
        if (accs_[i].key == key && !accs_[i].link) {
            accs_[i].link = link;
            still = true;
        }
    }
    pthread_mutex_unlock(&mu_);
    if (!still) {
        aoap::usbLog("[UsbDirect] %s: unplugged while it was being opened\n", key.c_str());
        delete link;
        return NULL;
    }
    return link;
}

void UsbDirect::released(UsbDirectLink* link) {
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < accs_.size(); ++i) {
        if (accs_[i].link == link) accs_[i].link = NULL;
    }
    pthread_mutex_unlock(&mu_);
}

bool UsbDirect::takePresentAtStart(const std::string& key) {
    bool present = false;
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < accs_.size(); ++i) {
        if (accs_[i].key != key) continue;
        present = accs_[i].present_at_start;
        accs_[i].present_at_start = false;
    }
    pthread_mutex_unlock(&mu_);
    return present;
}

void UsbDirect::noteSwitchSent() {
    pthread_mutex_lock(&mu_);
    switch_s_ = monoS();
    pthread_mutex_unlock(&mu_);
}

bool UsbDirect::resetDevice(const std::string& key) {
    if (!conn_) return false;
    usbd_device_instance_t inst;
    bool found = false;
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < accs_.size() && !found; ++i) {
        if (accs_[i].key == key && !accs_[i].link) {
            memcpy(&inst, &accs_[i].instance[0], sizeof(inst));
            found = true;
        }
    }
    pthread_mutex_unlock(&mu_);
    if (!found) {
        aoap::usbLog("[UsbDirect] %s: not reset: unplugged, or a link is still open on it\n", key.c_str());
        return false;
    }

    // Not under mu_: the reset can make io-usb's callback thread report the phone removed, which needs it.
    struct usbd_device* dev = NULL;
    int r = usbd_attach(conn_, &inst, 0, &dev);
    if (r != EOK) {
        aoap::usbLog("[UsbDirect] %s: not reset: usbd_attach failed: %s\n", key.c_str(), strerror(r));
        return false;
    }
    r = usbd_reset_device(dev);
    usbd_detach(dev);
    if (r != EOK) {
        aoap::usbLog("[UsbDirect] %s: usbd_reset_device failed: %s\n", key.c_str(), strerror(r));
        return false;
    }
    aoap::usbLog("[UsbDirect] %s: USB reset done\n", key.c_str());
    return true;
}

// The control pipe of a device we attached to for the AOA requests.
struct Ctrl {
    struct usbd_device* dev;
    struct usbd_pipe* pipe;
    struct usbd_urb* urb;
    uint8_t* buf;
    _Uint32t len;   // bytes the last request moved
};

// One vendor request to the device, waited for inside usbd_io(): io-usb times it out and takes the URB back, so nothing
// is left queued. (With a completion callback, the car never called it back, not even after an abort: 2026-11-01.)
// false: it failed (why says how); *timed_out: the device did not answer at all.
static bool ctrlRequest(Ctrl* c, bool in, uint16_t request, uint16_t index, const char* data, size_t n,
                        bool* timed_out, char* why, size_t why_n) {
    if (!in && n) memcpy(c->buf, data, n);
    usbd_setup_vendor(c->urb, in ? (URB_DIR_IN | URB_SHORT_XFER_OK) : n ? URB_DIR_OUT : URB_DIR_NONE, request,
                      USB_TYPE_VENDOR | USB_RECIPIENT_DEVICE | (in ? USB_DIRECTION_HOST : USB_DIRECTION_DEVICE), 0,
                      index, n ? c->buf : NULL, n);
    int r = usbd_io(c->urb, c->pipe, NULL, NULL, kCtrlTimeoutMs);
    _Uint32t status = 0;
    c->len = 0;
    usbd_urb_status(c->urb, &status, &c->len);
    if (r == EOK && (status & USBD_URB_STATUS_MASK) == USBD_STATUS_CMP) return true;
    *timed_out = r == ETIMEDOUT || (status & USBD_URB_STATUS_MASK) == USBD_STATUS_TIMEOUT;
    if (*timed_out) {
        snprintf(why, why_n, "request %u: no answer in %u ms", (unsigned)request, kCtrlTimeoutMs);
    } else {
        snprintf(why, why_n, "request %u: %s (%s, status 0x%08x)", (unsigned)request,
                 (status & USBD_USB_STATUS_MASK) == USBD_STATUS_STALL ? "stall" : "failed", strerror(r),
                 (unsigned)status);
    }
    return false;
}

static void ctrlClose(Ctrl* c) {
    if (c->urb) usbd_free_urb(c->urb);
    if (c->buf) usbd_free(c->buf);
    if (c->pipe) usbd_close_pipe(c->pipe);
    if (c->dev) usbd_detach(c->dev);
    delete c;
}

// kSwitchTimedOut: the device left a request unanswered. A phone answers or refuses (stall) at once, so it is not
// asked again.
enum SwitchResult { kSwitchSent, kNoAoa, kSwitchError, kSwitchTimedOut };

// What aoap-switch does for /dev/android*: ask for the AOA protocol, send our identity, start accessory mode. The
// phone then drops off the bus and comes back as 18d1:2d0x.
static SwitchResult aoaSwitch(struct usbd_connection* conn, usbd_device_instance_t* inst, const aoap::Identity& id,
                              int* proto, char* why, size_t why_n) {
    Ctrl* c = new Ctrl();
    memset(c, 0, sizeof(*c));
    int r = usbd_attach(conn, inst, 0, &c->dev);
    if (r != EOK) {
        c->dev = NULL;
        snprintf(why, why_n, "usbd_attach: %s", strerror(r));
        ctrlClose(c);
        return kSwitchError;
    }
    struct usbd_desc_node* dn = NULL;
    usbd_descriptors_t* dd = usbd_parse_descriptors(c->dev, NULL, USB_DESC_DEVICE, 0, &dn);
    r = dd ? usbd_open_pipe(c->dev, dd, &c->pipe) : ENODEV;   // the device descriptor opens endpoint 0
    if (r != EOK) {
        c->pipe = NULL;
        snprintf(why, why_n, "opening the control pipe: %s", strerror(r));
        ctrlClose(c);
        return kSwitchError;
    }
    c->urb = usbd_alloc_urb(NULL);
    c->buf = reinterpret_cast<uint8_t*>(usbd_alloc(kCtrlBuf));
    if (!c->urb || !c->buf) {
        snprintf(why, why_n, "out of USB transfer memory");
        ctrlClose(c);
        return kSwitchError;
    }

    SwitchResult res = kSwitchSent;
    bool timed_out = false;
    if (!ctrlRequest(c, true, kAoaGetProtocol, 0, NULL, 2, &timed_out, why, why_n)) {
        res = timed_out ? kSwitchTimedOut : kNoAoa;
    } else if (c->len < 2) {
        snprintf(why, why_n, "%u-byte answer to request %u", (unsigned)c->len, (unsigned)kAoaGetProtocol);
        res = kNoAoa;
    } else if ((*proto = c->buf[0] | (c->buf[1] << 8)) == 0) {
        snprintf(why, why_n, "AOA protocol 0");
        res = kNoAoa;
    } else {
        const char* strs[6] = { id.manufacturer, id.model, id.description, id.version, id.url, id.serial };
        for (uint16_t i = 0; i < 6 && res == kSwitchSent; ++i) {
            size_t n = strlen(strs[i]) + 1;
            if (n > kCtrlBuf) n = kCtrlBuf;
            if (!ctrlRequest(c, false, kAoaSendString, i, strs[i], n, &timed_out, why, why_n)) res = kSwitchError;
        }
        if (res == kSwitchSent && !ctrlRequest(c, false, kAoaStart, 0, NULL, 0, &timed_out, why, why_n))
            res = kSwitchError;
        if (res == kSwitchError && timed_out) res = kSwitchTimedOut;
    }
    ctrlClose(c);
    return res;
}

int UsbDirect::pendingPhones() {
    int n = 0;
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < cands_.size(); ++i)
        if (!cands_[i].done) ++n;
    pthread_mutex_unlock(&mu_);
    return n;
}

int UsbDirect::switchPhones(const aoap::Identity& id, double min_age_s) {
    if (!conn_) return 0;
    const double now = monoS();
    std::vector<Candidate> due;
    pthread_mutex_lock(&mu_);
    for (size_t i = 0; i < cands_.size(); ++i) {
        const Candidate& c = cands_[i];
        if (!c.done && now - c.seen_s >= min_age_s && now >= c.next_try_s) due.push_back(c);
    }
    pthread_mutex_unlock(&mu_);

    int switched = 0;
    for (size_t i = 0; i < due.size(); ++i) {
        // Not under mu_: io-usb's callback thread may need it meanwhile.
        usbd_device_instance_t inst;
        memcpy(&inst, &due[i].instance[0], sizeof(inst));
        int proto = 0;
        char why[128] = "";
        noteSwitchSent();   // before: the phone can be back as an accessory before aoaSwitch() returns
        SwitchResult r = aoaSwitch(conn_, &inst, id, &proto, why, sizeof(why));
        const double t = monoS();
        bool give_up = r == kSwitchTimedOut || (r != kSwitchSent && t - due[i].seen_s >= kSwitchGiveUpS);
        bool still = false;
        pthread_mutex_lock(&mu_);
        for (size_t j = 0; j < cands_.size(); ++j) {
            Candidate& c = cands_[j];
            if (c.key != due[i].key) continue;
            still = true;
            c.done = r == kSwitchSent || give_up;
            c.next_try_s = t + kSwitchRetryS;
            c.last = r;
        }
        pthread_mutex_unlock(&mu_);
        if (!still) continue;   // unplugged meanwhile
        const char* k = due[i].key.c_str();
        if (r == kSwitchSent) {
            ++switched;
            aoap::usbLog("[UsbDirect] %s: AOA protocol %d: switch to accessory mode sent as '%s' / '%s'\n", k, proto,
                   id.manufacturer, id.model);
        } else if (r == kSwitchTimedOut) {
            aoap::usbLog("[UsbDirect] %s: no answer to the accessory request (%s): not a phone, not asking it again\n", k,
                   why);
        } else if (give_up) {
            aoap::usbLog("[UsbDirect] %s: still not switched after %.0f s (%s): not asking any more\n", k, kSwitchGiveUpS,
                   why);
        } else if (due[i].last != r) {
            aoap::usbLog("[UsbDirect] %s: %s (%s): asking again every %.0f s while it is plugged in\n", k,
                   r == kNoAoa ? "refused the accessory request (phone set to charging only, or locked?)"
                               : "accessory switch failed",
                   why, kSwitchRetryS);
        }
    }
    return switched;
}

// The driver path claim: a resource manager on the driver's paths that answers every open with EACCES. Only ENOENT (and
// ENOSYS) make the client library try the next server for a path, so the real file behind it is never reached.
struct DriverClaim {
    dispatch_t* dpp;
    dispatch_context_t* ctp;
    int ids[kAoapDriverPathCount];
    iofunc_attr_t attr;
    resmgr_connect_funcs_t connect;
    resmgr_io_funcs_t io;
    pthread_t thread;
    bool has_thread;
    pthread_mutex_t mu;
    bool running;
};

static int refuseOpen(resmgr_context_t*, io_open_t*, RESMGR_HANDLE_T*, void*) {
    return EACCES;
}

static bool claimRunning(DriverClaim* c) {
    pthread_mutex_lock(&c->mu);
    bool r = c->running;
    pthread_mutex_unlock(&c->mu);
    return r;
}

static void* claimThread(void* arg) {
    DriverClaim* c = reinterpret_cast<DriverClaim*>(arg);
    struct timespec tick = { 0, 500000000L };   // dispatch_block() returns ETIMEDOUT: running is checked twice a second
    dispatch_timeout(c->dpp, &tick);
    while (claimRunning(c)) {
        dispatch_context_t* r = dispatch_block(c->ctp);
        if (r) {
            c->ctp = r;
            dispatch_handler(r);
        } else if (errno != ETIMEDOUT && errno != EINTR) {
            aoap::usbLog("[UsbDirect] driver path claim: dispatch_block failed: %s\n", strerror(errno));
            break;
        }
    }
    return NULL;
}

static void freeClaim(DriverClaim* c) {
    for (unsigned i = 0; i < kAoapDriverPathCount; ++i) {
        if (c->ids[i] != -1) resmgr_detach(c->dpp, c->ids[i], _RESMGR_DETACH_ALL);
    }
    if (c->has_thread) {
        pthread_mutex_lock(&c->mu);
        c->running = false;
        pthread_mutex_unlock(&c->mu);
        pthread_join(c->thread, NULL);
    }
    if (c->ctp) dispatch_context_free(c->ctp);
    if (c->dpp) dispatch_destroy(c->dpp);
    pthread_mutex_destroy(&c->mu);
    delete c;
}

bool UsbDirect::claimAoapDriver() {
    if (claim_) return true;
    DriverClaim* c = new DriverClaim();
    memset(c, 0, sizeof(*c));
    pthread_mutex_init(&c->mu, NULL);
    c->running = true;
    for (unsigned i = 0; i < kAoapDriverPathCount; ++i) c->ids[i] = -1;
    c->dpp = dispatch_create();
    if (!c->dpp) {
        aoap::usbLog("[UsbDirect] driver path claim: dispatch_create failed: %s\n", strerror(errno));
        freeClaim(c);
        return false;
    }
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &c->connect, _RESMGR_IO_NFUNCS, &c->io);
    // Only opens are refused (spawn, stat and access all start with one); anything else is ENOSYS, which passes the
    // request on to the file system.
    c->connect.open = &refuseOpen;
    c->connect.unlink = NULL;
    c->connect.rename = NULL;
    c->connect.mknod = NULL;
    c->connect.readlink = NULL;
    c->connect.link = NULL;
    c->connect.mount = NULL;
    iofunc_attr_init(&c->attr, S_IFREG | 0555, NULL, NULL);
    resmgr_attr_t ra;
    memset(&ra, 0, sizeof(ra));
    ra.nparts_max = 1;
    ra.msg_max_size = 2048;
    unsigned attached = 0;
    for (unsigned i = 0; i < kAoapDriverPathCount; ++i) {
        // _RESMGR_FLAG_SELF: procnto hides a process's own paths from it unless asked, and then the check below would
        // not see the claim (it went past it to ENOENT on the car, 2026-11-01). Only the check opens these paths here.
        c->ids[i] = resmgr_attach(c->dpp, &ra, kAoapDriverPaths[i], _FTYPE_ANY, _RESMGR_FLAG_SELF, &c->connect,
                                  &c->io, &c->attr);
        if (c->ids[i] == -1)
            aoap::usbLog("[UsbDirect] driver path claim: %s: %s\n", kAoapDriverPaths[i], strerror(errno));
        else
            ++attached;
    }
    c->ctp = attached ? dispatch_context_alloc(c->dpp) : NULL;
    c->has_thread = c->ctp && pthread_create(&c->thread, NULL, &claimThread, c) == 0;
    if (!c->has_thread) {
        if (attached) aoap::usbLog("[UsbDirect] driver path claim: could not start its thread\n");
        freeClaim(c);
        return false;
    }

    // Our own open goes the way medialauncher's spawn does: refused only if the claim is in front of the real file.
    // The first path is the one umass-enum.cfg names; the other is only logged.
    int err[kAoapDriverPathCount];
    for (unsigned i = 0; i < kAoapDriverPathCount; ++i) {
        int fd = ::open(kAoapDriverPaths[i], O_RDONLY);
        err[i] = fd < 0 ? errno : 0;
        if (fd >= 0) ::close(fd);
        if (err[i] != EACCES)
            aoap::usbLog("[UsbDirect] driver path claim: opening %s: %s\n", kAoapDriverPaths[i],
                   err[i] ? strerror(err[i]) : "opened (not refused)");
    }
    if (err[0] != EACCES) {
        aoap::usbLog("[UsbDirect] driver path claim not effective: stopping devc-serusb-aoap instead\n");
        freeClaim(c);
        return false;
    }
    claim_ = c;
    aoap::usbLog("[UsbDirect] claimed %s: the head unit cannot start devc-serusb-aoap while nbt-aad runs "
           "(NBT_USB_CLAIM_DRIVER=0 turns this off)\n", kAoapDriverPaths[0]);
    return true;
}

void UsbDirect::releaseAoapDriver() {
    if (!claim_) return;
    freeClaim(claim_);
    claim_ = NULL;
    aoap::usbLog("[UsbDirect] released the devc-serusb-aoap path\n");
}

int UsbDirect::stopAoapDriver() {
    std::vector<long> pids;
    DIR* d = opendir("/proc");
    if (!d) return 0;
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        char* end = NULL;
        long pid = strtol(e->d_name, &end, 10);
        if (pid <= 1 || !end || *end) continue;
        char path[64];
        snprintf(path, sizeof(path), "/proc/%ld/as", pid);
        int fd = ::open(path, O_RDONLY);
        if (fd < 0) continue;
        struct {
            procfs_debuginfo info;
            char buf[PATH_MAX];
        } name;
        memset(&name, 0, sizeof(name));
        int r = devctl(fd, DCMD_PROC_MAPDEBUG_BASE, &name, sizeof(name), NULL);
        ::close(fd);
        if (r != EOK) continue;
        const char* base = strrchr(name.info.path, '/');
        base = base ? base + 1 : name.info.path;
        if (strcmp(base, "devc-serusb-aoap") == 0) pids.push_back(pid);
    }
    closedir(d);

    const double now = monoS();
    for (size_t i = signalled_.size(); i-- > 0;) {   // forget the ones that are gone
        bool alive = false;
        for (size_t j = 0; j < pids.size(); ++j) alive = alive || pids[j] == signalled_[i].pid;
        if (!alive) {
            aoap::usbLog("[UsbDirect] devc-serusb-aoap (pid %ld) has exited: only nbt-aad reads the phone now\n",
                   signalled_[i].pid);
            signalled_.erase(signalled_.begin() + i);
        }
    }
    for (size_t j = 0; j < pids.size(); ++j) {
        Signalled* s = NULL;
        for (size_t i = 0; i < signalled_.size(); ++i) {
            if (signalled_[i].pid == pids[j]) s = &signalled_[i];
        }
        if (!s) {
            kill((pid_t)pids[j], SIGTERM);
            aoap::usbLog("[UsbDirect] stopping devc-serusb-aoap (pid %ld) so it does not read the phone alongside us\n",
                   pids[j]);
            Signalled n = { pids[j], now, false };
            signalled_.push_back(n);
        } else if (!s->killed && now - s->term_s >= 2.0) {
            kill((pid_t)pids[j], SIGKILL);
            aoap::usbLog("[UsbDirect] devc-serusb-aoap (pid %ld) is still there 2 s after SIGTERM: SIGKILL\n", pids[j]);
            s->killed = true;
        }
    }
    return (int)pids.size();
}

UsbDirectLink::UsbDirectLink(UsbDirect* owner, const std::string& key, struct usbd_device* dev)
    : owner_(owner), key_(key), dev_(dev), in_(NULL), out_(NULL), max_packet_out_(512), cb_(NULL), user_(NULL),
      aborting_(false), ended_(false), rx_out_(0), next_submit_(0), next_deliver_(0), tx_urb_(NULL), tx_buf_(NULL),
      tx_busy_(false), tx_done_(false), tx_ok_(false), zlp_ok_(true) {
    why_[0] = 0;
    pthread_mutex_init(&mu_, NULL);
    pthread_cond_init(&cv_, NULL);
}

// Only reached with nothing queued in io-usb (close() leaks the link otherwise).
UsbDirectLink::~UsbDirectLink() {
    for (size_t i = 0; i < slots_.size(); ++i) {
        if (slots_[i].urb) usbd_free_urb(slots_[i].urb);
        if (slots_[i].buf) usbd_free(slots_[i].buf);
    }
    if (tx_urb_) usbd_free_urb(tx_urb_);
    if (tx_buf_) usbd_free(tx_buf_);
    if (in_) usbd_close_pipe(in_);
    if (out_) usbd_close_pipe(out_);
    if (dev_) usbd_detach(dev_);
    pthread_cond_destroy(&cv_);
    pthread_mutex_destroy(&mu_);
}

bool UsbDirectLink::openFrom(struct usbd_desc_node* ifc, const char* how) {
    usbd_descriptors_t* bin = NULL;
    usbd_descriptors_t* bout = NULL;
    usbd_descriptors_t* ed;
    struct usbd_desc_node* ep = NULL;
    int eps = 0;
    for (int k = 0; (ed = usbd_parse_descriptors(dev_, ifc, USB_DESC_ENDPOINT, k, &ep)); ++k) {
        ++eps;
        if ((ed->endpoint.bmAttributes & 0x03) != USB_ATTRIB_BULK) continue;
        if (ed->endpoint.bEndpointAddress & USB_ENDPOINT_IN) bin = ed;
        else bout = ed;
    }
    if (!bin || !bout) {
        aoap::usbLog("[UsbDirect] %s: %s: %d endpoints, no bulk in/out pair\n", key_.c_str(), how, eps);
        return false;
    }
    int ri = usbd_open_pipe(dev_, bin, &in_);
    int ro = usbd_open_pipe(dev_, bout, &out_);
    if (ri != EOK || ro != EOK) {
        aoap::usbLog("[UsbDirect] %s: opening the bulk pipes failed: in %s, out %s\n", key_.c_str(), strerror(ri),
               strerror(ro));
        if (ri == EOK) usbd_close_pipe(in_);
        if (ro == EOK) usbd_close_pipe(out_);
        in_ = out_ = NULL;
        return false;
    }
    max_packet_out_ = bout->endpoint.wMaxPacketSize ? bout->endpoint.wMaxPacketSize : 512;
    aoap::usbLog("[UsbDirect] %s: %s: bulk in 0x%02x / out 0x%02x (max packet %u / %u)\n", key_.c_str(), how,
           (unsigned)bin->endpoint.bEndpointAddress, (unsigned)bout->endpoint.bEndpointAddress,
           (unsigned)bin->endpoint.wMaxPacketSize, max_packet_out_);
    return true;
}

// The interface io-usb reported first (what devc-serusb-aoap uses), then any non-adb interface of the device.
bool UsbDirectLink::openPipes(unsigned config, unsigned iface, unsigned alternate) {
    struct usbd_desc_node* ifc = NULL;
    char how[64];
    snprintf(how, sizeof(how), "config %u interface %u", config, iface);
    if (usbd_interface_descriptor(dev_, config, iface, alternate, &ifc) && openFrom(ifc, how)) {
        // done
    } else {
        struct usbd_desc_node* dn = NULL;
        struct usbd_desc_node* cn = NULL;
        usbd_descriptors_t* ifd;
        if (!usbd_parse_descriptors(dev_, NULL, USB_DESC_DEVICE, 0, &dn) ||
            !usbd_parse_descriptors(dev_, dn, USB_DESC_CONFIGURATION, 0, &cn)) {
            aoap::usbLog("[UsbDirect] %s: no device / configuration descriptor\n", key_.c_str());
            return false;
        }
        for (int i = 0; !in_ && (ifd = usbd_parse_descriptors(dev_, cn, USB_DESC_INTERFACE, i, &ifc)); ++i) {
            snprintf(how, sizeof(how), "interface %u (class %02x/%02x)", (unsigned)ifd->interface.bInterfaceNumber,
                     (unsigned)ifd->interface.bInterfaceClass, (unsigned)ifd->interface.bInterfaceSubClass);
            if (ifd->interface.bInterfaceSubClass == 0x42) continue;   // the adb interface of 2d01 / 2d03 / 2d05
            openFrom(ifc, how);
        }
    }
    if (!(in_ && out_)) {
        aoap::usbLog("[UsbDirect] %s: no bulk in/out endpoint pair found\n", key_.c_str());
        return false;
    }
    slots_.resize(kRxSlots);
    for (size_t i = 0; i < slots_.size(); ++i) {
        RxSlot& s = slots_[i];
        s.link = this;
        s.urb = usbd_alloc_urb(NULL);
        s.buf = reinterpret_cast<uint8_t*>(usbd_alloc(kRxBuf));
        s.seq = 0;
        s.busy = false;
        if (!s.urb || !s.buf) {
            aoap::usbLog("[UsbDirect] %s: out of USB transfer memory\n", key_.c_str());
            return false;
        }
    }
    tx_urb_ = usbd_alloc_urb(NULL);
    tx_buf_ = reinterpret_cast<uint8_t*>(usbd_alloc(kTxBuf));
    if (!tx_urb_ || !tx_buf_) {
        aoap::usbLog("[UsbDirect] %s: out of USB transfer memory\n", key_.c_str());
        return false;
    }
    return true;
}

bool UsbDirectLink::submit(RxSlot* s) {
    s->seq = next_submit_++;
    usbd_setup_bulk(s->urb, URB_DIR_IN | URB_SHORT_XFER_OK, s->buf, kRxBuf);
    int r = usbd_io(s->urb, in_, &UsbDirectLink::rxDone, s, USBD_TIME_INFINITY);
    if (r != EOK) {
        --next_submit_;
        snprintf(why_, sizeof(why_), "queueing a USB read failed: %s", strerror(r));
        return false;
    }
    s->busy = true;
    ++rx_out_;
    return true;
}

bool UsbDirectLink::startRx(UsbRxCallback cb, void* user) {
    pthread_mutex_lock(&mu_);
    cb_ = cb;
    user_ = user;
    bool ok = true;
    for (size_t i = 0; i < slots_.size() && ok; ++i) ok = submit(&slots_[i]);
    pthread_mutex_unlock(&mu_);
    if (!ok) aoap::usbLog("[UsbDirect] %s: %s\n", key_.c_str(), why_);
    return ok;
}

void UsbDirectLink::finish(const char* why) {
    if (ended_) return;
    ended_ = true;
    if (!why_[0]) snprintf(why_, sizeof(why_), "%s", why);
    if (cb_) cb_(NULL, 0, user_);
}

void UsbDirectLink::rxDone(struct usbd_urb* urb, struct usbd_pipe*, void* handle) {
    RxSlot* s = reinterpret_cast<RxSlot*>(handle);
    UsbDirectLink* l = s->link;
    _Uint32t status = 0, len = 0;
    usbd_urb_status(urb, &status, &len);
    pthread_mutex_lock(&l->mu_);
    s->busy = false;
    --l->rx_out_;
    if (!l->aborting_ && !l->ended_) {
        Ready r;
        r.seq = s->seq;
        r.ok = (status & USBD_URB_STATUS_MASK) == USBD_STATUS_CMP;
        if (r.ok) {
            r.data.assign(s->buf, s->buf + len);
        } else {
            unsigned us = status & USBD_USB_STATUS_MASK;
            snprintf(l->why_, sizeof(l->why_), "USB read ended: status 0x%08x%s", (unsigned)status,
                     us == USBD_STATUS_DEV_NOANSWER ? " (phone gone)" : us == USBD_STATUS_STALL ? " (stall)" : "");
        }
        l->ready_.push_back(r);
        // Hand transfers over in the order they were queued (io-usb completes them in order on one pipe).
        bool progress = true;
        while (progress && !l->ended_) {
            progress = false;
            for (size_t i = 0; i < l->ready_.size(); ++i) {
                if (l->ready_[i].seq != l->next_deliver_) continue;
                Ready t;
                t.data.swap(l->ready_[i].data);
                t.ok = l->ready_[i].ok;
                l->ready_.erase(l->ready_.begin() + i);
                ++l->next_deliver_;
                progress = true;
                if (!t.ok) l->finish("USB read failed");
                else if (!t.data.empty() && !l->cb_(&t.data[0], t.data.size(), l->user_))
                    l->finish("session not reading");
                break;
            }
        }
        if (r.ok && !l->ended_ && !l->submit(s)) l->finish("queueing a USB read failed");
    }
    pthread_cond_broadcast(&l->cv_);
    pthread_mutex_unlock(&l->mu_);
}

void UsbDirectLink::txDone(struct usbd_urb* urb, struct usbd_pipe*, void* handle) {
    UsbDirectLink* l = reinterpret_cast<UsbDirectLink*>(handle);
    _Uint32t status = 0, len = 0;
    usbd_urb_status(urb, &status, &len);
    pthread_mutex_lock(&l->mu_);
    l->tx_ok_ = (status & USBD_URB_STATUS_MASK) == USBD_STATUS_CMP;
    l->tx_done_ = true;
    pthread_cond_broadcast(&l->cv_);
    pthread_mutex_unlock(&l->mu_);
}

bool UsbDirectLink::transfer(const uint8_t* p, size_t n) {
    pthread_mutex_lock(&mu_);
    if (aborting_ || ended_ || tx_busy_) {
        pthread_mutex_unlock(&mu_);
        return false;
    }
    tx_busy_ = true;
    tx_done_ = false;
    pthread_mutex_unlock(&mu_);
    if (n) memcpy(tx_buf_, p, n);
    usbd_setup_bulk(tx_urb_, URB_DIR_OUT, tx_buf_, n);
    int r = usbd_io(tx_urb_, out_, &UsbDirectLink::txDone, this, USBD_TIME_INFINITY);
    pthread_mutex_lock(&mu_);
    if (r != EOK) {
        tx_busy_ = false;
        pthread_mutex_unlock(&mu_);
        aoap::usbLog("[UsbDirect] %s: USB write of %u bytes failed: %s\n", key_.c_str(), (unsigned)n, strerror(r));
        return false;
    }
    // abort() makes io-usb complete it; the wait is bounded anyway so a lost completion cannot hang the writer.
    unsigned waited_ms = 0;
    while (!tx_done_ && !(aborting_ && waited_ms >= 2000)) {
        struct timespec ts;
        deadline(ts, 100);
        pthread_cond_timedwait(&cv_, &mu_, &ts);
        if (aborting_) waited_ms += 100;
    }
    bool ok = tx_done_ && tx_ok_;
    if (tx_done_) tx_busy_ = false;   // else the URB stays io-usb's: close() leaks the link rather than free it
    pthread_mutex_unlock(&mu_);
    return ok;
}

bool UsbDirectLink::write(const uint8_t* p, size_t n) {
    while (n > 0) {
        size_t c = n < kTxBuf ? n : kTxBuf;
        if (!transfer(p, c)) return false;
        p += c;
        n -= c;
        // A transfer that is a whole number of packets needs a zero-length one after it, or the phone's read waits
        // for more.
        if (n == 0 && c % max_packet_out_ == 0 && zlp_ok_ && !transfer(p, 0)) {
            pthread_mutex_lock(&mu_);
            bool stopping = aborting_ || ended_;
            pthread_mutex_unlock(&mu_);
            if (stopping) return false;
            zlp_ok_ = false;
            aoap::usbLog("[UsbDirect] %s: zero-length USB write refused: not sending them any more\n", key_.c_str());
        }
    }
    return true;
}

void UsbDirectLink::abort() {
    pthread_mutex_lock(&mu_);
    bool first = !aborting_;
    aborting_ = true;
    pthread_mutex_unlock(&mu_);
    if (!first) return;
    // Not under mu_: io-usb may complete the transfers (and call rxDone / txDone) right here.
    usbd_abort_pipe(in_);
    usbd_abort_pipe(out_);
    pthread_mutex_lock(&mu_);
    pthread_cond_broadcast(&cv_);
    pthread_mutex_unlock(&mu_);
}

void UsbDirectLink::gone() {
    pthread_mutex_lock(&mu_);
    snprintf(why_, sizeof(why_), "phone unplugged");
    finish("phone unplugged");
    pthread_mutex_unlock(&mu_);
}

const char* UsbDirectLink::why() {
    return why_[0] ? why_ : "stopped";
}

void UsbDirectLink::close() {
    abort();
    pthread_mutex_lock(&mu_);
    for (unsigned waited = 0; (rx_out_ || tx_busy_) && waited < 2000; waited += 100) {
        struct timespec ts;
        deadline(ts, 100);
        pthread_cond_timedwait(&cv_, &mu_, &ts);
    }
    bool drained = !rx_out_ && !tx_busy_;
    unsigned left = rx_out_;
    pthread_mutex_unlock(&mu_);
    if (!drained) {
        // io-usb still owns some transfers: freeing them could crash in a late callback. Keep it all, and keep the
        // accessory marked as in use until the phone is unplugged.
        aoap::usbLog("[UsbDirect] %s: %u USB transfers did not complete after the abort: leaving them until the phone is "
               "replugged\n", key_.c_str(), left);
        return;
    }
    owner_->released(this);
    delete this;
}

#else   // host builds (tests): there is no io-usb

UsbDirect::UsbDirect() : conn_(NULL), connected_s_(0), switch_s_(0), claim_(NULL) { pthread_mutex_init(&mu_, NULL); }
UsbDirect::~UsbDirect() { pthread_mutex_destroy(&mu_); }
bool UsbDirect::start() {
    aoap::usbLog("[UsbDirect] needs QNX io-usb: not available here\n");
    return false;
}
void UsbDirect::stop() {}
std::vector<std::string> UsbDirect::accessories(double) { return std::vector<std::string>(); }
UsbDirectLink* UsbDirect::open(const std::string&) { return NULL; }
bool UsbDirect::resetDevice(const std::string&) { return false; }
bool UsbDirect::takePresentAtStart(const std::string&) { return false; }
void UsbDirect::noteSwitchSent() {}
int UsbDirect::switchPhones(const aoap::Identity&, double) { return 0; }
int UsbDirect::pendingPhones() { return 0; }
bool UsbDirect::claimAoapDriver() { return false; }
void UsbDirect::releaseAoapDriver() {}
int UsbDirect::stopAoapDriver() { return 0; }
void UsbDirect::inserted(const void*) {}
void UsbDirect::removed(const void*) {}
void UsbDirect::released(UsbDirectLink*) {}

bool UsbDirectLink::startRx(UsbRxCallback, void*) { return false; }
bool UsbDirectLink::write(const uint8_t*, size_t) { return false; }
void UsbDirectLink::abort() {}
const char* UsbDirectLink::why() { return "no io-usb"; }
void UsbDirectLink::close() {}

#endif

} // namespace nbt
