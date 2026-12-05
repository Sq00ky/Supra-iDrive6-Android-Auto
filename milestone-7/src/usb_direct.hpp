// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
#ifndef NBT_USB_DIRECT_HPP
#define NBT_USB_DIRECT_HPP

// NBT_USB_DIRECT (QNX only; on by default with Android Auto over USB, 0 turns it off): talk to a phone in accessory
// mode through libusbdi instead of devc-serusb-aoap. That driver lets every client read /dev/oap*, and a transfer that
// completes while our read() is not waiting goes to whichever client reads next (the media app's A4A handler opens
// the node too), or is lost in the driver's own queue: TLS records went missing in every burst (car logs 2026-10-31).
// Here io-usb hands the bulk-in transfers to us only, with several reads queued so a burst always has somewhere to
// land. The driver has to go first (it keeps a read queued on the same endpoint): UsbAccessory stops it once the
// phone is in accessory mode.
//
// It also switches phones itself. vdev-medialaunch asks a new USB device for its AOA protocol once, when it is
// plugged in, and only creates /dev/android* (aoap-switch) when it gets an answer. A phone that is still in "charging
// only" (or locked) does not answer then, and choosing "Android Auto" / "File transfer" on it later does not make
// medialauncher ask again: nothing happened until the phone was replugged (car, 2026-11-01). io-usb reports every
// device to us, so a device that has no /dev/android* node is asked again every second while it stays plugged in.
//
// And it keeps the driver from starting at all: it claims the driver's path in the QNX path space and refuses every
// open of it, so medialauncher's spawn fails. vdev-medialaunch then logs "spawnning devc-serusb-aoap driver failed",
// sends its clients an ADD_USB_OAP_IGN notice and leaves that accessory alone, with no retry (firmware disassembly,
// 2026-11-01). QNX drops the claim when this process exits, so the stock driver is back as soon as nbt-aad is gone.
//
// And it can reset a phone. A phone stays in accessory mode with its session running when the daemon stops or a session
// fails: it keeps streaming that session and ignores a new one until the USB connection goes away.

#include <stddef.h>
#include <stdint.h>
#include <pthread.h>
#include <string>
#include <vector>

struct usbd_connection;
struct usbd_desc_node;
struct usbd_device;
struct usbd_pipe;
struct usbd_urb;

namespace nbt {

namespace aoap {
struct Identity;
}
struct DriverClaim;

// Each completed bulk-in transfer, in the order the phone sent it. data == NULL: receiving ended (why() says why).
// Returns false to stop receiving. Called on io-usb's callback thread with the link's lock held: queue and return.
typedef bool (*UsbRxCallback)(const uint8_t* data, size_t n, void* user);

class UsbDirectLink;

class UsbDirect {
public:
    UsbDirect();
    ~UsbDirect();

    bool start();   // connects to io-usb; false (logged) when it refuses, and off QNX
    void stop();    // links must be closed first

    // Accessory devices (18d1:2d00-2d05) that io-usb reported at least min_age_s ago and that are still plugged in,
    // as stable keys.
    std::vector<std::string> accessories(double min_age_s = 0);

    // Attaches to accessory `key` and opens its bulk pipes. NULL on failure (logged).
    UsbDirectLink* open(const std::string& key);

    // USB reset of accessory `key`, which must not be open (close its link first). Blocks for the reset. false: not
    // reset (logged). The phone may stay under the same key or come back as a new device: both are normal.
    bool resetDevice(const std::string& key);

    // True once for an accessory that was already plugged in when start() connected: it went into accessory mode
    // before this daemon ran, so a session of an earlier one may still be running on it.
    bool takePresentAtStart(const std::string& key);

    // nbt-aad is about to send an accessory switch (either path: /dev/android* or switchPhones): an accessory that
    // appears after this is the phone we switched, not one left over from before, and is not reset.
    void noteSwitchSent();

    // Devices other than accessories that have been plugged in for at least min_age_s: asks each one for its AOA
    // protocol (again every second while it does not answer, for up to 2 minutes) and switches the ones that answer to
    // accessory mode with `id`. Blocks for the control transfers (1 s timeout each). Returns how many it switched.
    int switchPhones(const aoap::Identity& id, double min_age_s);

    // Devices switchPhones() has not finished with (not switched, not given up on): a phone still to be switched. Used
    // while a Wi-Fi session runs and USB leaves the phone alone (NBT_USB_OFFER).
    int pendingPhones();

    // Claims the paths medialauncher starts devc-serusb-aoap from and refuses every open of them. true when an open
    // of the path in umass-enum.cfg is now refused (checked, logged). stop() releases it.
    bool claimAoapDriver();
    void releaseAoapDriver();
    bool aoapDriverClaimed() const { return claim_ != NULL; }

    // Stops every devc-serusb-aoap process: SIGTERM, then SIGKILL if it is still there 2 s later (it does not exit
    // on SIGTERM while it holds a phone). Returns how many are still running. Call it about once a second.
    int stopAoapDriver();

    // libusbdi callbacks (no user pointer: one UsbDirect per process).
    void inserted(const void* instance);
    void removed(const void* instance);

private:
    struct Accessory {
        std::string key;
        std::vector<uint8_t> instance;   // usbd_device_instance_t
        double seen_s;                    // monotonic time of the insertion
        UsbDirectLink* link;              // attached, or NULL
        bool present_at_start;            // see takePresentAtStart()
    };
    struct Candidate {                    // a device that may be a phone not yet in accessory mode
        std::string key;
        std::vector<uint8_t> instance;   // usbd_device_instance_t
        double seen_s;
        double next_try_s;
        int last;                         // what the last attempt gave (a SwitchResult), to log changes only
        bool done;                        // switched, or given up
    };
    struct Signalled {
        long pid;
        double term_s;
        bool killed;
    };
    UsbDirect(const UsbDirect&);
    UsbDirect& operator=(const UsbDirect&);
    friend class UsbDirectLink;
    void released(UsbDirectLink* link);   // link closed: the accessory can be opened again

    pthread_mutex_t mu_;
    struct usbd_connection* conn_;
    double connected_s_;                 // guarded by mu_: when usbd_connect returned, 0 until then
    double switch_s_;                    // guarded by mu_: when nbt-aad last sent a switch, 0 = never
    std::vector<Accessory> accs_;
    std::vector<Candidate> cands_;
    std::vector<Signalled> signalled_;   // watch thread only
    DriverClaim* claim_;
};

class UsbDirectLink {
public:
    bool startRx(UsbRxCallback cb, void* user);
    bool write(const uint8_t* p, size_t n);   // one bulk-out transfer (+ a zero-length one when needed); blocks
    void abort();                             // ends receiving and a write in progress; callbacks stop
    const char* why();                        // why receiving ended
    void close();                             // after abort(): waits for the transfers, detaches; deletes this

private:
    friend class UsbDirect;
    struct RxSlot {
        UsbDirectLink* link;
        struct usbd_urb* urb;
        uint8_t* buf;
        uint64_t seq;
        bool busy;
    };
    struct Ready {
        uint64_t seq;
        std::vector<uint8_t> data;
        bool ok;
    };
    UsbDirectLink(UsbDirect* owner, const std::string& key, struct usbd_device* dev);
    ~UsbDirectLink();
    bool openPipes(unsigned config, unsigned iface, unsigned alternate);
    bool openFrom(struct usbd_desc_node* ifc, const char* how);   // the bulk in/out pair of one interface
    bool submit(RxSlot* s);                    // mu_ held
    void finish(const char* why);              // mu_ held: receiving ended
    void gone();                               // phone unplugged
    static void rxDone(struct usbd_urb* urb, struct usbd_pipe* pipe, void* handle);
    static void txDone(struct usbd_urb* urb, struct usbd_pipe* pipe, void* handle);
    bool transfer(const uint8_t* p, size_t n);

    UsbDirect* owner_;
    std::string key_;
    struct usbd_device* dev_;
    struct usbd_pipe* in_;
    struct usbd_pipe* out_;
    unsigned max_packet_out_;

    pthread_mutex_t mu_;
    pthread_cond_t cv_;
    UsbRxCallback cb_;
    void* user_;
    bool aborting_;
    bool ended_;                 // receiving ended (callback told)
    char why_[96];
    std::vector<RxSlot> slots_;
    unsigned rx_out_;            // bulk-in transfers queued in io-usb
    uint64_t next_submit_;
    uint64_t next_deliver_;
    std::vector<Ready> ready_;   // completed out of order (io-usb normally completes in order)

    struct usbd_urb* tx_urb_;
    uint8_t* tx_buf_;
    bool tx_busy_;
    bool tx_done_;
    bool tx_ok_;
    bool zlp_ok_;
};

} // namespace nbt

#endif // NBT_USB_DIRECT_HPP
